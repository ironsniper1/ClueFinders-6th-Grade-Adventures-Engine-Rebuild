/* Which pictures of a scene cover each other: every 100 ms each trinket is drawn alone, twice over different
 * grounds, so that the pixels it really covers are known, and these are compared pair by pair. CF6_OVERLAP=1 prints
 * the pairs at the end: the largest overlap, when it was, and for how long the pair overlapped. */
#include "overlap.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define W CF6_SCREEN_W
#define H CF6_SCREEN_H
#define MAX_T 300
#define MAX_P 20000

typedef struct { char name[40]; rect box; int z; } who;
typedef struct { who a, b; int px, small, samples; uint32_t at, first, last; int doubled; } pair;
typedef struct { const trinket *t; rect r; uint8_t *mask; int n; } item;

static pair *pairs;
static int npairs, samples;
static uint8_t g0[W * H], g1[W * H];

static void who_set(who *w, const trinket *t)
{
    memset(w, 0, sizeof *w);
    snprintf(w->name, sizeof w->name, "%s", t->name ? t->name : "?");
    w->box = t->box;
    w->z = t->z;
}

static void print(void)
{
    printf("overlap: %d samples, %d pairs\n", samples, npairs);
    for (int i = 0; i < npairs; i++) {
        const pair *p = &pairs[i];
        printf("overlap: %3d%% %6d px %s | %s (%d,%d %dx%d) z%d | %s (%d,%d %dx%d) z%d | at %u, %u-%u, %d samples\n", p->px * 100 / p->small, p->px,
               p->doubled ? "DOUBLE" : p->a.z == p->b.z ? "same-z" : "",
               p->a.name, p->a.box.x0 - 16, p->a.box.y0 - 16, p->a.box.x1 - p->a.box.x0, p->a.box.y1 - p->a.box.y0, p->a.z,
               p->b.name, p->b.box.x0 - 16, p->b.box.y0 - 16, p->b.box.x1 - p->b.box.x0, p->b.box.y1 - p->b.box.y0, p->b.z,
               (unsigned)p->at, (unsigned)p->first, (unsigned)p->last, p->samples);
    }
}

static pair *pair_of(const trinket *a, const trinket *b)
{
    /* two texts, answers or stones of one kind are told apart by their place at first sight */
    for (int i = 0; i < npairs; i++)
        if (!strcmp(pairs[i].a.name, a->name ? a->name : "?") && !strcmp(pairs[i].b.name, b->name ? b->name : "?") &&
            pairs[i].a.box.x0 == a->box.x0 && pairs[i].a.box.y0 == a->box.y0 && pairs[i].b.box.x0 == b->box.x0 && pairs[i].b.box.y0 == b->box.y0)
            return &pairs[i];
    if (npairs == MAX_P) return NULL;
    memset(&pairs[npairs], 0, sizeof *pairs);
    return &pairs[npairs++];
}

void overlap_frame(scene *s, uint32_t now)
{
    static item it[MAX_T];
    static uint32_t next;
    int n = 0;
    if (!pairs) { pairs = calloc(MAX_P, sizeof *pairs); atexit(print); }
    if (now < next || s->black) return;
    next = now + 100;
    samples++;
    for (trinket *t = s->first; t && n < MAX_T; t = t->next) {
        rect r = { t->box.x0 - s->view_x, t->box.y0 - s->view_y, t->box.x1 - s->view_x, t->box.y1 - s->view_y };
        int w;
        if (!trinket_shown(t) || !t->cls->paint || (s->covered && t->z < s->cover_z)) continue;
        if (r.x0 < 0) r.x0 = 0;
        if (r.y0 < 0) r.y0 = 0;
        if (r.x1 > W) r.x1 = W;
        if (r.y1 > H) r.y1 = H;
        if (r.x0 >= r.x1 || r.y0 >= r.y1) continue;
        w = r.x1 - r.x0;
        for (int y = r.y0; y < r.y1; y++) { memset(g0 + y * W + r.x0, 0, (size_t)w); memset(g1 + y * W + r.x0, 255, (size_t)w); }
        t->cls->paint(t, g0, &r, s->view_x, s->view_y);
        t->cls->paint(t, g1, &r, s->view_x, s->view_y);
        it[n].t = t;
        it[n].r = r;
        it[n].n = 0;
        it[n].mask = malloc((size_t)(w * (r.y1 - r.y0)));
        for (int y = r.y0, k = 0; y < r.y1; y++)
            for (int x = r.x0; x < r.x1; x++, k++) it[n].n += it[n].mask[k] = g0[y * W + x] == g1[y * W + x];
        n++;
    }
    for (int i = 0; i < n; i++)
        for (int j = i + 1; j < n; j++) {
            const item *a = &it[i], *b = &it[j];
            int x0 = a->r.x0 > b->r.x0 ? a->r.x0 : b->r.x0, x1 = a->r.x1 < b->r.x1 ? a->r.x1 : b->r.x1;
            int y0 = a->r.y0 > b->r.y0 ? a->r.y0 : b->r.y0, y1 = a->r.y1 < b->r.y1 ? a->r.y1 : b->r.y1, px = 0;
            int small = a->n < b->n ? a->n : b->n;
            pair *p;
            for (int y = y0; y < y1; y++)
                for (int x = x0; x < x1; x++)
                    px += a->mask[(y - a->r.y0) * (a->r.x1 - a->r.x0) + x - a->r.x0] & b->mask[(y - b->r.y0) * (b->r.x1 - b->r.x0) + x - b->r.x0];
            if (px < 12 || !(p = pair_of(a->t, b->t))) continue;
            if (!p->samples) p->first = now;
            p->last = now;
            p->samples++;
            if (px > p->px) {
                p->px = px; p->small = small; p->at = now;
                who_set(&p->a, a->t);
                who_set(&p->b, b->t);
                p->doubled = a->t->name && b->t->name && !strcmp(a->t->name, b->t->name) && px * 10 > small * 5;
            }
        }
    for (int i = 0; i < n; i++) free(it[i].mask);
}