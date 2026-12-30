/* The puzzles' own classes, and the paths things fly along. */

static int text_height(const nfnt *f) { return f ? f->ascent + f->descent : 0; }
static int text_width(const nfnt *f, const char *s) { return f ? nfnt_text_width(f, s, strlen(s)) : 0; }
static void draw_text(const nfnt *f, uint8_t *fb, const rect *c, int x, int y, const char *s, int color) { if (f) nfnt_draw(f, fb, c, x, y, s, strlen(s), (uint8_t)color); }
static void rect_size(const rect *r, int *w, int *h) { *w = r->x1 - r->x0; *h = r->y1 - r->y0; }

static int overlap(const rect *a, const rect *b)
{
    int w = (a->x1 < b->x1 ? a->x1 : b->x1) - (a->x0 > b->x0 ? a->x0 : b->x0);
    int h = (a->y1 < b->y1 ? a->y1 : b->y1) - (a->y0 > b->y0 ? a->y0 : b->y0);
    return w > 0 && h > 0 ? w * h : 0;
}

static rtext *plain_text(const char *s, int font, int color, int z)
{
    rtext *t = rtext_new(NULL, s, color);
    t->font = font;
    rtext_place(t, 0, 0);
    scene_add(&SC, &t->t);
    set_z(&t->t, z);
    return t;
}

/* a text in the middle of a box */
static void center_in(trinket *t, const rect *r)
{
    int w, h, tw, th;
    rect_size(r, &w, &h);
    rect_size(&t->box, &tw, &th);
    move_to(t, r->x0 + (w - tw) / 2, r->y0 + (h - th) / 2);
}

/* "@one@ @two@": the k-th piece, from 0, into out; 0 if there is none */
static int at_piece(const char *s, int k, char *out, size_t cap)
{
    for (; *s; k--) {
        const char *e;
        if (!(s = strchr(s, '@'))) return 0;
        if (!(e = strchr(s + 1, '@'))) e = s + strlen(s);
        if (k == 0) { snprintf(out, cap, "%.*s", (int)(e - s - 1), s + 1); return 1; }
        if (!*e) return 0;
        s = e + 1;
    }
    return 0;
}

static ranim *still(int id, int frame, int z)
{
    ranim *r = ranim_new(id, ANIM_DEFAULT_POS, ANIM_DEFAULT_POS, "RAnimation");
    if (!r) return NULL;
    anim_set_frame(&r->a, frame);
    set_z(&r->a.t, z);
    return r;
}

static void group_empty(group *g) { while (g->n) group_let_go(g, g->n - 1); free(g->m); g->m = NULL; g->cap = 0; }
static void group_enable(group *g, int on)
{
    g->touchy = g->movable = on;
    for (int i = 0; i < g->n; i++) { set_touchy(g->m[i].t, on); g->m[i].t->movable = on; }
}

/* ---------------------------------------------------------------- Bridge planks dates font "@event@ @event@"
 * Planks with an event's text, to be laid in the order of the dates. */

#define BR_MAX 16
typedef struct bridge bridge;
typedef struct { bridge *b; group g; ranim *a; rtext *t; char text[96]; int slot; rect home; } plank;
struct bridge {
    vm_obj *obj;
    int plank_id, date_id, font, z, n, nplanks, laid;
    char want[BR_MAX][96];
    rect slot[BR_MAX], pos[BR_MAX];
    int npos;
    plank p[BR_MAX];
    ranim *date[BR_MAX];
    rtext *date_text[BR_MAX];
};

static int frame_boxes(int id, rect *out)
{
    ranim *r = still(id, 1, 0);
    int n;
    if (!r) return 0;
    n = anim_frame_count(&r->a);
    if (n > BR_MAX) n = BR_MAX;
    for (int i = 0; i < n; i++) { anim_set_frame(&r->a, i + 1); out[i] = r->a.t.box; }
    ranim_free(r);
    return n;
}

static void plank_z(plank *p, int z) { set_z(&p->a->a.t, z); set_z(&p->t->t, z + 1); }
static void plank_to(plank *p, const rect *r)
{
    plank_z(p, p->b->z);
    move_to(&p->a->a.t, r->x0, r->y0);
    center_in(&p->t->t, &p->a->a.t.box);
}

static void bridge_check(bridge *b)
{
    int right = 0;
    for (int s = 0; s < b->n; s++)
        for (int i = 0; i < b->nplanks; i++) {
            plank *p = &b->p[i];
            if (p->slot != s) continue;
            if (strcmp(p->text, b->want[b->n - 1 - s]) == 0) {
                right++;
                group_enable(&p->g, 0);
                fire_result(b->obj, "filledSlot", s);
            } else {
                p->slot = -1;
                b->laid--;
                plank_to(p, &p->home);
            }
            break;
        }
    fire(b->obj, right == b->n ? "completedProblem" : "incompletedProblem");
}

static void plank_event(group *g, int event)
{
    plank *p = (plank *)((char *)g - offsetof(plank, g));
    bridge *b = p->b;
    if (event == TE_DOWN) {
        if (p->slot >= 0) { p->slot = -1; b->laid--; }
        plank_z(p, b->z + 2);
        fire(b->obj, "plankSelected");
    } else if (event == TE_UP) {
        int best = 0, at = -1;
        for (int s = 0; s < b->n; s++) {
            int a = overlap(&p->a->a.t.box, &b->slot[s]);
            for (int i = 0; i < b->nplanks; i++) if (b->p[i].slot == s) a = 0;
            if (a > best) { best = a; at = s; }
        }
        if (at < 0) { plank_to(p, &p->home); return; }
        plank_to(p, &b->slot[at]);
        p->slot = at;
        b->laid++;
        fire(b->obj, "plankLaid");
        if (b->laid == b->n) bridge_check(b);
    }
}

static int bridge_create(vm *v, vm_obj *o, int argc, const value *argv)
{
    bridge *b = calloc(1, sizeof *b);
    char t[64];
    const char *text = arg_text(argc, argv, 3, t, sizeof t);
    (void)v;
    b->obj = o;
    b->plank_id = arg_int(argc, argv, 0, 0);
    b->date_id = arg_int(argc, argv, 1, 0);
    b->font = arg_int(argc, argv, 2, 0);
    b->z = 10;
    b->n = frame_boxes(b->plank_id, b->slot);
    for (int i = 0; i < b->n; i++) at_piece(text, i, b->want[i], sizeof b->want[i]);
    o->data = b;
    return 0;
}

static void bridge_destroy(vm *v, vm_obj *o)
{
    bridge *b = o->data;
    (void)v;
    if (!b) return;
    for (int i = 0; i < b->nplanks; i++) group_empty(&b->p[i].g);
    for (int i = 0; i < BR_MAX; i++) { ranim_free(b->date[i]); if (b->date_text[i]) rtext_free(b->date_text[i]); }
    free(b);
    o->data = NULL;
}

static int bridge_play(vm *v, vm_obj *o, const char *m, int argc, const value *argv)
{
    bridge *b = o->data;
    char t[64], piece[96];
    const char *text = arg_text(argc, argv, 0, t, sizeof t);
    int n = arg_int(argc, argv, 1, 0);
    (void)v;
    if (!b) return VM_OK;
    if (n > BR_MAX) n = BR_MAX;
    if (IS(m, "addDistractors")) {
        for (int i = b->nplanks; i < n && i < b->npos && at_piece(text, i, piece, sizeof piece); i++) {
            plank *p = &b->p[i];
            if (!(p->a = still(b->plank_id, 1, b->z))) break;
            p->t = plain_text(piece, b->font, 11, b->z + 1);
            snprintf(p->text, sizeof p->text, "%s", piece);
            p->b = b;
            p->slot = -1;
            p->home = b->pos[i];
            p->g.movable = p->g.touchy = 1;
            p->g.cursor = p->g.grab = 1000;
            p->g.on = plank_event;
            group_add(&p->g, &p->a->a.t, 0, 1);
            group_add(&p->g, &p->t->t, 0, 1);
            b->nplanks = i + 1;
            plank_to(p, &p->home);
        }
        return VM_OK;
    }
    if (IS(m, "addDates")) {
        int count = 0;
        while (count < n && at_piece(text, count, piece, sizeof piece)) count++;
        for (int i = 0; i < b->n && i < count; i++) {
            /* from the last date to the first */
            if (b->date[i] || !(b->date[i] = still(b->date_id, i + 1, b->z / 4))) continue;
            b->date[i]->a.t.touchy = b->date[i]->a.t.movable = 0;
            at_piece(text, count - 1 - i, piece, sizeof piece);
            b->date_text[i] = plain_text(piece, b->font, 10, b->z / 4 + 1);
            b->date_text[i]->t.touchy = b->date_text[i]->t.movable = 0;
            center_in(&b->date_text[i]->t, &b->date[i]->a.t.box);
        }
        return VM_OK;
    }
    return VM_UNKNOWN;
}

static int bridge_set(vm *v, vm_obj *o, const char *p, const value *val)
{
    bridge *b = o->data;
    (void)v;
    if (b && IS(p, "locations")) { b->npos = frame_boxes(vint(val), b->pos); return VM_OK; }
    if (b && IS(p, "priority")) {
        b->z = vint(val);
        for (int i = 0; i < b->nplanks; i++) plank_z(&b->p[i], b->z);
        for (int i = 0; i < b->n; i++) if (b->date[i]) { set_z(&b->date[i]->a.t, b->z / 4); set_z(&b->date_text[i]->t, b->z / 4 + 1); }
        return VM_OK;
    }
    return VM_PROP_STORE;
}

static int bridge_get(vm *v, vm_obj *o, const char *p, int argc, const value *argv, value *out)
{
    (void)v; (void)argc; (void)argv;
    if (o->data && IS(p, "priority")) { val_int(out, ((bridge *)o->data)->z); return VM_OK; }
    return VM_PROP_STORE;
}

static const vm_class c_bridge = { "Bridge", bridge_create, bridge_destroy, bridge_play, bridge_set, bridge_get, NULL };

/* ---------------------------------------------------------------- Locket text l t r b left right font flag
 * A question and answers one leafs through with two buttons. flag 1: the answers are shuffled, and slide. */

#define LK_MAX 20
typedef struct locket {
    vm_obj *obj;
    rect area, clip;
    int font, flag, z, n, cur, slide;
    uint32_t next_at;
    char *question, *answer;
    rtext *q, *line[LK_MAX];
    pbutton *b[2];
    struct locket *next;
} locket;
static locket *lockets;

static void button_enable(pbutton *b, int on) { if (b && b->enabled != on) { b->enabled = on; pbutton_show(b, pbutton_rest(b)); } }

static void locket_show(locket *l)
{
    if (!l->n) return;
    center_in(&l->line[l->cur]->t, &l->clip);
    trinket_set_visible(&l->line[l->cur]->t, 1);
    button_enable(l->b[0], l->cur > 0);
    button_enable(l->b[1], l->cur < l->n - 1);
}

static void locket_hit(pbutton *b)
{
    locket *l = b->arg;
    int d = b == l->b[1] ? 1 : -1, w, h;
    rect *r;
    if (l->slide || l->cur + d < 0 || l->cur + d >= l->n) return;
    if (!l->flag) {
        trinket_set_visible(&l->line[l->cur]->t, 0);
        l->cur += d;
        locket_show(l);
        return;
    }
    /* the next comes from the left, the one before from the right */
    center_in(&l->line[l->cur + d]->t, &l->clip);
    r = &l->line[l->cur + d]->t.box;
    rect_size(r, &w, &h);
    move_to(&l->line[l->cur + d]->t, d > 0 ? l->clip.x0 - (l->clip.x1 - l->clip.x0) : l->clip.x1 + (l->clip.x1 - l->clip.x0) - w, r->y0);
    trinket_set_visible(&l->line[l->cur + d]->t, 1);
    l->slide = d;
    l->next_at = real_now;
}

static void lockets_update(void)
{
    for (locket *l = lockets; l; l = l->next) {
        trinket *a, *b;
        int w, h, mid;
        if (!l->slide || (int32_t)(real_now - l->next_at) < 0) continue;
        l->next_at = real_now + 33;
        a = &l->line[l->cur]->t;
        b = &l->line[l->cur + l->slide]->t;
        trinket_move(a, l->slide * 15, 0);
        trinket_move(b, l->slide * 15, 0);
        rect_size(&b->box, &w, &h);
        mid = l->clip.x0 + (l->clip.x1 - l->clip.x0 - w) / 2;
        if (l->slide > 0 ? b->box.x0 < mid : b->box.x0 > mid) continue;
        trinket_set_visible(a, 0);
        l->cur += l->slide;
        l->slide = 0;
        locket_show(l);
    }
}

static char *at_dup(const char *s, int k)
{
    size_t n = strlen(s) + 1;
    char *out = calloc(1, n);
    at_piece(s, k, out, n);
    return out;
}

static int locket_create(vm *v, vm_obj *o, int argc, const value *argv)
{
    locket *l = calloc(1, sizeof *l);
    char *s = load_text(arg_int(argc, argv, 0, 0));
    int pieces = 0, order[LK_MAX];
    (void)v;
    o->data = l;
    l->obj = o;
    l->area.x0 = arg_int(argc, argv, 1, 0);
    l->area.y0 = arg_int(argc, argv, 2, 0);
    l->area.x1 = arg_int(argc, argv, 3, 0);
    l->area.y1 = arg_int(argc, argv, 4, 0);
    l->font = arg_int(argc, argv, 7, 0);
    l->flag = arg_int(argc, argv, 8, 0);
    l->z = 10;
    for (const char *p = s; p && *p; p++) pieces += *p == '@';
    pieces /= 2;
    l->n = pieces - 2;
    if (l->n < 0) l->n = 0;
    if (l->n > LK_MAX) l->n = LK_MAX;
    l->question = at_dup(s ? s : "", 0);
    l->answer = at_dup(s ? s : "", pieces - 1);

    l->q = plain_text(l->question, l->font, 0, l->z);
    if (l->flag) {
        l->q->boxed = l->q->wrap = 1;
        trinket_set_box(&l->q->t, &l->area);
    } else center_in(&l->q->t, &l->area);
    l->q->t.touchy = l->q->t.movable = 0;

    for (int i = 0; i < l->n; i++) order[i] = i;
    if (l->flag) for (int i = l->n - 1; i > 0; i--) { int k = rand_between(0, i), t = order[i]; order[i] = order[k]; order[k] = t; }
    for (int i = 0; i < l->n; i++) {
        char *t = at_dup(s, order[i] + 1);
        l->line[i] = plain_text(t, l->font, 0, 1);
        l->line[i]->t.touchy = l->line[i]->t.movable = 0;
        trinket_set_visible(&l->line[i]->t, 0);
        free(t);
    }
    free(s);
    for (int i = 0; i < 2; i++) {
        l->b[i] = pbutton_init(ranim_new(arg_int(argc, argv, 5 + i, 0), ANIM_DEFAULT_POS, ANIM_DEFAULT_POS, "RPButton"), NULL);
        if (!l->b[i]) continue;
        l->b[i]->on_hit = locket_hit;
        l->b[i]->arg = l;
        set_z(&l->b[i]->r.a.t, l->z + 1);
    }
    if (l->b[0] && l->b[1]) {
        l->clip.x0 = l->b[0]->r.a.t.box.x1;
        l->clip.y0 = l->b[0]->r.a.t.box.y0;
        l->clip.x1 = l->b[1]->r.a.t.box.x0;
        l->clip.y1 = l->b[1]->r.a.t.box.y1;
    }
    locket_show(l);
    l->next = lockets;
    lockets = l;
    return 0;
}

static void locket_destroy(vm *v, vm_obj *o)
{
    locket *l = o->data, **pp = &lockets;
    (void)v;
    if (!l) return;
    while (*pp && *pp != l) pp = &(*pp)->next;
    if (*pp) *pp = l->next;
    rtext_free(l->q);
    for (int i = 0; i < l->n; i++) rtext_free(l->line[i]);
    pbutton_free(l->b[0]);
    pbutton_free(l->b[1]);
    free(l->question);
    free(l->answer);
    free(l);
    o->data = NULL;
}

static int locket_set(vm *v, vm_obj *o, const char *p, const value *val)
{
    locket *l = o->data;
    (void)v;
    if (!l || !IS(p, "priority")) return VM_PROP_STORE;
    l->z = vint(val);
    for (int i = 0; i < 2; i++) if (l->b[i]) set_z(&l->b[i]->r.a.t, l->z + 1);
    return VM_OK;
}

static int locket_get(vm *v, vm_obj *o, const char *p, int argc, const value *argv, value *out)
{
    locket *l = o->data;
    (void)v; (void)argc; (void)argv;
    if (!l) return VM_PROP_STORE;
    if (IS(p, "priority")) { val_int(out, l->z); return VM_OK; }
    if (IS(p, "question")) { val_auto(out, l->question); return VM_OK; }
    if (IS(p, "answer")) { val_auto(out, l->answer); return VM_OK; }
    if (IS(p, "currentSelection")) { val_auto(out, l->n ? l->line[l->cur]->text : ""); return VM_OK; }
    if (IS(p, "correct")) {
        int right = l->n && strcmp(l->line[l->cur]->text, l->answer) == 0;
        if (right) for (int i = 0; i < 2; i++) button_enable(l->b[i], 0);
        val_int(out, right);
        return VM_OK;
    }
    return VM_PROP_STORE;
}

static const vm_class c_locket = { "Locket", locket_create, locket_destroy, NULL, locket_set, locket_get, NULL };

/* ---------------------------------------------------------------- RFraction, RChemical, REquText: texts with layout */

enum { FX_FRACTION, FX_CHEMICAL, FX_EQUATION };
typedef struct {
    trinket t;
    int kind, font, small, color;
    int whole, num, den;    /* RFraction */
    char *text;             /* the others */
    int op, x[2], y[2], lx, ly;  /* REquText, from the box's corner */
    ranim *radical;
} formula;

static void hline(uint8_t *fb, const rect *c, int x0, int x1, int y, int thick, int color) { fill_rect(fb, c, x0, y - thick / 2, x1, y - thick / 2 + thick, color); }

/* the next run of a chemical formula: digits behind a letter are set small and low */
static const char *chem_run(const char *s, int *len, int *low)
{
    int n = 0, letter = 0;
    if (*low) { while (s[n] >= '1' && s[n] <= '9') n++; *len = n; return s; }
    for (; s[n]; n++) {
        if (letter && s[n] >= '1' && s[n] <= '9') break;
        letter = (s[n] >= 'A' && s[n] <= 'Z') || (s[n] >= 'a' && s[n] <= 'z');
    }
    *len = n;
    return s;
}

static int chem_walk(const formula *f, uint8_t *fb, const rect *c, int x, int y, int *lowered)
{
    const nfnt *b = font_get(f->font), *s = font_get(f->small);
    int len, low = 0, x0 = x;
    if (!b || !s) return 0;
    for (const char *p = f->text; *p; p += len, low = !low) {
        chem_run(p, &len, &low);
        if (low) {
            x++;
            if (fb) nfnt_draw(s, fb, c, x, y + b->ascent + s->ascent / 2, p, (size_t)len, (uint8_t)f->color);
            x += nfnt_text_width(s, p, (size_t)len);
            *lowered = 1;
        } else {
            if (fb) nfnt_draw(b, fb, c, x, y + b->ascent, p, (size_t)len, (uint8_t)f->color);
            x += nfnt_text_width(b, p, (size_t)len);
        }
    }
    return x - x0;
}

static void formula_paint(trinket *t, uint8_t *fb, const rect *c, int dx, int dy)
{
    const formula *f = (const formula *)t;
    const nfnt *b = font_get(f->font), *s = font_get(f->small);
    int x = t->box.x0 - dx, y = t->box.y0 - dy, mid = y + (t->box.y1 - t->box.y0) / 2, low;
    char w[16], n[16], d[16];
    if (f->kind == FX_CHEMICAL) { chem_walk(f, fb, c, x, y, &low); return; }
    if (f->kind == FX_EQUATION) {
        const char *second = f->text + strlen(f->text) + 1;
        char op[2] = { (char)f->op, 0 };
        draw_text(b, fb, c, x + f->x[0], y + f->y[0], f->text, f->color);
        draw_text(b, fb, c, x + f->x[1], y + f->y[1], second, f->color);
        if (f->op == 0xd6) hline(fb, c, x + f->x[0] - 1, x + f->lx, y + f->ly + 1, 2, f->color);
        else if (f->op) draw_text(b, fb, c, x + f->lx, y + f->ly, op, f->color);
        return;
    }
    if (!b || !s) return;
    snprintf(w, sizeof w, "%d", f->whole);
    snprintf(n, sizeof n, "%d", f->num);
    snprintf(d, sizeof d, "%d", f->den);
    if (!f->num || !f->den) { draw_text(b, fb, c, x, y + b->ascent, w, f->color); return; }
    if (f->whole) {
        draw_text(b, fb, c, x, mid + b->ascent / 2, w, f->color);
        x += 5 + text_width(b, w);
    }
    draw_text(s, fb, c, x + (text_width(s, d) - text_width(s, n)) / 2, mid - s->descent, n, f->color);
    draw_text(s, fb, c, x, mid + s->descent + s->ascent, d, f->color);
    hline(fb, c, x, x + text_width(s, d) + !f->whole, mid, 2, f->color);
}

static const trinket_class formula_class = { formula_paint, NULL, NULL };

static void formula_size(formula *f, int *w, int *h)
{
    const nfnt *b = font_get(f->font), *s = font_get(f->small);
    char wt[16], d[16];
    *w = *h = 0;
    if (!b || !s) return;
    *h = text_height(b);
    if (f->kind == FX_CHEMICAL) {
        int low = 0;
        *w = chem_walk(f, NULL, NULL, 0, 0, &low) + 2;
        if (low) *h += text_height(s) / 2;
        return;
    }
    snprintf(wt, sizeof wt, "%d", f->whole);
    snprintf(d, sizeof d, "%d", f->den);
    if (!f->num || !f->den) { *w = text_width(b, wt) + 3; return; }
    *h = *h / 2 + *h * 2;
    *w = f->whole ? text_width(b, wt) + 10 + text_width(s, d) : text_width(s, d) + 3;
}

/* its middle stays where it is */
static void formula_resize(formula *f, int cx, int cy)
{
    rect r;
    int w, h;
    formula_size(f, &w, &h);
    r.x0 = cx - w / 2;
    r.y0 = cy - h / 2;
    r.x1 = r.x0 + w;
    r.y1 = r.y0 + h;
    trinket_set_box(&f->t, &r);
    if (f->t.visible) scene_invalidate(&SC, &f->t.box);
}
static void formula_again(formula *f) { formula_resize(f, (f->t.box.x0 + f->t.box.x1) / 2, (f->t.box.y0 + f->t.box.y1) / 2); }

static formula *formula_new(vm_obj *o, int kind, const char *name)
{
    formula *f = calloc(1, sizeof *f);
    f->kind = kind;
    f->t.cls = &formula_class;
    f->t.name = name;
    f->t.visible = f->t.touchy = f->t.movable = f->t.tracking = 1;
    f->t.obj = o;
    o->data = f;
    return f;
}

static int fraction_create(vm *v, vm_obj *o, int argc, const value *argv)
{
    formula *f = formula_new(o, FX_FRACTION, "RFraction");
    int w, h;
    (void)v;
    f->whole = arg_int(argc, argv, 0, 0);
    f->num = arg_int(argc, argv, 1, 0);
    f->den = arg_int(argc, argv, 2, 0);
    f->font = arg_int(argc, argv, 3, 0);
    f->small = arg_int(argc, argv, 4, 0);
    f->color = arg_int(argc, argv, 5, 0);
    formula_size(f, &w, &h);
    f->t.box.x1 = w;
    f->t.box.y1 = h;
    scene_add(&SC, &f->t);
    return 0;
}

static int chemical_create(vm *v, vm_obj *o, int argc, const value *argv)
{
    formula *f = formula_new(o, FX_CHEMICAL, "RChemical");
    char b[64];
    int w, h;
    (void)v;
    f->text = strdup(arg_text(argc, argv, 0, b, sizeof b));
    f->font = arg_int(argc, argv, 1, 0);
    f->small = arg_int(argc, argv, 2, 0);
    f->color = arg_int(argc, argv, 3, 0);
    formula_size(f, &w, &h);
    f->t.box.x1 = w;
    f->t.box.y1 = h;
    scene_add(&SC, &f->t);
    return 0;
}

/* REquText "12+5" x y font colour radical: a sum set out under each other, or a long division (the sign 0xd6) */
static int equation_create(vm *v, vm_obj *o, int argc, const value *argv)
{
    formula *f = formula_new(o, FX_EQUATION, "REquText");
    const nfnt *n;
    char b[64], *second;
    int x = arg_int(argc, argv, 1, 0), y = arg_int(argc, argv, 2, 0), w1, w2, h, half;
    size_t len;
    (void)v;
    arg_text(argc, argv, 0, b, sizeof b);
    snprintf(b, sizeof b, "%s", arg_text(argc, argv, 0, b, sizeof b));
    len = strlen(b);
    f->text = calloc(1, len + 2);
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)b[i];
        if (c == '+' || c == '-' || c == 'x' || c == 0xd6) { f->op = c; f->text[i] = 0; }
        else f->text[i] = b[i];
    }
    second = f->text + strlen(f->text) + 1;
    f->font = f->small = arg_int(argc, argv, 3, 0);
    f->color = arg_int(argc, argv, 4, 0);
    n = font_get(f->font);
    w1 = text_width(n, f->text);
    w2 = text_width(n, second);
    h = text_height(n);
    f->t.touchy = f->t.movable = 0;
    if (f->op == 0xd6) {
        int left = x - (w1 + 10 + w2) / 2, bar = left + 2 + w2;
        f->x[0] = bar + 8;
        f->y[0] = f->y[1] = y;
        f->x[1] = left;
        f->ly = y - h;
        f->lx = f->x[0] + w1;
        f->t.box.x0 = left - 3;
        f->t.box.x1 = f->x[0] + 3 + w1;
        if ((f->radical = ranim_new(arg_int(argc, argv, 5, 0), bar, f->ly, "RAnimation")) != NULL) f->radical->a.t.touchy = f->radical->a.t.movable = 0;
    } else {
        half = ((w1 > w2 ? w1 : w2) + 10) / 2;
        f->x[0] = x - w1 + half;
        f->y[0] = y - 2;
        f->x[1] = x - w2 + half;
        f->y[1] = y + h;
        f->lx = x - half;
        f->ly = f->y[1];
        f->t.box.x0 = f->lx - 3;
        f->t.box.x1 = x + 3 + half;
    }
    f->t.box.y0 = y - h - 3;
    f->t.box.y1 = y + 3 + h;
    for (int i = 0; i < 2; i++) { f->x[i] -= f->t.box.x0; f->y[i] -= f->t.box.y0; }
    f->lx -= f->t.box.x0;
    f->ly -= f->t.box.y0;
    scene_add(&SC, &f->t);
    return 0;
}

static void formula_destroy(vm *v, vm_obj *o)
{
    formula *f = o->data;
    (void)v;
    if (!f) return;
    leave_group(&f->t);
    trinket_gone(&f->t);
    ranim_free(f->radical);
    free(f->text);
    free(f);
    o->data = NULL;
}

static int formula_play(vm *v, vm_obj *o, const char *m, int argc, const value *argv)
{
    formula *f = o->data;
    (void)v;
    if (!f) return VM_OK;
    if (IS(m, "center")) {
        int w, h;
        rect_size(&f->t.box, &w, &h);
        move_to(&f->t, arg_int(argc, argv, 0, 0) - w / 2, arg_int(argc, argv, 1, 0) - h / 2);
        return VM_OK;
    }
    return trinket_play(&f->t, m, argc, argv);
}

static int formula_set(vm *v, vm_obj *o, const char *p, const value *val)
{
    formula *f = o->data;
    char b[64];
    (void)v;
    if (is_signal(p) || !f) return VM_PROP_STORE;
    if (f->kind == FX_FRACTION && (IS(p, "wholePart") || IS(p, "numerator") || IS(p, "denominator"))) {
        *(*p == 'w' ? &f->whole : *p == 'n' ? &f->num : &f->den) = vint(val);
        formula_again(f);
        return VM_OK;
    }
    if (f->kind == FX_CHEMICAL && IS(p, "chemical")) { char *s = strdup(vtext(val, b, sizeof b)); free(f->text); f->text = s; formula_again(f); return VM_OK; }
    if (IS(p, "cursor")) { set_cursors(&f->t, val); return VM_OK; }
    if (f->radical && (IS(p, "z") || IS(p, "visible"))) trinket_set(&f->radical->a.t, p, val);
    return trinket_set(&f->t, p, val);
}

static int formula_get(vm *v, vm_obj *o, const char *p, int argc, const value *argv, value *out)
{
    formula *f = o->data;
    (void)v; (void)argc; (void)argv;
    if (is_signal(p) || !f) return VM_PROP_STORE;
    if (IS(p, "wholePart")) { val_int(out, f->whole); return VM_OK; }
    if (IS(p, "numerator")) { val_int(out, f->num); return VM_OK; }
    if (IS(p, "denominator")) { val_int(out, f->den); return VM_OK; }
    if (IS(p, "chemical")) { val_auto(out, f->text ? f->text : ""); return VM_OK; }
    return trinket_get(&f->t, p, out);
}

static const vm_class c_fraction = { "RFraction", fraction_create, formula_destroy, formula_play, formula_set, formula_get, NULL };
static const vm_class c_chemical = { "RChemical", chemical_create, formula_destroy, formula_play, formula_set, formula_get, NULL };
static const vm_class c_equation = { "REquText", equation_create, formula_destroy, formula_play, formula_set, formula_get, NULL };

/* ---------------------------------------------------------------- RFractionMath w n d w n d */

typedef struct { int w[2], n[2], d[2], m[2], rw, rn, rd; } fracmath;

static int fracmath_create(vm *v, vm_obj *o, int argc, const value *argv)
{
    fracmath *f = calloc(1, sizeof *f);
    (void)v;
    for (int i = 0; i < 2; i++) {
        f->w[i] = arg_int(argc, argv, i * 3, 0);
        f->n[i] = arg_int(argc, argv, i * 3 + 1, 0);
        f->d[i] = arg_int(argc, argv, i * 3 + 2, 0);
    }
    o->data = f;
    return 0;
}

static void plain_destroy(vm *v, vm_obj *o) { (void)v; free(o->data); o->data = NULL; }

static void fracmath_reduce(fracmath *f)
{
    int a = abs(f->m[0]), b = abs(f->rd), t;
    if (!f->rd) return;
    while (b) { t = a % b; a = b; b = t; }
    if (!a) a = 1;
    f->m[0] /= a;
    f->rd /= a;
    f->rw = f->m[0] / f->rd;
    f->rn = f->m[0] % f->rd;
    if (!f->rn) f->rd = 0;
}

static int fracmath_play(vm *v, vm_obj *o, const char *m, int argc, const value *argv)
{
    fracmath *f = o->data;
    int whole = !f->d[0] && !f->d[1];
    (void)v; (void)argc; (void)argv;
    if (IS(m, "add") || IS(m, "subtract")) {
        int s = *m == 'a' ? 1 : -1;
        if (whole) { f->rw = f->w[0] + s * f->w[1]; return VM_OK; }
        if (!f->d[0]) f->d[0] = f->d[1];
        if (!f->d[1]) f->d[1] = f->d[0];
        f->rd = f->d[0] * f->d[1];
        f->m[0] = (f->w[0] * f->d[0] + f->n[0]) * f->d[1] + s * (f->w[1] * f->d[1] + f->n[1]) * f->d[0];
        fracmath_reduce(f);
        return VM_OK;
    }
    if (IS(m, "multiply") || IS(m, "divide")) {
        if (whole && *m == 'm') { f->rw = f->w[0] * f->w[1]; return VM_OK; }
        for (int i = 0; i < 2; i++) { if (!f->d[i]) f->d[i] = 1; f->m[i] = f->w[i] * f->d[i] + f->n[i]; }
        f->rd = f->d[0] * (*m == 'm' ? f->d[1] : f->m[1]);
        f->m[0] *= *m == 'm' ? f->m[1] : f->d[1];
        fracmath_reduce(f);
        return VM_OK;
    }
    return VM_UNKNOWN;
}

static int fracmath_get(vm *v, vm_obj *o, const char *p, int argc, const value *argv, value *out)
{
    const fracmath *f = o->data;
    (void)v; (void)argc; (void)argv;
    if (IS(p, "whole")) { val_int(out, f->rw); return VM_OK; }
    if (IS(p, "numerator")) { val_int(out, f->rn); return VM_OK; }
    if (IS(p, "denominator")) { val_int(out, f->rd); return VM_OK; }
    return VM_PROP_STORE;
}

static const vm_class c_fracmath = { "RFractionMath", fracmath_create, plain_destroy, fracmath_play, NULL, fracmath_get, NULL };

/* ---------------------------------------------------------------- EPAMatch left box, right box, entries font colour
 * Two columns; a line is drawn from an entry to one on the other side: press, move, let go, or click and click. */

#define EM_MAX 12
typedef struct { int l, r; ranim *a; } em_line;
typedef struct epamatch {
    trinket drag;           /* first: the line that follows the pointer */
    vm_obj *obj;
    rect side[2];
    int count, font, color, z, right_id, line_id, cursor, grab;
    trinket spot[2][EM_MAX];
    rtext *text[2][EM_MAX];
    int n[2];
    em_line line[EM_MAX * EM_MAX], good[EM_MAX * EM_MAX];
    int nlines, ngood;
    int want[EM_MAX * EM_MAX][2], nwant;
    int from_side, from, left_start;
    int x0, y0, x1, y1;
} epamatch;

static void em_paint(trinket *t, uint8_t *fb, const rect *c, int dx, int dy)
{
    const epamatch *e = (const epamatch *)t;
    int ax = e->x1 - e->x0, ay = e->y1 - e->y0, n = abs(ax) > abs(ay) ? abs(ax) : abs(ay);
    for (int i = 0; i <= n; i++) {
        int x = e->x0 + (n ? ax * i / n : 0) - dx, y = e->y0 + (n ? ay * i / n : 0) - dy;
        fill_rect(fb, c, x - 2, y - 2, x + 2, y + 2, 3);
    }
}
static const trinket_class em_class = { em_paint, NULL, NULL };
static void nothing_paint(trinket *t, uint8_t *fb, const rect *c, int dx, int dy) { (void)t; (void)fb; (void)c; (void)dx; (void)dy; }
static const trinket_class spot_class = { nothing_paint, NULL, NULL };

static void em_drag_box(epamatch *e)
{
    rect r;
    e->x1 = mouse_x;
    e->y1 = mouse_y;
    r.x0 = (e->x0 < e->x1 ? e->x0 : e->x1) - 3;
    r.x1 = (e->x0 > e->x1 ? e->x0 : e->x1) + 3;
    r.y0 = (e->y0 < e->y1 ? e->y0 : e->y1) - 3;
    r.y1 = (e->y0 > e->y1 ? e->y0 : e->y1) + 3;
    trinket_set_box(&e->drag, &r);
    scene_invalidate(&SC, &r);
}

static void em_line_down(trinket *t, int event, int dx, int dy)
{
    epamatch *e = t->hook_arg;
    (void)dx; (void)dy;
    if (event != TE_DOWN && event != TE_DBLCLICK) return;
    for (int i = 0; i < e->nlines; i++) if (&e->line[i].a->a.t == t) {
        ranim_free(e->line[i].a);
        e->line[i] = e->line[--e->nlines];
        fire(e->obj, "lineDeleted");
        return;
    }
}

static void em_connect(epamatch *e, int l, int r)
{
    ranim *a;
    int h = (e->side[0].y1 - e->side[0].y0) / e->count, n;
    for (int i = 0; i < e->nlines; i++) if (e->line[i].l == l && e->line[i].r == r) { em_line_down(&e->line[i].a->a.t, TE_DOWN, 0, 0); return; }
    for (int i = 0; i < e->ngood; i++) if (e->good[i].l == l && e->good[i].r == r) return;
    if (e->nlines == EM_MAX * EM_MAX || !(a = still(e->line_id, 1, e->z))) return;
    n = anim_frame_count(&a->a);
    if (r < l) {
        move_to(&a->a.t, e->side[0].x1, e->side[0].y0 + h / 2 - h * (n / 2 - l));
        anim_set_frame(&a->a, n - (l - r) + 1);
    } else {
        move_to(&a->a.t, e->side[0].x1, e->side[0].y0 + h / 2 + h * l);
        anim_set_frame(&a->a, r - l + 1);
    }
    a->a.t.movable = 0;
    a->a.t.hook = em_line_down;
    a->a.t.hook_arg = e;
    if (e->cursor) a->a.t.cursor = e->cursor;
    if (e->grab) a->a.t.grab = e->grab;
    e->line[e->nlines].l = l;
    e->line[e->nlines].r = r;
    e->line[e->nlines++].a = a;
    fire(e->obj, "lineCreated");
}

static void em_drag_hook(trinket *t, int event, int dx, int dy)
{
    epamatch *e = (epamatch *)t;
    const rect *s = &e->spot[e->from_side][e->from].box;
    (void)dx; (void)dy;
    if (event != TE_UP) return;
    if (mouse_x >= s->x0 && mouse_x < s->x1 && mouse_y >= s->y0 && mouse_y < s->y1) {
        if (!e->left_start++) return;  /* a click on it: the line follows the pointer to the next */
    }
    track_trinket(t, 0, 0);
    trinket_set_visible(t, 0);
    for (int i = 0; i < e->n[!e->from_side]; i++) {
        const rect *b = &e->spot[!e->from_side][i].box;
        if (mouse_x < b->x0 || mouse_x >= b->x1 || mouse_y < b->y0 || mouse_y >= b->y1) continue;
        if (e->from_side) em_connect(e, i, e->from); else em_connect(e, e->from, i);
        return;
    }
}

static void em_spot_hook(trinket *t, int event, int dx, int dy)
{
    epamatch *e = t->hook_arg;
    (void)dx; (void)dy;
    if (event != TE_DOWN && event != TE_DBLCLICK) return;
    e->from_side = t >= &e->spot[1][0];
    e->from = (int)(t - &e->spot[e->from_side][0]);
    e->left_start = 0;
    e->x0 = e->from_side ? t->box.x0 : t->box.x1;
    e->y0 = (t->box.y0 + t->box.y1) / 2;
    em_drag_box(e);
    trinket_set_visible(&e->drag, 1);
    track_trinket(&e->drag, 1, 0);
}

static epamatch *the_match;
static void match_update(void) { if (the_match && held == &the_match->drag) em_drag_box(the_match); }

static int epamatch_create(vm *v, vm_obj *o, int argc, const value *argv)
{
    epamatch *e = calloc(1, sizeof *e);
    (void)v;
    e->obj = o;
    for (int i = 0; i < 2; i++) {
        e->side[i].x0 = arg_int(argc, argv, i * 4, 0);
        e->side[i].y0 = arg_int(argc, argv, i * 4 + 1, 0);
        e->side[i].x1 = arg_int(argc, argv, i * 4 + 2, 0);
        e->side[i].y1 = arg_int(argc, argv, i * 4 + 3, 0);
    }
    e->count = arg_int(argc, argv, 8, 1);
    if (e->count < 1) e->count = 1;
    if (e->count > EM_MAX) e->count = EM_MAX;
    e->font = arg_int(argc, argv, 9, 0);
    e->color = arg_int(argc, argv, 10, 0);
    e->z = 10;
    e->drag.cls = &em_class;
    e->drag.name = "EPALine";
    e->drag.z = 30;
    e->drag.tracking = 1;
    e->drag.hook = em_drag_hook;
    scene_add(&SC, &e->drag);
    for (int s = 0; s < 2; s++) {
        int h = (e->side[s].y1 - e->side[s].y0) / e->count;
        e->n[s] = e->count;
        for (int i = 0; i < e->count; i++) {
            trinket *t = &e->spot[s][i];
            t->cls = &spot_class;
            t->name = "EPAMatch entry";
            t->z = e->z;
            t->visible = t->touchy = t->tracking = 1;
            t->hook = em_spot_hook;
            t->hook_arg = e;
            t->box.x0 = e->side[s].x0;
            t->box.x1 = e->side[s].x1;
            t->box.y0 = e->side[s].y0 + i * h;
            t->box.y1 = t->box.y0 + h;
            scene_add(&SC, t);
        }
    }
    the_match = e;
    o->data = e;
    return 0;
}

static void epamatch_destroy(vm *v, vm_obj *o)
{
    epamatch *e = o->data;
    (void)v;
    if (!e) return;
    for (int i = 0; i < e->nlines; i++) ranim_free(e->line[i].a);
    for (int i = 0; i < e->ngood; i++) ranim_free(e->good[i].a);
    for (int s = 0; s < 2; s++) for (int i = 0; i < e->count; i++) {
        trinket_gone(&e->spot[s][i]);
        if (e->text[s][i]) rtext_free(e->text[s][i]);
    }
    trinket_gone(&e->drag);
    if (the_match == e) the_match = NULL;
    free(e);
    o->data = NULL;
}

/* "3 first_word second@one ...": a number, then so many words, whose @ are spaces */
static const char *em_word(const char *p, char *out, size_t cap)
{
    size_t n = 0;
    while (*p == ' ') p++;
    for (; *p && *p != ' '; p++) if (n + 1 < cap) out[n++] = *p == '@' ? ' ' : *p;
    out[n] = 0;
    while (*p == ' ') p++;
    return p;
}

static int epamatch_play(vm *v, vm_obj *o, const char *m, int argc, const value *argv)
{
    epamatch *e = o->data;
    char b[64], w[200];
    const char *p = arg_text(argc, argv, 0, b, sizeof b);
    if (!e) return VM_OK;
    if (IS(m, "leftEntries") || IS(m, "rightEntries")) {
        int s = *m == 'r', n;
        p = em_word(p, w, sizeof w);
        n = atoi(w);
        if (n > e->count) n = e->count;
        for (int i = 0; i < n; i++) {
            rtext *t;
            int tw, th, bw, bh;
            p = em_word(p, w, sizeof w);
            if (e->text[s][i]) rtext_free(e->text[s][i]);
            t = e->text[s][i] = plain_text(w, e->font, e->color, e->z);
            t->t.touchy = t->t.movable = 0;
            rect_size(&t->t.box, &tw, &th);
            rect_size(&e->spot[s][i].box, &bw, &bh);
            move_to(&t->t, s ? e->spot[s][i].box.x0 : e->spot[s][i].box.x1 - tw, e->spot[s][i].box.y0 + (bh - th) / 2);
        }
        for (int i = n; i < e->count; i++) { e->spot[s][i].touchy = 0; if (hover == &e->spot[s][i]) hover = NULL; }
        e->n[s] = n;
        return VM_OK;
    }
    if (IS(m, "answers")) {
        p = em_word(p, w, sizeof w);
        e->nwant = 0;
        for (int n = atoi(w); n > 0 && *p && e->nwant < EM_MAX * EM_MAX; n--) {
            p = em_word(p, w, sizeof w);
            e->want[e->nwant][0] = atoi(w);
            p = em_word(p, w, sizeof w);
            e->want[e->nwant++][1] = atoi(w);
        }
        return VM_OK;
    }
    if (IS(m, "checkAnswers")) {
        for (int i = 0; i < e->nlines; i++) {
            em_line *l = &e->line[i];
            int k = 0, frame, x, y;
            while (k < e->nwant && (e->want[k][0] != l->l || e->want[k][1] != l->r)) k++;
            if (k == e->nwant) continue;
            frame = anim_frame_number(&l->a->a);
            anim_set_frame(&l->a->a, 1);
            x = l->a->a.t.box.x0;
            y = l->a->a.t.box.y0;
            ranim_free(l->a);
            l->a = still(e->right_id, 1, e->z);
            if (l->a) {
                l->a->a.t.movable = l->a->a.t.touchy = 0;
                move_to(&l->a->a.t, x, y);
                anim_set_frame(&l->a->a, frame);
            }
            e->good[e->ngood++] = *l;
            e->line[i--] = e->line[--e->nlines];
        }
        /* 1 all found; 2 what is there is right, but some are missing */
        vm_set_result(v, e->nlines ? 0 : e->ngood == e->nwant ? 1 : 2);
        return VM_OK;
    }
    return VM_UNKNOWN;
}

static int epamatch_set(vm *v, vm_obj *o, const char *p, const value *val)
{
    epamatch *e = o->data;
    (void)v;
    if (!e) return VM_PROP_STORE;
    if (IS(p, "connection")) { e->line_id = vint(val); return VM_OK; }
    if (IS(p, "correctConnection")) { e->right_id = vint(val); return VM_OK; }
    if (IS(p, "grabCursor")) { e->cursor = vint(val); return VM_OK; }
    if (IS(p, "spotCursor")) { e->grab = vint(val); return VM_OK; }
    return VM_PROP_STORE;
}

static const vm_class c_epamatch = { "EPAMatch", epamatch_create, epamatch_destroy, epamatch_play, epamatch_set, NULL, NULL };

/* ---------------------------------------------------------------- Paragraph words x y width, sentence x y width gap, answers font
 * A sentence with gaps of three shapes, and word blocks of those shapes to fill them. */

#define PG_FONT 1160
#define PG_SLOT 0x2f6d
#define PG_BLOCKS 64
typedef struct paragraph paragraph;
typedef struct block {
    paragraph *p;
    group g;            /* left piece, middle ones, right piece, text */
    int x, y, ox, oy, type, mids, sentence;
    char text[64], want[64];
    int has_want;
    struct block *blank;  /* the gap a held one left behind */
} block;
struct paragraph {
    vm_obj *obj;
    int sx, sy, swidth, gap, dx, dy, dwidth, z;
    block *b[PG_BLOCKS];  /* in the order of the sentence, then the words */
    int n, mids[3];
};
static const char pg_mark[3] = { '*', '@', '&' };
static const int pg_art[3] = { 0x2f6f, 0x2f6e, 0x2f70 };

static void block_z(block *b, int z)
{
    for (int i = 0; i < b->g.n; i++) set_z(b->g.m[i].t, z + (i == b->g.n - 1));
}

static void block_place(block *b, int x, int y)
{
    rect r;
    b->x = x;
    b->y = y;
    for (int i = 0; i < b->g.n - 1; i++) { trinket *t = b->g.m[i].t; move_to(t, x, y); x += t->box.x1 - t->box.x0; }
    if (!b->g.n) return;
    r = b->g.m[0].t->box;
    r.x1 = x;
    center_in(b->g.m[b->g.n - 1].t, &r);
}

static void block_event(group *g, int event);

static void block_build(block *b, int mids)
{
    int on = b->g.touchy, z = b->p->z;
    group_empty(&b->g);
    b->g.on = block_event;
    b->g.cursor = b->g.grab = 1000;
    b->mids = mids;
    for (int i = 0; i < mids + 2; i++) {
        ranim *r = still(pg_art[b->type], i == 0 ? 1 : i <= mids ? 2 : 3, z);
        if (r) group_add(&b->g, &r->a.t, 0, 1);
    }
    group_add(&b->g, &plain_text(b->text, PG_FONT, 0, z + 1)->t, 0, 1);
    block_place(b, b->x, b->y);
    group_enable(&b->g, on);
}

static void block_text(block *b, const char *s)
{
    rtext *t = (rtext *)b->g.m[b->g.n - 1].t;
    snprintf(b->text, sizeof b->text, "%s", s);
    rtext_set_text(t, s);
    block_place(b, b->x, b->y);
}

static block *block_new(paragraph *p, int type, const char *text, int x, int y, int sentence)
{
    block *b;
    if (p->n == PG_BLOCKS) return NULL;
    b = calloc(1, sizeof *b);
    b->p = p;
    b->type = type;
    b->x = b->ox = x;
    b->y = b->oy = y;
    b->sentence = sentence;
    snprintf(b->text, sizeof b->text, "%s", text);
    p->b[p->n++] = b;
    return b;
}

static void block_free(block *b)
{
    paragraph *p = b->p;
    for (int i = 0; i < p->n; i++) if (p->b[i] == b) { memmove(&p->b[i], &p->b[i + 1], (size_t)(--p->n - i) * sizeof *p->b); break; }
    group_empty(&b->g);
    free(b);
}

static void paragraph_check(paragraph *p)
{
    int all = 1;
    for (int i = 0; i < p->n; i++) if (p->b[i]->sentence && !p->b[i]->text[0]) return;
    for (int i = 0; i < p->n; i++) {
        block *b = p->b[i];
        if (!b->sentence) continue;
        if (b->has_want && strcmp(b->text, b->want) != 0) { all = 0; continue; }
        group_enable(&b->g, 0);
        fire(p->obj, "filledSlot");
    }
    fire(p->obj, all ? "completedProblem" : "incompletedProblem");
}

static void block_event(group *g, int event)
{
    static const rect tray = { 158, 0, 488, 77 };
    block *b = (block *)((char *)g - offsetof(block, g)), *to = NULL;
    paragraph *p = b->p;
    rect r = group_box(g);
    int best = 0;
    if (event == TE_DOWN) {
        if (b->sentence) {
            /* an empty gap of its shape stays in its place */
            block *e = block_new(p, b->type, "", b->x, b->y, 1);
            if (!e) return;
            memcpy(e->want, b->want, sizeof e->want);
            e->has_want = b->has_want;
            block_build(e, b->mids);
            b->sentence = 0;
            b->blank = e;
        }
        block_z(b, p->z * 2);
        fire(p->obj, "pickupBlock");
        return;
    }
    if (event != TE_UP) return;
    block_z(b, p->z);
    if (!overlap(&r, &tray)) {
        for (int i = 0; i < p->n; i++) {
            block *s = p->b[i];
            rect q;
            int a;
            if (!s->sentence || s->type != b->type || s->text[0]) continue;
            q = group_box(&s->g);
            if ((a = overlap(&r, &q)) > best) { best = a; to = s; }
        }
        if (!to) to = b->blank;  /* back into the gap it came from */
    }
    if (!to) {
        b->blank = NULL;
        block_place(b, b->ox, b->oy);
        fire(p->obj, "returnedBlock");
        return;
    }
    block_text(to, b->text);
    to->ox = b->ox;
    to->oy = b->oy;
    block_z(to, p->z);
    group_enable(&to->g, 1);
    block_free(b);
    if (!best) { fire(p->obj, "returnedBlock"); return; }
    fire(p->obj, "placedBlock");
    paragraph_check(p);
}

static const char *pg_word(const char *s, char *out, size_t cap)
{
    size_t n = 0;
    while (*s && strchr(" \r\n\t", *s)) s++;
    for (; *s && !strchr(" \r\n\t", *s); s++) if (n + 1 < cap) out[n++] = *s;
    out[n] = 0;
    return s;
}

/* a word of the sentence that is given: drawn into the background */
static void pg_draw_word(paragraph *p, const char *word, int *x, int *y, int *line)
{
    const nfnt *f = font_get(PG_FONT);
    ranim *a[3];
    int w[3], n, total, at, h;
    rect r;
    for (int i = 0; i < 3; i++) {
        if (!(a[i] = still(PG_SLOT, i + 1, 0))) { while (i--) ranim_free(a[i]); return; }
        w[i] = a[i]->a.t.box.x1 - a[i]->a.t.box.x0;
    }
    h = a[0]->a.t.box.y1 - a[0]->a.t.box.y0;
    n = text_width(f, word) / (w[1] ? w[1] : 1) + 1;
    total = w[0] + w[2] + n * w[1];
    if (*x + total > p->sx + p->swidth) { *x = p->sx; *y += h + ((++*line & 1) ? p->gap : 0); }
    at = *x;
    for (int i = 0; i < n + 2; i++) {
        int k = i == 0 ? 0 : i <= n ? 1 : 2;
        stamp_anim(&a[k]->a, at, *y, 0);
        at += w[k];
    }
    r.x0 = r.y0 = 0;
    r.x1 = SC.bg_w;
    r.y1 = SC.bg_h;
    if (f && bg) nfnt_draw(f, bg, &r, *x + (total - text_width(f, word)) / 2, *y + (h - text_height(f)) / 2 + f->ascent, word, strlen(word), 0);
    *x += total;
    for (int i = 0; i < 3; i++) ranim_free(a[i]);
}

static int paragraph_create(vm *v, vm_obj *o, int argc, const value *argv)
{
    paragraph *p = calloc(1, sizeof *p);
    char *words, *sentence, *answers, w[128];
    const char *s, *ans;
    block *pool[PG_BLOCKS];
    int np = 0, x, y, line, row_w[16] = { 0 }, row_of[PG_BLOCKS], row = 0, first;
    (void)v;
    p->obj = o;
    p->z = 20;
    p->dx = arg_int(argc, argv, 1, 0);
    p->dy = arg_int(argc, argv, 2, 0);
    p->dwidth = arg_int(argc, argv, 3, 0);
    p->sx = arg_int(argc, argv, 5, 0);
    p->sy = arg_int(argc, argv, 6, 0);
    p->swidth = arg_int(argc, argv, 7, 0);
    p->gap = arg_int(argc, argv, 9, 0);
    for (int i = 0; i < 3; i++) p->mids[i] = 1;
    o->data = p;
    words = load_text(arg_int(argc, argv, 0, 0));
    sentence = load_text(arg_int(argc, argv, 4, 0));
    answers = load_text(arg_int(argc, argv, 8, 0));
    if (!words || !sentence || !answers) { free(words); free(sentence); free(answers); return 0; }

    /* the word blocks, as long as the longest of their shape, in any order, each row in the middle */
    first = p->n;
    for (s = pg_word(words, w, sizeof w); w[0] && np < 40; s = pg_word(s, w, sizeof w)) {
        size_t n = strlen(w);
        int type = 0, mids;
        ranim *a;
        block *b;
        while (type < 3 && w[n - 1] != pg_mark[type]) type++;
        if (type == 3) { vm_log("natives: Paragraph: %s has no shape\n", w); continue; }
        w[n - 1] = 0;
        if (!(b = block_new(p, type, w, p->dx, p->dy, 0))) break;
        b->g.touchy = b->g.movable = 1;
        if ((a = still(pg_art[type], 2, 0)) != NULL) {
            int mw = a->a.t.box.x1 - a->a.t.box.x0;
            mids = text_width(font_get(PG_FONT), w) / (mw ? mw : 1) + 1;
            if (mids > p->mids[type]) p->mids[type] = mids;
            ranim_free(a);
        }
        pool[np++] = b;
    }
    (void)first;
    for (int i = np - 1; i > 0; i--) { int k = rand_between(0, i); block *t = pool[i]; pool[i] = pool[k]; pool[k] = t; }
    x = p->dx;
    y = p->dy;
    for (int i = 0; i < np; i++) {
        rect r;
        block_build(pool[i], p->mids[pool[i]->type]);
        r = group_box(&pool[i]->g);
        if (x + r.x1 - r.x0 > p->dx + p->dwidth && x > p->dx && row < 15) { x = p->dx; y += r.y1 - r.y0; row++; }
        block_place(pool[i], x, y);
        row_of[i] = row;
        row_w[row] += r.x1 - r.x0;
        x += r.x1 - r.x0;
    }
    for (int i = 0; i < np; i++) {
        block *b = pool[i];
        block_place(b, b->x + (p->dwidth - row_w[row_of[i]]) / 2, b->y);
        b->ox = b->x;
        b->oy = b->y;
    }

    x = p->sx;
    y = p->sy;
    line = 1;
    ans = answers;
    for (s = pg_word(sentence, w, sizeof w); w[0]; s = pg_word(s, w, sizeof w)) {
        int type = 0;
        block *b;
        rect r;
        while (type < 3 && w[0] != pg_mark[type]) type++;
        if (type == 3) { pg_draw_word(p, w, &x, &y, &line); continue; }
        if (!(b = block_new(p, type, "", x, y, 1))) break;
        ans = pg_word(ans, b->want, sizeof b->want);
        b->has_want = 1;
        block_build(b, p->mids[type]);
        r = group_box(&b->g);
        if (x + r.x1 - r.x0 > p->sx + p->swidth) {
            x = p->sx;
            y += r.y1 - r.y0 + ((++line & 1) ? p->gap : 0);
            block_place(b, x, y);
        }
        x += r.x1 - r.x0;
    }
    free(words);
    free(sentence);
    free(answers);
    return 0;
}

static void paragraph_destroy(vm *v, vm_obj *o)
{
    paragraph *p = o->data;
    (void)v;
    if (!p) return;
    while (p->n) block_free(p->b[p->n - 1]);
    free(p);
    o->data = NULL;
}

static int paragraph_play(vm *v, vm_obj *o, const char *m, int argc, const value *argv)
{
    paragraph *p = o->data;
    (void)v; (void)argc; (void)argv;
    if (!p) return VM_OK;
    if (IS(m, "deleteHeader")) { for (int i = p->n - 1; i >= 0; i--) if (!p->b[i]->sentence) block_free(p->b[i]); return VM_OK; }
    return VM_UNKNOWN;
}

static int paragraph_set(vm *v, vm_obj *o, const char *prop, const value *val)
{
    paragraph *p = o->data;
    (void)v;
    if (!p || !IS(prop, "priority")) return VM_PROP_STORE;
    p->z = vint(val);
    for (int i = 0; i < p->n; i++) block_z(p->b[i], p->z);
    return VM_OK;
}

static int paragraph_get(vm *v, vm_obj *o, const char *prop, int argc, const value *argv, value *out)
{
    (void)v; (void)argc; (void)argv;
    if (o->data && IS(prop, "priority")) { val_int(out, ((paragraph *)o->data)->z); return VM_OK; }
    return VM_PROP_STORE;
}

static const vm_class c_paragraph = { "Paragraph", paragraph_create, paragraph_destroy, paragraph_play, paragraph_set, paragraph_get, NULL };

/* ---------------------------------------------------------------- RLine, RSimpleLine, RCurve, RBounce
 * RMultiTrinkets that move by themselves. Places and speeds are 16.16. */

enum { PA_LINE, PA_SIMPLE, PA_CURVE, PA_BOUNCE };
typedef struct path {
    group g;                /* first */
    int kind, on;
    int32_t x, y, vx, vy;
    uint32_t last;
    int left;               /* the lines: ms still to go, -1 over */
    int radius, last_step, step, skip, from, scale, height, flip;     /* RCurve */
    int32_t lo_x, lo_y, hi_x, hi_y;                                  /* RBounce */
    int bounces, sfx, limit;
    uint32_t start;
    struct path *next;
} path;
static path *paths;

static void path_move(path *p, int32_t dx, int32_t dy)
{
    int32_t x = p->x, y = p->y;
    p->x += dx;
    p->y += dy;
    dx = (p->x >> 16) - (x >> 16);
    dy = (p->y >> 16) - (y >> 16);
    if (dx || dy) group_move(&p->g, dx, dy);
}

static void path_aim(path *p, int x, int y, int steps)
{
    if (steps < 1) steps = 1;
    p->vx = (int32_t)((x * 65536 - p->x) / steps);
    p->vy = (int32_t)((y * 65536 - p->y) / steps);
}

static void path_speed(path *p, int dx, int dy, int speed)
{
    double n = sqrt((double)dx * dx + (double)dy * dy);
    p->vx = n > 0 ? (int32_t)(dx / n * 65536 / (speed ? speed : 1)) : 0;
    p->vy = n > 0 ? (int32_t)(dy / n * 65536 / (speed ? speed : 1)) : 0;
}

static void curve_step(path *p)
{
    if (p->step > p->last_step) {
        /* back to the first frame, for the next jump [pauseItemAnimation: gotoVisibleFrame 1] */
        for (int i = 0; i < p->g.n; i++) if (p->g.m[i].t->cls != &rtext_class) anim_set_frame((anim *)p->g.m[i].t, 1);
        p->on = 0;
        fire(p->g.obj, "finished");
        return;
    }
    if (p->step == 0) {
        p->step = 1;
        p->from++;
        if (p->flip) {
            int d = ((p->flip & 1) && p->vx < 0 ? 1 : 0) | ((p->flip & 2) && p->vy > 0 ? 2 : 0);
            for (int i = 0; i < p->g.n; i++) if (p->g.m[i].t->cls != &rtext_class) anim_set_dir((anim *)p->g.m[i].t, d);
            p->last = real_now;
            return;
        }
    }
    if (real_now - p->last < (uint32_t)p->scale) return;
    if (p->step >= p->from && p->step <= p->radius) {
        int32_t a = (int32_t)(sin(3.14159265359 * p->step / p->radius) * p->height * 65536);
        int32_t b = (int32_t)(sin(3.14159265359 * (p->step - 1) / p->radius) * p->height * 65536);
        path_move(p, p->vx, p->vy - (a - b));
    }
    for (int i = 0; i < p->g.n; i++) if (p->g.m[i].t->cls != &rtext_class) {
        anim *a = (anim *)p->g.m[i].t;
        int n = anim_frame_number(a);
        if (n < anim_frame_count(a)) anim_set_frame(a, n + 1);
        if (a->on_advance && ((ranim *)a)->notify) a->on_advance(a);  /* [advanceItemFrame] */
    }
    p->step++;
    p->last = real_now;
}

static void bounce_step(path *p)
{
    int32_t fix = 0, fix_x = 0, ms = (int32_t)(real_now - p->last);
    int hit = 0;
    if (!p->start) p->start = p->last;
    if (ms > 100) ms = 100;
    if (p->y > p->hi_y) {
        p->vy = -p->vy;
        fix = p->hi_y - p->y;
        if (!p->limit || (int)(real_now - p->start) >= p->limit) p->bounces++;
        if (p->bounces > (p->limit ? 0 : 2)) { p->on = 0; fire(p->g.obj, "finished"); return; }
        hit = 1;
    }
    if (p->y < p->lo_y) { p->vy = -p->vy; fix = p->lo_y - p->y; hit = 1; }
    if (p->x > p->hi_x) { p->vx = -p->vx; fix_x = p->hi_x - p->x; hit = 1; }
    if (p->x < p->lo_x) { p->vx = -p->vx; fix_x = p->lo_x - p->x; hit = 1; }
    path_move(p, p->vx * ms + fix_x, p->vy * ms + fix);
    if (hit && p->sfx) soundbank_play_ex(p->sfx, 100, 0);
    p->last = real_now;
}

static void paths_update(void)
{
    for (path *p = paths; p; p = p->next) {
        if (paths_paused()) { if (p->start) p->start += real_now - p->last; p->last = real_now; continue; }
        if (!p->on) { p->last = real_now; continue; }
        if (p->kind == PA_CURVE) curve_step(p);
        else if (p->kind == PA_BOUNCE) bounce_step(p);
        else if (p->left == 0) { p->left = -1; fire(p->g.obj, "finished"); }
        else if (p->left > 0) {
            int ms = (int)(real_now - p->last);
            if (ms > p->left) ms = p->left;
            path_move(p, p->vx * ms, p->vy * ms);
            p->left -= ms;
            p->last = real_now;
        }
    }
}

static path *path_new(vm_obj *o, int kind, int x, int y)
{
    path *p = calloc(1, sizeof *p);
    p->g.obj = o;
    p->g.movable = p->g.touchy = 1;
    p->g.cursor = p->g.grab = 1000;
    p->kind = kind;
    p->x = x * 65536;
    p->y = y * 65536;
    p->last = real_now;
    p->next = paths;
    paths = p;
    o->data = p;
    return p;
}

static int line_create(vm *v, vm_obj *o, int argc, const value *argv)
{
    path *p = path_new(o, PA_LINE, arg_int(argc, argv, 0, 0), arg_int(argc, argv, 1, 0));
    (void)v;
    p->left = arg_int(argc, argv, 4, 0) * 6;
    path_aim(p, arg_int(argc, argv, 2, 0), arg_int(argc, argv, 3, 0), p->left);
    return 0;
}

/* RSimpleLine x y x2 y2 speed "animation": it flies a copy of that */
static int simpleline_create(vm *v, vm_obj *o, int argc, const value *argv)
{
    vm_obj *src = arg_object(argc, argv, 5);
    path *p;
    ranim *r;
    line_create(v, o, argc, argv);
    p = o->data;
    p->kind = PA_SIMPLE;
    if (!src || (src->cls != &c_ranimation && src->cls != &c_omanimation) || !src->data) return 0;
    if (!(r = ranim_new(((ranim *)src->data)->id, ANIM_DEFAULT_POS, ANIM_DEFAULT_POS, "RSimpleLine"))) return 0;
    anim_set_frame(&r->a, anim_frame_number(&((ranim *)src->data)->a));
    set_z(&r->a.t, ((ranim *)src->data)->a.t.z);
    if (((ranim *)src->data)->a.state == ANIM_PLAYING) { r->a.repeat = ((ranim *)src->data)->a.repeat; anim_resume(&r->a); }
    p->g.touchy = p->g.movable = 0;
    group_add(&p->g, &r->a.t, 0, 1);
    move_to(&r->a.t, p->x >> 16, p->y >> 16);
    trinket_set_visible(&r->a.t, 0);
    return 0;
}

static int curve_create(vm *v, vm_obj *o, int argc, const value *argv)
{
    path *p = path_new(o, PA_CURVE, arg_int(argc, argv, 0, 0), arg_int(argc, argv, 1, 0));
    (void)v;
    p->height = arg_int(argc, argv, 2, 0);
    p->radius = arg_int(argc, argv, 3, 1);
    if (p->radius < 1) p->radius = 1;
    p->last_step = arg_int(argc, argv, 4, 0);
    p->step = p->last_step + 1;
    p->scale = arg_int(argc, argv, 5, 0) * 100 / p->radius;
    return 0;
}

static int bounce_create(vm *v, vm_obj *o, int argc, const value *argv)
{
    path *p = path_new(o, PA_BOUNCE, arg_int(argc, argv, 0, 0), arg_int(argc, argv, 1, 0));
    (void)v;
    path_speed(p, arg_int(argc, argv, 2, 0), arg_int(argc, argv, 3, 0), arg_int(argc, argv, 4, 0));
    return 0;
}

static void path_destroy(vm *v, vm_obj *o)
{
    path *p = o->data, **pp = &paths;
    if (!p) return;
    while (*pp && *pp != p) pp = &(*pp)->next;
    if (*pp) *pp = p->next;
    group_destroy(v, o);  /* its group is all there is to free */
}

static int path_play(vm *v, vm_obj *o, const char *m, int argc, const value *argv)
{
    path *p = o->data;
    int line;
    if (!p) return VM_OK;
    line = p->kind == PA_LINE || p->kind == PA_SIMPLE;
    if (line && (IS(m, "pause") || IS(m, "resume"))) {
        p->on = *m == 'r';
        p->last = real_now;
        if (p->kind == PA_SIMPLE && p->g.n) trinket_set_visible(p->g.m[0].t, p->on);
        return VM_OK;
    }
    if (!line && IS(m, "start")) { p->on = 1; if (p->kind == PA_CURVE) p->step = 0; p->last = real_now; return VM_OK; }
    if (p->kind == PA_BOUNCE && IS(m, "stop")) { p->on = 0; return VM_OK; }
    return group_play(v, o, m, argc, argv);
}

static int path_set(vm *v, vm_obj *o, const char *prop, const value *val)
{
    path *p = o->data;
    const value *ex;
    int n = vm_set_extra(V, &ex), w[5] = { 0 };
    if (!p || is_signal(prop)) return VM_PROP_STORE;
    w[0] = vint(val);
    for (int i = 0; i < 4 && i < n; i++) w[i + 1] = vint(&ex[i]);
    if (IS(prop, "resetAll")) {
        /* an RBounce's pictures stay where the script has just put them */
        if (p->g.n && p->kind == PA_SIMPLE) move_to(p->g.m[0].t, w[0], w[1]);
        p->x = w[0] * 65536;
        p->y = w[1] * 65536;
        p->on = p->bounces = 0;
        p->start = 0;
        if (p->kind == PA_BOUNCE) path_speed(p, w[2], w[3], w[4]);
        else {
            p->left = w[4] * 6;
            path_aim(p, w[2], w[3], p->left);
            if (p->g.n) trinket_set_visible(p->g.m[0].t, 0);
        }
        return VM_OK;
    }
    if (p->kind == PA_CURVE) {
        if (IS(prop, "skip")) { p->skip = w[0]; return VM_OK; }
        if (IS(prop, "flipDirection")) { p->flip = w[0]; return VM_OK; }
        if (IS(prop, "moveTo")) { path_aim(p, w[0], w[1], p->radius - p->skip); p->from = p->skip; return VM_OK; }
    }
    if (p->kind == PA_BOUNCE) {
        if (IS(prop, "boundingBox")) { p->lo_x = w[0] * 65536; p->lo_y = w[1] * 65536; p->hi_x = w[2] * 65536; p->hi_y = w[3] * 65536; return VM_OK; }
        if (IS(prop, "SFX")) { p->sfx = w[0]; return VM_OK; }
        if (IS(prop, "timeLimit")) { p->limit = w[0] * 100; return VM_OK; }
    }
    return group_set(v, o, prop, val);
}

static int path_get(vm *v, vm_obj *o, const char *prop, int argc, const value *argv, value *out)
{
    const path *p = o->data;
    if (!p) return VM_PROP_STORE;
    if (IS(prop, "x")) { val_int(out, p->x >> 16); return VM_OK; }
    if (IS(prop, "y")) { val_int(out, p->y >> 16); return VM_OK; }
    return group_get(v, o, prop, argc, argv, out);
}

static const vm_class c_line = { "RLine", line_create, path_destroy, path_play, path_set, path_get, NULL };
static const vm_class c_simpleline = { "RSimpleLine", simpleline_create, path_destroy, path_play, path_set, path_get, NULL };
static const vm_class c_curve = { "RCurve", curve_create, path_destroy, path_play, path_set, path_get, NULL };
static const vm_class c_bounce = { "RBounce", bounce_create, path_destroy, path_play, path_set, path_get, NULL };

/* ---------------------------------------------------------------- RNestData, RCliffData: tables for the scripts' variables */

static void set_var(const char *name, const char *text)
{
    value x = { VAL_NONE, 0, 0, NULL, NULL };
    val_auto(&x, text);
    vm_var_set(V, name, &x);
    val_free(&x);
}

typedef struct { char *text; int kind; } leveldata;

static int leveldata_create(vm *v, vm_obj *o, int argc, const value *argv)
{
    leveldata *d = calloc(1, sizeof *d);
    (void)v; (void)argc; (void)argv;
    d->kind = 1;
    o->data = d;
    return 0;
}

static void leveldata_destroy(vm *v, vm_obj *o) { leveldata *d = o->data; if (d) free(d->text); plain_destroy(v, o); }

static int nestdata_play(vm *v, vm_obj *o, const char *m, int argc, const value *argv)
{
    leveldata *d = o->data;
    char w[64], name[64];
    const char *s;
    (void)v;
    if (!d) return VM_OK;
    if (IS(m, "load")) {
        /* id records [numbers in each: 1 plain, 2 fractions, 3 mixed] */
        free(d->text);
        d->text = load_text(arg_int(argc, argv, 0, 0));
        if (has(argc, argv, 2)) d->kind = arg_int(argc, argv, 2, 1);
        return VM_OK;
    }
    if (IS(m, "dataset")) {
        int n = arg_int(argc, argv, 0, 1), to = arg_int(argc, argv, 1, 0), rest = d->kind == 1 ? 1 : d->kind * 2 + 1;
        int fields = d->kind == 1 ? 5 : d->kind + 4 * rest;
        if (!(s = d->text)) return VM_OK;
        for (int i = (n - 1) * fields; i > 0; i--) s = pg_word(s, w, sizeof w);
        for (int i = 1; i <= 5; i++) {
            int k = d->kind == 1 ? 1 : i == 1 ? d->kind : rest;
            for (int j = 1; j <= k; j++) {
                s = pg_word(s, w, sizeof w);
                if (d->kind == 1) snprintf(name, sizeof name, "kLevelData.%d.%d", to, i);
                else snprintf(name, sizeof name, "kLevelData.%d.%d.%d", to, i, j);
                set_var(name, w);
            }
        }
        return VM_OK;
    }
    return VM_UNKNOWN;
}

static int cliffdata_total(const leveldata *d)
{
    int n = 0;
    for (const char *s = d->text; s && *s; s++) n += *s == ';';
    return n > 1 ? n - 1 : 0;  /* the last one closes the table */
}

static int cliffdata_play(vm *v, vm_obj *o, const char *m, int argc, const value *argv)
{
    leveldata *d = o->data;
    char w[64], name[64];
    const char *s;
    (void)v;
    if (!d) return VM_OK;
    if (IS(m, "load")) { free(d->text); d->text = load_text(arg_int(argc, argv, 0, 0)); return VM_OK; }
    if (IS(m, "dataset")) {
        int n = arg_int(argc, argv, 0, 1);
        for (s = d->text; s && *s && n > 0; s++) if (*s == ';') n--;
        if (!s) return VM_OK;
        for (int i = 1; i <= 28; i++) { s = pg_word(s, w, sizeof w); snprintf(name, sizeof name, "kLevelMatrix.%d", i); set_var(name, w); }
        for (int i = 1; i <= 3; i++) {
            int len;
            s = pg_word(s, w, sizeof w);
            snprintf(name, sizeof name, "kLevelAnswer.%d.1", i);
            set_var(name, w);
            s = pg_word(s, w, sizeof w);
            snprintf(name, sizeof name, "kLevelAnswer.%d.2", i);
            set_var(name, w);
            len = atoi(w);
            for (int k = 1; k <= len; k++) { s = pg_word(s, w, sizeof w); snprintf(name, sizeof name, "kLevelWord.%d.%d", i, k); set_var(name, w); }
        }
        return VM_OK;
    }
    return VM_UNKNOWN;
}

static int cliffdata_get(vm *v, vm_obj *o, const char *p, int argc, const value *argv, value *out)
{
    (void)v; (void)argc; (void)argv;
    if (o->data && IS(p, "totalMatrix")) { val_int(out, cliffdata_total(o->data)); return VM_OK; }
    return VM_PROP_STORE;
}

static const vm_class c_nestdata = { "RNestData", leveldata_create, leveldata_destroy, nestdata_play, NULL, NULL, NULL };
static const vm_class c_cliffdata = { "RCliffData", leveldata_create, leveldata_destroy, cliffdata_play, NULL, cliffdata_get, NULL };
