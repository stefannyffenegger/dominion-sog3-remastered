/* The platform layer on SDL3: sound (../platform.h, subsystem 7). DirectSound's model, mixed
 * here: each sound buffer is a ring of PCM (8 or 16 bits, mono or stereo) that plays once
 * or looping at its own frequency, with a volume and pan in 1/100 dB as DirectSound has
 * them; its play position advances as the mix takes from it, so the modules that stream
 * into a buffer (the music, Smacker's sound) see it move as on Windows. The primary buffer's
 * volume and pan act on the whole mix. Without a sound device (or with $SDL_AUDIO_DRIVER
 * set to dummy) it all runs silently at the same pace. */
#include "sdl_internal.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define MIX_RATE 44100

struct PlatAudio {
    SDL_AudioStream *stream;
    SDL_Mutex *lock;
    PlatSound sounds;  /* every buffer */
    PlatSound primary;
};

struct PlatSound {
    PlatAudio audio;
    PlatSound next;
    int primary;
    PlatWaveFormat f;
    uint8_t *data;
    uint32_t bytes, frames;
    double pos;          /* in frames */
    int playing, loop;
    int32_t volume, pan;
    uint32_t freq;       /* 0: the format's */
};

static float gain_db(int32_t hundredths) { return hundredths >= 0 ? 1.0f : hundredths <= -10000 ? 0.0f : powf(10.0f, (float)hundredths / 2000.0f); }

/* one frame of the buffer as two floats */
static void sample(PlatSound s, uint32_t frame, float *l, float *r)
{
    const uint8_t *p = s->data + (size_t)frame * s->f.align;
    if (s->f.bits == 8) {
        *l = ((float)p[0] - 128.0f) / 128.0f;
        *r = s->f.channels > 1 ? ((float)p[1] - 128.0f) / 128.0f : *l;
    } else {
        *l = (float)(int16_t)(p[0] | p[1] << 8) / 32768.0f;
        *r = s->f.channels > 1 ? (float)(int16_t)(p[2] | p[3] << 8) / 32768.0f : *l;
    }
}

static void mix(PlatAudio a, float *out, int frames)
{
    memset(out, 0, (size_t)frames * 2 * sizeof *out);
    float master = a->primary ? gain_db(a->primary->volume) : 1.0f;
    int32_t mpan = a->primary ? a->primary->pan : 0;
    float ml = master * (mpan > 0 ? gain_db(-mpan) : 1.0f), mr = master * (mpan < 0 ? gain_db(mpan) : 1.0f);
    for (PlatSound s = a->sounds; s; s = s->next) {
        if (s->primary || !s->playing || !s->frames)
            continue;
        float v = gain_db(s->volume);
        float gl = v * (s->pan > 0 ? gain_db(-s->pan) : 1.0f) * ml, gr = v * (s->pan < 0 ? gain_db(s->pan) : 1.0f) * mr;
        double step = (double)(s->freq ? s->freq : s->f.rate) / MIX_RATE;
        for (int i = 0; i < frames && s->playing; i++) {
            uint32_t f0 = (uint32_t)s->pos;
            double t = s->pos - f0;
            uint32_t f1 = f0 + 1 < s->frames ? f0 + 1 : (s->loop ? 0 : f0);
            float l0, r0, l1, r1;
            sample(s, f0, &l0, &r0);
            sample(s, f1, &l1, &r1);
            out[2 * i] += (l0 + (l1 - l0) * (float)t) * gl;
            out[2 * i + 1] += (r0 + (r1 - r0) * (float)t) * gr;
            s->pos += step;
            if (s->pos >= s->frames) {
                if (s->loop) {
                    s->pos -= s->frames;
                } else { /* played to its end */
                    s->playing = 0;
                    s->pos = 0;
                }
            }
        }
    }
    for (int i = 0; i < frames * 2; i++)
        out[i] = out[i] > 1.0f ? 1.0f : out[i] < -1.0f ? -1.0f : out[i];
}

static void SDLCALL feed(void *ctx, SDL_AudioStream *stream, int additional, int total)
{
    (void)total;
    PlatAudio a = ctx;
    float buf[2 * 1024];
    int frames = additional / (int)(2 * sizeof(float));
    while (frames > 0) {
        int n = frames > 1024 ? 1024 : frames;
        SDL_LockMutex(a->lock);
        mix(a, buf, n);
        SDL_UnlockMutex(a->lock);
        SDL_PutAudioStreamData(stream, buf, n * 2 * (int)sizeof(float));
        frames -= n;
    }
}

int plat_audio_open(PlatWindow w, PlatAudio *out)
{
    (void)w;
    *out = NULL;
    if (!SDL_WasInit(SDL_INIT_AUDIO) && !SDL_InitSubSystem(SDL_INIT_AUDIO))
        return 0;
    PlatAudio a = calloc(1, sizeof *a);
    if (!a)
        return 0;
    a->lock = SDL_CreateMutex();
    SDL_AudioSpec spec = {SDL_AUDIO_F32, 2, MIX_RATE};
    a->stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, feed, a);
    if (!a->stream || !a->lock) {
        if (a->lock)
            SDL_DestroyMutex(a->lock);
        free(a);
        return 0;
    }
    SDL_ResumeAudioStreamDevice(a->stream);
    *out = a;
    return 1;
}

void plat_audio_close(PlatAudio a)
{
    if (!a)
        return;
    SDL_DestroyAudioStream(a->stream);
    while (a->sounds) {
        PlatSound s = a->sounds;
        a->sounds = s->next;
        free(s->data);
        free(s);
    }
    SDL_DestroyMutex(a->lock);
    free(a);
}

static PlatSound sound_new(PlatAudio a)
{
    PlatSound s = calloc(1, sizeof *s);
    if (!s)
        return NULL;
    s->audio = a;
    SDL_LockMutex(a->lock);
    s->next = a->sounds;
    a->sounds = s;
    SDL_UnlockMutex(a->lock);
    return s;
}

int plat_audio_primary(PlatAudio a, PlatSound *out)
{
    if (!a->primary) {
        a->primary = sound_new(a);
        if (!a->primary)
            return 0;
        a->primary->primary = 1;
    }
    *out = a->primary;
    return 1;
}

int plat_sound_create(PlatAudio a, const PlatWaveFormat *f, uint32_t bytes, uint32_t flags, PlatSound *out)
{
    (void)flags;
    *out = NULL;
    if (f->tag != 1 || (f->bits != 8 && f->bits != 16) || (f->channels != 1 && f->channels != 2) ||
        f->align != f->channels * f->bits / 8 || !f->rate || bytes < f->align || bytes > (64u << 20))
        return 0;
    uint8_t *data = calloc(bytes, 1);
    if (!data)
        return 0;
    if (f->bits == 8)
        memset(data, 0x80, bytes);
    PlatSound s = sound_new(a);
    if (!s) {
        free(data);
        return 0;
    }
    s->f = *f;
    s->data = data;
    s->bytes = bytes;
    s->frames = bytes / f->align;
    *out = s;
    return 1;
}

void plat_sound_release(PlatSound s)
{
    if (!s || s->primary)
        return;
    PlatAudio a = s->audio;
    SDL_LockMutex(a->lock);
    for (PlatSound *p = &a->sounds; *p; p = &(*p)->next)
        if (*p == s) {
            *p = s->next;
            break;
        }
    SDL_UnlockMutex(a->lock);
    free(s->data);
    free(s);
}

/* a part of the ring for writing: up to the end, and the rest from the start */
int plat_sound_lock(PlatSound s, uint32_t pos, uint32_t n, void **p1, uint32_t *n1, void **p2, uint32_t *n2)
{
    if (s->primary || pos >= s->bytes || n > s->bytes)
        return 0;
    *p1 = s->data + pos;
    *n1 = n <= s->bytes - pos ? n : s->bytes - pos;
    *p2 = n > *n1 ? s->data : NULL;
    *n2 = n - *n1;
    return 1;
}

void plat_sound_unlock(PlatSound s, void *p1, uint32_t n1, void *p2, uint32_t n2) { (void)s, (void)p1, (void)n1, (void)p2, (void)n2; }

int plat_sound_play(PlatSound s, int loop)
{
    SDL_LockMutex(s->audio->lock);
    s->playing = 1;
    s->loop = loop;
    SDL_UnlockMutex(s->audio->lock);
    return 1;
}

void plat_sound_stop(PlatSound s)
{
    SDL_LockMutex(s->audio->lock);
    s->playing = 0;
    SDL_UnlockMutex(s->audio->lock);
}

int plat_sound_playing(PlatSound s) { return s->primary ? 1 : s->playing; }

int plat_sound_position(PlatSound s, uint32_t *play)
{
    if (s->primary)
        return 0;
    SDL_LockMutex(s->audio->lock);
    *play = (uint32_t)s->pos * s->f.align;
    SDL_UnlockMutex(s->audio->lock);
    return 1;
}

void plat_sound_set_position(PlatSound s, uint32_t pos)
{
    if (s->primary || pos >= s->bytes)
        return;
    SDL_LockMutex(s->audio->lock);
    s->pos = pos / s->f.align;
    SDL_UnlockMutex(s->audio->lock);
}

int plat_sound_set_volume(PlatSound s, int32_t v)
{
    if (v > 0 || v < -10000)
        return 0;
    s->volume = v;
    return 1;
}

int plat_sound_volume(PlatSound s, int32_t *v)
{
    *v = s->volume;
    return 1;
}

int plat_sound_set_pan(PlatSound s, int32_t pan)
{
    if (pan > 10000 || pan < -10000)
        return 0;
    s->pan = pan;
    return 1;
}

int plat_sound_pan(PlatSound s, int32_t *pan)
{
    *pan = s->pan;
    return 1;
}

int plat_sound_set_frequency(PlatSound s, uint32_t hz)
{
    if (s->primary || (hz && (hz < 100 || hz > 200000)))
        return 0;
    s->freq = hz; /* (0: the format's own) */
    return 1;
}

int plat_sound_frequency(PlatSound s, uint32_t *hz)
{
    *hz = s->freq ? s->freq : s->f.rate;
    return 1;
}
