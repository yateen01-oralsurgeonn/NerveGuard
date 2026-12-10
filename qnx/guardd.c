/*
 * guardd.c - NerveGuard safety monitor (QNX 8.0)
 *
 * SIMULATION ONLY. Synthetic geometry, no patient data, not a medical device.
 *
 * Two threads, joined by QNX native message passing:
 *   io thread     (prio IO_PRIO)     recvfrom() UDP tool position -> MsgSend()
 *   safety thread (prio SAFETY_PRIO) MsgReceive() -> distance to nerve -> decide
 *
 * The simulated output starts OFF. It is enabled once, after STARTUP_PACKETS
 * valid in-sequence packets. Decision while enabled: if the tool tip comes
 * within THRESHOLD_MM of the nerve centreline, a reading is not finite, the
 * input goes silent, GAP_LIMIT or more packets in a row are missing, or a
 * sequence number does not advance, "cut the handpiece" (a flag + a log line;
 * there is no real output pin). The cut-off stays latched until the process exits.
 *
 * Latency measured here = ClockCycles() at packet arrival (right after
 * recvfrom returns) -> ClockCycles() once the decision is made. It does NOT
 * include network or sender time. Under QEMU these are EMULATOR timings.
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include <unistd.h>
#include <pthread.h>
#include <sched.h>
#include <errno.h>
#include <time.h>
#include <sys/neutrino.h>
#include <sys/syspage.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <poll.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/iofunc.h>
#include <sys/dispatch.h>
#include <sys/resmgr.h>
#include <signal.h>
#include "heartbeat.h"

#define THRESHOLD_MM   2.0f
#define PORT           5005
#define MAX_NERVE_PTS  4096
#define MAX_SAMPLES    400000
#define END_SEQ        0xFFFFFFFFu

#ifndef WATCHDOG_MS
#define WATCHDOG_MS 20   /* while enabled: no new packet for this long -> cut off */
#endif
#ifndef STARTUP_PACKETS
#define STARTUP_PACKETS 50   /* valid in-sequence packets needed before the output is enabled (our own assumption) */
#endif

#ifndef GAP_LIMIT
#define GAP_LIMIT 5          /* this many or more packets lost in a row -> cut off (our own assumption, no data behind it yet) */
#endif
#define END_SILENCE_MS    1000   /* after at least one packet: this long with no datagram closes the run */
#define IO_RCV_TIMEOUT_MS 100    /* how often the io thread wakes to check for that silence */

#ifndef SAFETY_PRIO
#define SAFETY_PRIO 250
#endif
#ifndef IO_PRIO
#define IO_PRIO 200
#endif

#pragma pack(push, 1)
typedef struct { uint32_t seq; float x, y, z; } pkt_t;        /* 16 bytes, little-endian */
#pragma pack(pop)

typedef struct { pkt_t p; uint64_t t_rx; } req_t;
typedef struct { uint8_t tripped; uint8_t state; uint8_t reason; float dist; } rep_t;

/* Status datagram, io thread -> the sender of each position packet (plan S1, DEMO-SPEC 1.2).
 * 12 bytes, little-endian: seq, state (0 STARTUP, 1 ENABLED, 2 CUTOFF), reason (0 none,
 * 1 proximity, 2 bad input, 3 watchdog, 4 sequence gap, 5 repeated sequence), 0, distance.
 * It is sent after MsgSend returns, so it never adds to the decision time. */
#pragma pack(push, 1)
typedef struct { uint32_t seq; uint8_t state, reason; uint16_t zero; float dist; } status_t;
#pragma pack(pop)

static float nx[MAX_NERVE_PTS], ny[MAX_NERVE_PTS], nz[MAX_NERVE_PTS];
static int   n_nerve = 0;
static int   chid = -1;
static uint64_t cps;                       /* cycles per second */

static double *lat_us;                     /* per-packet latency */
static uint32_t *lat_seq;
static float *lat_dist;
static int    n_lat = 0;

static int run_prio_min = 1000, run_prio_max = -1;
static int bad_input = 0;                  /* packets with non-finite coordinates (treated as a breach) */
static const char *cutoff_reason = "";      /* "proximity", "bad input", "watchdog", "sequence gap" or "repeated sequence" */
static uint32_t gap_lost = 0;               /* sequence gap cut-off: packets missing before the latching packet */
static uint32_t rep_prev = 0;               /* repeated sequence cut-off: the number seen just before */
static int    wd_trips = 0;                 /* watchdog expiries (only the first latches; later ones are counted) */
static double wd_gap_ms = 0;                /* measured silence when the watchdog first fired */
static uint32_t wd_last_seq = 0;            /* last packet seen before the silence */

#ifndef FIXED_PRIO
#define FIXED_PRIO 1   /* 1: safety thread keeps its own priority; 0: QNX default (inherits the sender's) */
#endif

static uint8_t cutoff_code = 0;             /* cutoff_reason as a status code; set after the decision, not in latch() */
static volatile int cutoff_latched = 0;
static uint32_t cutoff_seq = 0;             /* valid only while cutoff_latched is 1; no value means "unset" */
static int      cutoff_recorded = 0;        /* 1 once the distance and latency of the latching packet are stored */
static double   cutoff_lat_us = 0;
static float    cutoff_dist = 0;
static int      io_done = 0;
/* Sequence counters. They run in every state, also after a cut-off. */
static unsigned seq_gaps = 0;               /* times one or more sequence numbers were missing */
static unsigned long long seq_lost = 0;     /* missing sequence numbers in total */
static unsigned seq_max_gap = 0;            /* most numbers missing in a row */
static unsigned seq_repeated = 0;           /* packets whose number was equal to or lower than the one before */
static unsigned malformed = 0;              /* datagrams of the wrong size (io thread; read after it has ended) */
static int      end_by_silence = 0;         /* 1: the run was closed by silence, not by the end marker */
static int      sock = -1;                  /* UDP socket, bound in main before the threads start */
static int      coid = -1;                  /* io thread's connection to the safety thread's channel */
static int      sup_coid = -1;              /* connection to guardsup; -1: run without a supervisor, no heartbeat */

/* A check failed before the threads were started: print one line and exit.
 * The exit code tells the caller why (2 nerve file, 3 UDP, 4 real-time setup). */
static void refuse(int code, const char *fmt, ...)
{
    va_list ap;
    printf("REFUSED: ");
    va_start(ap, fmt); vprintf(fmt, ap); va_end(ap);
    printf("\n");
    fflush(stdout);
    exit(code);
}

/* Returns NULL when the nerve file is usable, else the reason it is refused.
 * Nothing is skipped silently: a line that is not three finite numbers refuses the whole file. */
static const char *load_nerve(const char *path)
{
    static char why[160];
    char line[256];
    int ln = 0;
    FILE *f = fopen(path, "r");
    if (!f) { snprintf(why, sizeof why, "cannot open: %s", strerror(errno)); return why; }
    why[0] = '\0';
    while (fgets(line, sizeof line, f)) {
        float a, b, c; char extra;
        ln++;
        if (line[strspn(line, " \t\r\n")] == '\0') continue;            /* empty line */
        if (sscanf(line, "%f ,%f ,%f %c", &a, &b, &c, &extra) != 3) {
            snprintf(why, sizeof why, "line %d: not three numbers", ln); break;
        }
        if (!isfinite(a) || !isfinite(b) || !isfinite(c)) {
            snprintf(why, sizeof why, "line %d: value is not finite", ln); break;
        }
        if (n_nerve >= MAX_NERVE_PTS) {
            snprintf(why, sizeof why, "more than %d points", MAX_NERVE_PTS); break;
        }
        nx[n_nerve] = a; ny[n_nerve] = b; nz[n_nerve] = c; n_nerve++;
    }
    fclose(f);
    if (why[0]) return why;
    if (n_nerve < 2) { snprintf(why, sizeof why, "fewer than 2 points"); return why; }
    double len = 0.0;
    for (int i = 0; i + 1 < n_nerve; i++) {
        double dx = (double)nx[i+1] - nx[i], dy = (double)ny[i+1] - ny[i], dz = (double)nz[i+1] - nz[i];
        len += sqrt(dx*dx + dy*dy + dz*dz);
    }
    if (!isfinite(len) || !(len > 0.0)) { snprintf(why, sizeof why, "total length is zero or not finite"); return why; }
    return NULL;
}

/* shortest distance from point P to the polyline (segments between nerve points) */
static float dist_to_nerve(float px, float py, float pz)
{
    float best = 1e30f;
    for (int i = 0; i + 1 < n_nerve; i++) {
        float ax = nx[i], ay = ny[i], az = nz[i];
        float bx = nx[i+1] - ax, by = ny[i+1] - ay, bz = nz[i+1] - az;
        float wx = px - ax, wy = py - ay, wz = pz - az;
        float len2 = bx*bx + by*by + bz*bz;
        float t = len2 > 0 ? (wx*bx + wy*by + wz*bz) / len2 : 0;
        if (t < 0) t = 0; else if (t > 1) t = 1;
        float dx = wx - t*bx, dy = wy - t*by, dz = wz - t*bz;
        float d2 = dx*dx + dy*dy + dz*dz;
        if (d2 < best) best = d2;
    }
    return sqrtf(best);
}

/* ---- the simulated output -------------------------------------------------------------
 * There is no real output pin. `enable` is this process's half of the output. Only the
 * safety thread writes it, and it is set to 1 in exactly one place (STARTUP -> ENABLED). */
enum { ST_STARTUP, ST_ENABLED, ST_CUTOFF };
static volatile int enable = 0;             /* 0 = output off */
static int      state = ST_STARTUP;         /* safety thread only */
static int      good = 0;                   /* STARTUP: valid in-sequence packets in a row */
static int      startup_resets = 0;         /* times a run of good packets was broken before enabling */
static int      was_enabled = 0;            /* the output was on at some point in this run */
static uint32_t enable_seq = 0;             /* packet that completed the start-up count */
static pthread_mutex_t start_gate = PTHREAD_MUTEX_INITIALIZER;   /* holds the io thread until STARTUP is printed */
/* Published for /dev/nerveguard only. The safety thread writes them after each decision; the
 * resource manager thread only reads them. A read can mix two packets' values: it is a status
 * display, never an input to a decision. */
static volatile uint32_t pub_seq = 0;       /* last data packet decided */
static volatile float    pub_dist = -1.0f;  /* its distance to the nerve, mm (-1: none yet) */
static volatile int      pub_ended = 0;     /* the run has ended (end marker or silence) */

/* One live line per state change, written after the output has changed, so the line exists
 * even if the process is killed later. Plain write(): no stdio and no stdio lock in the
 * safety thread. */
static void say(const char *line, int len, size_t cap)
{
    if (len <= 0) return;
    if ((size_t)len >= cap) len = (int)cap - 1;
    ssize_t w = write(2, line, (size_t)len);
    (void)w;
}

/* Simulated relay: on real hardware this would write a GPIO pin.
 * The only place the cut-off is latched. The first reason wins: a later call changes nothing.
 * Returns 1 if this call latched it, 0 if it was latched already. */
static int latch(const char *reason, uint32_t seq)
{
    if (cutoff_latched) return 0;
    enable = 0;                          /* output off FIRST; record keeping comes after */
    cutoff_latched = 1;
    state = ST_CUTOFF;
    cutoff_reason = reason;
    cutoff_seq = seq;
    return 1;
}

static uint8_t reason_code(const char *r)
{
    static const char *const names[] = { "proximity", "bad input", "watchdog", "sequence gap", "repeated sequence" };
    for (int i = 0; i < 5; i++) if (strcmp(r, names[i]) == 0) return (uint8_t)(i + 1);
    return 0;
}

static void say_cutoff(void)
{
    char b[160];
    int n = snprintf(b, sizeof b, "guardd: STATE CUTOFF output=OFF seq=%u reason=%s\n", cutoff_seq, cutoff_reason);
    say(b, n, sizeof b);
}

static void *safety_thread(void *arg)
{
    (void)arg;
    req_t m; rep_t r; struct _msg_info info;
    uint64_t last_rx = 0; uint32_t last_seq = 0;
    int have_last = 0;                   /* 0 until the first data packet */
    const uint64_t wd_cycles = (uint64_t)WATCHDOG_MS * cps / 1000;
    uint64_t wd_ref = 0;                 /* start of the current silence window: last packet or last expiry */
    int resume = 0;                      /* 1 after a wake-up that was neither a packet nor a timeout */
    for (;;) {
        /* Watchdog by state. In STARTUP with no good packet it is not armed: the output is
         * off already, and an idle guard should not wake 50 times a second. */
        int armed = (state != ST_STARTUP) || good > 0;
        if (armed) {                     /* kernel timeout on the next MsgReceive only (one-shot per call) */
            uint64_t ns = (uint64_t)WATCHDOG_MS * 1000000ULL;
            if (resume) {                /* arm only what is left of the window, not a new 20 ms */
                uint64_t el = ClockCycles() - wd_ref;
                ns = el < wd_cycles ? (wd_cycles - el) * 1000000000ULL / cps : 0;
                if (ns == 0) ns = 1;
            }
            TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_RECEIVE, NULL, &ns, NULL);
        }
        resume = 0;
        int rcvid = MsgReceive(chid, &m, sizeof m, &info);
        /* Heartbeat tick: answer it from THIS thread, so a stuck safety thread stops the beat.
         * The tick then falls through as an ordinary non-packet wake-up. */
        if (rcvid == 0 && ((const struct _pulse *)(const void *)&m)->code == HB_TICK)
            MsgSendPulse(sup_coid, -1, HB_BEAT, 0);
        int expired = (rcvid == -1 && errno == ETIMEDOUT);
        if (!expired && rcvid <= 0) {
            /* Neither a packet nor a timeout (a signal, a pulse). Such wake-ups must not push
             * the watchdog back: measure the silence from the last packet, not from here. */
            if (armed && ClockCycles() - wd_ref >= wd_cycles) expired = 1;
            else { resume = 1; continue; }
        }
        if (expired) {
            wd_ref = ClockCycles();      /* later expiries are counted one window at a time */
            if (state == ST_STARTUP) {   /* silence before enabling: start the count again, no latch */
                if (good > 0) { good = 0; startup_resets++; }
                continue;
            }
            /* input went silent: fail safe */
            wd_trips++;
            if (latch("watchdog", last_seq)) {
                wd_gap_ms = (double)(ClockCycles() - last_rx) * 1e3 / (double)cps;
                wd_last_seq = last_seq;
                say_cutoff();
            }
            continue;
        }
        if (m.p.seq == END_SEQ) {        /* end of the run: the output goes off and stays off */
            static const char ended[] = "guardd: STATE ENDED output=OFF\n";
            enable = 0;
            pub_ended = 1;
            if (sup_coid != -1) MsgSendPulse(sup_coid, -1, HB_END, 0);   /* writing the report is not a hang */
            r.tripped = cutoff_latched; r.state = (uint8_t)state; r.reason = cutoff_code; r.dist = 0;
            MsgReply(rcvid, 0, &r, sizeof r);
            say(ended, (int)sizeof ended - 1, sizeof ended);
            break;
        }
        int in_seq = have_last && m.p.seq == last_seq + 1;
        int repeat = have_last && m.p.seq <= last_seq;
        uint32_t lost = (have_last && m.p.seq > last_seq + 1) ? m.p.seq - last_seq - 1 : 0;
        if (lost)   { seq_gaps++; seq_lost += lost; if (lost > seq_max_gap) seq_max_gap = lost; }
        if (repeat) seq_repeated++;
        last_rx = m.t_rx; wd_ref = m.t_rx;
        if (n_lat < 20) {                       /* audit: the priority this thread actually runs at while working */
            int pol; struct sched_param sp;
            if (pthread_getschedparam(pthread_self(), &pol, &sp) == 0) {
                if (sp.sched_priority < run_prio_min) run_prio_min = sp.sched_priority;
                if (sp.sched_priority > run_prio_max) run_prio_max = sp.sched_priority;
            }
        }

        float d = dist_to_nerve(m.p.x, m.p.y, m.p.z);
        /* fail safe: a non-finite coordinate gives a NaN distance, and NaN < 2.0 is false,
         * so corrupted input would otherwise never trip. Treat it as distance 0. */
        int bad = !isfinite(m.p.x) || !isfinite(m.p.y) || !isfinite(m.p.z) || !isfinite(d);
        if (bad) { d = 0.0f; bad_input++; }

        int latched_here = 0, enabled_here = 0;
        if (state == ST_STARTUP) {
            /* a failing packet starts the count again; it does not latch (the output is off) */
            int ok = !repeat && !bad && d >= THRESHOLD_MM;
            int prev = good;
            if (!ok)          good = 0;
            else if (in_seq)  good++;
            else              good = 1;          /* first packet ever, or first after a break in the numbers */
            if (prev > 0 && good <= 1) startup_resets++;
            if (good >= STARTUP_PACKETS) {
                enable = 1;                      /* the ONLY place the output is turned on */
                state = ST_ENABLED; was_enabled = 1; enable_seq = m.p.seq; enabled_here = 1;
            }
        } else if (state == ST_ENABLED) {
            /* Sequence first: a packet in the wrong order is not a new measurement, so its
             * content is not used to pick the reason. A repeated number is the only sign of a
             * sender that keeps resending old data (that keeps the watchdog quiet for ever). */
            if (repeat)                  { latched_here = latch("repeated sequence", m.p.seq); if (latched_here) rep_prev = last_seq; }
            else if (lost >= GAP_LIMIT)  { latched_here = latch("sequence gap", m.p.seq);      if (latched_here) gap_lost = lost; }
            else if (bad)                latched_here = latch("bad input", m.p.seq);
            else if (d < THRESHOLD_MM)   latched_here = latch("proximity", m.p.seq);
        }                                /* ST_CUTOFF: nothing can change the output */
        uint64_t t_done = ClockCycles();
        double us = (double)(t_done - m.t_rx) * 1e6 / (double)cps;

        /* figures of the packet that latched, and of no other packet */
        if (latched_here && !cutoff_recorded) { cutoff_lat_us = us; cutoff_dist = d; cutoff_recorded = 1; }
        if (n_lat < MAX_SAMPLES) { lat_us[n_lat] = us; lat_seq[n_lat] = m.p.seq; lat_dist[n_lat] = d; n_lat++; }
        last_seq = m.p.seq; have_last = 1;

        /* after t_done: the code lookup and the published values are not part of the decision time */
        if (cutoff_latched && !cutoff_code) cutoff_code = reason_code(cutoff_reason);
        pub_seq = m.p.seq; pub_dist = d;
        r.tripped = cutoff_latched; r.state = (uint8_t)state; r.reason = cutoff_code; r.dist = d;
        MsgReply(rcvid, 0, &r, sizeof r);
        if (enabled_here) {
            char b[96];
            int n = snprintf(b, sizeof b, "guardd: STATE ENABLED output=ON seq=%u\n", enable_seq);
            say(b, n, sizeof b);
        }
        if (latched_here) say_cutoff();
    }
    return NULL;
}

static void *io_thread(void *arg)
{
    (void)arg;
    pthread_mutex_lock(&start_gate);     /* wait until main has printed STATE STARTUP */
    pthread_mutex_unlock(&start_gate);

    /* A lost end marker must not hang the run: wake up every IO_RCV_TIMEOUT_MS even with no
     * datagram. If the socket option is refused, poll() gives the same wake-up. */
    struct timeval tv = { .tv_sec = 0, .tv_usec = IO_RCV_TIMEOUT_MS * 1000 };
    int use_poll = setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv) != 0;
    const uint64_t end_cycles = (uint64_t)END_SILENCE_MS * cps / 1000;
    uint64_t last_dgram = 0;             /* arrival of the last datagram of any kind */
    int got_data = 0;                    /* at least one data packet was handed to the safety thread */
    for (;;) {
        req_t m; rep_t r;
        unsigned char buf[sizeof(pkt_t) + 1];   /* one byte more than a packet, so an oversize datagram is seen as one */
        struct sockaddr_in src;                 /* the sender, for the status datagram */
        socklen_t src_len = sizeof src;
        ssize_t n = -1;
        int ready = 1;
        if (use_poll) {
            struct pollfd pf = { .fd = sock, .events = POLLIN, .revents = 0 };
            ready = poll(&pf, 1, IO_RCV_TIMEOUT_MS) > 0;
            if (!ready) errno = EAGAIN;
        }
        if (ready) n = recvfrom(sock, buf, sizeof buf, 0, (struct sockaddr *)&src, &src_len);
        m.t_rx = ClockCycles();
        if (n < 0) {                     /* nothing arrived */
            if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR && errno != ETIMEDOUT)
                usleep(1000);            /* unexpected socket error: do not spin at priority 200 */
            if (got_data && m.t_rx - last_dgram >= end_cycles) {
                /* the sender stopped without an end marker: close the run so the report is written */
                end_by_silence = 1;
                m.p.seq = END_SEQ; m.p.x = m.p.y = m.p.z = 0.0f;
                MsgSend(coid, &m, sizeof m, &r, sizeof r);
                break;
            }
            continue;
        }
        last_dgram = m.t_rx;
        if (n != (ssize_t)sizeof m.p) { malformed++; continue; }   /* not a position packet: counted, not used */
        memcpy(&m.p, buf, sizeof m.p);
        if (m.p.seq != END_SEQ) got_data = 1;
        int sent_ok = MsgSend(coid, &m, sizeof m, &r, sizeof r) != -1;
        if (m.p.seq == END_SEQ) break;
        if (!sent_ok) continue;              /* no decision came back: no status to report */
        /* Status back to the sender, after the decision. Best effort: it never blocks, and a lost
         * status changes nothing here (the host side then treats the output as off, DEMO-SPEC 1.3). */
        status_t st = { .seq = m.p.seq, .state = r.state, .reason = r.reason, .zero = 0, .dist = r.dist };
        (void)sendto(sock, &st, sizeof st, MSG_DONTWAIT, (struct sockaddr *)&src, src_len);
    }
    io_done = 1;
    return NULL;
}

/* ---- /dev/nerveguard: a read-only QNX resource manager ---------------------------------
 * `cat /dev/nerveguard` shows the guard's state as text. It is a separate channel served by a
 * separate thread at ordinary priority: a reader can never send anything to the safety thread,
 * and the file has no write handler, so nothing can switch the output back on through it (the
 * cut-off is latched by design). The path disappears when guardd exits. */
static const char *const STATE_NAMES[] = { "STARTUP", "ENABLED", "CUTOFF" };
static resmgr_connect_funcs_t rm_connect;
static resmgr_io_funcs_t      rm_io;
static iofunc_attr_t          rm_attr;
static dispatch_t            *rm_dpp;

static int status_text(char *b, size_t cap)
{
    int st = state;                              /* one read of each shared value */
    int on = enable;
    uint32_t seq = pub_seq;
    float dist = pub_dist;
    char cs[16] = "-";
    if (cutoff_latched) snprintf(cs, sizeof cs, "%u", cutoff_seq);
    int n = snprintf(b, cap,
        "NerveGuard status (simulation only, not a medical device)\n"
        "output:      %s\n"
        "state:       %s\n"
        "reason:      %s\n"
        "cutoff_seq:  %s\n"
        "last_seq:    %u\n"
        "distance_mm: %.2f\n"
        "threshold:   %.1f mm, watchdog %d ms, channel %s\n",
        on ? "ON" : "OFF",
        pub_ended ? "ENDED" : STATE_NAMES[st >= 0 && st <= 2 ? st : 0],
        cutoff_latched ? cutoff_reason : "none",
        cs, seq, dist < 0 ? 0.0 : (double)dist,
        THRESHOLD_MM, WATCHDOG_MS, FIXED_PRIO ? "fixed-priority" : "default");
    return n < 0 ? 0 : (n >= (int)cap ? (int)cap - 1 : n);
}

static int rm_read(resmgr_context_t *ctp, io_read_t *msg, RESMGR_OCB_T *ocb)
{
    int status = iofunc_read_verify(ctp, msg, ocb, NULL);
    if (status != EOK) return status;
    if ((msg->i.xtype & _IO_XTYPE_MASK) != _IO_XTYPE_NONE) return ENOSYS;
    char b[512];
    int len = status_text(b, sizeof b);
    size_t off = (size_t)ocb->offset, nbytes = 0;
    if (off < (size_t)len) {
        nbytes = (size_t)len - off;
        if (nbytes > msg->i.nbytes) nbytes = msg->i.nbytes;
    }
    _IO_SET_READ_NBYTES(ctp, nbytes);
    ocb->offset += (off_t)nbytes;
    MsgReply(ctp->rcvid, (long)nbytes, b + off, nbytes);     /* reply now: b lives on this stack */
    return _RESMGR_NOREPLY;
}

/* Called in main before the real-time threads start. Returns NULL on success, else the reason. */
static const char *rm_attach(void)
{
    static char why[120];
    rm_dpp = dispatch_create();
    if (!rm_dpp) { snprintf(why, sizeof why, "dispatch_create failed (%s)", strerror(errno)); return why; }
    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &rm_connect, _RESMGR_IO_NFUNCS, &rm_io);
    rm_io.read = rm_read;                         /* no write handler: the file is read-only */
    iofunc_attr_init(&rm_attr, S_IFNAM | 0444, NULL, NULL);
    resmgr_attr_t ra;
    memset(&ra, 0, sizeof ra);
    ra.nparts_max = 1;
    ra.msg_max_size = 2048;
    if (resmgr_attach(rm_dpp, &ra, "/dev/nerveguard", _FTYPE_ANY, 0, &rm_connect, &rm_io, &rm_attr) == -1) {
        snprintf(why, sizeof why, "resmgr_attach /dev/nerveguard failed (%s)", strerror(errno)); return why;
    }
    return NULL;
}

static void *rm_thread(void *arg)
{
    (void)arg;
    dispatch_context_t *ctp = dispatch_context_alloc(rm_dpp);
    if (!ctp) return NULL;
    for (;;) {
        dispatch_context_t *c = dispatch_block(ctp);
        if (c) { ctp = c; dispatch_handler(ctp); }
    }
    return NULL;
}

static int cmp_d(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return (x > y) - (x < y); }

/* Start a thread at a real-time priority, or refuse to run. There is no fall-back to a default
 * priority: a guard at the wrong priority is not the guard that was measured. */
static void start_rt(pthread_t *t, void *(*fn)(void *), int prio, const char *name)
{
    pthread_attr_t at; struct sched_param sp = { .sched_priority = prio };
    int rc = pthread_attr_init(&at);                     /* these return the error code; they do not set errno */
    if (rc == 0) rc = pthread_attr_setinheritsched(&at, PTHREAD_EXPLICIT_SCHED);
    if (rc == 0) rc = pthread_attr_setschedpolicy(&at, SCHED_FIFO);
    if (rc == 0) rc = pthread_attr_setschedparam(&at, &sp);
    if (rc == 0) rc = pthread_create(t, &at, fn, NULL);
    if (rc != 0) refuse(4, "cannot set %s thread priority %d (%s)", name, prio, strerror(rc));
    fprintf(stderr, "guardd: %s thread started at SCHED_FIFO priority %d\n", name, prio);
}

int main(int argc, char **argv)
{
    const char *nerve = argc > 1 ? argv[1] : "nerve.csv";
    const char *out   = argc > 2 ? argv[2] : "latency.csv";
    const char *why = load_nerve(nerve);
    if (why) refuse(2, "invalid nerve file %s (%s)", nerve, why);
    cps = SYSPAGE_ENTRY(qtime)->cycles_per_sec;
    lat_us = malloc(sizeof(double) * MAX_SAMPLES);
    lat_seq = malloc(sizeof(uint32_t) * MAX_SAMPLES);
    lat_dist = malloc(sizeof(float) * MAX_SAMPLES);
    if (!lat_us || !lat_seq || !lat_dist) refuse(4, "malloc failed (%s)", strerror(ENOMEM));
    /* By default a QNX server thread runs at its CLIENT's priority while handling a message
     * (priority inheritance). The io thread (200) would then pull the safety thread (250)
     * down to 200. _NTO_CHF_FIXED_PRIORITY keeps the safety thread at its own priority. */
    chid = ChannelCreate(FIXED_PRIO ? _NTO_CHF_FIXED_PRIORITY : 0);
    if (chid == -1) refuse(4, "ChannelCreate failed (%s)", strerror(errno));
    coid = ConnectAttach(0, 0, chid, _NTO_SIDE_CHANNEL, 0);
    if (coid == -1) refuse(4, "ConnectAttach failed (%s)", strerror(errno));

    /* without input there is nothing to monitor: refuse, do not hang */
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(PORT), .sin_addr.s_addr = INADDR_ANY };
    sock = socket(AF_INET, SOCK_DGRAM, 0);
    if (sock < 0) refuse(3, "udp socket failed (%s)", strerror(errno));
    if (bind(sock, (struct sockaddr *)&a, sizeof a) < 0) refuse(3, "udp bind failed (%s)", strerror(errno));

    /* the status file: refuse rather than run without it, like every other setup step */
    const char *rm_why = rm_attach();
    if (rm_why) refuse(4, "%s", rm_why);
    pthread_t tr;
    if (pthread_create(&tr, NULL, rm_thread, NULL) != 0) refuse(4, "cannot start the /dev/nerveguard thread");
    fprintf(stderr, "guardd: /dev/nerveguard ready (read-only status, ordinary priority)\n");

    pthread_t ts, ti;
    pthread_mutex_lock(&start_gate);     /* no packet is handled before the STARTUP line is out */
    start_rt(&ts, safety_thread, SAFETY_PRIO, "safety");
    start_rt(&ti, io_thread, IO_PRIO, "io");

    /* Heartbeat to the supervisor, only when guardsup started us. The scripts that run guardd
     * alone (timing study, priority A/B) get no extra pulses, so what they measure is unchanged. */
    const char *sup = getenv(HB_ENV);
    if (sup) {
        sup_coid = ConnectAttach(0, getppid(), atoi(sup), _NTO_SIDE_CHANNEL, 0);
        if (sup_coid == -1) refuse(4, "cannot connect to the supervisor (%s)", strerror(errno));
        struct sigevent ev;
        timer_t tick;
        struct itimerspec its = { .it_value = { 0, HB_PERIOD_MS * 1000000L }, .it_interval = { 0, HB_PERIOD_MS * 1000000L } };
        SIGEV_PULSE_INIT(&ev, coid, SAFETY_PRIO, HB_TICK, 0);
        if (timer_create(CLOCK_MONOTONIC, &ev, &tick) == -1 || timer_settime(tick, 0, &its, NULL) == -1)
            refuse(4, "cannot start the heartbeat timer (%s)", strerror(errno));
    }
    fprintf(stderr, "guardd: listening on UDP %d, nerve points %d, threshold %.1f mm\n", PORT, n_nerve, THRESHOLD_MM);
    fprintf(stderr, "guardd: STATE STARTUP output=OFF\n");
    pthread_mutex_unlock(&start_gate);
    pthread_join(ti, NULL);
    pthread_join(ts, NULL);

    FILE *f = fopen(out, "w");
    if (f) {
        fprintf(f, "seq,dist_mm,latency_us\n");
        for (int i = 0; i < n_lat; i++) fprintf(f, "%u,%.3f,%.2f\n", lat_seq[i], lat_dist[i], lat_us[i]);
        fclose(f);
    }
    if (n_lat > 0) {
        double *s = malloc(sizeof(double) * n_lat), sum = 0;
        memcpy(s, lat_us, sizeof(double) * n_lat);
        qsort(s, n_lat, sizeof(double), cmp_d);
        for (int i = 0; i < n_lat; i++) sum += s[i];
        printf("packets=%d  latency_us: min=%.1f mean=%.1f p50=%.1f p99=%.1f max=%.1f\n",
               n_lat, s[0], sum / n_lat, s[n_lat/2], s[(int)(n_lat * 0.99)], s[n_lat-1]);
    }
    if (was_enabled)
        printf("ENABLE: enabled at seq=%u after %d valid in-sequence packets (startup resets=%d)\n",
               enable_seq, STARTUP_PACKETS, startup_resets);
    else
        printf("ENABLE: never enabled (packets=%d, startup resets=%d)\n", n_lat, startup_resets);
    if (!was_enabled)
        printf("CUTOFF: not applicable (output was never enabled)\n");
    else if (cutoff_latched && strcmp(cutoff_reason, "watchdog") == 0)
        printf("CUTOFF (watchdog): no input for %d ms after seq=%u; measured silence when it fired = %.1f ms\n",
               WATCHDOG_MS, wd_last_seq, wd_gap_ms);
    else if (cutoff_latched && strcmp(cutoff_reason, "sequence gap") == 0)
        printf("CUTOFF (sequence gap): %u packets lost before seq=%u (limit %d)\n", gap_lost, cutoff_seq, GAP_LIMIT);
    else if (cutoff_latched && strcmp(cutoff_reason, "repeated sequence") == 0)
        printf("CUTOFF (repeated sequence): seq=%u arrived after seq=%u\n", cutoff_seq, rep_prev);
    else if (cutoff_latched)
        printf("CUTOFF (%s): latched at seq=%u, distance=%.2f mm, decision latency=%.1f us (< 20000 us target: %s)\n",
               cutoff_reason, cutoff_seq, cutoff_dist, cutoff_lat_us, cutoff_lat_us < 20000.0 ? "YES" : "NO");
    else
        printf("CUTOFF: not triggered (tool stayed outside %.1f mm)\n", THRESHOLD_MM);
    printf("watchdog (%d ms): %d expiry(ies)%s\n", WATCHDOG_MS, wd_trips,
           wd_trips && strcmp(cutoff_reason, "watchdog") ? " (after the cut-off had already latched)" : "");
    printf("sequence: gaps=%u lost=%llu max_gap=%u repeated=%u malformed=%u\n",
           seq_gaps, seq_lost, seq_max_gap, seq_repeated, malformed);
    if (bad_input) printf("BAD INPUT: %d packet(s) had non-finite coordinates and were treated as a breach\n", bad_input);
    if (end_by_silence)
        printf("END: no end marker; run closed after %d ms of silence\n", END_SILENCE_MS);
    else
        printf("END: end marker received\n");
    if (run_prio_max < 0)                                 /* no packet arrived: nothing was measured */
        printf("safety thread priority while handling packets: n/a (channel %s)\n",
               FIXED_PRIO ? "fixed-priority" : "default, inherits sender priority");
    else
        printf("safety thread priority while handling packets: %d..%d (channel %s)\n",
               run_prio_min, run_prio_max, FIXED_PRIO ? "fixed-priority" : "default, inherits sender priority");
    printf("NOTE: timings measured inside the QNX guest on QEMU = EMULATOR timings, not hardware.\n");
    return 0;
}
