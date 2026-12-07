/* Installing a package directory with the system promoter (the way VitaShell
 * installs a VPK). Used twice: by the game, to install the small updater
 * bubble from app0:updater/, and by that updater, to install the new game
 * over the current one while the game is not running. */
#ifndef PORT_PROMOTE_H
#define PORT_PROMOTE_H

#ifdef PORT_VITA

/* loads the system modules and initialises the promoter; 0 on success.
 * Safe to call again (the modules stay loaded). */
int port_promote_begin(void);

/* 1 if `titleid` is installed, 0 if not, <0 on error */
int port_promote_exists(const char *titleid);

/* Promotes the package extracted in `dir` (eboot.bin, sce_sys/param.sfo and
 * sce_sys/package/head.bin). Asynchronous promote + poll, as VitaShell does;
 * the synchronous mode hangs on hardware. 0 on success. */
int port_promote_dir(const char *dir);

/* Deletes the bubble of `titleid`. 0 on success. */
int port_promote_delete(const char *titleid);

/* scePromoterUtilityExit and unload; unload_paf=0 keeps the system PAF module
 * (unloading it right after a promote has been seen to hang). */
void port_promote_end(int unload_paf);

#endif /* PORT_VITA */

#endif /* PORT_PROMOTE_H */
