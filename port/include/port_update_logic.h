/* Pure helpers of the updater: version numbers, the GitHub release feed and
 * the checksum file. No Vita headers, so scripts/test_update.py can compile
 * and test this file on the PC. */
#ifndef PORT_UPDATE_LOGIC_H
#define PORT_UPDATE_LOGIC_H

#include <stddef.h>

/* Parses the first dotted number in `text` ("v0.3.1-beta" -> 0,3,1).
 * Needs at least one dot; 1 on success. */
int port_version_parse(const char *text, int out[3]);

/* <0, 0, >0 like strcmp */
int port_version_compare(const int a[3], const int b[3]);

/* The highest version among the release tags in a GitHub feed (releases.atom,
 * or the JSON of /releases): finds "/releases/tag/<tag>" and
 * "tag_name":"<tag>". Copies that release's tag to `tag`. 1 if one was found. */
int port_feed_latest_tag(const char *feed, size_t len, char *tag, size_t tag_size);

/* The SHA-256 hex string of `name` in a SHA256SUMS file ("<hex>  <name>",
 * also " *name"), lowercased into out (65 bytes). 1 if found. */
int port_sha256sums_lookup(const char *text, size_t len, const char *name, char out[65]);

#endif /* PORT_UPDATE_LOGIC_H */
