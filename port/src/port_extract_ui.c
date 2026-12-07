/* Vita: first start without the game files. Finds the player's own disc image
 * in ux0:data/crashwoc/, copies the files out of it (port_extract.c) with a
 * progress screen, and offers to delete the image. Runs before vitaGL: draws
 * straight on the display with the system font (port_ui.c). With the files in
 * place it costs two file-system calls. */
#include "port.h"

#ifdef PORT_VITA
#include "port_extract.h"
#include "port_ui.h"
#include <dirent.h>
#include <fcntl.h>
#include <psp2/appmgr.h>
#include <psp2/ctrl.h>
#include <psp2/io/fcntl.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#define EX_DIR "ux0:data/crashwoc"
#define EX_MANIFEST "app0:manifest.csv"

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
        return ("The game files are not on this console yet.\n\n"
                  "Copy the image of your own USA disc (.iso or .ciso)\n"
                  "to ux0:data/crashwoc/ and press X.");
    case EX_ERR_COMPRESSED:
        return ("The disc image is compressed (RVZ, WIA or GCZ).\n\n"
                  "Convert it to ISO in Dolphin: right click on the game,\n"
                  "Convert File, format ISO. Then copy it here again.");
    case EX_ERR_NOT_GC:
        return ("This file is not a GameCube disc image.");
    case EX_ERR_WRONG_DISC:
        return ("This is another disc. The game needs the USA version\nof The Wrath of Cortex (GCBE7D).");
    case EX_ERR_DAMAGED:
        return ("The disc image is damaged or incomplete.\nCopy it again, or make a new one from your disc.");
    case EX_ERR_WRITE:
        return ("The files could not be written.\nCheck the free space on ux0: and try again.");
    case EX_ERR_MANIFEST:
        return ("This installation is incomplete. Install crashwoc.vpk again.");
    default:
        return ("The disc image could not be read. Try again,\nor copy it to the console again.");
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
        port_ui_begin();
        port_ui_text(60, 150, PORT_UI_TEXT, ("Copying the game files from your disc image.\nThis is done only once."));
        port_ui_progress(60, 268, 840, 28, done, all);
        if (done > (16u << 20) && el > 5000000) {
            unsigned left = (unsigned)((double)el / 1e6 * (double)(all - done) / (double)done);
            snprintf(s, sizeof(s), ("%d %%     %u:%02u left"), pct, left / 60, left % 60);
        } else snprintf(s, sizeof(s), "%d %%", pct);
        port_ui_text(60, 340, PORT_UI_TEXT, s);
        port_ui_text(60, 480, PORT_UI_DIM, j.st.cancel ? ("Stopping...")
                                                       : ("O: stop (it continues the next time)"));
        port_ui_end();
        if (port_ui_pressed() & SCE_CTRL_CIRCLE) j.st.cancel = 1;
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
    if ((rc = port_ui_open()) != 0) {
        port_log("extract: no screen (%d)", rc);
        port_ui_close();
        return;
    }
    port_log("extract: no game files in '%s'", root);
    for (;;) {
        rc = find_image(&im, image, sizeof(image));
        if (rc == EX_OK) {
            uint64_t need = ex_space_needed(&im, root) + (32u << 20), max = 0, room = 0;
            if (sceAppMgrGetDevInfo("ux0:", &max, &room) >= 0 && room < need) {
                port_log("extract: %llu bytes free, %llu needed", (unsigned long long)room, (unsigned long long)need);
                snprintf(s, sizeof(s), ("There is not enough free space on ux0:.\n\nNeeded: %u MB more."),
                         (unsigned)((need - room + 0xFFFFF) >> 20));
                ex_close(&im);
                b = port_ui_message(s, ("X: try again     O: leave"),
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
        b = port_ui_message(error_text(rc), ("X: try again     O: leave"),
                            SCE_CTRL_CROSS | SCE_CTRL_CIRCLE);
        if (b & SCE_CTRL_CIRCLE) quit();
    }
    if (st.bad || st.missing) {
        snprintf(s, sizeof(s), ("The disc image is not a good one:\n%d files are damaged and %d are missing.\n\n"
                                  "The game may stop working at some point.\nBetter make a new image from your disc."),
                 st.bad, st.missing);
        b = port_ui_message(s, ("X: play anyway     O: leave"),
                            SCE_CTRL_CROSS | SCE_CTRL_CIRCLE);
        if (b & SCE_CTRL_CIRCLE) quit(); /* the marker stays: asked again */
        unlink(marker);
    } else {
        unlink(marker);
        sceIoSync("ux0:", 0);
        snprintf(s, sizeof(s), ("All the game files are ready and checked.\n\n"
                                  "The disc image is no longer needed on the console:\n%s\n"
                                  "Delete it to free %u MB?"), image, (unsigned)(im.file_size >> 20));
        b = port_ui_message(s, ("X: keep it and play     Square: delete it and play"),
                            SCE_CTRL_CROSS | SCE_CTRL_SQUARE);
        if (b & SCE_CTRL_SQUARE) {
            rc = unlink(image);
            port_log("extract: image deleted (%d)", rc);
        }
    }
    port_ui_close();
}
#else
void port_extract_vita(void) {}
#endif
