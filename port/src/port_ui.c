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
#define LINE_H 34

static SceUID g_blk[2] = {-1, -1};
static uint32_t *g_fb[2], *g_px;
static int g_back, g_open;
static SceFontLibHandle g_lib;
static SceFontHandle g_font;
static unsigned g_prev;
static struct glyph { uint8_t *px; short w, h, left, top, adv, known; } g_glyph[GLYPHS];

static void *pgf_alloc(void *u, unsigned int n) { (void)u; return malloc(n); }
static void pgf_free(void *u, void *p) { (void)u; free(p); }

void port_ui_close(void) {
    int i;
    if (!g_open && g_blk[0] < 0 && g_blk[1] < 0 && !g_font && !g_lib) return;
    for (i = 0; i < GLYPHS; i++) free(g_glyph[i].px);
    memset(g_glyph, 0, sizeof(g_glyph));
    if (g_font) sceFontClose(g_font);
    if (g_lib) sceFontDoneLib(g_lib);
    if (g_font || g_lib) sceSysmoduleUnloadModule(SCE_SYSMODULE_PGF);
    g_font = NULL;
    g_lib = NULL;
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
    int i, idx;
    SceAppUtilInitParam ip;
    SceAppUtilBootParam bp;

    port_ui_close(); /* a previous screen (extract) leaves the display free */
    memset(&ip, 0, sizeof(ip));
    memset(&bp, 0, sizeof(bp));
    sceAppUtilInit(&ip, &bp);
    for (i = 0; i < 2; i++) {
        void *base = NULL;
        g_blk[i] = sceKernelAllocMemBlock("port ui", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW,
                                          (PORT_UI_W * PORT_UI_HEIGHT * 4 + 0x3FFFF) & ~0x3FFFFu, NULL);
        if (g_blk[i] < 0 || sceKernelGetMemBlockBase(g_blk[i], &base) < 0) {
            port_ui_close();
            return -1;
        }
        g_fb[i] = base;
    }
    sceSysmoduleLoadModule(SCE_SYSMODULE_PGF);
    memset(&np, 0, sizeof(np));
    np.numFonts = 1;
    np.allocFunc = pgf_alloc;
    np.freeFunc = pgf_free;
    g_lib = sceFontNewLib(&np, &err);
    if (!g_lib || err) {
        port_ui_close();
        return -2;
    }
    sceFontSetResolution(g_lib, 128.0f, 128.0f);
    memset(&style, 0, sizeof(style));
    style.fontH = style.fontV = 10;
    style.fontLanguage = SCE_FONT_LANGUAGE_LATIN;
    idx = sceFontFindOptimumFont(g_lib, &style, &err);
    if (idx < 0 || err) {
        port_ui_close();
        return -3;
    }
    g_font = sceFontOpen(g_lib, idx, 0, &err);
    if (!g_font || err) {
        port_ui_close();
        return -4;
    }
    g_open = 1;
    g_prev = ~0u; /* a button held since before this screen does not count */
    return 0;
}

static struct glyph *glyph_get(unsigned c) {
    struct glyph *g;
    SceFontCharInfo ci;
    SceFontGlyphImage gi;
    if (c >= GLYPHS) c = '?';
    g = &g_glyph[c];
    if (g->known) return g;
    g->known = 1;
    if (!g_font || sceFontGetCharInfo(g_font, c, &ci) < 0) return g;
    g->adv = (short)((ci.sfp26AdvanceH + 32) >> 6);
    if (!ci.bitmapWidth || !ci.bitmapHeight || ci.bitmapWidth > 128 || ci.bitmapHeight > 128) return g;
    g->px = calloc(ci.bitmapWidth, ci.bitmapHeight);
    if (!g->px) return g;
    memset(&gi, 0, sizeof(gi));
    gi.pixelFormat = SCE_FONT_PIXELFORMAT_8;
    gi.bufWidth = gi.bytesPerLine = (unsigned short)ci.bitmapWidth;
    gi.bufHeight = (unsigned short)ci.bitmapHeight;
    gi.bufferPtr = (unsigned int)g->px;
    if (sceFontGetCharGlyphImage(g_font, c, &gi) < 0) return g;
    g->w = (short)ci.bitmapWidth;
    g->h = (short)ci.bitmapHeight;
    g->left = (short)ci.bitmapLeft;
    g->top = (short)ci.bitmapTop;
    return g;
}

void port_ui_rect(int x, int y, int w, int h, uint32_t c) {
    int i, j;
    if (!g_px || w <= 0 || h <= 0) return;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > PORT_UI_W) w = PORT_UI_W - x;
    if (y + h > PORT_UI_HEIGHT) h = PORT_UI_HEIGHT - y;
    if (w <= 0 || h <= 0) return;
    for (j = y; j < y + h; j++)
        for (i = x; i < x + w; i++) g_px[j * PORT_UI_W + i] = c;
}

/* UTF-8, Latin-1 range; '\n' starts a new line. */
void port_ui_text(int x, int y, uint32_t col, const char *s) {
    int pen = x;
    if (!s || !g_px) return;
    while (*s) {
        unsigned c = (unsigned char)*s++;
        struct glyph *g;
        int i, j;
        if (c >= 0xC0 && (*s & 0xC0) == 0x80) c = (c & 0x1F) << 6 | (*s++ & 0x3F);
        if (c == '\n') { pen = x; y += LINE_H; continue; }
        g = glyph_get(c);
        for (j = 0; j < g->h; j++) {
            int py = y - g->top + j;
            if (py < 0 || py >= PORT_UI_HEIGHT) continue;
            for (i = 0; i < g->w; i++) {
                int px = pen + g->left + i, a = g->px[j * g->w + i], k;
                uint32_t out = 0xFF000000u, bg;
                if (!a || px < 0 || px >= PORT_UI_W) continue;
                bg = PORT_UI_BG; /* every text sits on the plain background */
                for (k = 0; k < 24; k += 8) {
                    int f = (int)(col >> k & 255), b = (int)(bg >> k & 255);
                    out |= (uint32_t)(b + (f - b) * a / 255) << k;
                }
                g_px[py * PORT_UI_W + px] = out;
            }
        }
        pen += g->adv;
    }
}

void port_ui_begin(void) {
    if (!g_open) return;
    g_back ^= 1;
    g_px = g_fb[g_back];
    port_ui_rect(0, 0, PORT_UI_W, PORT_UI_HEIGHT, PORT_UI_BG);
    port_ui_rect(0, 0, PORT_UI_W, 6, PORT_UI_ACCENT);
    port_ui_text(60, 78, PORT_UI_ACCENT, PORT_UI_TITLE_TEXT);
}

void port_ui_end(void) {
    SceDisplayFrameBuf fb;
    if (!g_open) return;
    memset(&fb, 0, sizeof(fb));
    fb.size = sizeof(fb);
    fb.base = g_px;
    fb.pitch = fb.width = PORT_UI_W;
    fb.height = PORT_UI_HEIGHT;
    fb.pixelformat = SCE_DISPLAY_PIXELFORMAT_A8B8G8R8;
    sceDisplaySetFrameBuf(&fb, SCE_DISPLAY_SETBUF_NEXTFRAME);
    sceDisplayWaitVblankStart();
    /* no suspend while this screen is up */
    sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DEFAULT);
}

void port_ui_progress(int x, int y, int w, int h, uint64_t done, uint64_t total) {
    uint64_t filled;
    port_ui_rect(x, y, w, h, PORT_UI_BAR_BG);
    if (total == 0) return;
    if (done > total) done = total;
    filled = (uint64_t)(w - 4) * done / total;
    port_ui_rect(x + 2, y + 2, (int)filled, h - 4, PORT_UI_ACCENT);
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

unsigned port_ui_message(const char *body, const char *keys, unsigned mask) {
    unsigned hit;
    do {
        port_ui_begin();
        port_ui_text(60, 150, PORT_UI_TEXT, body);
        port_ui_text(60, 480, PORT_UI_DIM, keys);
        port_ui_end();
        hit = port_ui_pressed() & mask;
    } while (!hit);
    return hit;
}

#endif /* PORT_VITA */
