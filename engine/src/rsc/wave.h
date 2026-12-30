/* WAVE resources: RIFF PCM (the game's are 8-bit mono 22050 Hz). Engine side: OMWaveSound. */
#ifndef CF6_WAVE_H
#define CF6_WAVE_H

#include <stdint.h>
#include <stddef.h>

typedef struct {
    int rate, channels, bits;
    const uint8_t *samples;  /* points into the resource data */
    size_t bytes;
} wave_info;

int wave_parse(wave_info *w, const void *data, size_t size);  /* 0 on success (PCM only) */

#endif
