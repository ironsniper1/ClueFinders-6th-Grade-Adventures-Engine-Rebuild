#include "soundbank.h"
#include "mixer.h"
#include "../rsc/wave.h"
#include <stdio.h>
#include <stdlib.h>

#define MAX_ARCHIVES 8
#define MAX_SOUNDS   48

typedef struct { int id; uint8_t *raw; const uint8_t *pcm; size_t frames; unsigned last_use; } cached;  /* pcm lies in raw */

static const ne_archive *archives[MAX_ARCHIVES];
static int narchives;
static cached cache[MAX_SOUNDS];
static int ncached;
static unsigned use_clock;

void soundbank_add_archive(const ne_archive *a)
{
    if (narchives < MAX_ARCHIVES) archives[narchives++] = a;
}

void soundbank_clear(void)
{
    for (int i = 0; i < ncached; i++) mixer_stop_tag(cache[i].id), free(cache[i].raw);
    ncached = 0;
    narchives = 0;
}

static void *(*finder)(const char *type, int id, size_t *size);

void soundbank_set_finder(void *(*find)(const char *type, int id, size_t *size)) { finder = find; }

void soundbank_flush_except(int keep)
{
    int n = 0;
    for (int i = 0; i < ncached; i++) {
        if (cache[i].id == keep) { cache[n++] = cache[i]; continue; }
        mixer_stop_tag(cache[i].id);
        free(cache[i].raw);
    }
    ncached = n;
}

/* Reads one WAVE. Its samples are played from where they are: the game's are 8-bit mono at MIXER_RATE, but for
 * one at half that (each of its samples is then repeated). */
static int load(int id, cached *c)
{
    for (int i = 0; i < (finder ? 1 : narchives); i++) {
        const ne_entry *e = NULL;
        wave_info w;
        uint8_t *raw;
        size_t len = 0;
        if (finder) raw = finder("WAVE", id, &len);
        else if ((e = ne_find(archives[i], "WAVE", (uint16_t)id)) != NULL) { raw = ne_load(archives[i], e); len = e->length; }
        else raw = NULL;
        if (!raw) continue;
        if (wave_parse(&w, raw, len) == 0 && w.bits == 8 && w.channels == 1 && w.bytes > 0) {
            c->raw = raw;
            c->pcm = w.samples;
            c->frames = w.bytes;
            if (w.rate == MIXER_RATE) return 0;
            if (w.rate * 2 == MIXER_RATE && (c->raw = malloc(w.bytes * 2)) != NULL) {
                for (size_t k = 0; k < w.bytes; k++) c->raw[2 * k] = c->raw[2 * k + 1] = w.samples[k];
                c->pcm = c->raw;
                c->frames *= 2;
                free(raw);
                return 0;
            }
        }
        printf("cf6: WAVE %d has a form that is not supported\n", id);
        free(raw);
    }
    return -1;
}

const uint8_t *soundbank_pcm(int id, size_t *frames)
{
    for (int i = 0; i < ncached; i++)
        if (cache[i].id == id) { *frames = cache[i].frames; return cache[i].pcm; }
    return NULL;
}

int soundbank_play(int id)
{
    return soundbank_play_ex(id, 100, 0);
}

int soundbank_play_ex(int id, int volume, int loop)
{
    cached *c = NULL;
    for (int i = 0; i < ncached; i++)
        if (cache[i].id == id) { c = &cache[i]; break; }
    if (!c) {
        cached got = { 0 };
        if (load(id, &got) != 0) {
            printf("cf6: WAVE %d not found\n", id);
            return -1;
        }
        if (ncached < MAX_SOUNDS) {
            c = &cache[ncached++];
        } else {
            /* evict the least recently used sound that is not playing */
            for (int i = 0; i < ncached; i++)
                if (!mixer_busy(cache[i].id) && (!c || cache[i].last_use < c->last_use)) c = &cache[i];
            if (!c) { free(got.raw); return -1; }
            free(c->raw);
        }
        *c = got;
        c->id = id;
    }
    c->last_use = ++use_clock;
    return mixer_play_ex(c->pcm, c->frames, id, volume, loop);
}
