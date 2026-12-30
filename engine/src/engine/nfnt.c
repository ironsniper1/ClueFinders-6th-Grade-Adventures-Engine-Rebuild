#include "nfnt.h"
#include <stdlib.h>

static int s16(const uint8_t *p) { return (int16_t)(p[0] | p[1] << 8); }

int nfnt_init(nfnt *f, void *data, size_t size)
{
    const uint8_t *b = data;
    int n, strike_len, ow_tloc;
    size_t loc, ow;
    if (!data || size < 26) return -1;
    f->data = data;
    f->first = s16(b + 2);
    f->last = s16(b + 4);
    f->kern_max = s16(b + 8);
    f->height = s16(b + 14);
    ow_tloc = s16(b + 16) & 0xffff;
    f->ascent = s16(b + 18);
    f->descent = s16(b + 20);
    f->leading = s16(b + 22);
    f->row_bytes = s16(b + 24) * 2;
    if (f->last < f->first || f->height <= 0 || f->row_bytes <= 0) return -1;
    strike_len = f->row_bytes * f->height;
    n = f->last - f->first + 3;
    loc = 26 + (size_t)strike_len;
    ow = loc + (size_t)n * 2;
    /* owTLoc: the word offset from its own field to the offset/width table */
    if (16 + (size_t)ow_tloc * 2 != ow && 16 + (size_t)ow_tloc * 2 + (size_t)n * 2 <= size) ow = 16 + (size_t)ow_tloc * 2;
    if (ow + (size_t)n * 2 > size) return -1;
    f->strike = b + 26;
    f->loc = b + loc;
    f->ow = b + ow;
    return 0;
}

void nfnt_free(nfnt *f) { free(f->data); f->data = NULL; }

/* the glyph for c (the missing glyph past the range or where the table says 0xFFFF) */
static int glyph(const nfnt *f, unsigned char c, int *sx, int *w, int *off, int *adv)
{
    int i = c - f->first, n = f->last - f->first + 1, ow;
    if (c < f->first || c > f->last) i = n;
    ow = f->ow[i * 2] << 8 | f->ow[i * 2 + 1];
    if (ow == 0xffff) {
        if (i == n) return 0;
        i = n;
        ow = f->ow[i * 2] << 8 | f->ow[i * 2 + 1];
        if (ow == 0xffff) return 0;
    }
    *sx = s16(f->loc + i * 2) & 0xffff;
    *w = (s16(f->loc + i * 2 + 2) & 0xffff) - *sx;
    *off = (ow >> 8) + f->kern_max;
    *adv = ow & 0xff;
    return 1;
}

int nfnt_text_width(const nfnt *f, const char *s, size_t n)
{
    int w = 0, sx, gw, off, adv;
    for (size_t k = 0; k < n; k++) if (glyph(f, (unsigned char)s[k], &sx, &gw, &off, &adv)) w += adv;
    return w;
}

int nfnt_draw(const nfnt *f, uint8_t *fb, const rect *clip, int x, int baseline, const char *s, size_t n, uint8_t c)
{
    int pen = x, sx, gw, off, adv;
    for (size_t k = 0; k < n; k++) {
        if (!glyph(f, (unsigned char)s[k], &sx, &gw, &off, &adv)) continue;
        for (int yy = 0; yy < f->height; yy++) {
            int py = baseline - f->ascent + yy;
            const uint8_t *row = f->strike + yy * f->row_bytes;
            if (py < clip->y0 || py >= clip->y1) continue;
            for (int xx = 0; xx < gw; xx++) {
                int bx = sx + xx, px = pen + off + xx;
                if (px < clip->x0 || px >= clip->x1) continue;
                if (row[bx >> 3] & (0x80 >> (bx & 7))) fb[py * CF6_SCREEN_W + px] = c;
            }
        }
        pen += adv;
    }
    return pen - x;
}
