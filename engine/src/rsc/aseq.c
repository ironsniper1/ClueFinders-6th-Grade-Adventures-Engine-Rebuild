#include "aseq.h"
#include <string.h>

static int s16(const aseq *a, size_t o)
{
    const uint8_t *b = a->data + o;
    return (int16_t)(a->big_endian ? (b[0] << 8 | b[1]) : (b[0] | b[1] << 8));
}

static int32_t s32(const aseq *a, size_t o)
{
    const uint8_t *b = a->data + o;
    return a->big_endian ? (int32_t)((uint32_t)b[0] << 24 | (uint32_t)b[1] << 16 | (uint32_t)b[2] << 8 | b[3])
                         : (int32_t)((uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24);
}

/* The last answers of aseq_cel_opaque_at: with the pointer at rest the same pixels are asked for in every frame. */
#define HITS 8
static struct { const uint8_t *data; int index, x, y, opaque; } hits[HITS];
static unsigned next_hit;

int aseq_parse(aseq *a, const void *data, size_t size)
{
    size_t p;
    memset(a, 0, sizeof *a);
    memset(hits, 0, sizeof hits);  /* a new file may lie where a freed one was */
    a->data = data;
    a->size = size;
    if (size < 10) return -1;
    a->big_endian = a->data[5] != 0;
    a->seq_count = s16(a, 0);
    a->cel_count = s16(a, 2);
    a->fps = a->data[4];
    if (a->seq_count < 0 || a->cel_count < 0 || 10 + 4 * (size_t)(a->seq_count + a->cel_count) > size) return -1;

    /* cel offset table, then one 4-byte registration entry per sequence, then each sequence's steps */
    p = 10 + 4 * (size_t)a->cel_count + 4 * (size_t)a->seq_count;
    for (int i = 0; i < a->seq_count; i++) {
        if (p + 2 > size) return -1;
        p += 2 + 8 * (size_t)s16(a, p);
    }
    if (p > size) return -1;
    a->cel_base = p;
    return 0;
}

int aseq_cel_info(const aseq *a, int index, aseq_cel *out)
{
    size_t o;
    if (index < 0 || index >= a->cel_count) return -1;
    o = a->cel_base + (size_t)s32(a, 10 + 4 * (size_t)index);
    if (o + 6 > a->size) return -1;
    /* the type word is raw bytes ("04 00", sometimes "00 04"); width and height follow the file's byte order */
    out->type = a->data[o] ? a->data[o] : a->data[o + 1];
    out->width = s16(a, o + 2);
    out->height = s16(a, o + 4);
    out->offset = o + 6;
    if ((out->type != 4 && out->type != 0) || out->width <= 0 || out->height <= 0) return -1;
    return 0;
}

/* start of sequence `seq`'s step list (a u16 count, then 8-byte steps) */
static size_t seq_steps_offset(const aseq *a, int seq)
{
    size_t p = 10 + 4 * (size_t)a->cel_count + 4 * (size_t)a->seq_count;
    for (int i = 0; i < seq; i++) p += 2 + 8 * (size_t)s16(a, p);
    return p;
}

void aseq_seq_reg(const aseq *a, int seq, int *x, int *y)
{
    const uint8_t *b = a->data + 10 + 4 * (size_t)a->cel_count + 4 * (size_t)seq;
    int rx = b[0] + ((b[2] & 0x0f) << 8), ry = b[1] + ((b[2] & 0xf0) << 4);
    /* packed 12-bit values; above 0x800 they are negative */
    if (rx > 0x800) rx = 0x800 - rx;
    if (ry > 0x800) ry = 0x800 - ry;
    *x = rx;
    *y = ry;
}

int aseq_step_count(const aseq *a, int seq)
{
    if (seq < 0 || seq >= a->seq_count) return 0;
    return s16(a, seq_steps_offset(a, seq));
}

int aseq_get_step(const aseq *a, int seq, int k, aseq_step *out)
{
    size_t p;
    if (k < 0 || k >= aseq_step_count(a, seq)) return -1;
    p = seq_steps_offset(a, seq) + 2 + 8 * (size_t)k;
    out->x = s16(a, p);
    out->y = s16(a, p + 2);
    out->cel = s16(a, p + 4);
    out->extra = s16(a, p + 6);
    return 0;
}

/* A cel's RLE, row after row: FF c n = n pixels of colour c; 00 n = skip n (transparent); k = k literal bytes.
 * A run may go on into the next rows. */

/* n pixels of one row, clipped: copied from src, or all of one colour if src is NULL */
static void put_clipped(uint8_t *row, const aseq_clip *clip, int px, int n, const uint8_t *src, uint8_t color)
{
    int x0 = px < clip->x0 ? clip->x0 : px, x1 = px + n > clip->x1 ? clip->x1 : px + n;
    if (x0 >= x1) return;
    if (src) memcpy(row + x0, src + (x0 - px), (size_t)(x1 - x0));
    else memset(row + x0, color, (size_t)(x1 - x0));
}

/* The dithered full-screen cels (IBA's river, 10001) have over 40000 runs of a few pixels, 8 times a second:
 * the time goes into the runs, not the pixels, so the short ones are written in place. */
static int draw_cel(const aseq *a, int index, uint8_t *dst, int dst_w, const aseq_clip *clip, int x, int y, aseq_pos *part, size_t bytes)
{
    aseq_cel c;
    const uint8_t *end = a->data + a->size, *stop = end, *p;
    const int cx0 = clip->x0, cx1 = clip->x1;
    int px = x, right, bottom;
    uint8_t *row;  /* the row being drawn, NULL while it is above the clip */

    if (aseq_cel_info(a, index, &c) != 0) return -1;
    p = a->data + c.offset;
    right = x + c.width;
    bottom = y + c.height < clip->y1 ? y + c.height : clip->y1;
    if (part) {
        if (part->at) { p = a->data + part->at; px = part->px; y = part->y; }
        if ((size_t)(end - p) > bytes) stop = p + bytes;
    }
    row = y >= clip->y0 && y < bottom ? dst + y * dst_w : NULL;

#define NEXT_ROW() do { px -= c.width; y++; row = y >= clip->y0 && y < bottom ? dst + y * dst_w : NULL; } while (0)

    while (y < bottom && p < stop) {
        int t = *p++, n;
        const uint8_t *src;
        uint8_t color;
        if (t == 0x00) {
            if (p >= end) break;
            px += *p++;
            while (px >= right) NEXT_ROW();
            continue;
        }
        if (t == 0xff) {
            if (end - p < 2) return -1;
            color = p[0];
            n = p[1];
            src = NULL;
            p += 2;
        } else {
            if (end - p < t) return -1;
            color = 0;
            n = t;
            src = p;
            p += t;
        }
        if (px + n < right) {
            /* nearly every run: it ends inside its row */
            if (row) {
                if (n <= 8 && px >= cx0 && px + n <= cx1) {
                    uint8_t *d = row + px, *e = d + n;
                    if (src) while (d < e) *d++ = *src++;
                    else while (d < e) *d++ = color;
                } else {
                    put_clipped(row, clip, px, n, src, color);
                }
            }
            px += n;
            continue;
        }
        while (n > 0) {
            int m = right - px < n ? right - px : n;
            if (row) put_clipped(row, clip, px, m, src, color);
            if (src) src += m;
            n -= m;
            px += m;
            if (px >= right) NEXT_ROW();
        }
    }
#undef NEXT_ROW
    if (part) { part->at = (size_t)(p - a->data); part->px = px; part->y = y; }
    return part && y < bottom && p < end;
}

int aseq_draw_part(const aseq *a, int index, uint8_t *dst, int dst_w, int dst_h, aseq_pos *pos, size_t bytes)
{
    aseq_clip c = { 0, 0, dst_w, dst_h };
    int r = draw_cel(a, index, dst, dst_w, &c, 0, 0, pos, bytes);
    return r < 0 ? 1 : !r;
}

/* whether pixel q (row by row) of a cel is opaque */
static int opaque_at(const aseq *a, const aseq_cel *c, long q)
{
    const uint8_t *end = a->data + a->size, *p = a->data + c->offset;
    long o = 0;
    while (p < end) {
        int t = *p++, n;
        if (t == 0x00) {
            if (p >= end) break;
            o += *p++;
            if (q < o) return 0;
            continue;
        }
        n = t == 0xff ? (end - p >= 2 ? p[1] : 0) : t;
        o += n;
        if (q < o) return 1;
        p += t == 0xff ? 2 : t;
    }
    return 0;
}

int aseq_draw_cel(const aseq *a, int index, uint8_t *dst, int dst_w, int dst_h, int x, int y, const aseq_clip *clip)
{
    aseq_clip c = { 0, 0, dst_w, dst_h };
    if (clip) {
        if (clip->x0 > c.x0) c.x0 = clip->x0;
        if (clip->y0 > c.y0) c.y0 = clip->y0;
        if (clip->x1 < c.x1) c.x1 = clip->x1;
        if (clip->y1 < c.y1) c.y1 = clip->y1;
    }
    if (c.x0 >= c.x1 || c.y0 >= c.y1) return 0;
    return draw_cel(a, index, dst, dst_w, &c, x, y, NULL, 0);
}

int aseq_cel_opaque_at(const aseq *a, int index, int x, int y)
{
    aseq_cel c;
    int k;
    if (aseq_cel_info(a, index, &c) != 0 || x < 0 || y < 0 || x >= c.width || y >= c.height) return 0;
    for (k = 0; k < HITS; k++)
        if (hits[k].data == a->data && hits[k].index == index && hits[k].x == x && hits[k].y == y) return hits[k].opaque;
    k = next_hit++ % HITS;
    hits[k].data = a->data;
    hits[k].index = index;
    hits[k].x = x;
    hits[k].y = y;
    return hits[k].opaque = opaque_at(a, &c, (long)y * c.width + x);
}

int aseq_decode_cel(const aseq *a, int index, uint8_t *pix, uint8_t *mask)
{
    aseq_cel c;
    const uint8_t *end = a->data + a->size, *p;
    size_t at = 0, all;
    if (aseq_cel_info(a, index, &c) != 0) return -1;
    p = a->data + c.offset;
    all = (size_t)c.width * (size_t)c.height;
    while (p < end && at < all) {
        size_t n = *p++;
        if (n == 0) {
            if (p >= end) break;
            at += *p++;
        } else if (n == 0xff) {
            if (end - p < 2) break;
            n = p[1] < all - at ? p[1] : all - at;
            memset(pix + at, p[0], n);
            memset(mask + at, 1, n);
            at += n;
            p += 2;
        } else {
            size_t m = n < all - at ? n : all - at;
            if ((size_t)(end - p) < n) break;
            memcpy(pix + at, p, m);
            memset(mask + at, 1, m);
            at += n;
            p += n;
        }
    }
    return 0;
}

int aseq_seq_z(const aseq *a, int seq)
{
    return a->data[10 + 4 * (size_t)a->cel_count + 4 * (size_t)seq + 3];
}

void rrgb_to_palette(const void *data, size_t size, plat_rgb out[256])
{
    const uint8_t *d = data;
    for (int i = 0; i < 256; i++) {
        size_t o = (size_t)i * 6;
        if (o + 5 < size) {
            out[i].r = d[o];
            out[i].g = d[o + 2];
            out[i].b = d[o + 4];
        } else {
            out[i].r = 0xff; out[i].g = 0; out[i].b = 0xff;  /* missing entry: magenta */
        }
    }
}

void palette_to_screen(plat_rgb pal[256], unsigned wide)
{
    /* OMCanvasSetDefaultPalette: the first and last ten entries are always the Windows colours. The files have
     * the Macintosh order there: 0 is white and 255 black. */
    static const plat_rgb first[10] = { { 0, 0, 0 }, { 0x80, 0, 0 }, { 0, 0x80, 0 }, { 0x80, 0x80, 0 }, { 0, 0, 0x80 },
        { 0x80, 0, 0x80 }, { 0, 0x80, 0x80 }, { 0xc0, 0xc0, 0xc0 }, { 0xc0, 0xdc, 0xc0 }, { 0xa4, 0xc8, 0xf0 } };
    static const plat_rgb last[10] = { { 0xff, 0xfb, 0xf0 }, { 0xa0, 0xa0, 0xa4 }, { 0x80, 0x80, 0x80 }, { 0xff, 0, 0 },
        { 0, 0xff, 0 }, { 0xff, 0xff, 0 }, { 0, 0, 0xff }, { 0xff, 0, 0xff }, { 0, 0xff, 0xff }, { 0xff, 0xff, 0xff } };

    /* palette_FadeStep: 0.13 more HSV value, 1 at most. The hue and saturation stay, so all three components
     * grow by the same factor. In whole numbers this gives the engine's bytes for each of the 2^24 colours. */
    for (int i = 10; i < 246; i++) {
        plat_rgb *c = &pal[i];
        unsigned max = c->r > c->g ? c->r : c->g, v;
        if (c->b > max) max = c->b;
        v = max * wide * 100 + 851955;  /* in 1/100 of 1/65535 */
        if (v > 6553500) v = 6553500;
        if (!max) {
            c->r = c->g = c->b = (uint8_t)(v / 100 >> 8);
            continue;
        }
        c->r = (uint8_t)(c->r * v / (max * 100) >> 8);
        c->g = (uint8_t)(c->g * v / (max * 100) >> 8);
        c->b = (uint8_t)(c->b * v / (max * 100) >> 8);
        if (c->r == 0xff && c->g == 0xff && c->b == 0xff) c->r = c->g = c->b = 0xfe;
    }
    for (int i = 0; i < 10; i++) { pal[i] = first[i]; pal[246 + i] = last[i]; }
}
