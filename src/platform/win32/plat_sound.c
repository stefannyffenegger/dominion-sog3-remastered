/* The platform layer on Windows: sound (subsystem 7). Each function is the DirectSound
 * call the modules made before. */
#define COBJMACROS
#include <windows.h>
#include <mmsystem.h>
#include <dsound.h>
#include "platform.h"

_Static_assert(sizeof(PlatWaveFormat) == sizeof(PCMWAVEFORMAT), "PlatWaveFormat is laid out like PCMWAVEFORMAT");

#define DS(a) ((IDirectSound *)(a))
#define BUF(s) ((IDirectSoundBuffer *)(s))

int plat_audio_open(PlatWindow w, PlatAudio *out)
{
    IDirectSound *ds = NULL;
    *out = NULL;
    if (DirectSoundCreate(NULL, &ds, NULL) != DS_OK)
        return 0;
    if (IDirectSound_SetCooperativeLevel(ds, (HWND)w, DSSCL_PRIORITY) != DS_OK) {
        IDirectSound_Release(ds);
        return 0;
    }
    *out = (PlatAudio)ds;
    return 1;
}

void plat_audio_close(PlatAudio a)
{
    IDirectSound_Release(DS(a));
}

int plat_audio_primary(PlatAudio a, PlatSound *out)
{
    DSBUFFERDESC d;
    IDirectSoundBuffer *b = NULL;
    ZeroMemory(&d, sizeof d);
    d.dwSize = sizeof d;
    d.dwFlags = DSBCAPS_PRIMARYBUFFER | DSBCAPS_CTRLVOLUME | DSBCAPS_CTRLPAN;
    *out = NULL;
    if (IDirectSound_CreateSoundBuffer(DS(a), &d, &b, NULL) != DS_OK)
        return 0;
    *out = (PlatSound)b;
    return 1;
}

int plat_sound_create(PlatAudio a, const PlatWaveFormat *f, uint32_t bytes, uint32_t flags, PlatSound *out)
{
    WAVEFORMATEX wf;
    DSBUFFERDESC d;
    IDirectSoundBuffer *b = NULL;
    wf.wFormatTag = f->tag;
    wf.nChannels = f->channels;
    wf.nSamplesPerSec = f->rate;
    wf.nAvgBytesPerSec = f->bytes_per_sec;
    wf.nBlockAlign = f->align;
    wf.wBitsPerSample = f->bits;
    wf.cbSize = 0;
    ZeroMemory(&d, sizeof d);
    d.dwSize = sizeof d;
    d.dwFlags = DSBCAPS_GETCURRENTPOSITION2;
    if (flags & PLAT_SOUND_VOLUME)
        d.dwFlags |= DSBCAPS_CTRLVOLUME;
    if (flags & PLAT_SOUND_PAN)
        d.dwFlags |= DSBCAPS_CTRLPAN;
    if (flags & PLAT_SOUND_FREQ)
        d.dwFlags |= DSBCAPS_CTRLFREQUENCY;
    if (flags & PLAT_SOUND_GLOBAL)
        d.dwFlags |= DSBCAPS_GLOBALFOCUS;
    d.dwBufferBytes = bytes;
    d.lpwfxFormat = &wf;
    *out = NULL;
    if (IDirectSound_CreateSoundBuffer(DS(a), &d, &b, NULL) != DS_OK)
        return 0;
    *out = (PlatSound)b;
    return 1;
}

void plat_sound_release(PlatSound s)
{
    IDirectSoundBuffer_Release(BUF(s));
}

int plat_sound_lock(PlatSound s, uint32_t pos, uint32_t n, void **p1, uint32_t *n1, void **p2, uint32_t *n2)
{
    DWORD l1, l2;
    if (IDirectSoundBuffer_Lock(BUF(s), pos, n, p1, &l1, p2, &l2, 0) != DS_OK)
        return 0;
    *n1 = l1;
    *n2 = l2;
    return 1;
}

void plat_sound_unlock(PlatSound s, void *p1, uint32_t n1, void *p2, uint32_t n2)
{
    IDirectSoundBuffer_Unlock(BUF(s), p1, n1, p2, n2);
}

int plat_sound_play(PlatSound s, int loop)
{
    return IDirectSoundBuffer_Play(BUF(s), 0, 0, loop ? DSBPLAY_LOOPING : 0) == DS_OK;
}

void plat_sound_stop(PlatSound s)
{
    IDirectSoundBuffer_Stop(BUF(s));
}

int plat_sound_playing(PlatSound s)
{
    DWORD status = 0;
    if (IDirectSoundBuffer_GetStatus(BUF(s), &status) != DS_OK)
        return -1;
    return (status & DSBSTATUS_PLAYING) != 0;
}

int plat_sound_position(PlatSound s, uint32_t *play)
{
    DWORD p, w;
    if (IDirectSoundBuffer_GetCurrentPosition(BUF(s), &p, &w) != DS_OK)
        return 0;
    *play = p;
    return 1;
}

void plat_sound_set_position(PlatSound s, uint32_t pos)
{
    IDirectSoundBuffer_SetCurrentPosition(BUF(s), pos);
}

int plat_sound_set_volume(PlatSound s, int32_t v)
{
    return IDirectSoundBuffer_SetVolume(BUF(s), v) == DS_OK;
}

int plat_sound_volume(PlatSound s, int32_t *v)
{
    LONG l;
    if (IDirectSoundBuffer_GetVolume(BUF(s), &l) != DS_OK)
        return 0;
    *v = l;
    return 1;
}

int plat_sound_set_pan(PlatSound s, int32_t pan)
{
    return IDirectSoundBuffer_SetPan(BUF(s), pan) == DS_OK;
}

int plat_sound_pan(PlatSound s, int32_t *pan)
{
    LONG l;
    if (IDirectSoundBuffer_GetPan(BUF(s), &l) != DS_OK)
        return 0;
    *pan = l;
    return 1;
}

int plat_sound_set_frequency(PlatSound s, uint32_t hz)
{
    return IDirectSoundBuffer_SetFrequency(BUF(s), hz) == DS_OK;
}

int plat_sound_frequency(PlatSound s, uint32_t *hz)
{
    DWORD f;
    if (IDirectSoundBuffer_GetFrequency(BUF(s), &f) != DS_OK)
        return 0;
    *hz = f;
    return 1;
}
