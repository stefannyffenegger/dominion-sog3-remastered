/* Ripping the music from a game disc in a CD drive: its audio tracks (after the data track)
 * as WAV files, 44.1 kHz 16-bit stereo, the way the game's music player finds them
 * (<game>/music/DOMINION1/track02.cdda.wav). Linux reads the drive with the CD-ROM ioctls,
 * Windows with IOCTL_CDROM_RAW_READ. Disc images usually lack the audio tracks: the music
 * needs the physical disc once. */
#include "cdaudio.h"
#include <SDL3/SDL.h>
#include <string.h>

#define FRAME 2352   /* bytes of audio in a CD sector */
#define BATCH 25     /* sectors read at once */

#ifdef _WIN32
#include <windows.h>
#include <winioctl.h>

#define IOCTL_CDROM_READ_TOC 0x24000
#define IOCTL_CDROM_RAW_READ 0x2403e

typedef struct {
    UCHAR reserved, control_adr, number, reserved1, address[4]; /* control in the low 4 bits (0x04: data) */
} TrackData;
typedef struct {
    UCHAR length[2], first, last;
    TrackData tracks[100];
} Toc;
typedef struct {
    LARGE_INTEGER offset;
    ULONG count;
    ULONG mode; /* 2: CD-DA */
} RawRead;

struct Drive {
    HANDLE h;
    Toc toc;
    char root[4]; /* "D:\\" */
};

int cd_drives(char names[][64], int max)
{
    int n = 0;
    DWORD mask = GetLogicalDrives();
    for (int i = 0; i < 26 && n < max; i++) {
        char root[4] = {(char)('A' + i), ':', '\\', 0};
        if ((mask >> i & 1) && GetDriveTypeA(root) == DRIVE_CDROM)
            SDL_snprintf(names[n++], 64, "%c:", 'A' + i);
    }
    return n;
}

Drive *cd_open(const char *name)
{
    char path[16];
    SDL_snprintf(path, sizeof path, "\\\\.\\%c:", name[0]);
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE)
        return NULL;
    Drive *d = SDL_calloc(1, sizeof *d);
    DWORD got;
    if (!d || !DeviceIoControl(h, IOCTL_CDROM_READ_TOC, NULL, 0, &d->toc, sizeof d->toc, &got, NULL)) {
        CloseHandle(h);
        SDL_free(d);
        return NULL;
    }
    d->h = h;
    SDL_snprintf(d->root, sizeof d->root, "%c:\\", name[0]);
    return d;
}

/* the disc's label as Windows has it */
static int windows_label(Drive *d, char *out, size_t n)
{
    char label[64];
    if (!GetVolumeInformationA(d->root, label, sizeof label, NULL, NULL, NULL, NULL, 0) || !label[0])
        return 0;
    SDL_strlcpy(out, label, n);
    return 1;
}

void cd_close(Drive *d)
{
    if (d) {
        CloseHandle(d->h);
        SDL_free(d);
    }
}

static uint32_t msf_lba(const UCHAR a[4]) { return ((uint32_t)a[1] * 60 + a[2]) * 75 + a[3] - 150; }

int cd_tracks(Drive *d, CdTrack *out, int max)
{
    int n = 0;
    for (int t = d->toc.first; t <= d->toc.last && n < max; t++) {
        const TrackData *e = &d->toc.tracks[t - d->toc.first], *next = e + 1;
        out[n].number = t;
        out[n].audio = !(e->control_adr & 0x04);
        out[n].start = msf_lba(e->address);
        out[n].sectors = msf_lba(next->address) - out[n].start;
        n++;
    }
    return n;
}

static int read_audio(Drive *d, uint32_t lba, uint32_t count, uint8_t *buf)
{
    RawRead r;
    r.offset.QuadPart = (LONGLONG)lba * 2048;
    r.count = count;
    r.mode = 2;
    DWORD got;
    return DeviceIoControl(d->h, IOCTL_CDROM_RAW_READ, &r, sizeof r, buf, count * FRAME, &got, NULL) && got == count * FRAME;
}

int cd_read_data(Drive *d, uint32_t lba, uint8_t *buf)
{
    LARGE_INTEGER at;
    DWORD got;
    at.QuadPart = (LONGLONG)lba * 2048;
    return SetFilePointerEx(d->h, at, NULL, FILE_BEGIN) && ReadFile(d->h, buf, 2048, &got, NULL) && got == 2048;
}

#else
#include <fcntl.h>
#include <linux/cdrom.h>
#include <sys/ioctl.h>
#include <unistd.h>

struct Drive {
    int fd;
    struct cdrom_tochdr hdr;
};

int cd_drives(char names[][64], int max)
{
    int n = 0;
    for (int i = 0; i < 8 && n < max; i++) {
        char path[32];
        SDL_snprintf(path, sizeof path, "/dev/sr%d", i);
        if (!access(path, F_OK))
            SDL_strlcpy(names[n++], path, 64);
    }
    return n;
}

Drive *cd_open(const char *name)
{
    int fd = open(name, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0)
        return NULL;
    Drive *d = SDL_calloc(1, sizeof *d);
    if (!d || ioctl(fd, CDROMREADTOCHDR, &d->hdr)) {
        close(fd);
        SDL_free(d);
        return NULL;
    }
    d->fd = fd;
    return d;
}

void cd_close(Drive *d)
{
    if (d) {
        close(d->fd);
        SDL_free(d);
    }
}

static int toc_entry(Drive *d, int track, struct cdrom_tocentry *e)
{
    memset(e, 0, sizeof *e);
    e->cdte_track = (uint8_t)track;
    e->cdte_format = CDROM_LBA;
    return !ioctl(d->fd, CDROMREADTOCENTRY, e);
}

int cd_tracks(Drive *d, CdTrack *out, int max)
{
    int n = 0;
    for (int t = d->hdr.cdth_trk0; t <= d->hdr.cdth_trk1 && n < max; t++) {
        struct cdrom_tocentry e, next;
        if (!toc_entry(d, t, &e) || !toc_entry(d, t == d->hdr.cdth_trk1 ? CDROM_LEADOUT : t + 1, &next))
            break;
        out[n].number = t;
        out[n].audio = !(e.cdte_ctrl & CDROM_DATA_TRACK);
        out[n].start = (uint32_t)e.cdte_addr.lba;
        out[n].sectors = (uint32_t)(next.cdte_addr.lba - e.cdte_addr.lba);
        n++;
    }
    return n;
}

static int read_audio(Drive *d, uint32_t lba, uint32_t count, uint8_t *buf)
{
    struct cdrom_read_audio r;
    memset(&r, 0, sizeof r);
    r.addr.lba = (int)lba;
    r.addr_format = CDROM_LBA;
    r.nframes = (int)count;
    r.buf = buf;
    return !ioctl(d->fd, CDROMREADAUDIO, &r);
}

int cd_read_data(Drive *d, uint32_t lba, uint8_t *buf)
{
    return pread(d->fd, buf, 2048, (off_t)lba * 2048) == 2048;
}
#endif

/* the disc's volume label (its data track's ISO 9660 descriptor) */
int cd_label(Drive *d, char *out, size_t n)
{
#ifdef _WIN32
    if (windows_label(d, out, n))
        return 1;
#endif
    uint8_t pvd[2048];
    CdTrack t[100];
    int count = cd_tracks(d, t, 100);
    if (count < 1 || t[0].audio || !cd_read_data(d, t[0].start + 16, pvd) || pvd[0] != 1 || memcmp(pvd + 1, "CD001", 5))
        return 0;
    char label[33];
    memcpy(label, pvd + 40, 32);
    label[32] = 0;
    for (int i = 31; i >= 0 && label[i] == ' '; i--)
        label[i] = 0;
    SDL_strlcpy(out, label, n);
    return 1;
}

static void put32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v, p[1] = (uint8_t)(v >> 8), p[2] = (uint8_t)(v >> 16), p[3] = (uint8_t)(v >> 24); }

int cd_rip(Drive *d, const CdTrack *t, const char *path, void (*progress)(void *ctx, int percent), void *ctx)
{
    uint32_t bytes = t->sectors * FRAME;
    uint8_t head[44];
    memcpy(head, "RIFF....WAVEfmt ....\1\0\2\0....\0\0\0\0\4\0\20\0data....", 44);
    put32(head + 4, 36 + bytes);
    put32(head + 16, 16);
    put32(head + 24, 44100);
    put32(head + 28, 44100 * 4);
    put32(head + 40, bytes);
    SDL_IOStream *f = SDL_IOFromFile(path, "wb");
    if (!f)
        return 0;
    uint8_t *buf = SDL_malloc(BATCH * FRAME);
    int ok = buf && SDL_WriteIO(f, head, sizeof head) == sizeof head;
    int last = -1;
    for (uint32_t at = 0; ok && at < t->sectors;) {
        uint32_t n = t->sectors - at < BATCH ? t->sectors - at : BATCH;
        int tries = 0;
        while (!(ok = read_audio(d, t->start + at, n, buf)) && ++tries < 5)
            ;
        ok = ok && SDL_WriteIO(f, buf, (size_t)n * FRAME) == (size_t)n * FRAME;
        at += n;
        int pct = (int)((uint64_t)at * 100 / t->sectors);
        if (progress && pct != last)
            progress(ctx, last = pct);
    }
    SDL_free(buf);
    ok = SDL_CloseIO(f) && ok;
    if (!ok)
        SDL_RemovePath(path);
    return ok;
}
