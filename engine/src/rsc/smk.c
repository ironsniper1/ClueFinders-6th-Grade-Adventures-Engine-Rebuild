#include "smk.h"
#include "files.h"
#include "../platform/platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* the picture decoder's inner calls: inlined, so that the bits stay in registers */
#define INNER static inline __attribute__((always_inline))

/* ---------------------------------------------------------------- bits, lowest first */

typedef struct { const uint8_t *p, *end; uint64_t acc; int n; int over; } bits;

static void bits_init(bits *b, const uint8_t *p, size_t len) { b->p = p; b->end = p + len; b->acc = 0; b->n = 0; b->over = 0; }

/* keep at least 33 bits in the accumulator; past the end come zeros, and `over` counts them */
INNER void bits_fill(bits *b)
{
    if (b->n > 32) return;
    if (b->end - b->p >= 4) {
        uint32_t v;
        memcpy(&v, b->p, 4);  /* the PS2 and the PC are both little-endian */
        b->p += 4;
        b->acc |= (uint64_t)v << b->n;
        b->n += 32;
        return;
    }
    while (b->n <= 32) {
        if (b->p < b->end) b->acc |= (uint64_t)*b->p++ << b->n;
        else b->over++;
        b->n += 8;
    }
}
INNER void bits_drop(bits *b, int k) { b->acc >>= k; b->n -= k; }
static uint32_t bits_get(bits *b, int k)
{
    uint32_t v;
    bits_fill(b);
    v = (uint32_t)b->acc & ((1u << k) - 1);
    bits_drop(b, k);
    return v;
}
/* more than the accumulator could hold was read past the end */
static int bits_bad(const bits *b) { return b->over > 8; }

/* ---------------------------------------------------------------- Huffman trees
 * Nodes are in reading order: a branch's 0 side is the next node, its 1 side is at the index it holds. */

#define LEAF 0x80000000u
#define SLOT 0x40000000u  /* a leaf that stands for one of the three last values */

typedef struct {
    uint32_t *node;
    int n, cap;
    struct { uint32_t to; uint8_t len; } quick[256];  /* the first 8 bits at once */
    uint16_t last[3];
} tree;

static void tree_free(tree *t) { free(t->node); t->node = NULL; t->n = t->cap = 0; }

static int tree_add(tree *t, uint32_t v)
{
    if (t->n == t->cap) {
        int cap = t->cap ? t->cap * 2 : 512;
        uint32_t *p = realloc(t->node, (size_t)cap * sizeof *p);
        if (!p) return -1;
        t->node = p;
        t->cap = cap;
    }
    t->node[t->n] = v;
    return t->n++;
}

static void tree_index(tree *t)
{
    for (int i = 0; i < 256; i++) {
        uint32_t at = 0;
        int len = 0;
        while (len < 8 && !(t->node[at] & LEAF)) { at = (i >> len & 1) ? t->node[at] : at + 1; len++; }
        t->quick[i].to = t->node[at] & LEAF ? t->node[at] : at;
        t->quick[i].len = (uint8_t)len;
    }
}

INNER uint32_t tree_walk(const tree *t, bits *b)
{
    uint32_t to;
    int len;
    bits_fill(b);
    to = t->quick[b->acc & 255].to;
    len = t->quick[b->acc & 255].len;
    bits_drop(b, len);
    if (to & LEAF) return to;
    for (;;) {
        uint32_t v = t->node[to];
        if (v & LEAF) return v;
        if (!b->n) bits_fill(b);
        to = (b->acc & 1) ? v : to + 1;
        bits_drop(b, 1);
    }
}

static int byte_tree_part(tree *t, bits *b, int depth)
{
    int at, right;
    if (depth > 64 || t->n > 1024 || bits_bad(b)) return -1;
    if (!bits_get(b, 1)) return tree_add(t, LEAF | bits_get(b, 8));
    if ((at = tree_add(t, 0)) < 0 || byte_tree_part(t, b, depth + 1) < 0 || (right = byte_tree_part(t, b, depth + 1)) < 0) return -1;
    t->node[at] = (uint32_t)right;
    return at;
}

/* a tree of bytes; an absent one always gives 0 */
static int byte_tree(tree *t, bits *b)
{
    t->n = 0;
    if (bits_get(b, 1)) {
        if (byte_tree_part(t, b, 0) < 0) return -1;
        bits_get(b, 1);
    } else if (tree_add(t, LEAF) < 0) return -1;
    tree_index(t);
    return 0;
}

typedef struct { tree lo, hi; uint16_t esc[3]; } word_build;

static int word_tree_part(tree *t, bits *b, const word_build *w, int depth)
{
    int at, right;
    if (depth > 600 || t->n > 1 << 20 || bits_bad(b)) return -1;
    if (!bits_get(b, 1)) {
        uint32_t v = tree_walk(&w->lo, b) & 255;
        v |= (tree_walk(&w->hi, b) & 255) << 8;
        for (int i = 0; i < 3; i++) if (v == w->esc[i]) return tree_add(t, LEAF | SLOT | (uint32_t)i);
        return tree_add(t, LEAF | v);
    }
    if ((at = tree_add(t, 0)) < 0 || word_tree_part(t, b, w, depth + 1) < 0 || (right = word_tree_part(t, b, w, depth + 1)) < 0) return -1;
    t->node[at] = (uint32_t)right;
    return at;
}

/* a tree of 16-bit values, whose leaves are written with two byte trees */
static int word_tree(tree *t, bits *b)
{
    word_build *w;
    int r = -1;
    t->n = 0;
    if (!bits_get(b, 1)) {
        if (tree_add(t, LEAF) < 0) return -1;
        tree_index(t);
        return 0;
    }
    if (!(w = calloc(1, sizeof *w))) return -1;
    if (byte_tree(&w->lo, b) == 0 && byte_tree(&w->hi, b) == 0) {
        for (int i = 0; i < 3; i++) w->esc[i] = (uint16_t)bits_get(b, 16);
        if (word_tree_part(t, b, w, 0) >= 0) { bits_get(b, 1); tree_index(t); r = 0; }
    }
    tree_free(&w->lo);
    tree_free(&w->hi);
    free(w);
    return r;
}

INNER uint32_t word_get(tree *t, bits *b)
{
    uint32_t v = tree_walk(t, b);
    v = v & SLOT ? t->last[v & 3] : v & 0xffff;
    if (v != t->last[0]) { t->last[2] = t->last[1]; t->last[1] = t->last[0]; t->last[0] = (uint16_t)v; }
    return v;
}

/* ---------------------------------------------------------------- the movie */

enum { T_MMAP, T_MCLR, T_FULL, T_TYPE };

/* A frame is made in small steps (smk_work), so a game loop can spread one over the time until it is due. */
enum { S_START, S_READ, S_SOUND, S_PICTURE, S_READY, S_FAILED };
#define READ_STEP 16384
#define SOUND_STEP 4096    /* samples */
#define PICTURE_STEP 512   /* blocks */

struct smk {
    FILE *f;
    plat_ahead *ahead;  /* reads f in the background, or NULL */
    int wait;           /* smk_next: a frame is wanted now */
    int w, h, frames, at;
    uint32_t us10;                 /* frame time in 10 microseconds */
    uint32_t audio_rate[7], *size;
    uint8_t *type;
    tree t[4], at_tree[4];
    uint8_t *pic, *data;
    size_t data_cap;
    uint8_t pal[768];
    int pal_changed;
    int16_t *pcm;
    size_t pcm_cap, pcm_frames;
    int pcm_channels;

    /* the frame being made */
    int step;
    size_t got;                    /* bytes read */
    const uint8_t *video;          /* where its picture begins */
    bits b;
    size_t snd_at, snd_n;
    int stereo, wide, pred[2];
    int block, run;
    uint32_t type_word;
};

static uint32_t rd32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

int smk_width(const smk *s) { return s->w; }
int smk_height(const smk *s) { return s->h; }
int smk_frames(const smk *s) { return s->frames; }
uint64_t smk_frame_us(const smk *s, int n) { return (uint64_t)s->us10 * 10u * (uint64_t)n; }
const uint8_t *smk_picture(const smk *s) { return s->pic; }
const uint8_t *smk_palette(const smk *s) { return s->pal; }
int smk_palette_changed(const smk *s) { return s->pal_changed; }

const int16_t *smk_audio(const smk *s, size_t *frames, int *channels, int *rate)
{
    *frames = s->pcm_frames;
    *channels = s->pcm_channels;
    *rate = (int)(s->audio_rate[0] & 0xffffff);
    return s->pcm;
}

void smk_close(smk *s)
{
    if (!s) return;
    plat_ahead_close(s->ahead);
    if (s->f) fclose(s->f);
    for (int i = 0; i < 4; i++) { tree_free(&s->t[i]); tree_free(&s->at_tree[i]); }
    free(s->size);
    free(s->type);
    free(s->pic);
    free(s->data);
    free(s->pcm);
    free(s);
}

smk *smk_open(const char *path)
{
    uint8_t h[104], *b = NULL;
    uint32_t trees, n;
    int32_t rate;
    bits in;
    smk *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    if (!(s->f = file_open(path))) goto bad;
    if (fread(h, 1, sizeof h, s->f) != sizeof h || memcmp(h, "SMK2", 4) != 0) goto bad;
    s->w = (int)rd32(h + 4);
    s->h = (int)rd32(h + 8);
    s->frames = (int)rd32(h + 12);
    rate = (int32_t)rd32(h + 16);  /* > 0: milliseconds; < 0: 10 microseconds */
    s->us10 = rate > 0 ? (uint32_t)rate * 100u : rate < 0 ? (uint32_t)-rate : 10000u;
    trees = rd32(h + 52);
    for (int i = 0; i < 7; i++) s->audio_rate[i] = rd32(h + 72 + 4 * i);
    if (s->w <= 0 || s->h <= 0 || s->w > 2048 || s->h > 2048 || (s->w & 3) || (s->h & 3) || s->frames <= 0 || s->frames > 100000 || trees > 1 << 24) goto bad;
    n = (uint32_t)s->frames + (rd32(h + 20) & 1);  /* a ring frame, never shown */
    if (!(b = malloc(4u * n)) || fread(b, 4, n, s->f) != n) goto bad;
    if (!(s->size = malloc(4u * n)) || !(s->type = malloc(n)) || fread(s->type, 1, n, s->f) != n) goto bad;
    for (uint32_t i = 0; i < n; i++) s->size[i] = rd32(b + 4 * i) & ~3u;
    free(b);
    if (!(b = malloc(trees + 1u)) || fread(b, 1, trees, s->f) != trees) goto bad;
    bits_init(&in, b, trees);
    for (int i = 0; i < 4; i++) if (word_tree(&s->t[i], &in) != 0) goto bad;
    free(b);
    b = NULL;
    if (!(s->pic = calloc((size_t)s->w, (size_t)s->h))) goto bad;
    s->ahead = plat_ahead_open(s->f);
    return s;
bad:
    free(b);
    smk_close(s);
    return NULL;
}

/* new entries, runs kept from the last palette, and runs copied from elsewhere in it */
static void read_palette(smk *s, const uint8_t *p, const uint8_t *end)
{
    uint8_t old[768];
    int i = 0;
    memcpy(old, s->pal, sizeof old);
    while (i < 256 && p < end) {
        int c = *p++;
        if (c & 0x80) i += (c & 0x7f) + 1;
        else if (c & 0x40) {
            int from, n = (c & 0x3f) + 1;
            if (p >= end) break;
            for (from = *p++; n-- && i < 256 && from < 256; i++, from++) memcpy(s->pal + 3 * i, old + 3 * from, 3);
        } else {
            if (end - p < 2) break;
            s->pal[3 * i] = (uint8_t)(c << 2 | c >> 4);
            for (int k = 1; k < 3; k++) { c = *p++ & 0x3f; s->pal[3 * i + k] = (uint8_t)(c << 2 | c >> 4); }
            i++;
        }
    }
    s->pal_changed = 1;
}

/* the sound's head; its samples follow in sound_step, unless they are not packed */
static void sound_start(smk *s, const uint8_t *p, const uint8_t *end)
{
    uint32_t fl = s->audio_rate[0];
    size_t bytes, n;
    int stereo = fl >> 28 & 1, wide = fl >> 29 & 1;
    bits *b = &s->b;
    if (fl >> 31 & 1) {
        if (end - p < 4) return;
        bytes = rd32(p);
        p += 4;
    } else bytes = (size_t)(end - p);
    if (bytes > 1 << 22) return;
    n = bytes >> wide;  /* samples of all channels */
    if (n > s->pcm_cap) {
        int16_t *q = realloc(s->pcm, n * sizeof *q);
        if (!q) return;
        s->pcm = q;
        s->pcm_cap = n;
    }
    if (!(fl >> 31 & 1)) {
        for (size_t i = 0; i < n; i++) s->pcm[i] = wide ? (int16_t)(p[2 * i] | p[2 * i + 1] << 8) : (int16_t)((p[i] - 128) << 8);
    } else {
        /* the first value of each channel, then differences; 16-bit ones have a tree for each byte */
        bits_init(b, p, (size_t)(end - p));
        if (!bits_get(b, 1)) return;
        if ((int)bits_get(b, 1) != stereo || (int)bits_get(b, 1) != wide) return;
        for (int k = 0; k < 1 << (stereo + wide); k++) if (byte_tree(&s->at_tree[k], b) != 0) return;
        s->pred[0] = s->pred[1] = 0;
        for (int k = stereo; k >= 0; k--) {
            s->pred[k] = (int)bits_get(b, 8);
            if (wide) s->pred[k] = s->pred[k] << 8 | (int)bits_get(b, 8);
        }
        s->stereo = stereo;
        s->wide = wide;
        s->snd_n = n;
    }
    s->pcm_channels = stereo + 1;
    s->pcm_frames = n >> stereo;
}

/* some samples; 1 when all are done */
static int sound_step(smk *s)
{
    const int stereo = s->stereo, wide = s->wide;
    size_t i = s->snd_at, to = s->snd_n - i > SOUND_STEP ? i + SOUND_STEP : s->snd_n;
    int pred[2] = { s->pred[0], s->pred[1] };
    int16_t *pcm = s->pcm;
    bits b = s->b;
    for (; i < to; i++) {
        int c = (int)i & stereo;
        if (i > (size_t)stereo) {
            if (wide) {
                int d = (int)(tree_walk(&s->at_tree[2 * c], &b) & 255);
                pred[c] += d | (int)(tree_walk(&s->at_tree[2 * c + 1], &b) & 255) << 8;
            } else pred[c] += (int)(tree_walk(&s->at_tree[c], &b) & 255);
        }
        pcm[i] = wide ? (int16_t)pred[c] : (int16_t)(((pred[c] & 255) - 128) * 256);
    }
    s->b = b;
    s->pred[0] = pred[0];
    s->pred[1] = pred[1];
    s->snd_at = i;
    return i == s->snd_n;
}

static int run_length(uint32_t type)
{
    int k = type >> 2 & 63;
    return k < 59 ? k + 1 : 128 << (k - 59);
}

/* four pixels of a row, the first in the lowest byte; blocks begin at multiples of 4 */
INNER void put4(uint8_t *q, uint32_t v) { memcpy(__builtin_assume_aligned(q, 4), &v, 4); }

static void picture_start(smk *s)
{
    bits_init(&s->b, s->video, (size_t)(s->data + s->got - s->video));
    for (int i = 0; i < 4; i++) memset(s->t[i].last, 0, sizeof s->t[i].last);
    s->block = s->run = 0;
}

/* Some blocks; 1 when the picture is done. 4x4 blocks: two colours and a map, all 16 pixels, unchanged, or
 * one colour */
static int picture_step(smk *s)
{
    static const uint32_t mask[16] = {
        0x00000000, 0x000000ff, 0x0000ff00, 0x0000ffff, 0x00ff0000, 0x00ff00ff, 0x00ffff00, 0x00ffffff,
        0xff000000, 0xff0000ff, 0xff00ff00, 0xff00ffff, 0xffff0000, 0xffff00ff, 0xffffff00, 0xffffffff };
    const int w = s->w, bw = w >> 2, blocks = bw * (s->h >> 2);
    int at = s->block, run = s->run, left = PICTURE_STEP, x = at % bw;
    uint32_t type = s->type_word;
    uint8_t *o = s->pic + (size_t)(at / bw) * 4u * (size_t)w + 4 * x;
    bits b = s->b;
#define NEXT_BLOCK() do { o += 4; if (++x == bw) { x = 0; o += 3 * w; } } while (0)
    while (at < blocks && left > 0) {
        int n;
        if (!run) {
            if (bits_bad(&b)) { at = blocks; break; }
            type = word_get(&s->t[T_TYPE], &b);
            run = run_length(type);
            if (run > blocks - at) run = blocks - at;
            left--;
        }
        if ((type & 3) == 2) {
            at += run;
            x += run;
            o += 4 * run;
            while (x >= bw) { x -= bw; o += 3 * w; }
            run = 0;
            continue;
        }
        n = run < left ? run : left;
        run -= n;
        left -= n;
        at += n;
        switch (type & 3) {
        case 0:
            while (n-- > 0) {
                uint32_t c = word_get(&s->t[T_MCLR], &b), m = word_get(&s->t[T_MMAP], &b);
                uint32_t c0 = (c & 255) * 0x01010101u, diff = c0 ^ (c >> 8) * 0x01010101u;
                put4(o, c0 ^ (diff & mask[m & 15]));
                put4(o + w, c0 ^ (diff & mask[m >> 4 & 15]));
                put4(o + 2 * w, c0 ^ (diff & mask[m >> 8 & 15]));
                put4(o + 3 * w, c0 ^ (diff & mask[m >> 12]));
                NEXT_BLOCK();
            }
            break;
        case 1:
            while (n-- > 0) {
                uint8_t *q = o;
                for (int y = 0; y < 4; y++, q += w) {
                    uint32_t c = word_get(&s->t[T_FULL], &b) << 16;  /* the right half comes first */
                    put4(q, c | word_get(&s->t[T_FULL], &b));
                }
                NEXT_BLOCK();
            }
            break;
        case 3: {
            uint32_t c = (type >> 8 & 255) * 0x01010101u;
            while (n-- > 0) {
                put4(o, c);
                put4(o + w, c);
                put4(o + 2 * w, c);
                put4(o + 3 * w, c);
                NEXT_BLOCK();
            }
            break;
        }
        }
    }
#undef NEXT_BLOCK
    s->b = b;
    s->block = at;
    s->run = run;
    s->type_word = type;
    return at >= blocks;
}

/* the whole frame is read: its palette, and where its sound and picture are */
static int frame_parts(smk *s)
{
    const uint8_t *p = s->data, *end = p + s->got;
    int type = s->type[s->at];
    if (type & 1) {
        size_t n = p < end ? 4u * *p : 0;
        if (n == 0 || n > (size_t)(end - p)) return -1;
        read_palette(s, p + 1, p + n);
        p += n;
    }
    for (int k = 0; k < 7; k++) {
        uint32_t n;
        if (!(type >> (k + 1) & 1)) continue;
        if (end - p < 4 || (n = rd32(p)) < 4 || n > (size_t)(end - p)) return -1;
        if (k == 0) sound_start(s, p + 4, p + n);
        p += n;
    }
    s->video = p;
    return 0;
}

int smk_work(smk *s)
{
    switch (s->step) {
    case S_START: {
        size_t size;
        if (s->at >= s->frames) return -1;
        size = s->size[s->at];
        s->pal_changed = 0;
        s->pcm_frames = 0;
        s->got = s->snd_at = s->snd_n = 0;
        if (size > s->data_cap) {
            uint8_t *q = realloc(s->data, size);
            if (!q) break;
            s->data = q;
            s->data_cap = size;
        }
        s->step = S_READ;
    }
        /* fall through */
    case S_READ: {
        size_t n = s->size[s->at] - s->got;
        if (n > READ_STEP) n = READ_STEP;
        if (s->ahead) {
            if (!s->wait && !plat_ahead_ready(s->ahead, n)) return SMK_WAITING;
            if (plat_ahead_read(s->ahead, s->data + s->got, n) != n) break;
        } else if (n && fread(s->data + s->got, 1, n, s->f) != n) break;
        s->got += n;
        if (s->got < s->size[s->at]) return 0;
        if (frame_parts(s) != 0) break;
        s->step = S_SOUND;
        return 0;
    }
    case S_SOUND:
        if (!sound_step(s)) return 0;
        picture_start(s);
        s->step = S_PICTURE;
        return 0;
    case S_PICTURE:
        if (!picture_step(s)) return 0;
        s->step = S_READY;
        return 1;
    case S_READY:
        return 1;
    }
    s->step = S_FAILED;
    return -1;
}

int smk_next(smk *s)
{
    int r;
    s->wait = 1;
    while ((r = smk_work(s)) == 0) ;
    s->wait = 0;
    if (r < 0) return -1;
    s->step = S_START;
    return s->at++;
}
