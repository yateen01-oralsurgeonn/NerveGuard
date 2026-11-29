/*
 * load225.c - CPU load at a chosen SCHED_FIFO priority, for the mid-priority A/B (plan F4).
 * SIMULATION ONLY.
 *
 * Starts <threads> busy threads at SCHED_FIFO <prio>, each spinning until <seconds> have passed,
 * then exits by itself. At 225 it sits between guardd's io thread (200) and its safety thread
 * (250). With 4 threads on the 4-CPU guest it starves everything below 225, including the io
 * thread, the network stack and sshd, which is why it must end by itself.
 *
 * usage: load225 [prio=225] [seconds=2] [threads=4]       (needs root for a real-time priority)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <pthread.h>
#include <sched.h>
#include <time.h>
#include <unistd.h>

static struct timespec t_end;
static volatile double sink;

static int before_end(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return now.tv_sec < t_end.tv_sec || (now.tv_sec == t_end.tv_sec && now.tv_nsec < t_end.tv_nsec);
}

static void *spin(void *arg)
{
    (void)arg;
    double a = 1.0;
    while (before_end())                   /* the deadline is checked every few microseconds */
        for (int i = 0; i < 1000; i++) a = a * 1.0000001 + 0.5;
    sink = a;
    return NULL;
}

int main(int argc, char **argv)
{
    int prio     = argc > 1 ? atoi(argv[1]) : 225;
    double secs  = argc > 2 ? atof(argv[2]) : 2.0;
    int nthreads = argc > 3 ? atoi(argv[3]) : 4;
    if (nthreads < 1 || nthreads > 16 || secs <= 0 || secs > 5) {
        fprintf(stderr, "load225: refusing threads=%d seconds=%.1f (limits 1..16, 0..5 s)\n", nthreads, secs);
        return 2;
    }
    clock_gettime(CLOCK_MONOTONIC, &t_end);
    t_end.tv_sec += (time_t)secs;
    t_end.tv_nsec += (long)((secs - (double)(time_t)secs) * 1e9);
    if (t_end.tv_nsec >= 1000000000L) { t_end.tv_sec++; t_end.tv_nsec -= 1000000000L; }

    pthread_t t[16];
    for (int i = 0; i < nthreads; i++) {
        pthread_attr_t at; struct sched_param sp = { .sched_priority = prio };
        int rc = pthread_attr_init(&at);
        if (rc == 0) rc = pthread_attr_setinheritsched(&at, PTHREAD_EXPLICIT_SCHED);
        if (rc == 0) rc = pthread_attr_setschedpolicy(&at, SCHED_FIFO);
        if (rc == 0) rc = pthread_attr_setschedparam(&at, &sp);
        if (rc == 0) rc = pthread_create(&t[i], &at, spin, NULL);
        if (rc != 0) { fprintf(stderr, "load225: cannot start thread %d at priority %d (%s)\n", i, prio, strerror(rc)); return 1; }
    }
    for (int i = 0; i < nthreads; i++) pthread_join(t[i], NULL);
    printf("load225: %d threads at SCHED_FIFO %d ran for %.1f s and stopped\n", nthreads, prio, secs);
    return 0;
}
