/* Pure helpers of the updater. See port_update_logic.h. */
#include "port_update_logic.h"

#include <ctype.h>
#include <string.h>

static int is_boundary(char c) {
    return c == 0 || c == '"' || c == '<' || c == '>' || c == '&' || c == '\'' || c == ' ' || c == '\t' ||
           c == '\r' || c == '\n' || c == '/';
}

int port_version_parse(const char *text, int out[3]) {
    const char *p = text;
    int part;
    if (!text || !out) return 0;
    while (*p && !isdigit((unsigned char)*p)) p++;
    if (!*p) return 0;
    out[0] = out[1] = out[2] = 0;
    for (part = 0; part < 3; part++) {
        int value = 0, digits = 0;
        while (isdigit((unsigned char)*p)) {
            if (value < 100000) value = value * 10 + (*p - '0');
            p++;
            digits++;
        }
        if (!digits) return 0;
        out[part] = value;
        if (*p != '.' || !isdigit((unsigned char)p[1])) break;
        p++;
    }
    /* a single number ("2026") is a year or an issue id, not a version */
    return part > 0;
}

int port_version_compare(const int a[3], const int b[3]) {
    int i;
    for (i = 0; i < 3; i++) {
        if (a[i] != b[i]) return a[i] < b[i] ? -1 : 1;
    }
    return 0;
}

/* Copies the token after `p` (the pointer is moved past it); 0 if empty or
 * too long. */
static int take_token(const char **pp, char *out, size_t size) {
    const char *p = *pp;
    size_t n = 0;
    while (*p && !is_boundary(*p)) {
        if (n + 1 >= size) return 0;
        out[n++] = *p++;
    }
    out[n] = 0;
    *pp = p;
    return n > 0;
}

int port_feed_latest_tag(const char *feed, size_t len, char *tag, size_t tag_size) {
    static const char atom_marker[] = "/releases/tag/";
    static const char json_marker[] = "\"tag_name\":\"";
    const char *const end = feed + len;
    const char *p = feed;
    int best[3] = {0, 0, 0};
    int found = 0;

    if (!feed || !tag || tag_size < 2) return 0;
    tag[0] = 0;
    while (p < end) {
        const char *m = NULL, *q;
        size_t mlen = 0;
        char candidate[128];
        int version[3];

        /* the closer of the two next markers */
        for (q = p; q + sizeof(atom_marker) - 1 <= end; q++) {
            if (memcmp(q, atom_marker, sizeof(atom_marker) - 1) == 0) { m = q; mlen = sizeof(atom_marker) - 1; break; }
        }
        if (!m) {
            for (q = p; q + sizeof(json_marker) - 1 <= end; q++) {
                if (memcmp(q, json_marker, sizeof(json_marker) - 1) == 0) { m = q; mlen = sizeof(json_marker) - 1; break; }
            }
        }
        if (!m) break;
        q = m + mlen;
        if (!take_token(&q, candidate, sizeof(candidate))) { p = q; continue; }
        p = q;
        if (!port_version_parse(candidate, version)) continue;
        if (!found || port_version_compare(version, best) > 0) {
            memcpy(best, version, sizeof(best));
            strncpy(tag, candidate, tag_size - 1);
            tag[tag_size - 1] = 0;
            found = 1;
        }
    }
    return found;
}

int port_sha256sums_lookup(const char *text, size_t len, const char *name, char out[65]) {
    const char *p = text, *end = text + len;
    size_t name_len = name ? strlen(name) : 0;
    if (!text || !name || !out || name_len == 0) return 0;
    while (p < end) {
        const char *eol = memchr(p, '\n', (size_t)(end - p));
        const char *line_end = eol ? eol : end;
        const char *f_end = line_end;
        const char *q = p;
        int hex = 0;
        size_t i;

        while (f_end > p && (f_end[-1] == '\r' || f_end[-1] == ' ' || f_end[-1] == '\t')) f_end--;
        for (i = 0; i < 64 && q + i < line_end; i++) {
            char c = q[i];
            if (!isxdigit((unsigned char)c)) break;
            out[i] = (char)tolower((unsigned char)c);
        }
        hex = (i == 64);
        if (hex) {
            const char *f = q + 64;
            while (f < f_end && (*f == ' ' || *f == '\t')) f++;
            if (f < f_end && *f == '*') f++;
            if ((size_t)(f_end - f) == name_len && memcmp(f, name, name_len) == 0) {
                out[64] = 0;
                return 1;
            }
        }
        if (!eol) break;
        p = eol + 1;
    }
    return 0;
}
