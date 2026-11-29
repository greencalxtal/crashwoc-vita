/* Measurement build only (-DCWOC_FNPROF=ON, -finstrument-functions): how
 * often each function of the game and the port is entered, from frame
 * CWOC_FNPROF_FROM (default 600) on, in every thread. Before the run exits
 * (--frames / CWOC_STEADY) the counts go to the log as "fnp <addr> <count>",
 * after "fnp-base <addr>" (where port_fnprof_dump runs: the module is
 * relocated, scripts/hot_order.py maps the addresses back to the ELF). Input
 * of the hot function order (CWOC_HOTORDER, scripts/hot_order.py). */
#include "port.h"
#include <stdint.h>
#include <stdlib.h>

#define NI __attribute__((no_instrument_function))
#define FNP_SLOTS (1u << 16)

static struct { uintptr_t fn; unsigned n; } g_fnp[FNP_SLOTS];
static volatile int g_fnp_on;
static int g_fnp_from = -1;

NI void __cyg_profile_func_enter(void *fn, void *site) {
    uintptr_t f = (uintptr_t)fn;
    unsigned i;
    (void)site;
    if (!g_fnp_on) return;
    i = (unsigned)((f >> 1) * 2654435761u) & (FNP_SLOTS - 1);
    for (;;) {
        uintptr_t cur = g_fnp[i].fn;
        if (cur == f) break;
        if (!cur && __sync_bool_compare_and_swap(&g_fnp[i].fn, 0, f)) break;
        if (!cur && g_fnp[i].fn == f) break;
        i = (i + 1) & (FNP_SLOTS - 1);
    }
    g_fnp[i].n++; /* racy between threads: a count, not an exact one */
}

NI void __cyg_profile_func_exit(void *fn, void *site) {
    (void)fn;
    (void)site;
}

/* game thread, once per presented frame */
NI void port_fnprof_frame(int frame) {
    if (g_fnp_from < 0) {
        const char *e = getenv("CWOC_FNPROF_FROM");
        g_fnp_from = e ? atoi(e) : 600;
        port_log("fnprof: counting function entries from frame %d", g_fnp_from);
    }
    g_fnp_on = frame >= g_fnp_from;
}

NI void port_fnprof_dump(void) {
    unsigned i, n = 0;
    g_fnp_on = 0;
    port_log("fnp-base %08x", (unsigned)(uintptr_t)&port_fnprof_dump);
    for (i = 0; i < FNP_SLOTS; i++)
        if (g_fnp[i].fn) {
            port_log("fnp %08x %u", (unsigned)g_fnp[i].fn, g_fnp[i].n);
            n++;
        }
    port_log("fnprof: %u functions", n);
}
