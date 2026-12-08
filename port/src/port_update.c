/* Update from GitHub Releases. Called once at start, after the first-run
 * extractor: if the console is online and the newest release is newer than
 * this build, offer it (never force it), download and verify crashwoc.vpk,
 * stage it with a fake head.bin and install the little updater bubble
 * (port/updater/main.c). The updater promotes the staged package while this
 * game is not running and starts the new version.
 *
 * Everything here is Vita only; the PC build has no networking. */
#include "port.h"

#ifdef PORT_VITA

#include "port_head.h"
#include "port_promote.h"
#include "port_ui.h"
#include "port_update.h"
#include "port_update_logic.h"

#include <curl/curl.h>
#include <dirent.h>
#include <openssl/err.h>
#include <openssl/pem.h>
#include <openssl/ssl.h>
#include <openssl/sha.h>
#include <openssl/x509.h>
#include <psp2/appmgr.h>
#include <psp2/ctrl.h>
#include <psp2/io/fcntl.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/net/net.h>
#include <psp2/net/netctl.h>
#include <psp2/sysmodule.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>

#ifndef CWOC_VERSION
#define CWOC_VERSION "0.0.0"
#endif
#ifndef CWOC_REPO
#define CWOC_REPO "greencalxtal/crashwoc-vita"
#endif
#ifndef CWOC_TITLEID
#define CWOC_TITLEID "CRWC00001"
#endif

#define UPDATER_TITLEID "CRWCUPD01"
#define UP_DIR "ux0:data/crashwoc/update"
#define UP_VPK UP_DIR "/crashwoc.vpk"
#define UP_PART UP_DIR "/crashwoc.vpk.part"
#define UP_RESULT UP_DIR "/result.txt"
#define UP_PENDING UP_DIR "/pending.txt"
#define UP_CLEANUP UP_DIR "/cleanup.txt"
#define UP_SKIP "ux0:data/crashwoc/update-skip.txt"
#define PROMOTE_DIR "ux0:data/cwoc_pkg"
#define UPDATER_STAGE "ux0:data/cwoc_upd"
#define UP_NEED (16u << 20)
#define FETCH_MAX (512 * 1024)

static int g_net;
static int g_update_debug;
static char *g_ca; /* cacert.pem in memory: OpenSSL in VitaSDK cannot open
                      app0: paths by itself (X509_STORE_load_locations fails,
                      curl error 77), so it is handed over as a blob */
static size_t g_ca_len;

static int ca_load(void) {
    FILE *f;
    long size;
    if (g_ca) return 0;
    f = fopen("app0:cacert.pem", "rb");
    if (!f) return -1;
    if (fseek(f, 0, SEEK_END) != 0 || (size = ftell(f)) <= 0 || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return -2;
    }
    g_ca = malloc((size_t)size + 1);
    if (!g_ca) {
        fclose(f);
        return -3;
    }
    g_ca_len = fread(g_ca, 1, (size_t)size, f);
    fclose(f);
    if (g_ca_len != (size_t)size) {
        free(g_ca);
        g_ca = NULL;
        g_ca_len = 0;
        return -4;
    }
    g_ca[g_ca_len] = 0;
    return 0;
}

/* CURLOPT_DEBUGFUNCTION: the reason a handshake fails, in crashwoc.log.
 * Enabled with CWOC_UPDATE_DEBUG=1 (env.txt). */
static int curl_debug_cb(CURL *handle, curl_infotype type, char *data, size_t size, void *user) {
    char line[512];
    size_t n;
    (void)handle;
    (void)user;
    if (type != CURLINFO_TEXT) return 0;
    n = size < sizeof(line) - 1 ? size : sizeof(line) - 1;
    memcpy(line, data, n);
    line[n] = 0;
    while (n > 0 && (line[n - 1] == '\n' || line[n - 1] == '\r')) line[--n] = 0;
    if (n) port_log("update: curl: %s", line);
    return 0;
}

/* ---- files ---- */
static void make_dirs(const char *path) {
    char tmp[512], *p;
    snprintf(tmp, sizeof(tmp), "%s", path);
    for (p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = 0;
            mkdir(tmp, 0777);
            *p = '/';
        }
    }
    mkdir(tmp, 0777);
}

static int read_text(const char *path, char *buf, size_t size) {
    FILE *f = fopen(path, "r");
    size_t n;
    if (!f) return -1;
    n = fread(buf, 1, size - 1, f);
    fclose(f);
    buf[n] = 0;
    while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r' || buf[n - 1] == ' ')) buf[--n] = 0;
    return (int)n;
}

static void write_text(const char *path, const char *text) {
    FILE *f = fopen(path, "w");
    if (!f) return;
    fputs(text, f);
    fclose(f);
}

static int copy_file(const char *src, const char *dst) {
    char buf[16 * 1024];
    FILE *in = fopen(src, "rb"), *out;
    size_t n;
    if (!in) return -1;
    out = fopen(dst, "wb");
    if (!out) { fclose(in); return -2; }
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
        if (fwrite(buf, 1, n, out) != n) { fclose(in); fclose(out); return -3; }
    }
    fclose(in);
    return fclose(out) == 0 ? 0 : -4;
}

static void remove_tree(const char *path) {
    struct stat st;
    DIR *d;
    struct dirent *e;
    if (stat(path, &st) != 0) return;
    if (!S_ISDIR(st.st_mode)) { remove(path); return; }
    d = opendir(path);
    if (d) {
        while ((e = readdir(d)) != NULL) {
            char child[1024];
            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
            snprintf(child, sizeof(child), "%s/%s", path, e->d_name);
            remove_tree(child);
        }
        closedir(d);
    }
    rmdir(path);
}

/* ---- version skip ---- */
static int is_skipped(const char *tag) {
    char saved[128];
    if (read_text(UP_SKIP, saved, sizeof(saved)) <= 0) return 0;
    return strcmp(saved, tag) == 0;
}

/* ---- network ---- */
static int net_start(void) {
    static char net_mem[128 * 1024] __attribute__((aligned(16)));
    SceNetInitParam param;

    if (g_net) return 0;
    if (sceSysmoduleLoadModule(SCE_SYSMODULE_NET) < 0) return -1;
    memset(&param, 0, sizeof(param));
    param.memory = net_mem;
    param.size = (int)sizeof(net_mem);
    param.flags = 0;
    if (sceNetInit(&param) < 0) {
        sceSysmoduleUnloadModule(SCE_SYSMODULE_NET);
        return -2;
    }
    if (sceNetCtlInit() < 0) {
        sceNetTerm();
        sceSysmoduleUnloadModule(SCE_SYSMODULE_NET);
        return -3;
    }
    if (curl_global_init(CURL_GLOBAL_DEFAULT) != 0) {
        sceNetCtlTerm();
        sceNetTerm();
        sceSysmoduleUnloadModule(SCE_SYSMODULE_NET);
        return -4;
    }
    g_net = 1;
    g_update_debug = getenv("CWOC_UPDATE_DEBUG") != NULL;
    port_log("update: %s%s", curl_version(), g_update_debug ? " (debug)" : "");
    if (ca_load() != 0) port_log("update: cannot read app0:cacert.pem");
    else if (g_update_debug) port_log("update: CA bundle: %d bytes in memory", (int)g_ca_len);
    return 0;
}

static void net_stop(void) {
    if (!g_net) return;
    curl_global_cleanup();
    sceNetCtlTerm();
    sceNetTerm();
    sceSysmoduleUnloadModule(SCE_SYSMODULE_NET);
    g_net = 0;
}

static int net_connected(void) {
    int state = SCE_NETCTL_STATE_DISCONNECTED;
    if (net_start() < 0) return 0;
    if (sceNetCtlInetGetState(&state) < 0) return 0;
    return state == SCE_NETCTL_STATE_CONNECTED;
}

static CURL *curl_open(const char *url) {
    CURL *c = curl_easy_init();
    if (!c) return NULL;
    curl_easy_setopt(c, CURLOPT_URL, url);
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_MAXREDIRS, 8L);
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c, CURLOPT_USERAGENT, "crashwoc-vita/" CWOC_VERSION);
    curl_easy_setopt(c, CURLOPT_CAINFO, "app0:cacert.pem");
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 2L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 6L);
    curl_easy_setopt(c, CURLOPT_TCP_KEEPALIVE, 1L);
    if (g_update_debug) {
        curl_easy_setopt(c, CURLOPT_VERBOSE, 1L);
        curl_easy_setopt(c, CURLOPT_DEBUGFUNCTION, curl_debug_cb);
    }
    return c;
}

struct membuf { char *p; size_t len, cap; };

static size_t write_mem_cb(char *data, size_t size, size_t nmemb, void *userdata) {
    struct membuf *m = userdata;
    size_t n = size * nmemb;
    if (m->len + n + 1 > m->cap) return 0; /* over the cap: abort */
    memcpy(m->p + m->len, data, n);
    m->len += n;
    m->p[m->len] = 0;
    return n;
}

/* fetches a small file into memory; 0 on success, the HTTP status in *status */
static int fetch_mem(const char *url, char **out, size_t *outlen, long *status) {
    CURL *c;
    CURLcode rc;
    struct membuf m;
    long code = 0;

    *out = NULL;
    *outlen = 0;
    if (status) *status = 0;
    m.cap = FETCH_MAX;
    m.len = 0;
    m.p = malloc(m.cap);
    if (!m.p) return -1;
    m.p[0] = 0;

    c = curl_open(url);
    if (!c) { free(m.p); return -1; }
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, write_mem_cb);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &m);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 10L);
    curl_easy_setopt(c, CURLOPT_MAXFILESIZE_LARGE, (curl_off_t)FETCH_MAX);
    rc = curl_easy_perform(c);
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
    curl_easy_cleanup(c);
    if (status) *status = code;
    if (rc != CURLE_OK || code != 200) {
        port_log("update: fetch %s: curl %d (%s), HTTP %ld", url, (int)rc, curl_easy_strerror(rc), code);
        free(m.p);
        return -2;
    }
    *out = m.p;
    *outlen = m.len;
    return 0;
}

static void log_http(const char *what, const char *url, int rc, long status) {
    port_log("update: %s -> rc %d, HTTP %ld (%s)", what, rc, status, url);
}

/* ---- sha256 ---- */
static int sha256_file(const char *path, char out[65]) {
    FILE *f = fopen(path, "rb");
    SHA256_CTX ctx;
    unsigned char buf[64 * 1024], digest[32];
    size_t n;
    int i;
    if (!f) return -1;
    SHA256_Init(&ctx);
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) SHA256_Update(&ctx, buf, n);
    if (ferror(f)) { fclose(f); return -2; }
    fclose(f);
    SHA256_Final(digest, &ctx);
    for (i = 0; i < 32; i++) sprintf(out + i * 2, "%02x", digest[i]);
    out[64] = 0;
    return 0;
}

/* ---- param.sfo (little-endian, unlike head.bin) ---- */
static uint32_t sle32(const unsigned char *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static int sfo_title_id(const char *path, char *out, size_t size) {
    unsigned char *sfo;
    long len;
    FILE *f = fopen(path, "rb");
    uint32_t key_off, data_off, count, i;
    int found = 0;

    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    len = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (len < 0x14 || len > 1024 * 1024) { fclose(f); return -1; }
    sfo = malloc((size_t)len);
    if (!sfo) { fclose(f); return -1; }
    if (fread(sfo, 1, (size_t)len, f) != (size_t)len) { free(sfo); fclose(f); return -1; }
    fclose(f);
    if (memcmp(sfo, "\0PSF", 4) != 0) { free(sfo); return -2; }

    key_off = sle32(sfo + 8);
    data_off = sle32(sfo + 12);
    count = sle32(sfo + 16);
    for (i = 0; i < count && 0x14 + (size_t)(i + 1) * 16 <= (size_t)len; i++) {
        const unsigned char *e = sfo + 0x14 + i * 16;
        uint16_t ko = (uint16_t)(e[0] | e[1] << 8);
        uint32_t dl = sle32(e + 4);
        uint32_t doff = sle32(e + 12);
        const char *key;
        if (key_off + ko >= (size_t)len || data_off + doff >= (size_t)len) break;
        key = (const char *)sfo + key_off + ko;
        if (strcmp(key, "TITLE_ID") == 0) {
            size_t n = dl < size - 1 ? dl : size - 1;
            if (data_off + doff + n > (size_t)len) break;
            memcpy(out, sfo + data_off + doff, n);
            out[n] = 0;
            found = 1;
            break;
        }
    }
    free(sfo);
    return found ? 0 : -3;
}

/* ---- UI helpers ---- */
#define CONTINUE_KEY PORT_UI_KEYS(PORT_UI_KEY(SCE_CTRL_CIRCLE, "Continue"))
#define CANCEL_KEY PORT_UI_KEYS(PORT_UI_KEY(SCE_CTRL_CIRCLE, "Cancel"))

static void show_status(const char *heading, const char *body) {
    port_ui_begin();
    port_ui_heading(PORT_UI_NORMAL, heading);
    if (body) port_ui_body(body);
    port_ui_end();
}

/* ---- download ---- */
struct download {
    FILE *f;
    int cancel;
    uint64_t got, total;
    uint64_t last_draw;
    const char *tag;
};

static size_t write_file_cb(char *data, size_t size, size_t nmemb, void *userdata) {
    struct download *d = userdata;
    size_t n = size * nmemb;
    if (d->cancel) return 0;
    if (d->got + n > 64u * 1024 * 1024) return 0; /* never more than a VPK */
    if (fwrite(data, 1, n, d->f) != n) return 0;
    d->got += n;
    return n;
}

static int xfer_cb(void *userdata, curl_off_t dltotal, curl_off_t dlnow, curl_off_t ultotal, curl_off_t ulnow) {
    struct download *d = userdata;
    uint64_t now = sceKernelGetProcessTimeWide();
    char s[160];
    (void)ultotal;
    (void)ulnow;
    if (dltotal > 0) d->total = (uint64_t)dltotal;
    if (dlnow > 0) d->got = (uint64_t)dlnow;
    if (now - d->last_draw < 100 * 1000) {
        if (d->cancel) return 1;
        return 0;
    }
    d->last_draw = now;
    snprintf(s, sizeof(s), "%llu.%01llu MB of %llu.%01llu MB", (unsigned long long)(d->got / 1000000),
             (unsigned long long)(d->got / 100000 % 10), (unsigned long long)(d->total / 1000000),
             (unsigned long long)(d->total / 100000 % 10));
    port_ui_begin();
    port_ui_heading(PORT_UI_NORMAL, "Downloading the update");
    port_ui_body(d->tag);
    port_ui_progress(d->got, d->total ? d->total : 1, s, NULL);
    port_ui_footer(CANCEL_KEY);
    port_ui_end();
    if (port_ui_pressed() & SCE_CTRL_CIRCLE) d->cancel = 1;
    return d->cancel ? 1 : 0;
}

static int download_vpk(const char *tag) {
    char url[512], err[512];
    CURL *c;
    CURLcode rc;
    long code = 0;
    struct download d;
    int ret = -1;

    snprintf(url, sizeof(url), "https://github.com/" CWOC_REPO "/releases/download/%s/crashwoc.vpk", tag);
    remove(UP_PART);
    remove(UP_VPK);
    memset(&d, 0, sizeof(d));
    d.tag = tag;
    d.f = fopen(UP_PART, "wb");
    if (!d.f) return -1;

    c = curl_open(url);
    if (!c) { fclose(d.f); return -1; }
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, write_file_cb);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &d);
    curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, xfer_cb);
    curl_easy_setopt(c, CURLOPT_XFERINFODATA, &d);
    curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 256L);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 20L);
    curl_easy_setopt(c, CURLOPT_MAXFILESIZE_LARGE, (curl_off_t)(64 * 1024 * 1024));
    rc = curl_easy_perform(c);
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
    curl_easy_cleanup(c);
    if (fclose(d.f) != 0 && rc == CURLE_OK) rc = CURLE_WRITE_ERROR;

    if (d.cancel) {
        snprintf(err, sizeof(err), "The download was cancelled.");
        ret = -2;
    } else if (rc != CURLE_OK || code != 200) {
        snprintf(err, sizeof(err), "The download failed (HTTP %ld, curl %d).", code, (int)rc);
        ret = -3;
    } else if (rename(UP_PART, UP_VPK) != 0) {
        snprintf(err, sizeof(err), "The file could not be saved.");
        ret = -4;
    } else {
        ret = 0;
    }
    log_http("VPK", url, (int)rc, code);
    if (ret != 0) {
        remove(UP_PART);
        port_ui_message(PORT_UI_ERROR, "Update not installed", err,
                        PORT_UI_KEYS(PORT_UI_KEY(SCE_CTRL_CIRCLE, "Continue without updating")));
    }
    return ret;
}

/* ---- extraction ----
 * A VPK is a plain ZIP (central directory, stored or deflated entries). The
 * classic minizip in the SDK drags bzip2, lzma and ppmd into the eboot, and
 * the VPK only needs what zlib already gives. */
#define ZIP_EOCD 0x06054b50u
#define ZIP_CENTRAL 0x02014b50u
#define ZIP_LOCAL 0x04034b50u
#define ZIP_MAX_EOCD (65536 + 22)

static uint16_t zle16(const unsigned char *p) {
    return (uint16_t)(p[0] | p[1] << 8);
}

static uint32_t zle32(const unsigned char *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/* end of central directory: offsets of the directory and its entry count */
static int zip_eocd(FILE *f, long size, long *cd_offset, unsigned *count) {
    unsigned char buf[ZIP_MAX_EOCD];
    long n = size < (long)sizeof(buf) ? size : (long)sizeof(buf);
    long i;
    if (size < 22) return -1;
    if (fseek(f, size - n, SEEK_SET) != 0 || fread(buf, 1, (size_t)n, f) != (size_t)n) return -1;
    for (i = n - 22; i >= 0; i--) {
        if (zle32(buf + i) == ZIP_EOCD) {
            unsigned short c = zle16(buf + i + 10);
            long off = (long)zle32(buf + i + 16);
            if (c == 0xFFFF || off < 0) return -1; /* ZIP64: not a VPK */
            *count = c;
            *cd_offset = off;
            return 0;
        }
    }
    return -1;
}

static int zip_name_ok(const char *name) {
    return name[0] != '\0' && name[0] != '/' && strstr(name, "..") == NULL;
}

/* one entry from its local header, decompressed into `dest`; checks the CRC */
static int zip_entry(FILE *zip, long local_off, int method, uint32_t csize, uint32_t usize,
                     uint32_t crc, const char *dest) {
    unsigned char lh[30], in[32 * 1024], out[32 * 1024];
    uint32_t consumed = 0, produced = 0;
    uint32_t sum = crc32(0L, Z_NULL, 0);
    FILE *f;
    int rc = 0;

    if (fseek(zip, local_off, SEEK_SET) != 0 || fread(lh, 1, sizeof(lh), zip) != sizeof(lh)) return -1;
    if (zle32(lh) != ZIP_LOCAL) return -2;
    if (fseek(zip, local_off + 30 + zle16(lh + 26) + zle16(lh + 28), SEEK_SET) != 0) return -3;

    f = fopen(dest, "wb");
    if (!f) return -4;
    if (method == 0) {
        while (consumed < csize && rc == 0) {
            size_t n = csize - consumed < sizeof(in) ? (size_t)(csize - consumed) : sizeof(in);
            if (fread(in, 1, n, zip) != n) { rc = -5; break; }
            if (fwrite(in, 1, n, f) != n) { rc = -6; break; }
            sum = crc32(sum, in, (uInt)n);
            consumed += (uint32_t)n;
        }
    } else if (method == 8) {
        z_stream zs;
        memset(&zs, 0, sizeof(zs));
        if (inflateInit2(&zs, -MAX_WBITS) != Z_OK) { fclose(f); return -7; }
        while (rc == 0 && produced < usize) {
            int zr;
            if (zs.avail_in == 0) {
                size_t n = csize - consumed < sizeof(in) ? (size_t)(csize - consumed) : sizeof(in);
                if (n == 0) { rc = -8; break; }
                if (fread(in, 1, n, zip) != n) { rc = -5; break; }
                consumed += (uint32_t)n;
                zs.next_in = in;
                zs.avail_in = (uInt)n;
            }
            zs.next_out = out;
            zs.avail_out = sizeof(out);
            zr = inflate(&zs, Z_NO_FLUSH);
            if (zr != Z_OK && zr != Z_STREAM_END) { rc = -7; break; }
            {
                size_t have = sizeof(out) - zs.avail_out;
                if (fwrite(out, 1, have, f) != have) { rc = -6; break; }
                sum = crc32(sum, out, (uInt)have);
                produced += (uint32_t)have;
            }
        }
        inflateEnd(&zs);
    } else {
        rc = -9; /* only stored and deflated entries */
    }
    if (fclose(f) != 0 && rc == 0) rc = -6;
    if (rc == 0 && (produced != usize || sum != crc)) rc = -10;
    if (rc != 0) remove(dest);
    return rc;
}

static int extract_vpk(const char *vpk) {
    FILE *f = fopen(vpk, "rb");
    long size, cd_offset;
    unsigned count = 0, i, done = 0;
    int rc = 0;

    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (zip_eocd(f, size, &cd_offset, &count) != 0) { fclose(f); return -2; }

    remove_tree(PROMOTE_DIR);
    make_dirs(PROMOTE_DIR);
    if (fseek(f, cd_offset, SEEK_SET) != 0) { fclose(f); return -3; }

    for (i = 0; i < count; i++) {
        unsigned char h[46];
        char name[512], path[1024];
        uint16_t nlen, elen, clen;
        uint32_t csize, usize, crc;
        int method, is_dir;
        long local_off, next;

        if (fread(h, 1, sizeof(h), f) != sizeof(h) || zle32(h) != ZIP_CENTRAL) { rc = -3; break; }
        method = zle16(h + 10);
        crc = zle32(h + 16);
        csize = zle32(h + 20);
        usize = zle32(h + 24);
        nlen = zle16(h + 28);
        elen = zle16(h + 30);
        clen = zle16(h + 32);
        local_off = (long)zle32(h + 42);
        if (nlen == 0 || nlen >= sizeof(name)) { rc = -3; break; }
        if (fread(name, 1, nlen, f) != nlen) { rc = -3; break; }
        name[nlen] = 0;
        next = ftell(f) + elen + clen;
        if (!zip_name_ok(name)) { rc = -4; break; }
        is_dir = name[nlen - 1] == '/' || (zle32(h + 38) & 0x10) != 0;

        snprintf(path, sizeof(path), "%s/%s", PROMOTE_DIR, name);
        if (is_dir) {
            path[strlen(path) - 1] = 0;
            make_dirs(path);
        } else {
            char *slash = strrchr(path, '/');
            if (slash) { *slash = 0; make_dirs(path); *slash = '/'; }
            rc = zip_entry(f, local_off, method, csize, usize, crc, path);
            if (rc != 0) {
                port_log("update: '%s': zip entry error %d", name, rc);
                break;
            }
        }
        if (fseek(f, next, SEEK_SET) != 0) { rc = -3; break; }
        done++;
        if (done % 16 == 0) {
            port_ui_begin();
            port_ui_heading(PORT_UI_NORMAL, "Preparing the update...");
            port_ui_progress(done, count ? count : 1, NULL, NULL);
            port_ui_footer(CANCEL_KEY);
            port_ui_end();
            if (port_ui_pressed() & SCE_CTRL_CIRCLE) { rc = -9; break; }
        }
    }
    fclose(f);
    if (rc != 0) remove_tree(PROMOTE_DIR);
    port_log("update: extracted %u of %u entries from %s: %d", done, count, vpk, rc);
    return rc;
}

/* ---- helper bubble ---- */
static int install_updater(void) {
    char err[256];
    int rc;

    remove_tree(UPDATER_STAGE);
    make_dirs(UPDATER_STAGE "/sce_sys/package");
    if (copy_file("app0:updater/eboot.bin", UPDATER_STAGE "/eboot.bin") != 0) return -1;
    if (copy_file("app0:updater/param.sfo", UPDATER_STAGE "/sce_sys/param.sfo") != 0) return -2;
    rc = port_head_make("ux0:app/" CWOC_TITLEID "/sce_sys/package/head.bin",
                        UPDATER_STAGE "/sce_sys/package/head.bin", UPDATER_TITLEID, err, sizeof(err));
    if (rc != 0) {
        port_log("update: updater head.bin: %s", err);
        return -3;
    }
    /* written before the promote: if this process dies half way, the next
     * start still knows that the helper bubble may exist */
    write_text(UP_CLEANUP, UPDATER_TITLEID);
    rc = port_promote_dir(UPDATER_STAGE);
    port_promote_end(0); /* the process exits right after the handoff */
    port_log("update: updater bubble install: %d", rc);
    if (rc != 0) return -4;
    remove_tree(UPDATER_STAGE);
    return 0;
}

static int launch_updater(const char *tag) {
    char uri[64];
    int rc;
    write_text(UP_PENDING, tag);
    remove(UP_RESULT);
    snprintf(uri, sizeof(uri), "psgm:play?titleid=%s", UPDATER_TITLEID);
    port_log("update: launching %s", uri);
    port_ui_close();
    net_stop();
    sceIoSync("ux0:", 0);
    rc = sceAppMgrLaunchAppByUri(0xFFFFF, uri);
    port_log("update: launch returned %d", rc);
    if (rc < 0) return rc;
    sceKernelExitProcess(0);
    return 0;
}

/* ---- finishing a previous update ---- */
static void finish_previous_update(void) {
    char tag[128], result[64];
    int ok = 0, had_pending, had_cleanup;

    had_pending = read_text(UP_PENDING, tag, sizeof(tag)) > 0;
    had_cleanup = read_text(UP_CLEANUP, result, sizeof(result)) > 0;
    if (!had_pending && !had_cleanup) return;

    if (had_pending) {
        ok = read_text(UP_RESULT, result, sizeof(result)) > 0 && strncmp(result, "ok", 2) == 0;
        port_log("update: previous update '%s': %s", tag, ok ? "installed" : "not installed");
    }

    if (had_cleanup && port_promote_begin() == 0) {
        if (port_promote_exists(UPDATER_TITLEID) > 0) {
            int rc = port_promote_delete(UPDATER_TITLEID);
            port_log("update: helper bubble removed: %d", rc);
            if (rc == 0) remove(UP_CLEANUP);
        } else {
            remove(UP_CLEANUP); /* already gone */
        }
        port_promote_end(1);
    }

    if (had_pending) {
        if (ok) {
            remove(UP_VPK);
            remove_tree(PROMOTE_DIR);
        } else {
            port_log("update: keeping %s for a manual install with VitaShell", UP_VPK);
        }
        remove(UP_RESULT);
        remove(UP_PENDING);
    }
}

/* ---- the offer ---- */
static void update_offer(const char *tag, const char *local) {
    char body[512];
    unsigned b;
    long status = 0;
    char *sums = NULL;
    size_t sums_len = 0;
    char expected[65], got[65];
    char err[256];

    snprintf(body, sizeof(body),
             "Installed version: %s\n"
             "New version: %s\n\n"
             "The game will close, install the update and start again.\n"
             "Your saves and game files are kept.",
             local, tag);
    b = port_ui_message(PORT_UI_OK, "A new version is available", body,
                        PORT_UI_KEYS(PORT_UI_KEY(SCE_CTRL_CROSS, "Update now"),
                                     PORT_UI_KEY(SCE_CTRL_CIRCLE, "Not now"),
                                     PORT_UI_KEY(SCE_CTRL_SELECT, "Skip this version")));
    if (b & SCE_CTRL_CIRCLE) {
        port_log("update: the player said not now");
        return;
    }
    if (b & SCE_CTRL_SELECT) {
        write_text(UP_SKIP, tag);
        port_log("update: the player skipped %s", tag);
        return;
    }

    {
        uint64_t max = 0, free_space = 0;
        if (sceAppMgrGetDevInfo("ux0:", &max, &free_space) >= 0 && free_space < UP_NEED) {
            port_log("update: %llu bytes free, %u needed", (unsigned long long)free_space, (unsigned)UP_NEED);
            port_ui_message(PORT_UI_ERROR, "Not enough free space",
                            "ux0: needs more free space for the update.\n"
                            "Free some space, then start the game again to retry.",
                            CONTINUE_KEY);
            return;
        }
    }

    if (download_vpk(tag) != 0) return;

    /* checksum: the release publishes SHA256SUMS.txt next to the VPK */
    {
        char url[512];
        snprintf(url, sizeof(url), "https://github.com/" CWOC_REPO "/releases/download/%s/SHA256SUMS.txt", tag);
        if (fetch_mem(url, &sums, &sums_len, &status) != 0) {
            log_http("SHA256SUMS", url, -1, status);
            port_ui_message(PORT_UI_ERROR, "Update not installed",
                            "The update could not be checked: the release has no checksum file.",
                            CONTINUE_KEY);
            remove(UP_VPK);
            return;
        }
    }
    if (!port_sha256sums_lookup(sums, sums_len, "crashwoc.vpk", expected)) {
        free(sums);
        port_ui_message(PORT_UI_ERROR, "Update not installed",
                        "The update could not be checked: the checksum file does not list crashwoc.vpk.",
                        CONTINUE_KEY);
        remove(UP_VPK);
        return;
    }
    free(sums);
    if (sha256_file(UP_VPK, got) != 0 || strcasecmp(got, expected) != 0) {
        port_log("update: checksum mismatch: expected %s, got %s", expected, got);
        port_ui_message(PORT_UI_ERROR, "The download is damaged",
                        "The file does not match its checksum. Nothing was installed.\nTry again later.",
                        CONTINUE_KEY);
        remove(UP_VPK);
        return;
    }
    port_log("update: checksum ok (%s)", got);

    show_status("Preparing the update...", NULL);
    if (extract_vpk(UP_VPK) != 0) {
        port_ui_message(PORT_UI_ERROR, "The update could not be unpacked",
                        "The package is kept at " UP_VPK ", install it with VitaShell.",
                        CONTINUE_KEY);
        return;
    }

    /* the extracted package must be this game */
    {
        char id[16] = "";
        if (sfo_title_id(PROMOTE_DIR "/sce_sys/param.sfo", id, sizeof(id)) != 0 || strcmp(id, CWOC_TITLEID) != 0) {
            port_log("update: wrong title in the update: '%s'", id);
            port_ui_message(PORT_UI_ERROR, "Not the update for this game",
                            "The package is for another title. Nothing was installed.", CONTINUE_KEY);
            remove_tree(PROMOTE_DIR);
            remove(UP_VPK);
            return;
        }
    }

    /* a bubble needs a package header; build one from ours */
    {
        int rc;
        make_dirs(PROMOTE_DIR "/sce_sys/package");
        rc = port_head_make("ux0:app/" CWOC_TITLEID "/sce_sys/package/head.bin",
                            PROMOTE_DIR "/sce_sys/package/head.bin", CWOC_TITLEID, err, sizeof(err));
        if (rc != 0) {
            port_log("update: head.bin for the game: %s", err);
            port_ui_message(PORT_UI_ERROR, "The update could not be prepared",
                            "The package header could not be made.\nThe package is kept at " UP_VPK ".",
                            CONTINUE_KEY);
            remove_tree(PROMOTE_DIR);
            return;
        }
    }

    show_status("Preparing the updater...", "Please do not power off the console.");
    if (install_updater() != 0) {
        port_ui_message(PORT_UI_ERROR, "The updater could not be installed",
                        "You can still install the update with VitaShell:\n" UP_VPK,
                        CONTINUE_KEY);
        return;
    }

    /* the updater does the promote while this game is not running */
    if (launch_updater(tag) < 0) {
        if (port_ui_open() == 0) {
            port_ui_message(PORT_UI_ERROR, "The updater could not be started",
                            "Install the update with VitaShell:\n" UP_VPK, CONTINUE_KEY);
        }
    }
}

void port_update_start(void) {
    const char *env = getenv("CWOC_UPDATE");
    char *feed = NULL;
    size_t feed_len = 0;
    long status = 0;
    char tag[128];
    int local[3], remote[3];
    char url[512];

    make_dirs(UP_DIR);
    finish_previous_update(); /* also when the check is disabled */

    if (env && (!strcmp(env, "0") || !strcasecmp(env, "off") || !strcasecmp(env, "no"))) {
        port_log("update: disabled by CWOC_UPDATE");
        return;
    }

    if (!port_version_parse(CWOC_VERSION, local)) {
        port_log("update: this build has no usable version ('%s')", CWOC_VERSION);
        return;
    }
    if (!net_connected()) {
        port_log("update: no internet connection, skipped");
        net_stop();
        return;
    }

    if (g_update_debug) {
        port_log("update: starting release check");
    }

    snprintf(url, sizeof(url), "https://github.com/" CWOC_REPO "/releases.atom");
    {
        int frc = fetch_mem(url, &feed, &feed_len, &status);
        if (frc != 0) {
            log_http("release feed", url, frc, status);
            net_stop();
            return;
        }
    }
    if (!port_feed_latest_tag(feed, feed_len, tag, sizeof(tag))) {
        port_log("update: no release tag found in the feed");
        free(feed);
        net_stop();
        return;
    }
    free(feed);
    if (!port_version_parse(tag, remote)) {
        port_log("update: cannot parse the newest tag '%s'", tag);
        net_stop();
        return;
    }
    port_log("update: local %s, newest %s", CWOC_VERSION, tag);
    if (port_version_compare(remote, local) <= 0) {
        net_stop();
        return;
    }
    if (is_skipped(tag)) {
        port_log("update: %s was skipped by the player", tag);
        net_stop();
        return;
    }
    if (port_ui_open() != 0) {
        port_log("update: no screen for the update prompt");
        net_stop();
        return;
    }
    update_offer(tag, CWOC_VERSION);
    port_ui_close();
    net_stop();
}

#else
void port_update_start(void) {}
#endif /* PORT_VITA */
