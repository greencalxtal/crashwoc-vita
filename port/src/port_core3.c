/* The Vita's fourth CPU core (core 3), from the Galaxy port
 * (CBOC-Vita-Lab/galaxy-vita, platform/include/port/core_layout.h).
 *
 * Core 3 belongs to the system (Shell, network, plug-ins): an application may
 * run threads there only when the console's owner installed a kernel plug-in
 * that opens it to games (GrapheneCt's CapUnlocker). The game neither needs
 * nor looks for one. Every use is gated by one probe per process: a thread
 * made for core 3 must run, end within 200 ms, report CPU 3 and the mask
 * 0x80000 alone, and get at least half of a 10 ms spin. A low share alone is
 * retried (the start-up keeps the system core busy: Galaxy measured 3 % once
 * and 53-91 % on other launches), up to 6 probes 40 ms apart; anything else
 * fails at once and nothing moves. One "core3:" log line says which.
 *
 * Rules kept from Galaxy: only work that can wait goes there (never the game
 * thread or the render thread), nothing there spins, and a thread keeps the
 * core only when the change succeeded AND the mask reads back as asked.
 *
 * CWOC_CORE3=0      nothing uses core 3, no probe.
 * CWOC_CORE3=<parts> (default "x") letters for the parts that may move there
 *                   when the probe proves the core: x = the transform worker
 *                   (gx_gl.c), a = the audio thread (port_audio.c), g = the GX
 *                   recording thread (gx_rec.inc). */
#include "port.h"
#ifdef PORT_VITA
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/cpu.h>
#include <stdlib.h>
#include <string.h>

#define CORE3_MASK 0x80000
#define PROOF_SPIN_US 10000u
#define PROOF_TIMEOUT_US 200000u
#define PROOF_MIN_SHARE 50u
#define PROOF_TRIES 6
#define PROOF_GAP_US 40000u

static volatile int g_pr_reported, g_pr_cpu, g_pr_mask;
static volatile unsigned long long g_pr_wall, g_pr_cpu_us;

static int probe_thread(SceSize args, void *argp) {
    SceKernelThreadInfo a, b;
    unsigned long long t0, t;
    (void)args;
    (void)argp;
    memset(&a, 0, sizeof(a));
    memset(&b, 0, sizeof(b));
    a.size = b.size = sizeof(a);
    g_pr_cpu = sceKernelGetCpuId();
    g_pr_mask = sceKernelGetThreadCpuAffinityMask(sceKernelGetThreadId());
    sceKernelGetThreadInfo(sceKernelGetThreadId(), &a);
    t0 = t = sceKernelGetProcessTimeWide();
    while (t - t0 < PROOF_SPIN_US) {
        unsigned n = 64;
        __asm__ volatile("1: subs %0, %0, #1\n\tbne 1b" : "+r"(n) : : "cc");
        t = sceKernelGetProcessTimeWide();
    }
    sceKernelGetThreadInfo(sceKernelGetThreadId(), &b);
    if (sceKernelGetCpuId() != g_pr_cpu) g_pr_cpu = -1;
    g_pr_wall = t - t0;
    g_pr_cpu_us = b.runClocks - a.runClocks; /* microseconds of CPU */
    g_pr_reported = 1;
    return sceKernelExitDeleteThread(0);
}

/* one probe: 1 proven, 0 failed for good, -1 only the share was too low */
static int probe_once(const char **why, unsigned *share) {
    SceUInt timeout = PROOF_TIMEOUT_US;
    SceUID id;
    int rc;
    g_pr_reported = 0;
    g_pr_cpu = -1;
    g_pr_mask = 0;
    *share = 0;
    id = sceKernelCreateThread("cwoc_core3_probe", probe_thread, 0x10000100, 0x4000, 0, CORE3_MASK, NULL);
    if (id < 0) {
        /* the second route: made on core 2, then moved */
        id = sceKernelCreateThread("cwoc_core3_probe", probe_thread, 0x10000100, 0x4000, 0, SCE_KERNEL_CPU_MASK_USER_2, NULL);
        if (id < 0) { *why = "no probe thread could be made"; return 0; }
        if (sceKernelChangeThreadCpuAffinityMask(id, CORE3_MASK) < 0) {
            sceKernelDeleteThread(id);
            *why = "the system refused the mask";
            return 0;
        }
    }
    if (sceKernelStartThread(id, 0, NULL) < 0) {
        sceKernelDeleteThread(id);
        *why = "the probe thread did not start";
        return 0;
    }
    rc = sceKernelWaitThreadEnd(id, NULL, &timeout);
    if (rc < 0) {
        /* it ends by itself (static data only): never wait for it again */
        *why = "the probe thread did not end in 200 ms";
        return 0;
    }
    if (!g_pr_reported) { *why = "the probe thread did not report"; return 0; }
    if (g_pr_wall) *share = (unsigned)((g_pr_cpu_us > g_pr_wall ? g_pr_wall : g_pr_cpu_us) * 100ull / g_pr_wall);
    if (g_pr_cpu != 3) { *why = "the probe thread ran on another core"; return 0; }
    if (g_pr_mask != CORE3_MASK) { *why = "the probe thread's mask is not core 3 alone"; return 0; }
    if (g_pr_wall < PROOF_SPIN_US) { *why = "the probe thread's spin was not measured"; return 0; }
    if (*share < PROOF_MIN_SHARE) { *why = "the probe thread got too little of the core"; return -1; }
    *why = "ok";
    return 1;
}

static int g_core3 = -1;
static char g_parts[8] = "x";

int port_core3_available(void) {
    if (g_core3 < 0) {
        const char *e = getenv("CWOC_CORE3"), *why = "off (CWOC_CORE3=0)";
        unsigned share = 0;
        int tries = 0, r = 0;
        if (e && e[0]) {
            strncpy(g_parts, e, sizeof(g_parts) - 1);
            g_parts[sizeof(g_parts) - 1] = 0;
        }
        if (!(e && e[0] == '0')) {
            for (;;) {
                r = probe_once(&why, &share);
                tries++;
                if (r >= 0 || tries >= PROOF_TRIES) break;
                sceKernelDelayThread(PROOF_GAP_US);
            }
        }
        g_core3 = r == 1;
        port_log("core3: the fourth core is %s (%s; share %u%%, %d probe%s; parts \"%s\")",
                 g_core3 ? "available" : "not used", why, share, tries, tries == 1 ? "" : "s", g_parts);
    }
    return g_core3;
}

int port_core3_wants(char part) {
    return strchr(g_parts, part) != NULL && port_core3_available();
}

/* the calling thread asks for core 3: kept only when the change succeeded and
 * the mask reads back as asked; otherwise back to `fallback` */
int port_core3_move_self(int fallback) {
    int rc = sceKernelChangeThreadCpuAffinityMask(0, CORE3_MASK);
    if (rc >= 0 && sceKernelGetThreadCpuAffinityMask(sceKernelGetThreadId()) == CORE3_MASK) return 1;
    sceKernelChangeThreadCpuAffinityMask(0, fallback);
    return 0;
}
#else
int port_core3_available(void) { return 0; }
int port_core3_wants(char part) { (void)part; return 0; }
int port_core3_move_self(int fallback) { (void)fallback; return 0; }
#endif
