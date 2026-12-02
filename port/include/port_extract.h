/* Game file extraction from a disc image (port_extract.c; the Vita screen is
 * in port_extract_ui.c). */
#ifndef PORT_EXTRACT_H
#define PORT_EXTRACT_H

#include <stdint.h>

enum {
    EX_OK,
    EX_CANCELLED,
    EX_ERR_OPEN,       /* the image cannot be opened or read at all */
    EX_ERR_COMPRESSED, /* RVZ / WIA / GCZ */
    EX_ERR_NOT_GC,     /* not a GameCube image */
    EX_ERR_WRONG_DISC, /* a GameCube image, not GCBE7D */
    EX_ERR_DAMAGED,    /* bad or cut-off image */
    EX_ERR_READ,
    EX_ERR_WRITE,
    EX_ERR_MANIFEST,   /* the list of good files is missing */
    EX_ERR_MEMORY
};

struct ex_file { char *path; uint32_t offset, size; };

struct ex_image {
    int fd;
    char id[7];
    uint64_t size;      /* of the decoded disc */
    uint64_t file_size; /* of the image file */
    uint32_t ciso_bs;   /* 0: plain image */
    int *ciso_map;      /* block -> stored block, -1: zeros */
    struct ex_file *files;
    int count;
    uint64_t total;     /* bytes in all the files */
};

/* written by the thread that extracts, read by the one that draws */
struct ex_state {
    volatile uint64_t done;    /* bytes finished, of ex_image.total */
    volatile uint64_t written; /* of those, bytes written in this run */
    volatile int files;        /* files finished */
    volatile int cancel;       /* set by the reader */
    int bad, missing;          /* files unlike a good dump, files not in the image */
    int kept;                  /* files already there and right */
    uint64_t us_read, us_hash, us_write, us_create, us_close;
};

int ex_open(struct ex_image *im, const char *path);
void ex_close(struct ex_image *im);
/* free space the extraction still needs, rounded up to whole clusters */
uint64_t ex_space_needed(const struct ex_image *im, const char *root);
/* every file of the image into root (created), checked against the manifest
 * (path,size,SHA-256 lines). Files already there and right are kept, so a
 * run that was cut short continues. */
int ex_extract(struct ex_image *im, const char *root, const char *manifest, struct ex_state *st);

#endif
