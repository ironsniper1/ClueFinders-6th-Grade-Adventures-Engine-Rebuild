/* NFNT bitmap fonts (the game's font resources, 4100-4114 in COMPRE): a Mac font record converted
 * for the PC, its 13-word header little-endian, the 1-bit strike as is, then the location table and
 * the offset/width table (offset byte first). Decoded as in cf5\decomp\tools\NfntTool.cs. */
#ifndef CF6_NFNT_H
#define CF6_NFNT_H

#include <stddef.h>
#include <stdint.h>
#include "trinket.h"

typedef struct {
    int first, last, kern_max, height, ascent, descent, leading, row_bytes;
    const uint8_t *strike;
    const uint8_t *loc;   /* (last - first + 3) words */
    const uint8_t *ow;    /* (last - first + 3) words */
    void *data;           /* the resource, owned */
} nfnt;

int  nfnt_init(nfnt *f, void *data, size_t size);  /* takes data; 0 on success */
void nfnt_free(nfnt *f);
int  nfnt_text_width(const nfnt *f, const char *s, size_t n);
/* draws n characters with the pen at (x, baseline) in colour c, clipped to clip; returns the advance */
int  nfnt_draw(const nfnt *f, uint8_t *fb, const rect *clip, int x, int baseline, const char *s, size_t n, uint8_t c);

#endif
