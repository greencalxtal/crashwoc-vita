/* Profile-generating build only (CWOC_PGO=gen scripts/build_vita.sh): before
 * the run exits (--frames / CWOC_STEADY) the edge counters of every unit go
 * to ux0:data/crashwoc/pgo.stream. VitaSDK's libgcov is freestanding (no
 * file I/O), so this is GCC's embedded route: the units register in the
 * gcov_info section (-fprofile-info-section=gcov_info), libgcov serializes
 * them, and on the PC `arm-vita-eabi-gcov-tool merge-stream pgo.stream`
 * writes (and adds up, run after run) the .gcda files the profile-using
 * build reads (scripts/pgo_train.py). */
#include "port.h"
#include <stdio.h>
#include <stdlib.h>

struct gcov_info;
/* GCC's gcov.h (not installed with VitaSDK) */
void __gcov_info_to_gcda(const struct gcov_info *info, void (*filename_fn)(const char *, void *),
                         void (*dump_fn)(const void *, unsigned, void *), void *(*allocate_fn)(unsigned, void *),
                         void *arg);
void __gcov_filename_to_gcfn(const char *filename, void (*dump_fn)(const void *, unsigned, void *), void *arg);

/* the linker's bounds of the gcov_info section */
extern const struct gcov_info *const __start_gcov_info[];
extern const struct gcov_info *const __stop_gcov_info[];

static void pgo_dump(const void *d, unsigned n, void *arg) { fwrite(d, 1, n, (FILE *)arg); }
static void pgo_filename(const char *f, void *arg) { __gcov_filename_to_gcfn(f, pgo_dump, arg); }
static void *pgo_alloc(unsigned n, void *arg) {
    (void)arg;
    return malloc(n);
}

void port_pgo_dump(void) {
    const char *path = "ux0:data/crashwoc/pgo.stream";
    const struct gcov_info *const *p;
    FILE *f = fopen(path, "wb");
    long n;
    if (!f) {
        port_log("pgo: cannot write %s", path);
        return;
    }
    for (p = __start_gcov_info; p < __stop_gcov_info; p++) __gcov_info_to_gcda(*p, pgo_filename, pgo_dump, pgo_alloc, f);
    n = ftell(f);
    fclose(f);
    port_log("pgo: %d units, %ld bytes in %s", (int)(__stop_gcov_info - __start_gcov_info), n, path);
}
