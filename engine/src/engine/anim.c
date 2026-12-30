#include "anim.h"
#include <stdlib.h>
#include <string.h>

/* The animation whose step runs; anim_free clears it, and the step then ends [currentAnimation]. */
static anim *stepping;

static int step_covers(trinket *t, int x, int y) { return anim_opaque_at((anim *)t, x, y); }
static const trinket_class anim_class = { anim_paint, anim_update, step_covers };

static const aseq_step *steps(const anim *a) { return a->seqs[a->seq].step; }
static int count(const anim *a) { return a->seqs[a->seq].count; }

static int set_steps(anim_steps *q, const aseq_step *s, int n)
{
    static const aseq_step end = { 0, 0, -1, 0 };
    int k = 0;
    while (k < n && s[k].cel != -1) k++;
    q->step = malloc((size_t)(k + 1) * sizeof *q->step);
    if (!q->step) return -1;
    if (k) memcpy(q->step, s, (size_t)k * sizeof *s);
    q->step[k] = k < n ? s[k] : end;
    q->count = k;
    return 0;
}

static void drop_decoded(anim *a)
{
    free(a->dec.pix);
    free(a->dec.mask);
    a->dec.pix = a->dec.mask = NULL;
    a->dec.cel = -1;
}

/* the size a cel takes on the screen */
static int cel_size(const anim *a, int cel, int *w, int *h)
{
    aseq_cel c;
    if (aseq_cel_info(&a->a, cel, &c) != 0) return -1;
    *w = a->dir & 4 ? c.height : c.width;
    *h = a->dir & 4 ? c.width : c.height;
    return 0;
}

int anim_init(anim *a, const void *data, size_t size, int x, int y, int use_z, const char *name)
{
    int k, w = 0, h = 0;
    rect b;
    memset(a, 0, sizeof *a);
    a->t.cls = &anim_class;
    a->t.name = name;
    a->t.touchy = a->t.movable = a->t.tracking = 1;
    a->t.visible = 1;
    a->stop_at = -1;
    a->dec.cel = -1;
    a->sound_on = 1;
    if (aseq_parse(&a->a, data, size) != 0 || a->a.seq_count < 1) return -1;
    a->seqs = calloc((size_t)a->a.seq_count, sizeof *a->seqs);
    if (!a->seqs) return -1;
    a->nseq = a->a.seq_count;
    a->fps = a->a.fps;
    for (int i = 0; i < a->nseq; i++) {
        int n = aseq_step_count(&a->a, i);
        aseq_step *s = calloc((size_t)(n > 0 ? n : 1), sizeof *s);
        for (int j = 0; j < n; j++) aseq_get_step(&a->a, i, j, &s[j]);
        k = set_steps(&a->seqs[i], s, n);
        free(s);
        if (k != 0) return -1;
    }
    a->state = ANIM_PLAYING;
    if (x == ANIM_DEFAULT_POS || y == ANIM_DEFAULT_POS) {
        int rx, ry;
        aseq_seq_reg(&a->a, 0, &rx, &ry);
        if (x == ANIM_DEFAULT_POS) x = rx;
        if (y == ANIM_DEFAULT_POS) y = ry;
    }
    if (use_z) a->t.z = aseq_seq_z(&a->a, 0);
    /* [setFrameRange] */
    for (k = 0; k < count(a) && steps(a)[k].cel < 0; k++) ;
    if (steps(a)[k].cel >= 0) cel_size(a, steps(a)[k].cel, &w, &h);
    a->shown = k;
    b.x0 = x + steps(a)[k].x;
    b.y0 = y + steps(a)[k].y;
    b.x1 = b.x0 + w;
    b.y1 = b.y0 + h;
    a->t.box = b;
    if (steps(a)[0].cel == -4) anim_set_frame(a, 1);
    return 0;
}

int anim_copy(anim *dst, const anim *src)
{
    *dst = *src;
    dst->t.scene = NULL;
    dst->t.next = NULL;
    dst->dec.pix = dst->dec.mask = NULL;
    dst->dec.cel = -1;
    dst->seqs = calloc((size_t)src->nseq, sizeof *dst->seqs);
    if (!dst->seqs) { dst->nseq = 0; return -1; }
    for (int i = 0; i < src->nseq; i++) set_steps(&dst->seqs[i], src->seqs[i].step, src->seqs[i].count + 1);
    if (src->cmap && (dst->cmap = malloc(256)) != NULL) memcpy(dst->cmap, src->cmap, 256);
    if (src->shade && (dst->shade = malloc((size_t)src->nshade * sizeof *src->shade)) != NULL)
        memcpy(dst->shade, src->shade, (size_t)src->nshade * sizeof *src->shade);
    return 0;
}

void anim_free(anim *a)
{
    if (stepping == a) stepping = NULL;
    if (a->t.scene) scene_remove(a->t.scene, &a->t);
    for (int i = 0; i < a->nseq; i++) free(a->seqs[i].step);
    free(a->seqs);
    free(a->cmap);
    free(a->shade);
    drop_decoded(a);
    memset(a, 0, sizeof *a);
}

static void invalidate(anim *a) { if (a->t.scene && trinket_shown(&a->t)) scene_invalidate(a->t.scene, &a->t.box); }

void anim_select(anim *a, int seq, int force)
{
    if (seq < 0) seq = 0;
    if (seq >= a->nseq) seq = a->nseq - 1;
    if (!force && seq == a->seq) return;
    a->seq = seq;
    a->shown = a->cur = 0;
}

void anim_restart(anim *a) { a->timed = 0; a->state = ANIM_PLAYING; }

void anim_resume(anim *a)
{
    if (a->state != ANIM_PAUSED) return;
    a->state = ANIM_PLAYING;
    a->timed = 0;
}

void anim_pause(anim *a)
{
    if (a->state != ANIM_STOPPED) a->state = ANIM_PAUSED;
    if (a->on_pause) a->on_pause(a);
}

void anim_show_step(anim *a, int force)
{
    const aseq_step *n = &steps(a)[a->cur], *o = &steps(a)[a->shown];
    int dx = n->x - o->x, dy = n->y - o->y, w, h;
    rect b = a->t.box, r;
    if (!force && !dx && !dy && n->cel == o->cel) return;
    if (n->cel >= a->a.cel_count || cel_size(a, n->cel, &w, &h) != 0) return;
    invalidate(a);
    a->shown = a->cur;
    r.x0 = a->dir & 1 ? b.x1 - w - dx : b.x0 + dx;
    r.y0 = a->dir & 2 ? b.y1 - h - dy : b.y0 + dy;
    r.x1 = r.x0 + w;
    r.y1 = r.y0 + h;
    trinket_set_box(&a->t, &r);
    invalidate(a);
}

void anim_set_frame(anim *a, int n)
{
    int k = 0;
    if (n <= 0) return;
    for (n -= steps(a)[0].cel >= 0; n && k < count(a); ) n -= steps(a)[++k].cel >= 0;
    while (k && steps(a)[k].cel < 0) k--;
    if (a->cur != k || a->shown != k) {
        a->cur = k;
        if (steps(a)[k].cel >= 0) anim_show_step(a, 0);
    }
    anim_pause(a);
}

int anim_frame_number(const anim *a)
{
    int n = 0;
    for (int i = 0; i <= a->cur && i <= count(a); i++) n += steps(a)[i].cel >= 0;
    return n;
}

int anim_frame_count(const anim *a)
{
    int n = 0;
    for (int i = 0; i <= count(a); i++) n += steps(a)[i].cel >= 0;
    return n;
}

void anim_set_dir(anim *a, int dir)
{
    if (a->dir == dir) return;
    invalidate(a);
    if ((a->dir ^ dir) & 4) {
        rect b = a->t.box, r = { b.x0, b.y0, b.x0 + (b.y1 - b.y0), b.y0 + (b.x1 - b.x0) };
        trinket_set_box(&a->t, &r);
    }
    a->dir = dir;
    invalidate(a);
}

void anim_set_x(anim *a, int x) { trinket_move(&a->t, x - a->t.box.x0, 0); }
void anim_set_y(anim *a, int y) { trinket_move(&a->t, 0, y - a->t.box.y0); }

int anim_add_sequence(anim *a, const aseq_step *s, int n)
{
    anim_steps *g = realloc(a->seqs, (size_t)(a->nseq + 1) * sizeof *g);
    if (!g) return -1;
    a->seqs = g;
    if (set_steps(&g[a->nseq], s, n) != 0) return -1;
    return a->nseq++;
}

void anim_delete_sequence(anim *a, int seq)
{
    if (seq < 0 || seq >= a->nseq || a->nseq < 2) return;
    free(a->seqs[seq].step);
    memmove(&a->seqs[seq], &a->seqs[seq + 1], (size_t)(a->nseq - seq - 1) * sizeof *a->seqs);
    a->nseq--;
    if (seq == a->nseq) seq--;
    anim_select(a, seq, 1);
}

void anim_insert_step(anim *a, int at, const aseq_step *s)
{
    anim_steps *q = &a->seqs[a->seq];
    aseq_step *g;
    if (at < 0 || at > q->count || !(g = realloc(q->step, (size_t)(q->count + 2) * sizeof *g))) return;
    q->step = g;
    memmove(&g[at + 1], &g[at], (size_t)(q->count + 1 - at) * sizeof *g);
    g[at] = *s;
    q->count++;
    if (a->cur >= at) a->cur++;
    if (a->shown >= at) a->shown++;
}

void anim_reverse(anim *a, int seq)
{
    static const aseq_step wait = { 0, 0, -4, 0 }, loop = { 0, 0, -2, 0 };
    const anim_steps *q;
    aseq_step *s;
    int n = 0;
    if (seq < 0 || seq >= a->nseq) return;
    q = &a->seqs[seq];
    if (!(s = malloc((size_t)(q->count + 3) * sizeof *s))) return;
    s[n++] = wait;
    for (int i = q->count; i >= 0; i--) if (q->step[i].cel >= 0) s[n++] = q->step[i];
    s[n++] = loop;
    anim_add_sequence(a, s, n);
    free(s);
}

void anim_attach_sound(anim *a, int sound_id, int frame)
{
    aseq_step s = { 0, 0, -101, sound_id };
    int k = -1, cur = a->cur;
    if (frame == -1) frame = anim_frame_number(a);
    if (frame <= 0) return;
    while (++k < count(a)) if ((frame -= steps(a)[k].cel >= 0) == 0) break;
    anim_insert_step(a, k, &s);
    if (cur == k) a->cur = cur;  /* the sound comes when this frame is due */
}

void anim_replace_color(anim *a, int from, int to)
{
    if (!a->cmap) {
        if (!(a->cmap = malloc(256))) return;
        for (int i = 0; i < 256; i++) a->cmap[i] = (uint8_t)i;
    }
    a->cmap[from & 255] = (uint8_t)to;
    invalidate(a);
}

/* ---- playing [stepSequence] */

static int advance(anim *a, int move)  /* 0: the animation is gone */
{
    if (a->cur < count(a)) {
        if (a->on_advance) a->on_advance(a);
        if (!stepping) return 0;
        if (move) a->cur++;
    }
    return 1;
}

static int finished(anim *a)
{
    if (a->on_finished) a->on_finished(a);
    return stepping != NULL;
}

/* back from the end to the last frame */
static void last_frame(anim *a)
{
    while (a->cur > 0) if (steps(a)[--a->cur].cel >= 0) break;
}

void anim_update(trinket *t, uint32_t now)
{
    anim *a = (anim *)t;
    uint32_t from;
    int turns = 0;
    if (a->state != ANIM_PLAYING || (a->timed && (int32_t)(now - a->next_ms) < 0)) return;
    from = a->in_step && a->timed ? a->next_ms : now;
    a->next_ms = from + (uint32_t)(a->fps ? 1000 / a->fps : steps(a)[a->cur].cel >= 0 ? steps(a)[a->cur].extra : 0);
    a->timed = 1;
    stepping = a;
    while (turns++ < 1000) {  /* a sequence without a frame would never leave */
        int cel = steps(a)[a->cur].cel;
        if (cel >= 0) {
            anim_show_step(a, 0);
            if (!advance(a, 1)) return;
            break;
        }
        if (cel == -101) {
            if (a->sound_on && a->on_sound) a->on_sound(a, steps(a)[a->cur].extra);
            if (!stepping || !advance(a, 1)) return;
            continue;
        }
        if (cel != -4 && cel != -2 && cel != -1) {
            if (cel < -499 && a->on_special) a->on_special(a);
            if (!stepping || !advance(a, 1)) return;
            if (a->state != ANIM_PLAYING) break;
            continue;
        }
        if (cel == -1 && a->repeat == 0) {
            a->state = ANIM_STOPPED;
            trinket_set_visible(&a->t, 0);
            if (!advance(a, 0)) return;
            a->cur = 0;
            break;
        }
        if (cel == -4 || a->repeat == 1) {
            if (cel != -4) a->repeat = 0;
            if (a->repeat == 0) {
                a->state = ANIM_PAUSED;
                if (cel != -4) last_frame(a);  /* before the owner is told: it may start it again */
                else if (!advance(a, 1)) return;
                if (!finished(a)) return;
                if (a->state != ANIM_PLAYING) {
                    /* pausing at its beginning it shows its first frame again, so a place set now is that one's */
                    if (cel == -4) {
                        int k = a->cur, was = k;
                        while (k < count(a) && steps(a)[k].cel < 0) k++;
                        if (steps(a)[k].cel >= 0) { a->cur = k; anim_show_step(a, 0); a->cur = was; }
                    }
                    break;
                }
                continue;
            }
            if (!advance(a, 1)) return;
            continue;
        }
        if (!advance(a, 0)) return;
        a->cur = 0;
        if (a->repeat > 0) a->repeat--;
        if (a->on_loop) a->on_loop(a);
        if (!stepping) return;
    }
    if (a->stop_at != -1 && a->cur == a->stop_at) { a->stop_at = -1; anim_pause(a); }
    stepping = NULL;
}

/* ---- drawing */

static int turned_pixel(int dir, int w, int h, int x, int y, int *sx, int *sy)
{
    if (dir & 4) {
        *sx = dir & 2 ? w - 1 - y : y;
        *sy = dir & 1 ? x : h - 1 - x;
    } else {
        *sx = dir & 1 ? w - 1 - x : x;
        *sy = dir & 2 ? h - 1 - y : y;
    }
    return *sx >= 0 && *sy >= 0 && *sx < w && *sy < h;
}

int anim_opaque_at(const anim *a, int x, int y)
{
    aseq_cel c;
    int cel = steps(a)[a->shown].cel, sx, sy;
    if (cel < 0 || aseq_cel_info(&a->a, cel, &c) != 0) return 0;
    if (!turned_pixel(a->dir, c.width, c.height, x - a->t.box.x0, y - a->t.box.y0, &sx, &sy)) return 0;
    return aseq_cel_opaque_at(&a->a, cel, sx, sy);
}

void anim_paint(trinket *t, uint8_t *fb, const rect *clip, int dx, int dy)
{
    anim *a = (anim *)t;
    int cel = steps(a)[a->shown].cel, x0 = t->box.x0 - dx, y0 = t->box.y0 - dy;
    aseq_cel c;
    if (cel < 0) return;
    if (!a->dir && !a->cmap && !a->shade) {
        aseq_draw_cel(&a->a, cel, fb, CF6_SCREEN_W, CF6_SCREEN_H, x0, y0, clip);
        return;
    }
    if (a->dec.cel != cel) {
        drop_decoded(a);
        if (aseq_cel_info(&a->a, cel, &c) != 0) return;
        a->dec.w = c.width;
        a->dec.h = c.height;
        a->dec.pix = calloc((size_t)c.width, (size_t)c.height);
        a->dec.mask = calloc((size_t)c.width, (size_t)c.height);
        if (!a->dec.pix || !a->dec.mask) { drop_decoded(a); return; }
        aseq_decode_cel(&a->a, cel, a->dec.pix, a->dec.mask);
        a->dec.cel = cel;
    }
    for (int y = clip->y0; y < clip->y1; y++)
        for (int x = clip->x0; x < clip->x1; x++) {
            uint8_t *d = fb + y * CF6_SCREEN_W + x, p;
            int sx, sy, k;
            if (!turned_pixel(a->dir, a->dec.w, a->dec.h, x - x0, y - y0, &sx, &sy)) continue;
            if (!a->dec.mask[sy * a->dec.w + sx]) continue;
            p = a->dec.pix[sy * a->dec.w + sx];
            for (k = 0; k < a->nshade; k++) if (a->shade[k].color < 0 || a->shade[k].color == p) break;
            if (k < a->nshade) *d = a->shade[k].map[*d];
            else *d = a->cmap ? a->cmap[p] : p;
        }
}
