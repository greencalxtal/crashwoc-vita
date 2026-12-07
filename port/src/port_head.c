/* Fake package header (head.bin). The HMAC layout and the recomputation are
 * the ones from PSVitaAlive's FakePackageBuilder (MIT), which in turn follows
 * VitaDB's makeHeadBin. */
#include "port_head.h"

#ifdef PORT_VITA

#include <openssl/sha.h>
#include <psp2/io/fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HEAD_MAX (256 * 1024)

static uint32_t be32(const uint8_t *p) {
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

static void fpkg_hmac(const uint8_t *data, size_t len, uint8_t out[16]) {
    SHA_CTX ctx;
    uint8_t sha1[20], buf[64];

    SHA1_Init(&ctx);
    SHA1_Update(&ctx, data, len);
    SHA1_Final(sha1, &ctx);

    memset(buf, 0, sizeof(buf));
    memcpy(&buf[0], &sha1[4], 8);
    memcpy(&buf[8], &sha1[4], 8);
    memcpy(&buf[16], &sha1[12], 4);
    buf[20] = sha1[16];
    buf[21] = sha1[1];
    buf[22] = sha1[2];
    buf[23] = sha1[3];
    memcpy(&buf[24], &buf[16], 8);

    SHA1_Init(&ctx);
    SHA1_Update(&ctx, buf, sizeof(buf));
    SHA1_Final(sha1, &ctx);
    memcpy(out, sha1, 16);
}

static int read_file(const char *path, uint8_t **data, size_t *size) {
    SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
    SceOff len;
    uint8_t *buf;
    size_t done = 0;
    if (fd < 0) return -1;
    len = sceIoLseek(fd, 0, SCE_SEEK_END);
    if (len <= 0 || len > HEAD_MAX) { sceIoClose(fd); return -2; }
    sceIoLseek(fd, 0, SCE_SEEK_SET);
    buf = malloc((size_t)len);
    if (!buf) { sceIoClose(fd); return -3; }
    while (done < (size_t)len) {
        int n = sceIoRead(fd, buf + done, (SceSize)((size_t)len - done));
        if (n <= 0) { free(buf); sceIoClose(fd); return -4; }
        done += (size_t)n;
    }
    sceIoClose(fd);
    *data = buf;
    *size = done;
    return 0;
}

static int write_file(const char *path, const uint8_t *data, size_t size) {
    SceUID fd = sceIoOpen(path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    size_t done = 0;
    if (fd < 0) return -1;
    while (done < size) {
        int n = sceIoWrite(fd, data + done, (SceSize)(size - done));
        if (n <= 0) { sceIoClose(fd); return -2; }
        done += (size_t)n;
    }
    sceIoClose(fd);
    return 0;
}

int port_head_make(const char *src, const char *dst, const char *titleid, char *err, size_t errsize) {
    uint8_t *head = NULL, hmac[16];
    size_t size = 0, i;
    char content_id[48];
    uint32_t header_len, info_off, info_len, info_hmac_off, whole_len;
    int rc;

    if (err && errsize) err[0] = 0;
    if (!src || !dst || !titleid || strlen(titleid) != 9) {
        if (err && errsize) snprintf(err, errsize, "bad title id");
        return -1;
    }
    rc = read_file(src, &head, &size);
    if (rc < 0) {
        if (err && errsize) snprintf(err, errsize, "cannot read %s (%d)", src, rc);
        return rc;
    }
    if (size < 0x100) {
        free(head);
        if (err && errsize) snprintf(err, errsize, "head.bin too small");
        return -2;
    }

    snprintf(content_id, sizeof(content_id), "EP9000-%s_00-0000000000000000", titleid);
    memset(&head[0x30], 0, 48);
    for (i = 0; content_id[i] && i < 47; i++) head[0x30 + i] = (uint8_t)content_id[i];

    header_len = be32(&head[0xD0]);
    if (header_len < 0xD0 || (size_t)header_len + 16 > size) {
        free(head);
        if (err && errsize) snprintf(err, errsize, "bad head.bin header length");
        return -3;
    }
    fpkg_hmac(head, header_len, hmac);
    memcpy(&head[header_len], hmac, 16);

    info_off = be32(&head[0x8]);
    info_len = be32(&head[0x10]);
    info_hmac_off = be32(&head[0xD4]);
    if ((size_t)info_off + info_len > size || info_len < 64 || (size_t)info_hmac_off + 16 > size ||
        (size_t)info_off + (info_len - 64) > size) {
        free(head);
        if (err && errsize) snprintf(err, errsize, "bad head.bin info block");
        return -4;
    }
    fpkg_hmac(&head[info_off], info_len - 64, hmac);
    memcpy(&head[info_hmac_off], hmac, 16);

    whole_len = be32(&head[0xE8]);
    if ((size_t)whole_len + 16 > size) {
        free(head);
        if (err && errsize) snprintf(err, errsize, "bad head.bin length");
        return -5;
    }
    fpkg_hmac(head, whole_len, hmac);
    memcpy(&head[whole_len], hmac, 16);

    rc = write_file(dst, head, size);
    free(head);
    if (rc < 0) {
        if (err && errsize) snprintf(err, errsize, "cannot write %s (%d)", dst, rc);
        return rc;
    }
    return 0;
}

#else
int port_head_make(const char *s, const char *d, const char *t, char *e, size_t n) {
    (void)s; (void)d; (void)t; (void)e; (void)n;
    return -1;
}
#endif /* PORT_VITA */
