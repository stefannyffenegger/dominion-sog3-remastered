/* The engine's audio library, after step 3b.
 *
 * The original (0x1003ea50-0x10046250) has a complete sound system: a software wave mixer
 * on waveOut, a MIDI sequencer and CD audio over MCI. Traced through the menus and the
 * missions, Dominion never opens any of its devices: all its sound and music go through
 * WAVEPLAY.R32, which only hooks into AudioService. Step 3b dropped the sound system
 * (docs/HIDDEN_AND_UNUSED.md). What is left: the context, the service hook, and the
 * random seed the library set at its start. The other exports do nothing and report
 * what the original did without a device: no sound made, nothing playing, volume 0. */
#include "orig.h"
#include "crt.h"
#include "audio.h"
#include "platform.h"

struct ServiceProc {
    void(__stdcall *proc)(void *);
    void *arg;
};

static struct ServiceProc g_service;
static int g_started;

/* version must be 0x0400 */
void *__stdcall AudioInitLibrary(void *wnd, uint32_t version)
{
    (void)wnd;
    if (!g_started) {
        g_started = 1;
        crt_srand(plat_time_ms()); /* the engine's own C runtime: the same random sequence */
    }
    if ((version & 0xffff) != 0x0400)
        return NULL;
    g_service.proc = NULL;
    g_service.arg = NULL;
    return &g_service;
}

void __stdcall AudioExitLibrary(uint8_t *a)
{
    (void)a;
}

void __stdcall AudioResetLibrary(uint8_t *a)
{
    (void)a;
}

/* Hooks proc(arg) into AudioService, which the engine calls every main-loop pass */
void __stdcall AudioSetServiceProc(uint8_t *a, const struct ServiceProc *set, struct ServiceProc *old)
{
    struct ServiceProc *s = (struct ServiceProc *)a;
    if (old)
        *old = *s;
    if (set)
        *s = *set;
}

void __stdcall AudioService(uint8_t *a)
{
    struct ServiceProc *s = (struct ServiceProc *)a;
    if (s->proc)
        s->proc(s->arg);
}

/* 1 = a wave device (the engine keeps it but never reads it) */
uint32_t __stdcall AudioGetWaveDeviceInfo(uint8_t *a, uint32_t *info)
{
    (void)a;
    if (info)
        info[0] = info[1] = 0;
    return 1;
}

void __stdcall AudioActivate(uint8_t *a, int active) { (void)a, (void)active; }
void __stdcall AudioMute(uint8_t *a, int16_t on) { (void)a, (void)on; }
void __stdcall AudioPause(uint8_t *a, int pause) { (void)a, (void)pause; }
void __stdcall AudioPauseMidi(uint8_t *a, int pause) { (void)a, (void)pause; }

void __stdcall AudioTimerProc(uint32_t id, uint32_t msg, uintptr_t user, uintptr_t r1, uintptr_t r2)
{
    (void)id, (void)msg, (void)user, (void)r1, (void)r2;
}

/* ---- sounds ---- */

uint8_t *__stdcall AudioCreateMidi(uint8_t *a, const struct Source *src, const uint32_t *info)
{
    (void)a, (void)src, (void)info;
    return NULL;
}

uint32_t __stdcall AudioDestroyMidi(uint8_t *a, uint8_t *m) { (void)a, (void)m; return 0; }

uint8_t *__stdcall AudioCreateWave(uint8_t *a, const struct Source *src, const uint8_t *info)
{
    (void)a, (void)src, (void)info;
    return NULL;
}

uint32_t __stdcall AudioDestroyWave(uint8_t *a, uint8_t *s) { (void)a, (void)s; return 0; }

uint8_t *__stdcall AudioCreateWaveFileSound(uint8_t *a, char *path, uint8_t flags)
{
    (void)a, (void)path, (void)flags;
    return NULL;
}

uint32_t *__stdcall AudioPrepareMidiData(const uint8_t *data, uint32_t size, uint32_t *out)
{
    (void)data, (void)size, (void)out;
    return NULL;
}

uint32_t __stdcall AudioResampleWave(const void *out_fmt, const void *in_fmt, uint32_t len, uint8_t *dst,
                                     const uint8_t *src)
{
    (void)out_fmt, (void)in_fmt, (void)len, (void)dst, (void)src;
    return 0;
}

void __stdcall AudioBreakMidiLoops(uint8_t *a, uint8_t *id) { (void)a, (void)id; }
int __stdcall AudioPlayMidi(uint8_t *a, uint8_t *id, const uint8_t *params) { (void)a, (void)id, (void)params; return 0; }
void __stdcall AudioSetMidi(uint8_t *a, uint8_t *id, const uint8_t *set) { (void)a, (void)id, (void)set; }
void __stdcall AudioStopMidi(uint8_t *a, uint8_t *id) { (void)a, (void)id; }
void __stdcall AudioBreakWaveLoops(uint8_t *a, uint8_t *id) { (void)a, (void)id; }
void __stdcall AudioClearNotifications(uint8_t *a) { (void)a; }
int __stdcall AudioGetWaveSoundInfo(uint8_t *a, uint8_t *id, uint32_t *out) { (void)a, (void)id, (void)out; return 0; }
uint32_t __stdcall AudioGetWaveSoundTime(uint8_t *a, uint8_t *id) { (void)a, (void)id; return 0; }
int __stdcall AudioPlayWave(uint8_t *a, uint8_t *id, const uint8_t *params) { (void)a, (void)id, (void)params; return 0; }
void __stdcall AudioSetWaveSoundPriority(uint8_t *a, uint8_t *id, int16_t priority) { (void)a, (void)id, (void)priority; }
int __stdcall AudioSetWaveSoundVolume(uint8_t *a, uint8_t *id, uint8_t volume) { (void)a, (void)id, (void)volume; return 0; }
void __stdcall AudioStopWave(uint8_t *a, uint8_t *id, const uint32_t *params) { (void)a, (void)id, (void)params; }

/* ---- devices ---- */

void __stdcall AudioCloseWave(uint8_t *a) { (void)a; }
void __stdcall AudioOpenWave(uint8_t *a, const void *format) { (void)a, (void)format; }
void __stdcall AudioSetWaveFormats(uint8_t *a, uint16_t formats) { (void)a, (void)formats; }
uint32_t __stdcall AudioGetWaveVolume(uint8_t *a) { (void)a; return 0; }
void __stdcall AudioSetWaveVolume(uint8_t *a, uint32_t v) { (void)a, (void)v; }
void *__stdcall AudioOpenMidiDevice(uint8_t *a, uint32_t *remap_drums) { (void)a, (void)remap_drums; return NULL; }
uint32_t __stdcall AudioGetMidiVolume(uint8_t *a) { (void)a; return 0; }
void __stdcall AudioSetMidiVolume(uint8_t *a, uint32_t v) { (void)a, (void)v; }
uint32_t __stdcall AudioGetCDPosition(uint8_t *a) { (void)a; return 0; }
uint32_t __stdcall AudioGetCDTracks(uint8_t *a) { (void)a; return 0; }
uint32_t __stdcall AudioGetCDVolume(uint8_t *a) { (void)a; return 0; }

uint32_t __stdcall AudioGetCDTrackLengths(uint8_t *a, uint8_t from, uint8_t to, uint32_t *out)
{
    (void)a, (void)from, (void)to, (void)out;
    return 0;
}

int __stdcall AudioIsCDPlaying(uint8_t *a) { (void)a; return 0; }
int __stdcall AudioPlayCD(uint8_t *a, uint32_t from, uint32_t to) { (void)a, (void)from, (void)to; return 0; }
int __stdcall AudioPlayCDTrack(uint8_t *a, uint8_t track) { (void)a, (void)track; return 0; }
int __stdcall AudioSetCDVolume(uint8_t *a, uint32_t v) { (void)a, (void)v; return 0; }
int __stdcall AudioStopCD(uint8_t *a) { (void)a; return 0; }
