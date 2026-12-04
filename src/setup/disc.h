/* A game disc: an ISO 9660 image, or a folder (a mounted disc, a drive, a copy) */
#ifndef SETUP_DISC_H
#define SETUP_DISC_H

#include <stddef.h>

typedef struct Disc Disc;

Disc *disc_open(const char *path); /* NULL if it is neither */
void disc_close(Disc *d);
const char *disc_label(const Disc *d); /* an image's volume label ("DOMINION1"), or the folder's name */

/* by path ("SETUP/DATA1.CAB"), ignoring case */
int disc_has(Disc *d, const char *path);
void *disc_read(Disc *d, const char *path, size_t *size); /* SDL_malloc'd; NULL if missing */
int disc_copy(Disc *d, const char *path, const char *dst);
/* the files of a folder matching "*.ext" (or one name), as they are named on the disc */
int disc_list(Disc *d, const char *dir, const char *pattern, void (*fn)(void *ctx, const char *name), void *ctx);

#endif
