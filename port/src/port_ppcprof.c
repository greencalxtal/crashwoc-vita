/* Measurement build only (-DCWOC_PPCPROF=ON): which translated (ppc2c)
 * function the game thread is running, sampled from another core every
 * ~100 us (g_ppcp_cur, set by the PPCP_* macros of ppc_rt.h). Every 600
 * frames one log line lists the 25 dearest functions in ms per frame of
 * their own time (callees that are translated count for themselves, native
 * callees count as "(native)" and are left out), plus the total. Core 3 when
 * the probe proved it, else core 2. */
#include "port.h"
#include "port_prof.h"
#include <SDL2/SDL.h>
#include <stdlib.h>
#include <string.h>
#ifdef PORT_VITA
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/processmgr.h>
#endif

volatile int g_ppcp_cur;
extern const int ppcp_count;
extern const char *const ppcp_names[];
extern int port_frame_count(void);

static unsigned *g_hist;
static volatile unsigned g_samples;

static int sampler(void *arg) {
    (void)arg;
#ifdef PORT_VITA
    sceKernelChangeThreadCpuAffinityMask(0, SCE_KERNEL_CPU_MASK_USER_2);
    if (port_core3_available()) port_core3_move_self(SCE_KERNEL_CPU_MASK_USER_2);
#endif
    SDL_SetThreadPriority(SDL_THREAD_PRIORITY_HIGH);
    for (;;) {
        int c = g_ppcp_cur;
        if ((unsigned)c < (unsigned)ppcp_count) g_hist[c]++;
        g_samples++;
#ifdef PORT_VITA
        sceKernelDelayThread(100);
#else
        SDL_Delay(1);
#endif
    }
    return 0;
}

/* game thread, once a frame (port_video.c) */
void port_ppcprof_frame(void) {
    static int on = -1, f0;
    static uint64_t t0;
    static unsigned s0;
    int nf;
    if (on < 0) {
        on = 0;
        g_hist = calloc((size_t)ppcp_count, sizeof(unsigned));
        if (g_hist && SDL_CreateThreadWithStackSize(sampler, "ppcprof", 32 * 1024, NULL)) on = 1;
        port_log("ppcprof: sampling %d translated functions %s", ppcp_count - 1, on ? "on" : "failed");
        f0 = port_frame_count();
        t0 = port_prof_now();
        return;
    }
    if (!on || (nf = port_frame_count() - f0) < 600) return;
    {
        uint64_t t = port_prof_now();
        unsigned ns = g_samples - s0, *h = malloc(sizeof(unsigned) * (size_t)ppcp_count), tot = 0;
        double ms_per_sample = ns ? (double)(t - t0) / 1000.0 / ns : 0;
        char buf[1600];
        int i, k, n;
        memcpy(h, g_hist, sizeof(unsigned) * (size_t)ppcp_count);
        memset(g_hist, 0, sizeof(unsigned) * (size_t)ppcp_count);
        for (i = 1; i < ppcp_count; i++) tot += h[i];
        n = snprintf(buf, sizeof(buf), "ppcprof ms/frame: total %.2f (%u samples, %.0f us each) |",
                     tot * ms_per_sample / nf, ns, ms_per_sample * 1000);
        for (k = 0; k < 25; k++) {
            int best = 0;
            for (i = 1; i < ppcp_count; i++)
                if (h[i] > (best ? h[best] : 0)) best = i;
            if (best == 0) break;
            n += snprintf(buf + n, sizeof(buf) - (size_t)n, " %s %.2f", ppcp_names[best], h[best] * ms_per_sample / nf);
            h[best] = 0;
            if (n > (int)sizeof(buf) - 64) break;
        }
        port_log("%s", buf);
        free(h);
        f0 = port_frame_count();
        t0 = t;
        s0 += ns;
    }
}
