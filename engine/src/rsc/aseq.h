/* ASEQ animations (sequence steps + RLE cels) and RRGB palettes.
 * Format from original\decomp\tools\AseqTool.cs; engine side is OMAnimation (decomp: OMAnimation::processFrame). */
#ifndef CF6_ASEQ_H
#define CF6_ASEQ_H

#include <stdint.h>
#include <stddef.h>
#include "../platform/platform.h"

typedef struct {
    const uint8_t *data;
    size_t   size;
    int      big_endian;  /* byte 5: 1 = Mac-authored */
    int      fps;
    int      seq_count, cel_count;
    size_t   cel_base;    /* cel offsets are relative to the end of the step tables */
} aseq;

typedef struct { int width, height; size_t offset; int type; } aseq_cel;

/* One sequence step. cel >= 0 shows that cel; negative values are commands (see engine/anim.c):
 * -1 end, -2 loop, -4 pause, -101 sound `extra`, <= -500 script event. x, y offset the cel. */
typedef struct { int x, y, cel, extra; } aseq_step;

typedef struct { int x0, y0, x1, y1; } aseq_clip;  /* half-open: x0 <= x < x1 */

int aseq_parse(aseq *a, const void *data, size_t size);        /* 0 on success */
int aseq_cel_info(const aseq *a, int index, aseq_cel *out);    /* 0 on success */

/* Registration point of sequence `seq`: where the animation sits on screen. */
void aseq_seq_reg(const aseq *a, int seq, int *x, int *y);
int  aseq_step_count(const aseq *a, int seq);
int  aseq_get_step(const aseq *a, int seq, int k, aseq_step *out);  /* 0 on success */

/* Draws cel `index` into an 8-bit destination with its top-left at (x, y), clipped to the destination
 * and to `clip` if given; skipped (transparent) pixels are left alone. */
int aseq_draw_cel(const aseq *a, int index, uint8_t *dst, int dst_w, int dst_h, int x, int y, const aseq_clip *clip);

/* The same without a clip, in parts: *pos starts as zeroes and keeps the place. Stops after about `bytes` of the
 * cel's data; 1 when the cel is complete, 0 if there is more. */
typedef struct { size_t at; int px, y; } aseq_pos;
int aseq_draw_part(const aseq *a, int index, uint8_t *dst, int dst_w, int dst_h, aseq_pos *pos, size_t bytes);

/* 1 if pixel (x, y) of the cel, relative to its top-left, is opaque (OMAnimation::visiblePixel). */
int aseq_cel_opaque_at(const aseq *a, int index, int x, int y);

/* the whole cel: its pixels, and 1 in mask where it is opaque (width * height bytes each, cleared by the caller) */
int aseq_decode_cel(const aseq *a, int index, uint8_t *pix, uint8_t *mask);

/* the z a sequence starts at: the last byte of its registration entry */
int aseq_seq_z(const aseq *a, int seq);

/* RRGB: 256 x (u16 R, u16 G, u16 B) big-endian; the high byte is the 8-bit value. */
void rrgb_to_palette(const void *data, size_t size, plat_rgb out[256]);

/* What the original puts on the screen for a palette. wide: how it widens a component to 16 bits, 256 for
 * an RRGB (the byte is the high one), 257 for a Smacker movie's (the byte twice). */
void palette_to_screen(plat_rgb pal[256], unsigned wide);

#endif
