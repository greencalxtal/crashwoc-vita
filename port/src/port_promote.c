/* System promoter (ScePromoterUtil), the package installer VitaShell uses.
 * Same sequence as PSVitaAlive's updater and Azahar's bubble installer. */
#include "port_promote.h"

#ifdef PORT_VITA

#include <psp2/appmgr.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/promoterutil.h>
#include <psp2/sysmodule.h>
#include <string.h>

#define PROMOTE_POLL_MS 10
#define PROMOTE_POLL_MAX 12000 /* 2 minutes */

static int g_begin, g_paf;

static int file_exists(const char *path) {
    SceIoStat st;
    memset(&st, 0, sizeof(st));
    return sceIoGetstat(path, &st) >= 0;
}

int port_promote_begin(void) {
    SceSysmoduleOpt opt;
    int module_result = -1;
    uint32_t paf_args[5] = {0x400000u, 0xEA60u, 0x40000u, 0u, 0u};
    int rc;

    if (g_begin) return 0;

    /* PAF with the arguments VitaShell uses; without it the promoter still
     * works for homebrew packages, so a failure here is not fatal. */
    if (sceSysmoduleIsLoadedInternal(SCE_SYSMODULE_INTERNAL_PAF) < 0) {
        memset(&opt, 0, sizeof(opt));
        opt.result = &module_result;
        rc = sceSysmoduleLoadModuleInternalWithArg(SCE_SYSMODULE_INTERNAL_PAF, sizeof(paf_args), paf_args, &opt);
        g_paf = rc >= 0 || module_result >= 0;
    } else {
        g_paf = 0; /* loaded by someone else: do not unload it */
    }

    if (sceSysmoduleIsLoadedInternal(SCE_SYSMODULE_INTERNAL_PROMOTER_UTIL) < 0) {
        rc = sceSysmoduleLoadModuleInternal(SCE_SYSMODULE_INTERNAL_PROMOTER_UTIL);
        if (rc < 0) return rc;
    }
    rc = scePromoterUtilityInit();
    if (rc < 0) return rc;
    g_begin = 1;
    return 0;
}

void port_promote_end(int unload_paf) {
    SceSysmoduleOpt opt;
    if (!g_begin) return;
    scePromoterUtilityExit();
    sceSysmoduleUnloadModuleInternal(SCE_SYSMODULE_INTERNAL_PROMOTER_UTIL);
    if (unload_paf && g_paf) {
        memset(&opt, 0, sizeof(opt));
        sceSysmoduleUnloadModuleInternalWithArg(SCE_SYSMODULE_INTERNAL_PAF, 0, NULL, &opt);
    }
    g_begin = 0;
    g_paf = 0;
}

int port_promote_exists(const char *titleid) {
    int exists = 0;
    int rc;
    if (!titleid || port_promote_begin() < 0) return -1;
    rc = scePromoterUtilityCheckExist(titleid, &exists);
    if (rc < 0) return rc;
    return exists ? 1 : 0;
}

/* waits for the asynchronous operation; 0 when it finished (state 0) */
static int wait_state(void) {
    int state = 1, polls;
    for (polls = 0; polls < PROMOTE_POLL_MAX; polls++) {
        state = 0;
        if (scePromoterUtilityGetState(&state) < 0) break;
        if (state == 0) break;
        sceKernelDelayThread(PROMOTE_POLL_MS * 1000);
    }
    return state == 0 ? 0 : -1;
}

int port_promote_dir(const char *dir) {
    int rc, op = 0;
    if (!dir || port_promote_begin() < 0) return -1;
    rc = scePromoterUtilityPromotePkg(dir, 0); /* 0: asynchronous */
    if (rc < 0) return rc;
    rc = wait_state();
    if (scePromoterUtilityGetResult(&op) >= 0 && op < 0) rc = op;
    return rc;
}

int port_promote_delete(const char *titleid) {
    int rc, op = 0;
    if (!titleid || port_promote_begin() < 0) return -1;
    /* the title must not be running when its bubble is removed */
    sceAppMgrDestroyOtherApp();
    rc = scePromoterUtilityDeletePkg(titleid);
    if (rc < 0) return rc;
    rc = wait_state();
    if (scePromoterUtilityGetResult(&op) >= 0 && op < 0) rc = op;
    return rc;
}

#else
int port_promote_begin(void) { return -1; }
int port_promote_exists(const char *t) { (void)t; return -1; }
int port_promote_dir(const char *d) { (void)d; return -1; }
int port_promote_delete(const char *t) { (void)t; return -1; }
void port_promote_end(int u) { (void)u; }
#endif /* PORT_VITA */
