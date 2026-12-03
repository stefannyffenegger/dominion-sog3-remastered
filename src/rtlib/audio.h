/* The engine's audio library (audio.c). Its sound system (a waveOut mixer, a MIDI
 * sequencer and CD audio over MCI) was dropped in step 3b: Dominion never opened any of
 * its devices. What is left is the service hook WAVEPLAY.R32 uses, and stubs for the
 * other exports. */
#ifndef DOMINION_RTLIB_AUDIO_H
#define DOMINION_RTLIB_AUDIO_H

#include <stdint.h>

#ifndef __stdcall
#define __stdcall __attribute__((stdcall))
#endif

struct ServiceProc;
struct Source;

void *__stdcall AudioInitLibrary(void *wnd, uint32_t version);
void __stdcall AudioExitLibrary(uint8_t *a);
void __stdcall AudioResetLibrary(uint8_t *a);
void __stdcall AudioSetServiceProc(uint8_t *a, const struct ServiceProc *set, struct ServiceProc *old);
void __stdcall AudioService(uint8_t *a);
uint32_t __stdcall AudioGetWaveDeviceInfo(uint8_t *a, uint32_t *info);
void __stdcall AudioActivate(uint8_t *a, int active);
void __stdcall AudioMute(uint8_t *a, int16_t on);
void __stdcall AudioPause(uint8_t *a, int pause);
void __stdcall AudioPauseMidi(uint8_t *a, int pause);
void __stdcall AudioTimerProc(uint32_t id, uint32_t msg, uintptr_t user, uintptr_t r1, uintptr_t r2);

/* sounds: none is ever made */
uint8_t *__stdcall AudioCreateMidi(uint8_t *a, const struct Source *src, const uint32_t *info);
uint32_t __stdcall AudioDestroyMidi(uint8_t *a, uint8_t *m);
uint8_t *__stdcall AudioCreateWave(uint8_t *a, const struct Source *src, const uint8_t *info);
uint32_t __stdcall AudioDestroyWave(uint8_t *a, uint8_t *s);
uint8_t *__stdcall AudioCreateWaveFileSound(uint8_t *a, char *path, uint8_t flags);
uint32_t *__stdcall AudioPrepareMidiData(const uint8_t *data, uint32_t size, uint32_t *out);
uint32_t __stdcall AudioResampleWave(const void *out_fmt, const void *in_fmt, uint32_t len, uint8_t *dst,
                                     const uint8_t *src);
void __stdcall AudioBreakMidiLoops(uint8_t *a, uint8_t *id);
int __stdcall AudioPlayMidi(uint8_t *a, uint8_t *id, const uint8_t *params);
void __stdcall AudioSetMidi(uint8_t *a, uint8_t *id, const uint8_t *set);
void __stdcall AudioStopMidi(uint8_t *a, uint8_t *id);
void __stdcall AudioBreakWaveLoops(uint8_t *a, uint8_t *id);
void __stdcall AudioClearNotifications(uint8_t *a);
int __stdcall AudioGetWaveSoundInfo(uint8_t *a, uint8_t *id, uint32_t *out);
uint32_t __stdcall AudioGetWaveSoundTime(uint8_t *a, uint8_t *id);
int __stdcall AudioPlayWave(uint8_t *a, uint8_t *id, const uint8_t *params);
void __stdcall AudioSetWaveSoundPriority(uint8_t *a, uint8_t *id, int16_t priority);
int __stdcall AudioSetWaveSoundVolume(uint8_t *a, uint8_t *id, uint8_t volume);
void __stdcall AudioStopWave(uint8_t *a, uint8_t *id, const uint32_t *params);

/* devices: none is ever opened */
void __stdcall AudioCloseWave(uint8_t *a);
void __stdcall AudioOpenWave(uint8_t *a, const void *format);
void __stdcall AudioSetWaveFormats(uint8_t *a, uint16_t formats);
uint32_t __stdcall AudioGetWaveVolume(uint8_t *a);
void __stdcall AudioSetWaveVolume(uint8_t *a, uint32_t v);
void *__stdcall AudioOpenMidiDevice(uint8_t *a, uint32_t *remap_drums);
uint32_t __stdcall AudioGetMidiVolume(uint8_t *a);
void __stdcall AudioSetMidiVolume(uint8_t *a, uint32_t v);
uint32_t __stdcall AudioGetCDPosition(uint8_t *a);
uint32_t __stdcall AudioGetCDTracks(uint8_t *a);
uint32_t __stdcall AudioGetCDVolume(uint8_t *a);
uint32_t __stdcall AudioGetCDTrackLengths(uint8_t *a, uint8_t from, uint8_t to, uint32_t *out);
int __stdcall AudioIsCDPlaying(uint8_t *a);
int __stdcall AudioPlayCD(uint8_t *a, uint32_t from, uint32_t to);
int __stdcall AudioPlayCDTrack(uint8_t *a, uint8_t track);
int __stdcall AudioSetCDVolume(uint8_t *a, uint32_t v);
int __stdcall AudioStopCD(uint8_t *a);

#endif
