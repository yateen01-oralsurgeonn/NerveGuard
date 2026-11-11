/*
 * gfx.c - stand-in for the AR rendering process (SIMULATION ONLY).
 *
 * Does what a heavy, untrusted-by-comparison graphics process does: pegs every
 * CPU with float work at ordinary priority, then CRASHES with a null-pointer
 * write after <crash_after> seconds. It never touches guardd's memory: on QNX
 * the two are separate processes, so the crash is contained.
 *
 * usage: gfx <crash_after_seconds> [threads]     (crash_after <= 0: never crash)
 */
#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <unistd.h>
#include <math.h>

static volatile double sink;

static void *render(void *arg)
{
    (void)arg;
    double a = 1.0;
    for (;;) for (int i = 0; i < 1000000; i++) a = sin(a) * cos(a) + 1.0001;
    return NULL;
}

int main(int argc, char **argv)
{
    int crash_after = argc > 1 ? atoi(argv[1]) : 3;
    int nthreads    = argc > 2 ? atoi(argv[2]) : 4;
    for (int i = 0; i < nthreads; i++) { pthread_t t; pthread_create(&t, NULL, render, NULL); }
    fprintf(stderr, "gfx: %d render threads busy (pid %d)\n", nthreads, getpid());
    if (crash_after <= 0) { for (;;) sleep(1); }
    sleep(crash_after);
    fprintf(stderr, "gfx: simulated renderer bug - writing to NULL now\n");
    *(volatile int *)0 = 1;                 /* SIGSEGV */
    return 0;
}
