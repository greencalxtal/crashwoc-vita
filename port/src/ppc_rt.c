/* Runtime for functions translated from the original PowerPC code (ppc2c.py). */
#include <stdlib.h>
#include <string.h>
#include "port.h"
#include "ppc_rt.h"

ppc_ctx_t ppc;

#define PPC_STACK_SIZE (2u * 1024u * 1024u)
static unsigned char ppc_stack[PPC_STACK_SIZE] __attribute__((aligned(64)));
u32 g_ppc_sp = 0;

static u32 frame_cur;
static struct { int off; u32 v; } outargs[16];
static int n_outargs;

void ppc_fatal(const char *msg) {
    port_fatal("ppc runtime: %s", msg);
    abort();
}

/* recomp.txt "!native=VAR": the translated function runs the decompiled C
 * (F__native) instead when VAR is set to something other than 0. VAR=2 (PC
 * only, debugging): both run on every call and the memory they leave is
 * compared (ppc_native_verify); the game goes on with the translation. */
int ppc_native_flag(const char *var, const char *fn) {
    const char *e = getenv(var);
    int on = e && e[0] && e[0] != '0' ? (e[0] == '2' ? 2 : 1) : 0;
    if (on == 1) port_log("ppc2c: %s runs its decompiled C (%s)", fn, var);
    if (on == 2) port_log("ppc2c: %s: decompiled C checked against the translation on each call (%s=2)", fn, var);
    return on;
}

int g_ppc_verify_busy;
#ifdef PORT_VITA
void ppc_native_verify(void (*shim)(void), void (*rec)(void), const char *fn) {
    (void)shim;
    (void)rec;
    (void)fn; /* PC only (fork) */
}
#else
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
/* The writable memory of the process (the executable's data and bss, the
 * heap, anonymous mappings) as [start, end) ranges; the thread stacks and
 * the PPC stack and registers are left out (they differ by design). */
#define PVD_MAXR 256
typedef struct { uintptr_t a, b; } PvdRange;
static int pvd_ranges(PvdRange *r) {
    FILE *f = fopen("/proc/self/maps", "r");
    char line[512];
    int n = 0;
    if (!f) return 0;
    while (fgets(line, sizeof(line), f) && n < PVD_MAXR) {
        unsigned long a, b;
        char perm[8], path[400] = "";
        if (sscanf(line, "%lx-%lx %7s %*s %*s %*s %399s", &a, &b, perm, path) < 3) continue;
        if (perm[0] != 'r' || perm[1] != 'w') continue;
        if (path[0] && !strstr(path, "crashwoc") && strcmp(path, "[heap]")) continue;
        /* small anonymous maps are the libraries' TLS and bss tails, not the game */
        if (!path[0] && (b - a > 256u * 1024u * 1024u || b - a < 64u * 1024u)) continue;
        r[n].a = a;
        r[n].b = b;
        n++;
    }
    fclose(f);
    return n;
}
static void pvd_child(void (*fn)(void), const char *path, const PvdRange *r, int n) {
    int fd, i;
    alarm(20); /* a lock held by another thread of the parent would hang the child */
    fn();
    fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) _exit(1);
    for (i = 0; i < n; i++) {
        const unsigned char *p = (const unsigned char *)r[i].a;
        size_t len = r[i].b - r[i].a, off = 0;
        while (off < len) {
            ssize_t w = write(fd, p + off, len - off > (1u << 20) ? (1u << 20) : len - off);
            if (w <= 0) _exit(2);
            off += (size_t)w;
        }
    }
    close(fd);
    _exit(0);
}
static int pvd_skip(uintptr_t ad) {
    if (ad >= (uintptr_t)ppc_stack && ad < (uintptr_t)ppc_stack + PPC_STACK_SIZE) return 1;
    if (ad >= (uintptr_t)&ppc && ad < (uintptr_t)(&ppc + 1)) return 1;
    if (ad >= (uintptr_t)&g_ppc_sp && ad < (uintptr_t)(&g_ppc_sp + 1)) return 1;
    /* the runtime's own frame bookkeeping for native -> translated calls */
    if (ad >= (uintptr_t)&frame_cur && ad < (uintptr_t)(&frame_cur + 1)) return 1;
    if (ad >= (uintptr_t)&n_outargs && ad < (uintptr_t)(&n_outargs + 1)) return 1;
    return 0;
}
static void pvd_run2(void (*fn)(void), const char *path, const PvdRange *r, int n) {
    pid_t pid = fork();
    int st = 0;
    if (pid == 0) pvd_child(fn, path, r, n);
    if (pid > 0) waitpid(pid, &st, 0);
}
static void (*g_pvd_rec)(void);
static void pvd_rec(void) {
    g_ppc_verify_busy = 1; /* rec_F runs its translation, not this check */
    g_pvd_rec();
}
/* in a child of the game (one thread, memory frozen): run both versions in
 * two children of its own and compare what they leave; returns the number
 * of differing words logged */
static int pvd_compare(void (*shim)(void), const char *fn, int calls) {
    static PvdRange r[PVD_MAXR];
    char pn[96], pt[96];
    int n, i, fdn, fdt, nd = 0;
    size_t total = 0, off;
    unsigned char *mn, *mt;
    n = pvd_ranges(r);
    for (i = 0; i < n; i++) total += r[i].b - r[i].a;
    snprintf(pn, sizeof(pn), "/dev/shm/cwoc-pvd-%d-nat", (int)getpid());
    snprintf(pt, sizeof(pt), "/dev/shm/cwoc-pvd-%d-tr", (int)getpid());
    pvd_run2(shim, pn, r, n);
    pvd_run2(pvd_rec, pt, r, n);
    fdn = open(pn, O_RDONLY);
    fdt = open(pt, O_RDONLY);
    mn = fdn >= 0 ? mmap(NULL, total, PROT_READ, MAP_PRIVATE, fdn, 0) : MAP_FAILED;
    mt = fdt >= 0 ? mmap(NULL, total, PROT_READ, MAP_PRIVATE, fdt, 0) : MAP_FAILED;
    if (mn == MAP_FAILED || mt == MAP_FAILED) {
        port_log("pvd %s: no dump (call %d)", fn, calls);
        nd = -1;
    } else {
        off = 0;
        for (i = 0; i < n && nd < 64; i++) {
            size_t len = r[i].b - r[i].a, k = 0;
            while (k < len && nd < 64) {
                size_t pg = len - k > 4096 ? 4096 : len - k;
                if (memcmp(mn + off + k, mt + off + k, pg)) {
                    size_t j;
                    for (j = 0; j < pg && nd < 64; j += 4) {
                        uintptr_t ad = r[i].a + k + j;
                        u32 a, b;
                        memcpy(&a, mn + off + k + j, 4);
                        memcpy(&b, mt + off + k + j, 4);
                        if (a == b || pvd_skip(ad)) continue;
                        port_log("pvd %s call %d: %08lx native %08x translated %08x", fn, calls, (unsigned long)ad, a, b);
                        nd++;
                    }
                }
                k += pg;
            }
            off += len;
        }
    }
    unlink(pn);
    unlink(pt);
    return nd;
}

void ppc_native_verify(void (*shim)(void), void (*rec)(void), const char *fn) {
    static int calls, bad, quiet;
    pid_t pid;
    int st = 0;
    calls++;
    if (quiet) return;
    g_pvd_rec = rec;
    fflush(NULL);
    pid = fork();
    if (pid == 0) {
        int nd = pvd_compare(shim, fn, calls);
        fflush(NULL);
        _exit(nd < 0 ? 255 : nd > 0);
    }
    if (pid > 0) waitpid(pid, &st, 0);
    if (!WIFEXITED(st) || WEXITSTATUS(st) == 255) {
        port_log("pvd %s: check failed at call %d", fn, calls);
        quiet = 1;
    } else if (WEXITSTATUS(st)) {
        if (++bad >= 3) quiet = 1;
    }
    if (quiet) port_log("pvd %s: stopped after %d calls (%d differing)", fn, calls, bad);
    else if (calls % 300 == 0) port_log("pvd %s: %d calls checked, %d differing", fn, calls, bad);
}
#endif

static void ppc_init_stack(void) {
    if (!g_ppc_sp)
        g_ppc_sp = (u32)(uintptr_t)(ppc_stack + PPC_STACK_SIZE - 64);
}

void ppc_enter_native_frame(void) {
    ppc_init_stack();
    frame_cur = (g_ppc_sp - 64) & ~15u;
    n_outargs = 0;
}

u32 ppc_alloc_stack(u32 size) {
    frame_cur = (frame_cur - size) & ~15u;
    return frame_cur;
}

u32 ppc_copy_to_stack(const void *p, u32 size) {
    u32 a = ppc_alloc_stack(size);
    memcpy((void *)(uintptr_t)a, p, size);
    return a;
}

void ppc_outarg(int off, u32 v) {
    if (n_outargs < 16) {
        outargs[n_outargs].off = off;
        outargs[n_outargs].v = v;
        n_outargs++;
    }
}

void ppc_finish_native_frame(void) {
    int i;
    u32 sp = (frame_cur - 128) & ~15u;
    if (sp < (u32)(uintptr_t)ppc_stack + 4096)
        ppc_fatal("emulated stack overflow");
    for (i = 0; i < n_outargs; i++)
        ST32(sp + outargs[i].off, outargs[i].v);
    ST32(sp, 0); /* back chain */
    ppc.r[1] = sp;
    g_ppc_sp = sp;
}

/* ---- indirect calls: native function address -> ctx shim */
#define HBITS 12
static struct { void *k; void (*fn)(void); } htab[1 << HBITS];
static int hinit;

static unsigned hslot(void *k) { return ((uintptr_t)k * 2654435761u) >> (32 - HBITS); }

static void hbuild(void) {
    const struct ppc_shim *s;
    for (s = ppc_shims; s->native; s++) {
        unsigned h = hslot(s->native);
        while (htab[h].k && htab[h].k != s->native) h = (h + 1) & ((1 << HBITS) - 1);
        htab[h].k = s->native;
        htab[h].fn = s->fn;
    }
    hinit = 1;
}

void ppc_call_indirect(u32 target) {
    unsigned h;
    void *k = (void *)(uintptr_t)target;
    if (!hinit) hbuild();
    if (!k) ppc_fatal("indirect call to NULL");
    h = hslot(k);
    while (htab[h].k) {
        if (htab[h].k == k) {
            htab[h].fn();
            return;
        }
        h = (h + 1) & ((1 << HBITS) - 1);
    }
    port_log("ppc runtime: indirect call to unknown native %p", k);
    ppc_fatal("indirect call target has no shim");
}

/* translated code called a function that only exists as SDK/hardware asm */
void ppc_missing(const char *name) {
    port_stub_hit(name);
}

/* ---- PPC SysV varargs (sprintf & co. called from translated code) */
struct ppc_va { int gpr, fpr; u32 stk; };

static u32 va_int(struct ppc_va *v) {
    u32 x;
    if (v->gpr <= 10) return ppc.r[v->gpr++];
    x = LD32(v->stk);
    v->stk += 4;
    return x;
}

static unsigned long long va_ll(struct ppc_va *v) {
    u32 hi, lo;
    if (v->gpr <= 9) {
        if (v->gpr % 2 == 0) v->gpr++;
        if (v->gpr <= 9) {
            hi = ppc.r[v->gpr]; lo = ppc.r[v->gpr + 1]; v->gpr += 2;
            return ((unsigned long long)hi << 32) | lo;
        }
    }
    v->gpr = 11;
    v->stk = (v->stk + 7) & ~7u;
    hi = LD32(v->stk); lo = LD32(v->stk + 4); v->stk += 8;
    return ((unsigned long long)hi << 32) | lo;
}

static double va_dbl(struct ppc_va *v) {
    double d;
    if (v->fpr <= 8) return ppc.f[v->fpr++];
    v->stk = (v->stk + 7) & ~7u;
    d = LDD_STK(v->stk);
    v->stk += 8;
    return d;
}

static int ppc_vformat(char *out, size_t cap, const char *fmt, struct ppc_va *v) {
    size_t n = 0;
    char spec[32], tmp[512];
    while (*fmt) {
        const char *st;
        int k, lng = 0;
        if (*fmt != '%') {
            if (n + 1 < cap) out[n] = *fmt;
            n++; fmt++;
            continue;
        }
        st = fmt++;
        if (*fmt == '%') { if (n + 1 < cap) out[n] = '%'; n++; fmt++; continue; }
        k = 0;
        spec[k++] = '%';
        while (*fmt && strchr("-+ #0", *fmt) && k < 20) spec[k++] = *fmt++;
        if (*fmt == '*') { k += snprintf(spec + k, sizeof(spec) - k, "%d", (s32)va_int(v)); fmt++; }
        while (*fmt >= '0' && *fmt <= '9' && k < 24) spec[k++] = *fmt++;
        if (*fmt == '.') {
            spec[k++] = *fmt++;
            if (*fmt == '*') { k += snprintf(spec + k, sizeof(spec) - k, "%d", (s32)va_int(v)); fmt++; }
            while (*fmt >= '0' && *fmt <= '9' && k < 28) spec[k++] = *fmt++;
        }
        while (*fmt && strchr("hlLqjzt", *fmt)) { if (*fmt == 'l' || *fmt == 'q' || *fmt == 'L') lng++; fmt++; }
        if (!*fmt) break;
        {
            char c = *fmt++;
            int w;
            spec[k] = 0;
            if (strchr("diouxXc", c)) {
                if (lng >= 2) {
                    spec[k++] = 'l'; spec[k++] = 'l'; spec[k++] = c; spec[k] = 0;
                    w = snprintf(tmp, sizeof(tmp), spec, va_ll(v));
                } else {
                    spec[k++] = c; spec[k] = 0;
                    w = snprintf(tmp, sizeof(tmp), spec, (s32)va_int(v));
                }
            } else if (strchr("feEgGaA", c)) {
                spec[k++] = c; spec[k] = 0;
                w = snprintf(tmp, sizeof(tmp), spec, va_dbl(v));
            } else if (c == 's') {
                u32 p = va_int(v);
                spec[k++] = 's'; spec[k] = 0;
                w = snprintf(tmp, sizeof(tmp), spec, p ? (const char *)(uintptr_t)p : "(null)");
            } else if (c == 'p') {
                w = snprintf(tmp, sizeof(tmp), "0x%08x", va_int(v));
            } else if (c == 'n') {
                u32 p = va_int(v);
                if (p) ST32(p, (u32)n);
                w = 0;
            } else {
                w = snprintf(tmp, sizeof(tmp), "%.*s", (int)(fmt - st), st);
            }
            if (w > (int)sizeof(tmp) - 1) w = sizeof(tmp) - 1;
            if (w > 0) {
                size_t i;
                for (i = 0; i < (size_t)w; i++) { if (n + 1 < cap) out[n] = tmp[i]; n++; }
            }
        }
    }
    if (cap) out[n < cap ? n : cap - 1] = 0;
    return (int)n;
}

/* sprintf(buf, fmt, ...) with arguments in the ppc context */
void ppc_va_sprintf(void) {
    struct ppc_va v = { 5, 1, ppc.r[1] + 8 };
    char *buf = (char *)(uintptr_t)ppc.r[3];
    ppc.r[3] = (u32)ppc_vformat(buf, 0x7FFFFFFF, (const char *)(uintptr_t)ppc.r[4], &v);
}

void ppc_va_printf(void) {
    char buf[1024];
    struct ppc_va v = { 4, 1, ppc.r[1] + 8 };
    ppc.r[3] = (u32)ppc_vformat(buf, sizeof(buf), (const char *)(uintptr_t)ppc.r[3], &v);
    port_log("game: %s", buf);
}

/* block trace for functions translated with PPC2C_TRACE=Func,... (debugging) */
int port_frame_count(void);
void ppc_trace(u32 addr) {
    static int on = -1, from, to;
    if (on < 0) {
        on = getenv("CWOC_PPCTRACE") != NULL;
        from = getenv("CWOC_PPCTRACE_FROM") ? atoi(getenv("CWOC_PPCTRACE_FROM")) : 0;
        to = getenv("CWOC_PPCTRACE_TO") ? atoi(getenv("CWOC_PPCTRACE_TO")) : 0x7FFFFFFF;
    }
    if (on && port_frame_count() >= from && port_frame_count() <= to) port_log("ppc: %08X", addr);
}
