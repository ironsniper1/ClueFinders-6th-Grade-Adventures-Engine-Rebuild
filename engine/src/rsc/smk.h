/* Smacker (SMK2) movies: what the game gets from SMACKW32.DLL. Frames are read from the file one at a time. */
#ifndef CF6_SMK_H
#define CF6_SMK_H

#include <stdint.h>
#include <stddef.h>

typedef struct smk smk;

smk *smk_open(const char *path);  /* NULL if it can't be read or is not an SMK2 movie */
void smk_close(smk *s);

int  smk_width(const smk *s);
int  smk_height(const smk *s);
int  smk_frames(const smk *s);
/* when frame n is due, in microseconds from the first */
uint64_t smk_frame_us(const smk *s, int n);

/* Decodes the next frame into the picture, or what smk_work left of it; its number, or -1 at the end or on
 * an error. */
int  smk_next(smk *s);
/* A small part of the next frame, one or two milliseconds on the PS2: 1 when it is ready (smk_next then only
 * gives its number), 0 while more is to do, SMK_WAITING if the file's next piece has not come yet, -1 as smk_next. The picture, palette and sound of the frame before
 * are overwritten from the first call on. */
#define SMK_WAITING 2
int  smk_work(smk *s);
const uint8_t *smk_picture(const smk *s);       /* width * height palette indexes */
const uint8_t *smk_palette(const smk *s);       /* 256 * r, g, b */
int  smk_palette_changed(const smk *s);         /* the frame just decoded brought a new palette */

/* The sound that came with the frame just decoded (track 0): signed 16-bit, `*frames` per channel. */
const int16_t *smk_audio(const smk *s, size_t *frames, int *channels, int *rate);

#endif
