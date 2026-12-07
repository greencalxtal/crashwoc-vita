/* Native port entry point: platform bring-up, then the game's own main(). */
#include "port.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Developer option: CWOC_SKIP_LOGOS=1 skips the licence/publisher screens. */
int port_skip_logos(void) {
    const char *v = getenv("CWOC_SKIP_LOGOS");
    return v && v[0] == '1';
}

#ifdef PORT_VITA
#include <psp2/kernel/threadmgr.h>
#include <psp2/io/stat.h>
#include <psp2/power.h>
#include <psp2/kernel/processmgr.h>
/* newlib heap for the game (GameCube had 24 MB; the port also keeps decoded
 * textures and translated-code stacks in main RAM). vitaGL uses CDRAM. */
int _newlib_heap_size_user = 128 * 1024 * 1024;
unsigned int sceUserMainThreadStackSize = 4 * 1024 * 1024;

/* The Vita has no process environment, so the CWOC_* developer options
 * (port/README.md) are read from ux0:data/crashwoc/env.txt when it exists:
 * one KEY=VALUE per line, blank lines and '#' comments ignored. Without the
 * file nothing changes. Loaded before the log opens; logged right after. */
#define ENV_FILE "ux0:data/crashwoc/env.txt"
#define ENV_MAX 32
static char *g_env_lines[ENV_MAX];
static int g_env_count;

static void env_file_load(void) {
    char line[1024];
    FILE *f = fopen(ENV_FILE, "r");
    if (!f) return;
    while (fgets(line, sizeof(line), f)) {
        char *key = line, *eq, *end = line + strlen(line);
        while (end > line && (end[-1] == '\n' || end[-1] == '\r' || end[-1] == ' ' || end[-1] == '\t')) *--end = 0;
        while (*key == ' ' || *key == '\t') key++;
        if (!*key || *key == '#' || !(eq = strchr(key, '=')) || eq == key) continue;
        *eq = 0;
        setenv(key, eq + 1, 1);
        *eq = '=';
        if (g_env_count < ENV_MAX) g_env_lines[g_env_count++] = strdup(key);
    }
    fclose(f);
}

static void env_file_log(void) {
    int i;
    for (i = 0; i < g_env_count; i++) port_log("env: %s (" ENV_FILE ")", g_env_lines[i]);
}
#endif

/* Camera far-clip cap per level (0 = keep the level's own value). Developer
 * option: CWOC_FARCLIP=<units> caps every level, for measuring. */
float port_farclip_cap(int level) {
    const char *v = getenv("CWOC_FARCLIP");
    if (v) return (float)atof(v);
    switch (level) {
    case 27: return 90.0f;  /* c\cast_bug: long corridor, nothing in view past it */
    default: return 0.0f;
    }
}

int cwoc_game_main(int argc, char **argv);
void port_dol_data_init(void);

/* The intro/title "cut movie" (logos, title screen with its menu). Developer
 * option: CWOC_INTRO=0 skips it and goes straight to the hub. */
int port_skip_intro(void) {
    const char *intro = getenv("CWOC_INTRO");
    int skip = intro && intro[0] == '0';
    if (skip) port_log("skipping intro cut movie (CWOC_INTRO=0)");
    return skip;
}

#ifdef PORT_VITA
/* vita-elf-create appends ~4 KB of module data to the end of the text segment
 * and fails ("segment 1 overlaps") when the text happens to end just below
 * the 64 KB boundary where the data segment starts. This read-only pad moves
 * that boundary; change PORT_VITA_TEXT_PAD (CMake) if the error comes back. */
#ifndef PORT_VITA_TEXT_PAD
#define PORT_VITA_TEXT_PAD 4096
#endif
const unsigned char port_vita_text_pad[PORT_VITA_TEXT_PAD] = {1};
#endif

#ifdef PORT_VITA
/* The ARM clock really running: a subs/bne pair is one cycle per iteration
 * on the Cortex-A9, so iterations per microsecond = MHz. Clock plug-ins can
 * run the core at 500 MHz while the system keeps reporting 444 (from the
 * Galaxy port). Best of three laps of 1 M iterations (~6 ms in all). */
static unsigned arm_mhz_measure(void) {
    unsigned best = 0;
    int lap;
    for (lap = 0; lap < 3; lap++) {
        unsigned n = 1000000;
        SceUInt64 t0 = sceKernelGetProcessTimeWide(), t1;
        __asm__ volatile("1: subs %0, %0, #1\n\tbne 1b" : "+r"(n) : : "cc");
        t1 = sceKernelGetProcessTimeWide();
        if (t1 > t0) {
            unsigned mhz = (unsigned)((1000000ull + (t1 - t0) / 2) / (t1 - t0));
            if (mhz > best) best = mhz;
        }
    }
    return best;
}
static unsigned g_arm_mhz_before;
static int g_arm_rc, g_arm_rc2;
#endif

#ifndef PORT_VITA
/* PC: a crash prints where it happened (no debugger needed): the faulting
 * address and the call stack, for addr2line -f -e crashwoc <addresses> */
#include <execinfo.h>
#include <signal.h>
#include <ucontext.h>
#if defined(__i386__) && !defined(REG_ESP) /* sys/ucontext.h hides them without _GNU_SOURCE */
#define REG_ESP 7
#define REG_EIP 14
#endif
#include <unistd.h>
static void pc_crash_handler(int sig, siginfo_t *si, void *uc) {
    void *bt[64];
    int n = backtrace(bt, 64);
    char msg[96];
    int len = snprintf(msg, sizeof(msg), "crash: signal %d at %p, stack:\n", sig, si->si_addr);
    write(2, msg, len);
#if defined(__i386__) && defined(REG_ESP)
    { /* a jump to a bad address leaves no frame: show the words at the stack top */
        const unsigned *sp = (const unsigned *)((ucontext_t *)uc)->uc_mcontext.gregs[REG_ESP];
        int i;
        len = snprintf(msg, sizeof(msg), "eip %08x esp %p:", (unsigned)((ucontext_t *)uc)->uc_mcontext.gregs[REG_EIP],
                       (const void *)sp);
        write(2, msg, len);
        for (i = 0; i < 16; i++) {
            len = snprintf(msg, sizeof(msg), " %08x", sp[i]);
            write(2, msg, len);
        }
        write(2, "\n", 1);
    }
#else
    (void)uc;
#endif
    backtrace_symbols_fd(bt, n, 2);
    _exit(128 + sig);
}

static void pc_crash_install(void) {
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_sigaction = pc_crash_handler;
    sa.sa_flags = SA_SIGINFO;
    sigaction(SIGSEGV, &sa, NULL);
    sigaction(SIGBUS, &sa, NULL);
    sigaction(SIGILL, &sa, NULL);
    sigaction(SIGFPE, &sa, NULL);
    sigaction(SIGABRT, &sa, NULL);
}
#endif

int main(int argc, char **argv) {
#ifndef PORT_VITA
    pc_crash_install();
#endif
#ifdef PORT_VITA
    (void)*(volatile const unsigned char *)port_vita_text_pad;
    {
        /* one-shot power off for unattended test sessions: the PC side
         * (vita-agent-use) cannot turn the console off, so it uploads this
         * file and starts the game, which removes it and puts the Vita in
         * standby. Removed first, so a failed request never repeats. */
        FILE *sf = fopen("ux0:data/crashwoc/standby.flag", "rb");
        if (sf) {
            fclose(sf);
            remove("ux0:data/crashwoc/standby.flag");
            scePowerRequestStandby();
            sceKernelDelayThread(10 * 1000 * 1000);
        }
    }
    sceIoMkdir("ux0:data/crashwoc", 0777); /* the first start: log, save and disc image go there */
    env_file_load();
    /* run at the highest clocks we are given (default ARM clock is 333 MHz):
     * the CPU asks for 500 MHz (granted where a clock plug-in allows it, as
     * the Galaxy port does), 444 if that is refused; a CPU already above
     * 470 MHz (a plug-in profile) is left alone. CWOC_ARMCLK=<MHz>: ask for
     * exactly that (444 = the old request). */
    {
        const char *e = getenv("CWOC_ARMCLK");
        int want = e && e[0] ? atoi(e) : 500;
        g_arm_mhz_before = arm_mhz_measure();
        if (e && e[0]) g_arm_rc = scePowerSetArmClockFrequency(want);
        else if (g_arm_mhz_before < 470) {
            g_arm_rc = scePowerSetArmClockFrequency(500);
            if (g_arm_rc < 0) g_arm_rc2 = scePowerSetArmClockFrequency(444);
        }
    }
    scePowerSetBusClockFrequency(222);
    scePowerSetGpuClockFrequency(222);
    scePowerSetGpuXbarClockFrequency(166);
#endif
    port_log_init();
    port_log("Crash WOC native port starting");
#ifdef PORT_VITA
    env_file_log();
    port_log("clocks: ARM measured %u MHz at start, asked (rc 0x%08x, 444 fallback rc 0x%08x), now measures %u MHz "
             "(system reports %d); bus %d, GPU %d, xbar %d", g_arm_mhz_before, (unsigned)g_arm_rc, (unsigned)g_arm_rc2,
             arm_mhz_measure(), scePowerGetArmClockFrequency(), scePowerGetBusClockFrequency(),
             scePowerGetGpuClockFrequency(), scePowerGetGpuXbarClockFrequency());
#endif
    {
        extern void port_extract_vita(void);
        port_extract_vita(); /* Vita, first start: game files from the disc image */
    }
    {
        extern void port_splash_show(void);
        port_splash_show(); /* Vita: boot image while the port starts */
    }
    {
        extern void port_update_start(void);
        port_update_start(); /* Vita: offer a newer release, if online */
    }
    {
        extern void port_splash_resume(void);
        port_splash_resume(); /* the update prompt may have used the display */
    }
    /* Flush denormals to zero (GameCube games typically run the FPU in
     * non-IEEE mode). Game data contains denormal floats, and handling them
     * at full IEEE precision made the vertex path ~4x slower. */
#if defined(__SSE__) && !defined(PORT_VITA)
    if (!getenv("CWOC_IEEE")) {
        unsigned csr;
        __asm__ volatile("stmxcsr %0" : "=m"(csr));
        csr |= 0x8040; /* FTZ + DAZ */
        __asm__ volatile("ldmxcsr %0" : : "m"(csr));
    }
#elif defined(__arm__)
    {
        unsigned fpscr;
        __asm__ volatile("vmrs %0, fpscr" : "=r"(fpscr));
        fpscr |= 1u << 24; /* FZ */
        __asm__ volatile("vmsr fpscr, %0" : : "r"(fpscr));
    }
#endif
    port_dol_data_init();
    {
        extern void port_hud_init(void); /* texts for the PS Vita buttons */
        port_hud_init();
    }
    port_platform_init(argc, argv);
    {
        extern void port_audio_init(void);
        port_audio_init(); /* after SDL video init (port_platform_init) */
    }

#ifndef PORT_VITA
    { extern void port_pcprof_init(void); port_pcprof_init(); } /* CWOC_PCPROF (port_pcprof.c) */
#endif
    return cwoc_game_main(argc, argv);
}
