/* Update from GitHub Releases (Vita). See port/src/port_update.c. */
#ifndef PORT_UPDATE_H
#define PORT_UPDATE_H

#ifdef PORT_VITA

/* Once at start, after the first-run extractor: finishes a previous update
 * (removes the updater bubble, cleans the staging) and, if the console is
 * online and the newest release is newer than this build, offers it. Never
 * blocks the game for longer than the HTTP timeout, and never forces the
 * update. */
void port_update_start(void);

#endif /* PORT_VITA */

#endif /* PORT_UPDATE_H */
