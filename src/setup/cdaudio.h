/* Ripping a game disc's music from a CD drive */
#ifndef SETUP_CDAUDIO_H
#define SETUP_CDAUDIO_H

#include <stddef.h>
#include <stdint.h>

typedef struct Drive Drive;
typedef struct {
    int number, audio;
    uint32_t start, sectors;
} CdTrack;

int cd_drives(char names[][64], int max); /* "/dev/sr0" or "D:" */
Drive *cd_open(const char *name);         /* NULL: no disc, or no drive */
void cd_close(Drive *d);
int cd_tracks(Drive *d, CdTrack *out, int max);
int cd_label(Drive *d, char *out, size_t n); /* the data track's volume label */
int cd_read_data(Drive *d, uint32_t lba, uint8_t *buf);
/* one track as a WAV file; progress gets 0-100 */
int cd_rip(Drive *d, const CdTrack *t, const char *path, void (*progress)(void *ctx, int percent), void *ctx);

#endif
