/* Fake sce_sys/package/head.bin for a homebrew bubble, the way VitaDB,
 * PSVitaAlive (MIT) and Azahar build one: take the head.bin the installer
 * wrote for this app, put the new title's content id in it and recompute the
 * three HMAC-SHA1 values. Needed to install the updater bubble. */
#ifndef PORT_HEAD_H
#define PORT_HEAD_H

#include <stddef.h>

#ifdef PORT_VITA

/* `src` is a valid head.bin (ux0:app/CRWC00001/sce_sys/package/head.bin);
 * writes the copy for `titleid` to `dst`. 0 on success. */
int port_head_make(const char *src, const char *dst, const char *titleid, char *err, size_t errsize);

#endif /* PORT_VITA */

#endif /* PORT_HEAD_H */
