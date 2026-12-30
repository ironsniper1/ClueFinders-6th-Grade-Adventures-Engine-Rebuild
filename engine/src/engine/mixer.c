#include "mixer.h"
#include "../platform/platform.h"
#include <stdlib.h>
#include <string.h>

typedef struct {
    const uint8_t *pcm;  /* 8-bit unsigned */
    size_t frames, pos;
    int tag;
    int volume;  /* 0..256 */
    int loop;
    int paused;
} voice;

#define STREAM_FRAMES 65536u  /* a power of 2: the positions run on and wrap */
static struct { int16_t *ring; unsigned head, tail; int channels, paused; } stream;

static voice voices[MIXER_VOICES];
#define OUT_FRAMES 2048
static int16_t out[OUT_FRAMES * 2];
static int32_t mix[OUT_FRAMES];
static int ready;
static unsigned long written;

unsigned long mixer_frames_written(void) { return written; }

int mixer_init(void)
{
    memset(voices, 0, sizeof voices);
    ready = plat_audio_open(MIXER_RATE, 2) == 0;
    return ready ? 0 : -1;
}

static int scale(int volume) { return (volume < 0 ? 0 : volume > 100 ? 100 : volume) * 256 / 100; }

int mixer_play_ex(const uint8_t *pcm, size_t frames, int tag, int volume, int loop)
{
    if (!pcm || !frames) return -1;
    for (int i = 0; i < MIXER_VOICES; i++)
        if (!voices[i].pcm) {
            voices[i].frames = frames;
            voices[i].pos = 0;
            voices[i].tag = tag;
            voices[i].volume = scale(volume);
            voices[i].loop = loop;
            voices[i].paused = 0;
            voices[i].pcm = pcm;
            return i;
        }
    return -1;
}

int mixer_play(const uint8_t *pcm, size_t frames, int tag)
{
    return mixer_play_ex(pcm, frames, tag, 100, 0);
}

void mixer_stop_tag(int tag)
{
    for (int i = 0; i < MIXER_VOICES; i++)
        if (voices[i].pcm && voices[i].tag == tag) voices[i].pcm = NULL;
}

void mixer_stop_all_but(int tag)
{
    for (int i = 0; i < MIXER_VOICES; i++)
        if (voices[i].pcm && voices[i].tag != tag) voices[i].pcm = NULL;
}

int mixer_busy(int tag)
{
    for (int i = 0; i < MIXER_VOICES; i++)
        if (voices[i].pcm && voices[i].tag == tag) return 1;
    return 0;
}

void mixer_pause_tag(int tag, int pause)
{
    for (int i = 0; i < MIXER_VOICES; i++) if (voices[i].pcm && voices[i].tag == tag) voices[i].paused = pause;
}

void mixer_set_volume(int tag, int volume)
{
    for (int i = 0; i < MIXER_VOICES; i++) if (voices[i].pcm && voices[i].tag == tag) voices[i].volume = scale(volume);
}

static voice *voice_of(int i, int tag)
{
    return i >= 0 && i < MIXER_VOICES && voices[i].pcm && voices[i].tag == tag ? &voices[i] : NULL;
}

void mixer_stop_voice(int i, int tag) { voice *v = voice_of(i, tag); if (v) v->pcm = NULL; }
void mixer_pause_voice(int i, int tag, int pause) { voice *v = voice_of(i, tag); if (v) v->paused = pause; }

void mixer_pause_all(int pause)
{
    for (int i = 0; i < MIXER_VOICES; i++) if (voices[i].pcm) voices[i].paused = pause;
}

int mixer_stream_open(int rate, int channels)
{
    if (rate != MIXER_RATE || channels < 1 || channels > 2) return -1;
    if (!stream.ring && !(stream.ring = malloc(STREAM_FRAMES * 2 * sizeof *stream.ring))) return -1;
    stream.head = stream.tail = 0;
    stream.channels = channels;
    stream.paused = 0;
    return 0;
}

void mixer_stream_write(const int16_t *pcm, size_t frames)
{
    if (!stream.ring) return;
    for (; frames && stream.head - stream.tail < STREAM_FRAMES; frames--, pcm += stream.channels) {
        int16_t *q = stream.ring + 2 * (stream.head++ & (STREAM_FRAMES - 1));
        q[0] = pcm[0];
        q[1] = pcm[stream.channels - 1];
    }
}

uint32_t mixer_stream_ms(void) { return (uint32_t)((uint64_t)stream.tail * 1000u / MIXER_RATE); }

void mixer_stream_pause(int pause) { stream.paused = pause; }

void mixer_stream_close(void)
{
    free(stream.ring);
    memset(&stream, 0, sizeof stream);
}

static inline int16_t clip16(int32_t v) { return (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v); }

void mixer_update(void)
{
    int active = 0, n;
    if (!ready) return;
    for (int i = 0; i < MIXER_VOICES; i++) active |= voices[i].pcm && !voices[i].paused;
    active |= stream.head != stream.tail && !stream.paused;
    if (!active) return;

    /* fill whatever audsrv has room for, up to one buffer */
    n = plat_audio_room();
    if (n > OUT_FRAMES) n = OUT_FRAMES;
    if (n <= 0) return;

    memset(mix, 0, (size_t)n * sizeof *mix);
    for (int i = 0; i < MIXER_VOICES; i++) {
        voice *v = &voices[i];
        if (!v->pcm || v->paused) continue;
        for (int k = 0; k < n; ) {
            size_t left = v->frames - v->pos;
            int m = left < (size_t)(n - k) ? (int)left : n - k;
            const uint8_t *q = v->pcm + v->pos;
            int32_t *d = mix + k;
            const int volume = v->volume;  /* 256: a sample's 8 bits become the high ones of 16 */
            for (int j = 0; j < m; j++) d[j] += (q[j] - 128) * volume;
            k += m;
            v->pos += (size_t)m;
            if (v->pos >= v->frames) {
                if (!v->loop) { v->pcm = NULL; break; }
                v->pos = 0;
            }
        }
    }
    {
        int m = 0, k = 0;
        if (!stream.paused) m = stream.head - stream.tail < (unsigned)n ? (int)(stream.head - stream.tail) : n;
        for (; k < m; k++) {
            const int16_t *q = stream.ring + 2 * (stream.tail++ & (STREAM_FRAMES - 1));
            out[2 * k] = clip16(mix[k] + q[0]);
            out[2 * k + 1] = clip16(mix[k] + q[1]);
        }
        for (; k < n; k++) out[2 * k] = out[2 * k + 1] = clip16(mix[k]);
    }
    written += (unsigned long)plat_audio_write(out, (size_t)n);
}
