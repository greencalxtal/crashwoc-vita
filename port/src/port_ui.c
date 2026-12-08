/* Native screen drawn straight on the display, before vitaGL. See port_ui.h. */
#include "port_ui.h"

#ifdef PORT_VITA

#include <psp2/apputil.h>
#include <psp2/ctrl.h>
#include <psp2/display.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/pgf.h>
#include <psp2/sysmodule.h>
#include <stdlib.h>
#include <string.h>

#define GLYPHS 256
#define W PORT_UI_W
#define H PORT_UI_HEIGHT

/* layout, in pixels from the top; baselines for text */
#define Y_TITLE 40
#define Y_TOP_RULE 60
#define Y_HEAD 150
#define Y_BODY 206
#define Y_LABEL 286
#define Y_BAR 300
#define BAR_H 12
#define Y_NOTE 372
#define Y_FOOT_RULE 452
#define Y_KEYS 474 /* top of the prompt glyphs */
#define KEY_SIZE 28
#define KEY_GAP 56

struct glyph { uint8_t *px; short w, h, left, top, adv; uint8_t known; };
struct font {
    SceFontLibHandle lib; /* one library per size: its resolution sets the pixels */
    SceFontHandle h;
    int line;            /* line height in pixels */
    int num, den;        /* glyphs are scaled by num/den after the library renders them */
    struct glyph g[GLYPHS];
};

/* The library's resolution (dpi) sets the size of the glyphs; the style's point
 * size does not, and the library stops at 128 dpi (the body text, about 21 px).
 * The heading is that size scaled by 3/2, see scale_glyph. */
static const struct { int dpi, line, num, den; } g_size[PORT_UI_FONTS] = {
    {98, 26, 1, 1},  /* PORT_UI_SMALL: the title bar, about 16 px */
    {128, 34, 1, 1}, /* PORT_UI_BODY */
    {128, 48, 3, 2}, /* PORT_UI_HEAD, about 32 px */
};

static SceUID g_blk[2] = {-1, -1};
static uint32_t *g_fb[2], *g_px;
static int g_back, g_open;
static struct font g_font[PORT_UI_FONTS];
static unsigned g_prev;
static int g_pgf;

static void *pgf_alloc(void *u, unsigned int n) { (void)u; return malloc(n); }
static void pgf_free(void *u, void *p) { (void)u; free(p); }

void port_ui_close(void) {
    int i, k;
    if (!g_open && g_blk[0] < 0 && g_blk[1] < 0 && !g_pgf) return;
    for (k = 0; k < PORT_UI_FONTS; k++) {
        for (i = 0; i < GLYPHS; i++) free(g_font[k].g[i].px);
        if (g_font[k].h) sceFontClose(g_font[k].h);
        if (g_font[k].lib) sceFontDoneLib(g_font[k].lib);
    }
    memset(g_font, 0, sizeof(g_font));
    if (g_pgf) sceSysmoduleUnloadModule(SCE_SYSMODULE_PGF);
    g_pgf = 0;
    if (g_open) {
        sceDisplaySetFrameBuf(NULL, SCE_DISPLAY_SETBUF_NEXTFRAME);
        sceDisplayWaitVblankStart();
        sceDisplayWaitVblankStart();
    }
    for (i = 0; i < 2; i++)
        if (g_blk[i] >= 0) sceKernelFreeMemBlock(g_blk[i]);
    g_blk[0] = g_blk[1] = -1;
    g_fb[0] = g_fb[1] = NULL;
    g_px = NULL;
    g_back = 0;
    g_open = 0;
}

int port_ui_open(void) {
    SceFontNewLibParams np;
    SceFontStyle style;
    unsigned int err = 0;
    int i, k, idx;
    SceFontLibHandle lib;
    SceAppUtilInitParam ip;
    SceAppUtilBootParam bp;

    port_ui_close(); /* a previous screen (extract) leaves the display free */
    memset(&ip, 0, sizeof(ip));
    memset(&bp, 0, sizeof(bp));
    sceAppUtilInit(&ip, &bp);
    for (i = 0; i < 2; i++) {
        void *base = NULL;
        g_blk[i] = sceKernelAllocMemBlock("port ui", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW,
                                          (W * H * 4 + 0x3FFFF) & ~0x3FFFFu, NULL);
        if (g_blk[i] < 0 || sceKernelGetMemBlockBase(g_blk[i], &base) < 0) {
            port_ui_close();
            return -1;
        }
        g_fb[i] = base;
    }
    if (sceSysmoduleLoadModule(SCE_SYSMODULE_PGF) < 0) {
        port_ui_close();
        return -2;
    }
    g_pgf = 1;
    for (k = 0; k < PORT_UI_FONTS; k++) {
        memset(&np, 0, sizeof(np));
        np.numFonts = 1;
        np.allocFunc = pgf_alloc;
        np.freeFunc = pgf_free;
        lib = sceFontNewLib(&np, &err);
        if (!lib || err) {
            port_ui_close();
            return -2;
        }
        g_font[k].lib = lib;
        sceFontSetResolution(lib, (float)g_size[k].dpi, (float)g_size[k].dpi);
        memset(&style, 0, sizeof(style));
        style.fontH = style.fontV = 10;
        style.fontLanguage = SCE_FONT_LANGUAGE_LATIN;
        idx = sceFontFindOptimumFont(lib, &style, &err);
        if (idx < 0 || err) {
            port_ui_close();
            return -3;
        }
        g_font[k].h = sceFontOpen(lib, idx, 0, &err);
        g_font[k].line = g_size[k].line;
        g_font[k].num = g_size[k].num;
        g_font[k].den = g_size[k].den;
        if (!g_font[k].h || err) {
            port_ui_close();
            return -4;
        }
    }
    g_open = 1;
    g_prev = ~0u; /* a button held since before this screen does not count */
    return 0;
}

/* replaces the glyph's bitmap by one num/den times as big (bilinear) */
static void scale_glyph(struct glyph *g, int num, int den) {
    int nw = (g->w * num + den - 1) / den, nh = (g->h * num + den - 1) / den;
    uint8_t *np = calloc((size_t)nw, (size_t)nh);
    int x, y;
    if (!np) return;
    for (y = 0; y < nh; y++)
        for (x = 0; x < nw; x++) {
            /* the source position in 1/256 pixels, centred on the new pixel */
            int sx = ((2 * x + 1) * g->w * 256) / (2 * nw) - 128, sy = ((2 * y + 1) * g->h * 256) / (2 * nh) - 128;
            int x0, y0, x1, y1, fx, fy, v;
            if (sx < 0) sx = 0;
            if (sy < 0) sy = 0;
            if (sx > (g->w - 1) * 256) sx = (g->w - 1) * 256;
            if (sy > (g->h - 1) * 256) sy = (g->h - 1) * 256;
            x0 = sx >> 8; y0 = sy >> 8;
            x1 = x0 + 1 < g->w ? x0 + 1 : x0;
            y1 = y0 + 1 < g->h ? y0 + 1 : y0;
            fx = sx & 255; fy = sy & 255;
            v = (g->px[y0 * g->w + x0] * (256 - fx) * (256 - fy) + g->px[y0 * g->w + x1] * fx * (256 - fy) +
                 g->px[y1 * g->w + x0] * (256 - fx) * fy + g->px[y1 * g->w + x1] * fx * fy) >> 16;
            np[y * nw + x] = (uint8_t)v;
        }
    free(g->px);
    g->px = np;
    g->left = (short)(g->left * num / den);
    g->top = (short)((g->top * num + den - 1) / den);
    g->adv = (short)(g->adv * num / den);
    g->w = (short)nw;
    g->h = (short)nh;
}

static struct glyph *glyph_get(struct font *f, unsigned c) {
    struct glyph *g;
    SceFontCharInfo ci;
    SceFontGlyphImage gi;
    if (c >= GLYPHS) c = '?';
    g = &f->g[c];
    if (g->known) return g;
    g->known = 1;
    if (!f->h || sceFontGetCharInfo(f->h, c, &ci) < 0) return g;
    g->adv = (short)((ci.sfp26AdvanceH + 32) >> 6);
    if (!ci.bitmapWidth || !ci.bitmapHeight || ci.bitmapWidth > 128 || ci.bitmapHeight > 128) return g;
    g->px = calloc(ci.bitmapWidth, ci.bitmapHeight);
    if (!g->px) return g;
    memset(&gi, 0, sizeof(gi));
    gi.pixelFormat = SCE_FONT_PIXELFORMAT_8;
    gi.bufWidth = gi.bytesPerLine = (unsigned short)ci.bitmapWidth;
    gi.bufHeight = (unsigned short)ci.bitmapHeight;
    gi.bufferPtr = (unsigned int)g->px;
    if (sceFontGetCharGlyphImage(f->h, c, &gi) < 0) return g;
    g->w = (short)ci.bitmapWidth;
    g->h = (short)ci.bitmapHeight;
    g->left = (short)ci.bitmapLeft;
    g->top = (short)ci.bitmapTop;
    if (f->num != f->den) scale_glyph(g, f->num, f->den);
    return g;
}

/* UTF-8 to a code point (Latin-1 range is all the screens use) */
static unsigned next_cp(const char **sp) {
    const unsigned char *s = (const unsigned char *)*sp;
    unsigned c = s[0];
    if (!c) return 0;
    (*sp)++;
    if (c >= 0xC0 && (s[1] & 0xC0) == 0x80) {
        c = (c & 0x1F) << 6 | (s[1] & 0x3F);
        (*sp)++;
    }
    return c;
}

/* blends col over the pixel, a = 0..255 */
static void blend(int x, int y, uint32_t col, int a) {
    uint32_t *p, out = 0xFF000000u;
    int k;
    if (a <= 0 || x < 0 || y < 0 || x >= W || y >= H) return;
    p = &g_px[y * W + x];
    for (k = 0; k < 24; k += 8) {
        int f = (int)(col >> k & 255), b = (int)(*p >> k & 255);
        out |= (uint32_t)(b + (f - b) * a / 255) << k;
    }
    *p = out;
}

static void rect(int x, int y, int w, int h, uint32_t c) {
    int i, j;
    if (!g_px || w <= 0 || h <= 0) return;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > W) w = W - x;
    if (y + h > H) h = H - y;
    if (w <= 0 || h <= 0) return;
    for (j = y; j < y + h; j++)
        for (i = x; i < x + w; i++) g_px[j * W + i] = c;
}

static int line_of(int font) { return g_font[font].line; }

/* the pen advance of a text, without drawing it */
static int measure(int font, const char *s) {
    int w = 0;
    if (!s) return 0;
    while (*s) {
        unsigned c = next_cp(&s);
        if (c == '\n') break;
        w += glyph_get(&g_font[font], c)->adv;
    }
    return w;
}

/* draws one text on one line, the pen starts at x, the baseline at y;
 * returns the pen after the text */
static int draw_run(int font, int x, int y, uint32_t col, const char *s, const char *end) {
    int pen = x;
    while (s < end) {
        struct glyph *g;
        unsigned c = next_cp(&s);
        int i, j;
        if (c == '\n') break;
        g = glyph_get(&g_font[font], c);
        for (j = 0; j < g->h; j++)
            for (i = 0; i < g->w; i++)
                blend(pen + g->left + i, y - g->top + j, col, g->px[j * g->w + i]);
        pen += g->adv;
    }
    return pen;
}

/* wrapped text in a column of `width` from (x, y); '\n' ends a paragraph.
 * Returns the baseline of the last line. */
static int paragraph(int font, int x, int y, int width, uint32_t col, const char *s) {
    int lh = line_of(font), space = glyph_get(&g_font[font], ' ')->adv;
    int pen = x;
    while (*s) {
        const char *e;
        int ww = 0;
        if (*s == '\n') { s++; pen = x; y += lh; continue; }
        if (*s == ' ') { s++; if (pen > x) pen += space; continue; }
        /* the next word and its width */
        e = s;
        for (;;) {
            const char *t = e;
            unsigned c;
            if (!*t || *t == ' ' || *t == '\n') break;
            c = next_cp(&t);
            ww += glyph_get(&g_font[font], c)->adv;
            e = t;
        }
        if (pen > x && pen + ww > x + width) { pen = x; y += lh; }
        pen = draw_run(font, pen, y, col, s, e);
        s = e;
    }
    return y;
}

/* a stroke from (x0, y0) to (x1, y1) with half-thickness t, in the box at
 * (ox, oy); drawn with the plain colour */
static void stroke(int ox, int oy, int x0, int y0, int x1, int y1, float t, uint32_t col) {
    int i, j;
    float vx = (float)(x1 - x0), vy = (float)(y1 - y0), len2 = vx * vx + vy * vy;
    for (j = 0; j < KEY_SIZE; j++)
        for (i = 0; i < KEY_SIZE; i++) {
            float wx = (float)(i - x0), wy = (float)(j - y0), k = (wx * vx + wy * vy) / len2, dx, dy;
            if (k < 0) k = 0;
            if (k > 1) k = 1;
            dx = wx - k * vx;
            dy = wy - k * vy;
            if (dx * dx + dy * dy <= t * t) blend(ox + i, oy + j, col, 255);
        }
}

/* the Vita's own prompt shapes; `top` is the top-left of the KEY_SIZE box */
static void prompt(int x, int y, unsigned button) {
    const int a = 6, b = 22, m = 14; /* square corners, triangle and centre */
    int i, j;
    switch (button) {
    case SCE_CTRL_CROSS:
        stroke(x, y, a, a, b, b, 1.8f, PORT_UI_CROSS_COL);
        stroke(x, y, b, a, a, b, 1.8f, PORT_UI_CROSS_COL);
        break;
    case SCE_CTRL_SQUARE:
        stroke(x, y, a, a, b, a, 1.6f, PORT_UI_SQUARE_COL);
        stroke(x, y, b, a, b, b, 1.6f, PORT_UI_SQUARE_COL);
        stroke(x, y, b, b, a, b, 1.6f, PORT_UI_SQUARE_COL);
        stroke(x, y, a, b, a, a, 1.6f, PORT_UI_SQUARE_COL);
        break;
    case SCE_CTRL_TRIANGLE:
        stroke(x, y, m, 4, b + 1, b, 1.6f, PORT_UI_TRIANGLE_COL);
        stroke(x, y, b + 1, b, a - 1, b, 1.6f, PORT_UI_TRIANGLE_COL);
        stroke(x, y, a - 1, b, m, 4, 1.6f, PORT_UI_TRIANGLE_COL);
        break;
    case SCE_CTRL_CIRCLE:
        for (j = 0; j < KEY_SIZE; j++)
            for (i = 0; i < KEY_SIZE; i++) {
                int dx = 2 * i - 27, dy = 2 * j - 27, d2 = dx * dx + dy * dy; /* 2x the radius, squared */
                if (d2 <= 24 * 24 && d2 >= 19 * 19) blend(x + i, y + j, PORT_UI_CIRCLE_COL, 255);
            }
        break;
    default:
        break;
    }
}

/* a button name that is a word, not a shape: SELECT, START */
static const char *word_prompt(unsigned button) {
    switch (button) {
    case SCE_CTRL_SELECT: return "SELECT";
    case SCE_CTRL_START: return "START";
    default: return NULL;
    }
}

static uint32_t tone_colour(int tone) {
    switch (tone) {
    case PORT_UI_WARN: return PORT_UI_WARN_COL;
    case PORT_UI_ERROR: return PORT_UI_ERROR_COL;
    case PORT_UI_OK: return PORT_UI_OK_COL;
    default: return PORT_UI_TEXT;
    }
}

void port_ui_begin(void) {
    if (!g_open) return;
    g_back ^= 1;
    g_px = g_fb[g_back];
    rect(0, 0, W, H, PORT_UI_BG);
    paragraph(PORT_UI_SMALL, PORT_UI_MARGIN, Y_TITLE, PORT_UI_COLUMN, PORT_UI_DIM, PORT_UI_TITLE_TEXT);
    rect(PORT_UI_MARGIN, Y_TOP_RULE, PORT_UI_COLUMN, 1, PORT_UI_RULE);
}

void port_ui_end(void) {
    SceDisplayFrameBuf fb;
    if (!g_open) return;
    memset(&fb, 0, sizeof(fb));
    fb.size = sizeof(fb);
    fb.base = g_px;
    fb.pitch = fb.width = W;
    fb.height = H;
    fb.pixelformat = SCE_DISPLAY_PIXELFORMAT_A8B8G8R8;
    sceDisplaySetFrameBuf(&fb, SCE_DISPLAY_SETBUF_NEXTFRAME);
    sceDisplayWaitVblankStart();
    /* no suspend while this screen is up */
    sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DEFAULT);
}

void port_ui_heading(int tone, const char *text) {
    if (!g_px || !text) return;
    paragraph(PORT_UI_HEAD, PORT_UI_MARGIN, Y_HEAD, PORT_UI_COLUMN, tone_colour(tone), text);
}

void port_ui_body(const char *text) {
    if (!g_px || !text) return;
    paragraph(PORT_UI_BODY, PORT_UI_MARGIN, Y_BODY, PORT_UI_COLUMN, PORT_UI_TEXT, text);
}

void port_ui_note(const char *text) {
    if (!g_px || !text) return;
    paragraph(PORT_UI_BODY, PORT_UI_MARGIN, Y_NOTE, PORT_UI_COLUMN, PORT_UI_DIM, text);
}

void port_ui_progress(uint64_t done, uint64_t total, const char *left, const char *right) {
    uint64_t filled;
    int rw = 0;
    if (!g_px) return;
    if (left) paragraph(PORT_UI_BODY, PORT_UI_MARGIN, Y_LABEL, PORT_UI_COLUMN, PORT_UI_TEXT, left);
    if (right) {
        rw = measure(PORT_UI_BODY, right);
        paragraph(PORT_UI_BODY, PORT_UI_MARGIN + PORT_UI_COLUMN - rw, Y_LABEL, rw, PORT_UI_DIM, right);
    }
    rect(PORT_UI_MARGIN, Y_BAR, PORT_UI_COLUMN, BAR_H, PORT_UI_TRACK);
    if (total == 0) return;
    if (done > total) done = total;
    filled = (uint64_t)PORT_UI_COLUMN * done / total;
    rect(PORT_UI_MARGIN, Y_BAR, (int)filled, BAR_H, PORT_UI_ACCENT);
}

void port_ui_footer(const struct port_ui_key *keys, int n) {
    int x = PORT_UI_MARGIN, i;
    if (!g_px) return;
    rect(PORT_UI_MARGIN, Y_FOOT_RULE, PORT_UI_COLUMN, 1, PORT_UI_RULE);
    for (i = 0; i < n; i++) {
        const char *word = word_prompt(keys[i].button);
        int lw = measure(PORT_UI_BODY, keys[i].label);
        if (keys[i].button == 0) { /* a note, no prompt */
            paragraph(PORT_UI_BODY, x, Y_KEYS + 21, PORT_UI_COLUMN, PORT_UI_DIM, keys[i].label);
            break;
        }
        if (word) {
            int ww = measure(PORT_UI_SMALL, word) + 20;
            rect(x, Y_KEYS + 2, ww, KEY_SIZE - 4, PORT_UI_TRACK);
            paragraph(PORT_UI_SMALL, x + 10, Y_KEYS + 19, ww, PORT_UI_TEXT, word);
            x += ww;
        } else {
            prompt(x, Y_KEYS, keys[i].button);
            x += KEY_SIZE;
        }
        x += 10;
        paragraph(PORT_UI_BODY, x, Y_KEYS + 21, lw + 4, PORT_UI_TEXT, keys[i].label);
        x += lw + KEY_GAP - 10;
    }
}

unsigned port_ui_pressed(void) {
    SceCtrlData p;
    unsigned b, hit;
    memset(&p, 0, sizeof(p));
    sceCtrlPeekBufferPositive(0, &p, 1);
    b = p.buttons;
    hit = b & ~g_prev;
    g_prev = b;
    return hit;
}

unsigned port_ui_message(int tone, const char *heading, const char *body, const struct port_ui_key *keys, int n) {
    unsigned mask = 0, hit;
    int i;
    for (i = 0; i < n; i++) mask |= keys[i].button;
    do {
        port_ui_begin();
        port_ui_heading(tone, heading);
        port_ui_body(body);
        port_ui_footer(keys, n);
        port_ui_end();
        hit = port_ui_pressed() & mask;
    } while (!hit);
    return hit;
}

#endif /* PORT_VITA */
