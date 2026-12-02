/* Vita: first start without the game files. Finds the player's own disc image
 * in ux0:data/crashwoc/, copies the files out of it (port_extract.c) with a
 * progress screen, and offers to delete the image. Runs before vitaGL: draws
 * straight on the display with the system font. With the files in place it
 * costs two file-system calls. */
#include "port.h"

#ifdef PORT_VITA
#include "port_extract.h"
#include <dirent.h>
#include <fcntl.h>
#include <psp2/appmgr.h>
#include <psp2/apputil.h>
#include <psp2/ctrl.h>
#include <psp2/display.h>
#include <psp2/io/devctl.h>
#include <psp2/io/fcntl.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/pgf.h>
#include <psp2/sysmodule.h>
#include <psp2/system_param.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#define EX_DIR "ux0:data/crashwoc"
#define EX_MANIFEST "app0:manifest.csv"
#define W 960
#define H 544

/* ---- drawing ---- */
static SceUID g_blk[2] = {-1, -1};
static uint32_t *g_fb[2], *g_px;
static int g_back;
static SceFontLibHandle g_lib;
static SceFontHandle g_font;
static int g_es; /* Spanish console */
#define GLYPHS 256
static struct glyph { uint8_t *px; short w, h, left, top, adv, known; } g_glyph[GLYPHS];

static void *pgf_alloc(void *u, unsigned int n) { (void)u; return malloc(n); }
static void pgf_free(void *u, void *p) { (void)u; free(p); }

static int ui_open(void) {
    SceFontNewLibParams np;
    SceFontStyle style;
    unsigned int err = 0;
    int i, idx, lang = -1;
    SceAppUtilInitParam ip;
    SceAppUtilBootParam bp;
    memset(&ip, 0, sizeof(ip));
    memset(&bp, 0, sizeof(bp));
    sceAppUtilInit(&ip, &bp);
    sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_LANG, &lang);
    g_es = lang == SCE_SYSTEM_PARAM_LANG_SPANISH;
    for (i = 0; i < 2; i++) {
        void *base = NULL;
        g_blk[i] = sceKernelAllocMemBlock("extract ui", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW,
                                          (W * H * 4 + 0x3FFFF) & ~0x3FFFF, NULL);
        if (g_blk[i] < 0 || sceKernelGetMemBlockBase(g_blk[i], &base) < 0) return -1;
        g_fb[i] = base;
    }
    sceSysmoduleLoadModule(SCE_SYSMODULE_PGF);
    memset(&np, 0, sizeof(np));
    np.numFonts = 1;
    np.allocFunc = pgf_alloc;
    np.freeFunc = pgf_free;
    g_lib = sceFontNewLib(&np, &err);
    if (!g_lib || err) return -2;
    sceFontSetResolution(g_lib, 128.0f, 128.0f);
    memset(&style, 0, sizeof(style));
    style.fontH = style.fontV = 10;
    style.fontLanguage = SCE_FONT_LANGUAGE_LATIN;
    idx = sceFontFindOptimumFont(g_lib, &style, &err);
    if (idx < 0 || err) return -3;
    g_font = sceFontOpen(g_lib, idx, 0, &err);
    return g_font && !err ? 0 : -4;
}

static void ui_close(void) {
    int i;
    for (i = 0; i < GLYPHS; i++) free(g_glyph[i].px);
    memset(g_glyph, 0, sizeof(g_glyph));
    if (g_font) sceFontClose(g_font);
    if (g_lib) sceFontDoneLib(g_lib);
    sceSysmoduleUnloadModule(SCE_SYSMODULE_PGF);
    g_font = NULL;
    g_lib = NULL;
    sceDisplaySetFrameBuf(NULL, SCE_DISPLAY_SETBUF_NEXTFRAME);
    sceDisplayWaitVblankStart();
    sceDisplayWaitVblankStart();
    for (i = 0; i < 2; i++)
        if (g_blk[i] >= 0) sceKernelFreeMemBlock(g_blk[i]);
}

static struct glyph *glyph_get(unsigned c) {
    struct glyph *g;
    SceFontCharInfo ci;
    SceFontGlyphImage gi;
    if (c >= GLYPHS) c = '?';
    g = &g_glyph[c];
    if (g->known) return g;
    g->known = 1;
    if (sceFontGetCharInfo(g_font, c, &ci) < 0) return g;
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

static void rect(int x, int y, int w, int h, uint32_t c) {
    int i, j;
    for (j = y; j < y + h; j++)
        for (i = x; i < x + w; i++) g_px[j * W + i] = c;
}

/* UTF-8, Latin-1 range; '\n' starts a new line. Colours are 0xAABBGGRR. */
static int text(int x, int y, uint32_t col, const char *s) {
    int pen = x;
    while (*s) {
        unsigned c = (unsigned char)*s++;
        struct glyph *g;
        int i, j;
        if (c >= 0xC0 && (*s & 0xC0) == 0x80) c = (c & 0x1F) << 6 | (*s++ & 0x3F);
        if (c == '\n') { pen = x; y += 34; continue; }
        g = glyph_get(c);
        for (j = 0; j < g->h; j++) {
            int py = y - g->top + j;
            if (py < 0 || py >= H) continue;
            for (i = 0; i < g->w; i++) {
                int px = pen + g->left + i, a = g->px[j * g->w + i], k;
                uint32_t out = 0xFF000000u, bg;
                if (!a || px < 0 || px >= W) continue;
                bg = 0xFF2A1B14u; /* every text sits on the plain background */
                for (k = 0; k < 24; k += 8) {
                    int f = (int)(col >> k & 255), b = (int)(bg >> k & 255);
                    out |= (uint32_t)(b + (f - b) * a / 255) << k;
                }
                g_px[py * W + px] = out;
            }
        }
        pen += g->adv;
    }
    return y;
}

#define C_TEXT 0xFFF0F0F0u
#define C_DIM 0xFFB0A8A0u
#define C_TITLE 0xFF30A8FFu

static void frame_begin(void) {
    g_back ^= 1;
    g_px = g_fb[g_back];
    rect(0, 0, W, H, 0xFF2A1B14u);
    rect(0, 0, W, 6, C_TITLE);
    text(60, 78, C_TITLE, "Crash Bandicoot: The Wrath of Cortex");
}

static void frame_end(void) {
    SceDisplayFrameBuf fb;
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

static unsigned pressed(void) {
    static unsigned prev = ~0u; /* a button held since before does not count */
    SceCtrlData p;
    unsigned b, hit;
    memset(&p, 0, sizeof(p));
    sceCtrlPeekBufferPositive(0, &p, 1);
    b = p.buttons;
    hit = b & ~prev;
    prev = b;
    return hit;
}

/* a message until one of the buttons */
static unsigned message(const char *body, const char *keys, unsigned mask) {
    unsigned hit;
    do {
        frame_begin();
        text(60, 150, C_TEXT, body);
        text(60, 480, C_DIM, keys);
        frame_end();
        hit = pressed() & mask;
    } while (!hit);
    return hit;
}

#define TR(en, es) (g_es ? (es) : (en))

static void quit(void) {
    port_log("extract: left by the player");
    sceKernelExitProcess(0);
}

/* ---- the image ---- */
static int is_image(const char *n) {
    static const char *const ext[] = {".iso", ".gcm", ".ciso", ".rvz", ".wia", ".gcz"};
    size_t l = strlen(n), i;
    if (n[0] == '.') return 0;
    for (i = 0; i < sizeof(ext) / sizeof(*ext); i++)
        if (l > strlen(ext[i]) && strcasecmp(n + l - strlen(ext[i]), ext[i]) == 0) return 1;
    return 0;
}

/* opens the first good image; else the error of the last one tried
 * (-1: no image at all) */
static int find_image(struct ex_image *im, char *path, size_t size) {
    DIR *d = opendir(EX_DIR);
    struct dirent *e;
    int rc = -1;
    if (!d) return -1;
    while (rc != EX_OK && (e = readdir(d)) != NULL) {
        if (SCE_S_ISDIR(e->d_stat.st_mode) || !is_image(e->d_name)) continue;
        snprintf(path, size, EX_DIR "/%s", e->d_name);
        rc = ex_open(im, path);
        port_log("extract: image '%s': %d (disc %s)", path, rc, im->id);
    }
    closedir(d);
    return rc;
}

static const char *error_text(int rc) {
    switch (rc) {
    case -1:
        return TR("The game files are not on this console yet.\n\n"
                  "Copy the image of your own USA disc (.iso or .ciso)\n"
                  "to ux0:data/crashwoc/ and press X.",
                  "Los archivos del juego aún no están en la consola.\n\n"
                  "Copia la imagen de tu propio disco USA (.iso o .ciso)\n"
                  "a ux0:data/crashwoc/ y pulsa X.");
    case EX_ERR_COMPRESSED:
        return TR("The disc image is compressed (RVZ, WIA or GCZ).\n\n"
                  "Convert it to ISO in Dolphin: right click on the game,\n"
                  "Convert File, format ISO. Then copy it here again.",
                  "La imagen está comprimida (RVZ, WIA o GCZ).\n\n"
                  "Conviértela a ISO en Dolphin: clic derecho en el juego,\n"
                  "Convertir archivo, formato ISO. Luego cópiala otra vez.");
    case EX_ERR_NOT_GC:
        return TR("This file is not a GameCube disc image.", "Este archivo no es una imagen de disco de GameCube.");
    case EX_ERR_WRONG_DISC:
        return TR("This is another disc. The game needs the USA version\nof The Wrath of Cortex (GCBE7D).",
                  "Es otro disco. Hace falta la versión USA de\nThe Wrath of Cortex (GCBE7D).");
    case EX_ERR_DAMAGED:
        return TR("The disc image is damaged or incomplete.\nCopy it again, or make a new one from your disc.",
                  "La imagen está dañada o incompleta.\nCópiala otra vez o créala de nuevo desde tu disco.");
    case EX_ERR_WRITE:
        return TR("The files could not be written.\nCheck the free space on ux0: and try again.",
                  "No se han podido escribir los archivos.\nComprueba el espacio libre en ux0: y prueba otra vez.");
    case EX_ERR_MANIFEST:
        return TR("This installation is incomplete. Install crashwoc.vpk again.",
                  "La instalación está incompleta. Instala otra vez crashwoc.vpk.");
    default:
        return TR("The disc image could not be read. Try again,\nor copy it to the console again.",
                  "No se ha podido leer la imagen. Prueba otra vez\no cópiala de nuevo a la consola.");
    }
}

/* ---- extraction ---- */
#define FILE_COST 100000u
struct job { struct ex_image *im; const char *root; struct ex_state st; volatile int rc, over; };

static int worker(SceSize n, void *arg) {
    struct job *j = *(struct job **)arg;
    (void)n;
    j->rc = ex_extract(j->im, j->root, EX_MANIFEST, &j->st);
    sceIoSync("ux0:", 0);
    j->over = 1;
    return 0;
}

static int run(struct ex_image *im, const char *root, struct ex_state *out) {
    static struct job j;
    struct job *pj = &j;
    uint64_t t0 = sceKernelGetProcessTimeWide();
    SceUID th;
    memset(&j, 0, sizeof(j));
    j.im = im;
    j.root = root;
    th = sceKernelCreateThread("extract", worker, 0x10000100, 256 * 1024, 0, SCE_KERNEL_CPU_MASK_USER_1, NULL);
    if (th < 0 || sceKernelStartThread(th, sizeof(pj), &pj) < 0) return EX_ERR_MEMORY;
    while (!j.over) {
        char s[128];
        /* creating a file takes as long as writing some 100 KB */
        uint64_t all = im->total + (uint64_t)im->count * FILE_COST;
        uint64_t done = j.st.done + (uint64_t)j.st.files * FILE_COST, el = sceKernelGetProcessTimeWide() - t0;
        int pct = (int)(done * 100 / all);
        frame_begin();
        text(60, 150, C_TEXT, TR("Copying the game files from your disc image.\nThis is done only once.",
                                 "Copiando los archivos del juego desde tu imagen.\nSolo se hace una vez."));
        rect(60, 268, 840, 28, 0xFF4A3A30u);
        rect(62, 270, (int)(836 * done / all), 24, C_TITLE);
        if (done > (16u << 20) && el > 5000000) {
            unsigned left = (unsigned)((double)el / 1e6 * (double)(all - done) / (double)done);
            snprintf(s, sizeof(s), TR("%d %%     %u:%02u left", "%d %%     quedan %u:%02u"), pct, left / 60, left % 60);
        } else snprintf(s, sizeof(s), "%d %%", pct);
        text(60, 340, C_TEXT, s);
        text(60, 480, C_DIM, j.st.cancel ? TR("Stopping...", "Parando...")
                                         : TR("O: stop (it continues the next time)", "O: parar (la próxima vez continúa)"));
        frame_end();
        if (pressed() & SCE_CTRL_CIRCLE) j.st.cancel = 1;
        sceKernelDelayThread(100 * 1000);
    }
    sceKernelWaitThreadEnd(th, NULL, NULL);
    sceKernelDeleteThread(th);
    *out = j.st;
    port_log("extract: rc %d, %d files of %llu bytes in %.1f s (wrote %llu; read %.1f s, check %.1f s, write %.1f s, create %.1f s, close %.1f s), "
             "kept %d, bad %d, missing %d", j.rc, im->count, (unsigned long long)im->total,
             (sceKernelGetProcessTimeWide() - t0) / 1e6, (unsigned long long)j.st.written, j.st.us_read / 1e6,
             j.st.us_hash / 1e6, j.st.us_write / 1e6, j.st.us_create / 1e6, j.st.us_close / 1e6, j.st.kept, j.st.bad, j.st.missing);
    return j.rc;
}

/* 1: the folder has something in it */
static int has_files(const char *root) {
    DIR *d = opendir(root);
    int some = d && readdir(d) != NULL;
    if (d) closedir(d);
    return some;
}

void port_extract_vita(void) {
    const char *env = getenv("CWOC_DATA");
    char root[256], marker[272], image[512], s[512];
    struct ex_image im;
    struct ex_state st;
    struct stat sb;
    int rc, fd;
    unsigned b;

    snprintf(root, sizeof(root), "%s", env ? env : EX_DIR "/files");
    /* there while a copy is not finished */
    snprintf(marker, sizeof(marker), "%s.partial", root);
    if (stat(marker, &sb) != 0 && has_files(root)) return;

    mkdir(EX_DIR, 0777);
    if ((rc = ui_open()) != 0) {
        port_log("extract: no screen (%d)", rc);
        ui_close();
        return;
    }
    port_log("extract: no game files in '%s'", root);
    for (;;) {
        rc = find_image(&im, image, sizeof(image));
        if (rc == EX_OK) {
            uint64_t need = ex_space_needed(&im, root) + (32u << 20), max = 0, room = 0;
            if (sceAppMgrGetDevInfo("ux0:", &max, &room) >= 0 && room < need) {
                port_log("extract: %llu bytes free, %llu needed", (unsigned long long)room, (unsigned long long)need);
                snprintf(s, sizeof(s), TR("There is not enough free space on ux0:.\n\nNeeded: %u MB more.",
                                          "No hay espacio libre suficiente en ux0:.\n\nHacen falta %u MB más."),
                         (unsigned)((need - room + 0xFFFFF) >> 20));
                ex_close(&im);
                b = message(s, TR("X: try again     O: leave", "X: probar otra vez     O: salir"),
                            SCE_CTRL_CROSS | SCE_CTRL_CIRCLE);
                if (b & SCE_CTRL_CIRCLE) quit();
                continue;
            }
            mkdir(root, 0777);
            fd = open(marker, O_WRONLY | O_CREAT, 0666);
            if (fd >= 0) close(fd);
            rc = run(&im, root, &st);
            ex_close(&im);
            if (rc == EX_CANCELLED) quit();
            if (rc == EX_OK) break;
        }
        b = message(error_text(rc), TR("X: try again     O: leave", "X: probar otra vez     O: salir"),
                    SCE_CTRL_CROSS | SCE_CTRL_CIRCLE);
        if (b & SCE_CTRL_CIRCLE) quit();
    }
    if (st.bad || st.missing) {
        snprintf(s, sizeof(s), TR("The disc image is not a good one:\n%d files are damaged and %d are missing.\n\n"
                                  "The game may stop working at some point.\nBetter make a new image from your disc.",
                                  "La imagen no es correcta:\n%d archivos están dañados y faltan %d.\n\n"
                                  "El juego puede fallar en algún momento.\nEs mejor crear otra imagen desde tu disco."),
                 st.bad, st.missing);
        b = message(s, TR("X: play anyway     O: leave", "X: jugar igualmente     O: salir"),
                    SCE_CTRL_CROSS | SCE_CTRL_CIRCLE);
        if (b & SCE_CTRL_CIRCLE) quit(); /* the marker stays: asked again */
        unlink(marker);
    } else {
        unlink(marker);
        sceIoSync("ux0:", 0);
        snprintf(s, sizeof(s), TR("All the game files are ready and checked.\n\n"
                                  "The disc image is no longer needed on the console:\n%s\n"
                                  "Delete it to free %u MB?",
                                  "Los archivos del juego están listos y comprobados.\n\n"
                                  "La imagen del disco ya no hace falta en la consola:\n%s\n"
                                  "¿Borrarla para liberar %u MB?"), image, (unsigned)(im.file_size >> 20));
        b = message(s, TR("X: keep it and play     Square: delete it and play",
                          "X: conservarla y jugar     Cuadrado: borrarla y jugar"),
                    SCE_CTRL_CROSS | SCE_CTRL_SQUARE);
        if (b & SCE_CTRL_SQUARE) {
            rc = unlink(image);
            port_log("extract: image deleted (%d)", rc);
        }
    }
    ui_close();
}
#else
void port_extract_vita(void) {}
#endif
