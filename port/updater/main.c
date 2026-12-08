/* Crash WOC updater (CRWCUPD01): a tiny second app the game installs when it
 * downloads an update. The game cannot promote a package over itself while it
 * is running, so it stages the new one at ux0:data/cwoc_pkg and starts this
 * bubble; this bubble promotes that directory (the same path VitaShell uses)
 * and starts the game again. It is removed by the game on the next start. */
#include "port_promote.h"
#include "port_ui.h"

#ifdef PORT_VITA

#include <psp2/appmgr.h>
#include <psp2/ctrl.h>
#include <psp2/io/fcntl.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#ifndef CWOC_TITLEID
#define CWOC_TITLEID "CRWC00001"
#endif
#ifndef CWOC_VERSION
#define CWOC_VERSION "0.0.0"
#endif

#define PROMOTE_DIR "ux0:data/cwoc_pkg"
#define UP_DIR "ux0:data/crashwoc/update"
#define UP_RESULT UP_DIR "/result.txt"
#define UP_VPK UP_DIR "/crashwoc.vpk"
#define CONTINUE_KEYS PORT_UI_KEYS(PORT_UI_KEY(SCE_CTRL_CROSS, "Continue"))
#define LOG_PATH "ux0:data/crashwoc/updater.log"

static FILE *g_log;

static void log_line(const char *fmt, ...) {
    va_list ap;
    if (!g_log) return;
    va_start(ap, fmt);
    vfprintf(g_log, fmt, ap);
    va_end(ap);
    fputc('\n', g_log);
    fflush(g_log);
}

static void result(const char *text) {
    FILE *f = fopen(UP_RESULT, "w");
    if (!f) return;
    fputs(text, f);
    fclose(f);
}

static void launch_game(void) {
    char uri[64];
    snprintf(uri, sizeof(uri), "psgm:play?titleid=%s", CWOC_TITLEID);
    log_line("launch %s", uri);
    port_ui_close();
    sceIoSync("ux0:", 0);
    sceAppMgrLaunchAppByUri(0xFFFFF, uri);
    sceKernelExitProcess(0);
}

static void frame(int tone, const char *heading, const char *body, int progress,
                  const struct port_ui_key *keys, int n) {
    port_ui_begin();
    port_ui_heading(tone, heading);
    if (body) port_ui_body(body);
    if (progress >= 0) port_ui_progress((uint64_t)progress, 100, NULL, NULL);
    port_ui_footer(keys, n);
    port_ui_end();
}

int main(int argc, char **argv) {
    int rc;
    (void)argc;
    (void)argv;

    g_log = fopen(LOG_PATH, "w");
    log_line("Crash WOC updater " CWOC_VERSION " starting");
    mkdir(UP_DIR, 0777);

    if (port_ui_open() != 0) log_line("no screen");
    frame(PORT_UI_NORMAL, "Installing the update", "Please do not power off the console.", 20, NULL, 0);

    /* the game has exited; make sure nothing else holds the package */
    sceAppMgrDestroyOtherApp();

    rc = port_promote_dir(PROMOTE_DIR);
    log_line("promote %s: %d", PROMOTE_DIR, rc);
    port_promote_end(0);

    if (rc != 0) {
        char body[256];
        result("fail");
        snprintf(body, sizeof(body), "Install it with VitaShell instead.\nThe package is kept at %s", UP_VPK);
        frame(PORT_UI_ERROR, "The update could not be installed", body, -1, CONTINUE_KEYS);
        log_line("failure; waiting for a button");
        for (;;) {
            if (port_ui_pressed() & (SCE_CTRL_CROSS | SCE_CTRL_CIRCLE)) break;
            sceKernelDelayThread(50 * 1000);
        }
        launch_game();
    }

    /* the promoter can report success with the package not consumed: check */
    {
        struct stat st;
        if (stat("ux0:app/" CWOC_TITLEID "/eboot.bin", &st) != 0 ||
            stat("ux0:app/" CWOC_TITLEID "/sce_sys/param.sfo", &st) != 0) {
            result("fail");
            frame(PORT_UI_ERROR, "The update could not be installed",
                  "Install it with VitaShell instead.\nThe package is kept at " UP_VPK, -1, CONTINUE_KEYS);
            log_line("promote returned 0 but the game files are missing");
            for (;;) {
                if (port_ui_pressed() & (SCE_CTRL_CROSS | SCE_CTRL_CIRCLE)) break;
                sceKernelDelayThread(50 * 1000);
            }
            launch_game();
        }
    }

    result("ok");
    frame(PORT_UI_OK, "Update installed", "Starting the game...", 100, NULL, 0);
    log_line("success");
    sceKernelDelayThread(1500 * 1000);
    launch_game();
    return 0;
}

#else
int main(void) { return 0; }
#endif /* PORT_VITA */
