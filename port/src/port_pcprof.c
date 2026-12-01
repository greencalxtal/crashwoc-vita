/* PC only: where the game thread spends its CPU time, by sampling.
 *
 * CWOC_PCPROF=<Hz> (e.g. 10000): a sampler thread interrupts the game thread
 * at that rate (wall clock; Linux CPU-time timers only fire on the
 * scheduler tick) and records the interrupted instruction address, from
 * frame CWOC_PCPROF_FROM (default 0) on. At exit the counts go to
 * <log>.pcprof ("<addr hex> <n>" per line, after a "# frames N cpu_us U
 * samples S" header), which scripts/pc_prof.py turns into a table per
 * function. With CWOC_RT=1 the PC renders on its own thread and records GX on
 * the GX thread, as the Vita does, so the game thread does only its own work.
 *
 * A hint of where the game thread works, never a measurement of the Vita:
 * the PC build is x86 at -O1 (the Vita build ARM with LTO). */
#ifndef PORT_VITA
#include "port.h"
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/syscall.h>

#if defined(__i386__) && !defined(REG_EIP) /* hidden without _GNU_SOURCE */
#define REG_EIP 14
#endif

#define PCP_MAX (1u << 22)
static unsigned *g_pcp_samples;
static volatile unsigned g_pcp_n;
static volatile int g_pcp_on;
static int g_pcp_from;
static pthread_t g_pcp_game;
static int g_pcp_hz, g_pcp_frames, g_pcp_frame0;
static struct timespec g_pcp_cpu0;
static clockid_t g_pcp_clock;

static void pcp_handler(int sig, siginfo_t *si, void *uc) {
    (void)sig;
    (void)si;
    if (!g_pcp_on || g_pcp_n >= PCP_MAX) return;
#ifdef REG_EIP
    g_pcp_samples[g_pcp_n++] = (unsigned)((ucontext_t *)uc)->uc_mcontext.gregs[REG_EIP];
#else
    (void)uc;
#endif
}

static int pcp_cmp(const void *a, const void *b) {
    unsigned x = *(const unsigned *)a, y = *(const unsigned *)b;
    return x < y ? -1 : x > y;
}

static void pcp_dump(void) {
    const char *log = getenv("CWOC_LOG");
    char path[512];
    FILE *f;
    unsigned i, n = g_pcp_n;
    struct timespec t;
    double cpu_us;
    g_pcp_on = 0;
    if (!g_pcp_samples) return;
    clock_gettime(g_pcp_clock, &t);
    cpu_us = (t.tv_sec - g_pcp_cpu0.tv_sec) * 1e6 + (t.tv_nsec - g_pcp_cpu0.tv_nsec) / 1e3;
    snprintf(path, sizeof(path), "%s.pcprof", log ? log : "crashwoc.log");
    f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "# frames %d cpu_us %.0f samples %u hz %d\n", g_pcp_frames - g_pcp_frame0, cpu_us, n, g_pcp_hz);
    qsort(g_pcp_samples, n, sizeof(unsigned), pcp_cmp);
    for (i = 0; i < n;) {
        unsigned j = i;
        while (j < n && g_pcp_samples[j] == g_pcp_samples[i]) j++;
        fprintf(f, "%08x %u\n", g_pcp_samples[i], j - i);
        i = j;
    }
    fclose(f);
    port_log("pcprof: %u samples, frames %d-%d -> %s", n, g_pcp_frame0, g_pcp_frames, path);
}

static void *pcp_sampler(void *arg) {
    struct timespec next;
    long step = 1000000000L / g_pcp_hz;
    (void)arg;
    clock_gettime(CLOCK_MONOTONIC, &next);
    for (;;) {
        next.tv_nsec += step;
        while (next.tv_nsec >= 1000000000L) {
            next.tv_nsec -= 1000000000L;
            next.tv_sec++;
        }
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);
        if (g_pcp_on) pthread_kill(g_pcp_game, SIGPROF);
    }
    return NULL;
}

/* called on the game thread before the game starts */
void port_pcprof_init(void) {
    const char *e = getenv("CWOC_PCPROF");
    struct sigaction sa;
    pthread_t th;
    if (!e || (g_pcp_hz = atoi(e)) <= 0) return;
    g_pcp_from = getenv("CWOC_PCPROF_FROM") ? atoi(getenv("CWOC_PCPROF_FROM")) : 0;
    g_pcp_samples = malloc(PCP_MAX * sizeof(unsigned));
    if (!g_pcp_samples) return;
    memset(&sa, 0, sizeof(sa));
    sa.sa_sigaction = pcp_handler;
    sa.sa_flags = SA_SIGINFO | SA_RESTART;
    sigaction(SIGPROF, &sa, NULL);
    g_pcp_game = pthread_self();
    pthread_getcpuclockid(g_pcp_game, &g_pcp_clock);
    if (pthread_create(&th, NULL, pcp_sampler, NULL) != 0) {
        port_log("pcprof: no sampler thread");
        return;
    }
    atexit(pcp_dump);
    port_log("pcprof: game thread sampled at %d Hz from frame %d", g_pcp_hz, g_pcp_from);
}

void port_pcprof_frame(int frame) {
    g_pcp_frames = frame;
    if (g_pcp_samples && !g_pcp_on && frame >= g_pcp_from) {
        g_pcp_frame0 = frame;
        clock_gettime(g_pcp_clock, &g_pcp_cpu0);
        g_pcp_on = 1;
    }
}
#endif
