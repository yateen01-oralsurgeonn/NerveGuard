/*
 * guardsup.c - NerveGuard supervisor (QNX 8.0)
 *
 * SIMULATION ONLY. Synthetic geometry, no patient data, not a medical device.
 *
 *   guardsup <path-to-guardd> [guardd arguments]
 *
 * Starts guardd, waits for it to end, and prints the final state of the simulated
 * output. It holds the second half of that output, `permit`: ON while the guardd
 * child is alive and sending heartbeats, OFF from the moment waitpid() returns or the
 * heartbeat stops (guardd hung: it is then killed). The effective output is
 * guardd's `enable` AND this `permit`, so a guardd that exits, crashes or is killed
 * leaves the output off, and one line says so.
 *
 * What this is NOT: an independent hardware circuit. It runs on the same computer,
 * kernel, clock and power as guardd. The heartbeat comes from the safety
 * thread, so a hang of another thread alone is not detected. It never restarts guardd, and nothing watches guardsup itself.
 * There is no physical output: "output OFF" is a printed line.
 *
 * Exit status: guardd's own exit status; 128 + signal number if guardd was killed;
 * 4 if the supervisor priority was refused; 5 if guardd could not be started;
 * 6 if waiting for guardd failed.
 */
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <signal.h>
#include <spawn.h>
#include <sched.h>
#include <pthread.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <stdlib.h>
#include <time.h>
#include "heartbeat.h"

#ifndef SUP_PRIO
#define SUP_PRIO 251   /* one above the safety thread (250): the last check does not wait behind what it checks */
#endif

extern char **environ;

static volatile int permit = 0;          /* supervisor half of the simulated output */

static int hb_chid = -1;
static volatile int hung = 0;            /* the heartbeat stopped: set before guardd is killed */

/* One line, one write(): no stdio buffer that could be lost or printed out of order. */
static void put(int fd, const char *fmt, ...)
{
    char b[256];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    if (n <= 0) return;
    if ((size_t)n >= sizeof b) n = (int)sizeof b - 1;
    ssize_t w = write(fd, b, (size_t)n);
    (void)w;
}

/* Waits for guardd's heartbeat. Armed by the first beat: loading the shape file may take a while,
 * and the output is off until guardd enables it. Runs at SUP_PRIO, above a spinning safety thread. */
static void *hb_thread(void *arg)
{
    pid_t pid = *(const pid_t *)arg;
    struct _pulse p;
    int armed = 0;
    for (;;) {
        if (armed) {
            uint64_t ns = (uint64_t)HB_TIMEOUT_MS * 1000000ULL;
            TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_RECEIVE, NULL, &ns, NULL);
        }
        if (MsgReceivePulse(hb_chid, &p, sizeof p, NULL) == -1) {
            if (errno != ETIMEDOUT) continue;
            permit = 0;                  /* output off FIRST */
            hung = 1;
            put(1, "CUTOFF (guardd hung): no heartbeat for %d ms; output OFF\n", HB_TIMEOUT_MS);
            kill(pid, SIGKILL);
            return NULL;
        }
        if (p.code == HB_BEAT) armed = 1;
        else if (p.code == HB_END) armed = 0;
    }
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        put(2, "usage: guardsup <path-to-guardd> [guardd arguments]\n");
        put(1, "REFUSED: cannot start guardd (no program given)\n");
        return 5;
    }

    /* The channel exists before guardd does; guardd learns its id from the environment. */
    char id[16];
    hb_chid = ChannelCreate(0);
    if (hb_chid == -1) {
        put(1, "REFUSED: cannot create the heartbeat channel (%s)\n", strerror(errno));
        return 4;
    }
    snprintf(id, sizeof id, "%d", hb_chid);
    setenv(HB_ENV, id, 1);

    static pid_t pid = -1;
    int rc = posix_spawn(&pid, argv[1], NULL, NULL, &argv[1], environ);   /* returns the error code */
    if (rc != 0 || pid <= 0) {
        put(1, "REFUSED: cannot start guardd (%s)\n", strerror(rc != 0 ? rc : ECHILD));
        return 5;
    }
    permit = 1;
    put(2, "guardsup: started guardd pid=%d\n", (int)pid);

    /* Raised only now, after the spawn, so that guardd does not inherit it. */
    struct sched_param sp;
    memset(&sp, 0, sizeof sp);
    sp.sched_priority = SUP_PRIO;
    rc = pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp);
    if (rc != 0) {
        permit = 0;
        kill(pid, SIGKILL);
        while (waitpid(pid, NULL, 0) == -1 && errno == EINTR) { }
        put(1, "REFUSED: cannot set supervisor priority %d (%s)\n", SUP_PRIO, strerror(rc));
        return 4;
    }

    pthread_t hb;                        /* inherits SUP_PRIO and SCHED_FIFO */
    rc = pthread_create(&hb, NULL, hb_thread, &pid);
    if (rc != 0) {
        permit = 0;
        kill(pid, SIGKILL);
        while (waitpid(pid, NULL, 0) == -1 && errno == EINTR) { }
        put(1, "REFUSED: cannot start the heartbeat monitor (%s)\n", strerror(rc));
        return 4;
    }

    /* Block until guardd is gone, for any reason. No CPU is used while waiting. */
    int st = 0;
    pid_t w;
    do { w = waitpid(pid, &st, 0); } while (w == -1 && errno == EINTR);
    permit = 0;                          /* output off FIRST; the line comes after */

    if (w != pid) {                      /* should not happen; still ends with the output off */
        int e = errno;
        kill(pid, SIGKILL);
        put(1, "CUTOFF (guardd exited): cannot wait for guardd (%s); output OFF\n", strerror(e));
        return 6;
    }
    if (WIFEXITED(st)) {
        int code = WEXITSTATUS(st);
        if (code == 0)
            put(1, "SUPERVISOR: guardd exited normally (status 0); output OFF\n");
        else if (code == 2 || code == 3 || code == 4)
            put(1, "SUPERVISOR: guardd refused to start (status %d); output OFF\n", code);
        else
            put(1, "CUTOFF (guardd exited): guardd exited with status %d; output OFF\n", code);
        return code;
    }
    if (WIFSIGNALED(st)) {
        int sig = WTERMSIG(st);
        if (hung) {                      /* the hang line is already printed */
            put(1, "SUPERVISOR: hung guardd was killed; output OFF\n");
            return 128 + sig;
        }
        put(1, "CUTOFF (guardd exited): guardd killed by signal %d; output OFF\n", sig);
        return 128 + sig;
    }
    put(1, "CUTOFF (guardd exited): guardd ended with wait status 0x%x; output OFF\n", (unsigned)st);
    return 6;
}
