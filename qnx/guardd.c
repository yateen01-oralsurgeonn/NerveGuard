/*
 * guardd.c - NerveGuard safety monitor (QNX 8.0)
 *
 * SIMULATION ONLY. Synthetic geometry, no patient data, not a medical device.
 *
 * Two threads, joined by QNX native message passing:
 *   io thread     (prio IO_PRIO)     recvfrom() UDP tool position -> MsgSend()
 *   safety thread (prio SAFETY_PRIO) MsgReceive() -> distance to nerve -> decide
 *
 * Decision: if the tool tip comes within THRESHOLD_MM of the nerve centreline,
 * "cut the handpiece" (simulated GPIO: latched flag + log line). The cut-off
 * stays latched until the process exits.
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
#include <netinet/in.h>
#include <arpa/inet.h>

#define THRESHOLD_MM   2.0f
#define PORT           5005
#define MAX_NERVE_PTS  4096
#define MAX_SAMPLES    400000
#define END_SEQ        0xFFFFFFFFu

#ifndef WATCHDOG_MS
#define WATCHDOG_MS 20   /* armed after the first packet: no new packet for this long -> cut off */
#endif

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
typedef struct { uint8_t tripped; float dist; } rep_t;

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
static const char *cutoff_reason = "";      /* "proximity", "bad input" or "watchdog" */
static int    wd_trips = 0;                 /* watchdog expiries (only the first latches; later ones are counted) */
static double wd_gap_ms = 0;                /* measured silence when the watchdog first fired */
static uint32_t wd_last_seq = 0;            /* last packet seen before the silence */

#ifndef FIXED_PRIO
#define FIXED_PRIO 1   /* 1: safety thread keeps its own priority; 0: QNX default (inherits the sender's) */
#endif

static volatile int cutoff_latched = 0;
static uint32_t cutoff_seq = 0;             /* valid only while cutoff_latched is 1; no value means "unset" */
static int      cutoff_recorded = 0;        /* 1 once the distance and latency of the latching packet are stored */
static double   cutoff_lat_us = 0;
static float    cutoff_dist = 0;
static int      io_done = 0;
static int      sock = -1;                  /* UDP socket, bound in main before the threads start */
static int      coid = -1;                  /* io thread's connection to the safety thread's channel */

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

/* Simulated relay: on real hardware this would write a GPIO pin.
 * The only place the cut-off is latched. The first reason wins: a later call changes nothing.
 * Returns 1 if this call latched it, 0 if it was latched already. */
static int latch(const char *reason, uint32_t seq)
{
    if (cutoff_latched) return 0;
    cutoff_latched = 1;                  /* output off FIRST; record keeping comes after */
    cutoff_reason = reason;
    cutoff_seq = seq;
    return 1;
}

static void *safety_thread(void *arg)
{
    (void)arg;
    req_t m; rep_t r; struct _msg_info info;
    int armed = 0;                       /* the watchdog starts after the first packet */
    uint64_t last_rx = 0; uint32_t last_seq = 0;
    for (;;) {
        if (armed) {                     /* kernel timeout on the next MsgReceive only (one-shot per call) */
            uint64_t ns = (uint64_t)WATCHDOG_MS * 1000000ULL;
            TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_RECEIVE, NULL, &ns, NULL);
        }
        int rcvid = MsgReceive(chid, &m, sizeof m, &info);
        if (rcvid == -1 && errno == ETIMEDOUT) {
            /* input went silent: fail safe */
            wd_trips++;
            if (latch("watchdog", last_seq)) {
                wd_gap_ms = (double)(ClockCycles() - last_rx) * 1e3 / (double)cps;
                wd_last_seq = last_seq;
            }
            continue;
        }
        if (rcvid <= 0) continue;
        if (m.p.seq == END_SEQ) { r.tripped = cutoff_latched; r.dist = 0; MsgReply(rcvid, 0, &r, sizeof r); break; }
        armed = 1; last_rx = m.t_rx; last_seq = m.p.seq;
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
        int latched_here = 0;
        if (d < THRESHOLD_MM) latched_here = latch(bad ? "bad input" : "proximity", m.p.seq);
        uint64_t t_done = ClockCycles();
        double us = (double)(t_done - m.t_rx) * 1e6 / (double)cps;

        /* figures of the packet that latched, and of no other packet */
        if (latched_here && !cutoff_recorded) { cutoff_lat_us = us; cutoff_dist = d; cutoff_recorded = 1; }
        if (n_lat < MAX_SAMPLES) { lat_us[n_lat] = us; lat_seq[n_lat] = m.p.seq; lat_dist[n_lat] = d; n_lat++; }

        r.tripped = cutoff_latched; r.dist = d;
        MsgReply(rcvid, 0, &r, sizeof r);
    }
    return NULL;
}

static void *io_thread(void *arg)
{
    (void)arg;
    for (;;) {
        req_t m; rep_t r;
        ssize_t n = recvfrom(sock, &m.p, sizeof m.p, 0, NULL, NULL);
        m.t_rx = ClockCycles();
        if (n != (ssize_t)sizeof m.p) continue;
        MsgSend(coid, &m, sizeof m, &r, sizeof r);
        if (m.p.seq == END_SEQ) break;
    }
    io_done = 1;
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

    pthread_t ts, ti;
    start_rt(&ts, safety_thread, SAFETY_PRIO, "safety");
    start_rt(&ti, io_thread, IO_PRIO, "io");
    fprintf(stderr, "guardd: listening on UDP %d, nerve points %d, threshold %.1f mm\n", PORT, n_nerve, THRESHOLD_MM);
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
    if (cutoff_latched && strcmp(cutoff_reason, "watchdog") == 0)
        printf("CUTOFF (watchdog): no input for %d ms after seq=%u; measured silence when it fired = %.1f ms\n",
               WATCHDOG_MS, wd_last_seq, wd_gap_ms);
    else if (cutoff_latched)
        printf("CUTOFF (%s): latched at seq=%u, distance=%.2f mm, decision latency=%.1f us (< 20000 us target: %s)\n",
               cutoff_reason, cutoff_seq, cutoff_dist, cutoff_lat_us, cutoff_lat_us < 20000.0 ? "YES" : "NO");
    else
        printf("CUTOFF: not triggered (tool stayed outside %.1f mm)\n", THRESHOLD_MM);
    printf("watchdog (%d ms): %d expiry(ies)%s\n", WATCHDOG_MS, wd_trips,
           wd_trips && strcmp(cutoff_reason, "watchdog") ? " (after the cut-off had already latched)" : "");
    if (bad_input) printf("BAD INPUT: %d packet(s) had non-finite coordinates and were treated as a breach\n", bad_input);
    if (run_prio_max < 0)                                 /* no packet arrived: nothing was measured */
        printf("safety thread priority while handling packets: n/a (channel %s)\n",
               FIXED_PRIO ? "fixed-priority" : "default, inherits sender priority");
    else
        printf("safety thread priority while handling packets: %d..%d (channel %s)\n",
               run_prio_min, run_prio_max, FIXED_PRIO ? "fixed-priority" : "default, inherits sender priority");
    printf("NOTE: timings measured inside the QNX guest on QEMU = EMULATOR timings, not hardware.\n");
    return 0;
}
