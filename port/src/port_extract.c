/* Copies the game files out of the player's own disc image (USA, GCBE7D):
 * plain .iso / .gcm (NKit .iso too) and .ciso. Same checks as the PC tool
 * (extractor/main.go). Portable: scripts/test_extract.py runs it on the PC. */
#include "port_extract.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef PORT_VITA
#include <psp2/kernel/processmgr.h>
static uint64_t ex_now(void) { return sceKernelGetProcessTimeWide(); }
#else
#include <time.h>
static uint64_t ex_now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000u + (uint64_t)t.tv_nsec / 1000u;
}
#endif

#define EX_BUF (1024 * 1024)
#define EX_PATH 512
#define CISO_HEADER 0x8000

static uint32_t rd_be32(const uint8_t *p) {
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

/* ---- SHA-256 (FIPS 180-4) ---- */
struct ex_sha { uint32_t h[8]; uint64_t len; uint8_t buf[64]; };

static const uint32_t sha_k[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};

#define ROR(x, n) ((x) >> (n) | (x) << (32 - (n)))
static void sha_block(uint32_t *h, const uint8_t *p) {
    uint32_t w[64], a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], k = h[7];
    int i;
    for (i = 0; i < 16; i++) w[i] = rd_be32(p + i * 4);
    for (; i < 64; i++) {
        uint32_t s0 = ROR(w[i - 15], 7) ^ ROR(w[i - 15], 18) ^ w[i - 15] >> 3;
        uint32_t s1 = ROR(w[i - 2], 17) ^ ROR(w[i - 2], 19) ^ w[i - 2] >> 10;
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    for (i = 0; i < 64; i++) {
        uint32_t t1 = k + (ROR(e, 6) ^ ROR(e, 11) ^ ROR(e, 25)) + ((e & f) ^ (~e & g)) + sha_k[i] + w[i];
        uint32_t t2 = (ROR(a, 2) ^ ROR(a, 13) ^ ROR(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
        k = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += k;
}

static void sha_init(struct ex_sha *s) {
    static const uint32_t h0[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                                   0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    memcpy(s->h, h0, sizeof(h0));
    s->len = 0;
}

static void sha_add(struct ex_sha *s, const uint8_t *p, size_t n) {
    size_t have = (size_t)(s->len & 63);
    s->len += n;
    if (have) {
        size_t t = 64 - have < n ? 64 - have : n;
        memcpy(s->buf + have, p, t);
        p += t;
        n -= t;
        if (have + t < 64) return;
        sha_block(s->h, s->buf);
    }
    for (; n >= 64; p += 64, n -= 64) sha_block(s->h, p);
    memcpy(s->buf, p, n);
}

static void sha_end(struct ex_sha *s, uint8_t out[32]) {
    uint8_t pad[72] = {0x80};
    uint64_t bits = s->len * 8;
    size_t n = 64 - (size_t)((s->len + 8) & 63); /* 1..64 */
    int i;
    for (i = 0; i < 8; i++) pad[n + i] = (uint8_t)(bits >> (56 - 8 * i));
    sha_add(s, pad, n + 8);
    for (i = 0; i < 32; i++) out[i] = (uint8_t)(s->h[i / 4] >> (24 - 8 * (i % 4)));
}

/* ---- disc image ---- */
static int raw_read(int fd, uint64_t off, void *buf, size_t n) {
    uint8_t *p = buf;
    if (lseek(fd, (off_t)off, SEEK_SET) == (off_t)-1) return -1;
    while (n) {
        int r = (int)read(fd, p, n);
        if (r <= 0) return -1;
        p += r;
        n -= (size_t)r;
    }
    return 0;
}

static int disc_read(const struct ex_image *im, uint64_t off, void *buf, size_t n) {
    uint8_t *p = buf;
    if (!im->ciso_bs) return raw_read(im->fd, off, buf, n);
    while (n) {
        uint32_t blk = (uint32_t)(off / im->ciso_bs), in = (uint32_t)(off % im->ciso_bs);
        size_t t = im->ciso_bs - in;
        if (t > n) t = n;
        if (blk >= CISO_HEADER - 8) return -1;
        if (im->ciso_map[blk] < 0) memset(p, 0, t);
        else if (raw_read(im->fd, CISO_HEADER + (uint64_t)im->ciso_map[blk] * im->ciso_bs + in, p, t)) return -1;
        p += t;
        off += t;
        n -= t;
    }
    return 0;
}

static int open_ciso(struct ex_image *im) {
    uint8_t *hdr = malloc(CISO_HEADER);
    int i, n = 0, rc = EX_ERR_DAMAGED;
    im->ciso_map = malloc(sizeof(int) * (CISO_HEADER - 8));
    if (!hdr || !im->ciso_map) rc = EX_ERR_MEMORY;
    else if (raw_read(im->fd, 0, hdr, CISO_HEADER) == 0) {
        uint32_t bs = hdr[4] | hdr[5] << 8 | hdr[6] << 16 | (uint32_t)hdr[7] << 24;
        if (bs && !(bs & (bs - 1))) {
            im->ciso_bs = bs;
            for (i = 0; i < CISO_HEADER - 8; i++) im->ciso_map[i] = hdr[8 + i] ? n++ : -1;
            im->size = (uint64_t)bs * (CISO_HEADER - 8);
            rc = EX_OK;
        }
    }
    free(hdr);
    return rc;
}

static int read_fst(struct ex_image *im) {
    uint8_t hdr[0x440], *fst = NULL;
    uint32_t fst_off, fst_size, n, i;
    const char *names;
    size_t names_len;
    struct { char path[EX_PATH]; uint32_t end; } *stack = NULL;
    int depth = 0, rc = EX_ERR_DAMAGED;

    if (disc_read(im, 0, hdr, sizeof(hdr))) return EX_ERR_NOT_GC;
    if (rd_be32(hdr + 0x1C) != 0xC2339F3Du) return EX_ERR_NOT_GC;
    memcpy(im->id, hdr, 6);
    for (i = 0; i < 6; i++)
        if (im->id[i] < ' ' || im->id[i] > '~') im->id[i] = '?';
    im->id[6] = 0;
    if (strcmp(im->id, "GCBE7D") != 0) return EX_ERR_WRONG_DISC;
    fst_off = rd_be32(hdr + 0x424);
    fst_size = rd_be32(hdr + 0x428);
    if (fst_size < 12 || fst_size > (8u << 20) || (uint64_t)fst_off + fst_size > im->size) return EX_ERR_DAMAGED;
    fst = malloc(fst_size + 1);
    stack = malloc(sizeof(*stack) * 12);
    if (!fst || !stack) { rc = EX_ERR_MEMORY; goto out; }
    if (disc_read(im, fst_off, fst, fst_size)) goto out;
    fst[fst_size] = 0; /* ends the last name */
    n = rd_be32(fst + 8);
    if (n == 0 || n > fst_size / 12) goto out;
    names = (const char *)fst + n * 12;
    names_len = fst_size - n * 12;
    im->files = calloc(n, sizeof(*im->files));
    if (!im->files) { rc = EX_ERR_MEMORY; goto out; }
    stack[0].path[0] = 0;
    stack[0].end = n;
    for (i = 1; i < n; i++) {
        const uint8_t *e = fst + i * 12;
        uint32_t no = rd_be32(e) & 0xFFFFFF;
        const char *nm;
        char path[EX_PATH];
        int len;
        while (depth > 0 && i >= stack[depth].end) depth--;
        if (no >= names_len) goto out;
        nm = names + no;
        if (!*nm || !strcmp(nm, ".") || !strcmp(nm, "..") || strpbrk(nm, "/\\:")) goto out;
        len = snprintf(path, sizeof(path), "%s%s%s", stack[depth].path, stack[depth].path[0] ? "/" : "", nm);
        if (len < 0 || len >= EX_PATH) goto out;
        if (e[0] & 1) {
            if (depth == 11) goto out;
            depth++;
            strcpy(stack[depth].path, path);
            stack[depth].end = rd_be32(e + 8);
        } else {
            struct ex_file *f = &im->files[im->count];
            f->offset = rd_be32(e + 4);
            f->size = rd_be32(e + 8);
            if ((uint64_t)f->offset + f->size > im->size) goto out;
            f->path = strdup(path);
            if (!f->path) { rc = EX_ERR_MEMORY; goto out; }
            im->count++;
            im->total += f->size;
        }
    }
    if (im->count) rc = EX_OK;
out:
    free(fst);
    free(stack);
    return rc;
}

int ex_open(struct ex_image *im, const char *path) {
    struct stat st;
    uint8_t m[4];
    int rc = EX_OK;
    memset(im, 0, sizeof(*im));
    im->fd = open(path, O_RDONLY);
    if (im->fd < 0) return EX_ERR_OPEN;
    if (fstat(im->fd, &st) != 0 || raw_read(im->fd, 0, m, 4)) rc = EX_ERR_OPEN;
    else if (!memcmp(m, "RVZ\1", 4) || !memcmp(m, "WIA\1", 4) || !memcmp(m, "\x01\xC0\x0B\xB1", 4)) rc = EX_ERR_COMPRESSED;
    else if (st.st_size <= 0) rc = EX_ERR_NOT_GC; /* over 2 GB: no GameCube disc */
    else {
        im->size = im->file_size = (uint64_t)st.st_size;
        if (!memcmp(m, "CISO", 4)) rc = open_ciso(im);
        if (rc == EX_OK) rc = read_fst(im);
    }
    if (rc != EX_OK) ex_close(im);
    return rc;
}

void ex_close(struct ex_image *im) {
    int i;
    if (im->fd >= 0) close(im->fd);
    for (i = 0; i < im->count; i++) free(im->files[i].path);
    free(im->files);
    free(im->ciso_map);
    im->fd = -1;
    im->files = NULL;
    im->ciso_map = NULL;
    im->count = 0;
}

/* ---- extraction ---- */
struct ex_good { const char *path; uint32_t size; uint8_t sha[32]; uint8_t seen; };

static int hex_digit(int c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

/* the paths stay in *text */
static struct ex_good *load_manifest(const char *path, char **text, int *count) {
    struct ex_good *g = NULL;
    struct stat st;
    int fd = open(path, O_RDONLY), n = 0, cap = 0, i;
    char *p, *t = NULL;
    *text = NULL;
    if (fd < 0) return NULL;
    if (fstat(fd, &st) == 0 && st.st_size > 0 && (t = malloc((size_t)st.st_size + 1)) != NULL &&
        raw_read(fd, 0, t, (size_t)st.st_size) == 0) {
        t[st.st_size] = 0;
        for (p = t; p && *p;) {
            char *nl = strchr(p, '\n'), *c1, *c2;
            if (nl) *nl = 0;
            c1 = strchr(p, ',');
            c2 = c1 ? strchr(c1 + 1, ',') : NULL;
            if (c2 && strlen(c2 + 1) >= 64) {
                if (n == cap) {
                    struct ex_good *ng = realloc(g, sizeof(*g) * (size_t)(cap = cap ? cap * 2 : 4096));
                    if (!ng) { n = 0; break; }
                    g = ng;
                }
                *c1 = 0;
                g[n].path = p;
                g[n].size = (uint32_t)strtoul(c1 + 1, NULL, 10);
                g[n].seen = 0;
                for (i = 0; i < 32; i++)
                    g[n].sha[i] = (uint8_t)(hex_digit(c2[1 + i * 2]) << 4 | hex_digit(c2[2 + i * 2]));
                n++;
            }
            p = nl ? nl + 1 : NULL;
        }
    }
    close(fd);
    *count = n;
    if (n) { *text = t; return g; }
    free(g);
    free(t);
    return NULL;
}

static struct ex_good *find_good(struct ex_good *g, int n, const char *path, int *hint) {
    int i;
    for (i = 0; i < n; i++) { /* the disc's order is close to the manifest's */
        int k = (*hint + i) % n;
        if (strcasecmp(g[k].path, path) == 0) { *hint = k + 1; return &g[k]; }
    }
    return NULL;
}

static int make_dirs(char *path, char *last, size_t last_size) {
    char *s = strrchr(path, '/'), *c;
    if (!s) return 0;
    *s = 0;
    if (strcmp(path, last) != 0) {
        for (c = path + 1;; c++) {
            if (*c == '/' || !*c) {
                char keep = *c;
                *c = 0;
                if (c[-1] != ':') mkdir(path, 0777); /* errors show when the file is created */
                *c = keep;
                if (!keep) break;
            }
        }
        snprintf(last, last_size, "%s", path);
    }
    *s = '/';
    return 0;
}

uint64_t ex_space_needed(const struct ex_image *im, const char *root) {
    uint64_t n = 0;
    struct stat st;
    char path[EX_PATH * 2];
    int i, fresh = stat(root, &st) != 0;
    for (i = 0; i < im->count; i++) {
        snprintf(path, sizeof(path), "%s/%s", root, im->files[i].path);
        if (!fresh && stat(path, &st) == 0 && (uint64_t)st.st_size == im->files[i].size) continue;
        n += ((uint64_t)im->files[i].size + 0x7FFF) & ~(uint64_t)0x7FFF;
    }
    return n;
}

/* 1: the file is there and is the good one. Counts its bytes as done. */
static int already_there(const char *path, const struct ex_good *g, uint8_t *buf, struct ex_state *st) {
    struct stat sb;
    struct ex_sha sha;
    uint8_t sum[32];
    uint64_t done0 = st->done;
    uint32_t left;
    int fd;
    if (!g || stat(path, &sb) != 0 || (uint64_t)sb.st_size != g->size) return 0;
    fd = open(path, O_RDONLY);
    if (fd < 0) return 0;
    sha_init(&sha);
    for (left = g->size; left && !st->cancel;) {
        int want = left < EX_BUF ? (int)left : EX_BUF, r = (int)read(fd, buf, (size_t)want);
        if (r <= 0) break;
        sha_add(&sha, buf, (size_t)r);
        left -= (uint32_t)r;
        st->done += (uint64_t)r;
    }
    close(fd);
    sha_end(&sha, sum);
    if (left || memcmp(sum, g->sha, 32) != 0) {
        st->done = done0;
        return 0;
    }
    return 1;
}

int ex_extract(struct ex_image *im, const char *root, const char *manifest, struct ex_state *st) {
    char path[EX_PATH * 2], last[EX_PATH * 2] = "", *text;
    int i, n_good = 0, hint = 0, rc = EX_OK;
    struct ex_good *good = load_manifest(manifest, &text, &n_good);
    uint8_t *buf;
    if (!good) return EX_ERR_MANIFEST;
    buf = malloc(EX_BUF);
    if (!buf) rc = EX_ERR_MEMORY;
    for (i = 0; i < im->count && rc == EX_OK; i++) {
        const struct ex_file *f = &im->files[i];
        struct ex_good *g = find_good(good, n_good, f->path, &hint);
        struct ex_sha sha;
        uint8_t sum[32];
        uint32_t o;
        uint64_t t0;
        int fd;
        if (g) g->seen = 1;
        snprintf(path, sizeof(path), "%s/%s", root, f->path);
        if (g && g->size == f->size && already_there(path, g, buf, st)) { st->kept++; st->files++; continue; }
        if (st->cancel) { rc = EX_CANCELLED; break; }
        t0 = ex_now();
        make_dirs(path, last, sizeof(last));
        /* straight under its name: a file that was cut short has another size
         * or sum, and the next run writes it again */
        fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
        st->us_create += ex_now() - t0;
        if (fd < 0) { rc = EX_ERR_WRITE; break; }
        sha_init(&sha);
        for (o = 0; o < f->size && rc == EX_OK;) {
            uint32_t n = f->size - o < EX_BUF ? f->size - o : EX_BUF, w;
            uint64_t t1, t2;
            t0 = ex_now();
            if (st->cancel) { rc = EX_CANCELLED; break; }
            if (disc_read(im, (uint64_t)f->offset + o, buf, n)) { rc = EX_ERR_READ; break; }
            t1 = ex_now();
            sha_add(&sha, buf, n);
            t2 = ex_now();
            for (w = 0; w < n;) {
                int r = (int)write(fd, buf + w, n - w);
                if (r <= 0) { rc = EX_ERR_WRITE; break; }
                w += (uint32_t)r;
            }
            st->us_read += t1 - t0;
            st->us_hash += t2 - t1;
            st->us_write += ex_now() - t2;
            o += n;
            st->done += n;
            st->written += n;
        }
        t0 = ex_now();
        if (close(fd) != 0 && rc == EX_OK) rc = EX_ERR_WRITE;
        st->us_close += ex_now() - t0;
        if (rc != EX_OK) { unlink(path); break; }
        st->files++;
        sha_end(&sha, sum);
        if (g && (g->size != f->size || memcmp(sum, g->sha, 32) != 0)) st->bad++;
    }
    if (rc == EX_OK)
        for (i = 0; i < n_good; i++) st->missing += !good[i].seen;
    free(buf);
    free(good);
    free(text);
    return rc;
}

#ifdef EX_TEST
int main(int argc, char **argv) { /* image root manifest [files to do] */
    struct ex_image im;
    struct ex_state st;
    int rc, all;
    memset(&st, 0, sizeof(st));
    (void)argc;
    rc = ex_open(&im, argv[1]);
    if (rc == EX_OK) {
        printf("need %llu ", (unsigned long long)ex_space_needed(&im, argv[2]));
        all = im.count;
        if (argc > 4) im.count = atoi(argv[4]); /* a cut-short run */
        rc = ex_extract(&im, argv[2], argv[3], &st);
        printf("total %llu done %llu written %llu ", (unsigned long long)im.total, (unsigned long long)st.done,
               (unsigned long long)st.written);
        im.count = all;
        ex_close(&im);
    }
    printf("rc %d bad %d missing %d kept %d\n", rc, st.bad, st.missing, st.kept);
    return 0;
}
#endif
