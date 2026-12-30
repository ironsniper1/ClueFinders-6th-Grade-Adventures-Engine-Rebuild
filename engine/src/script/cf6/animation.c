/* RAnimation, OMAnimation, RHotSpot and RPButton. */

typedef struct ranim ranim;
struct ranim {
    anim a;             /* first: its trinket is this one's address */
    afile *f;
    int id;
    vm_obj *obj;        /* the script's object, or NULL for one an action or a character made */
    int org_x, org_y;   /* where PlayAnimAction puts it back [dragOffset] */
    int notify;         /* frameNotify wanted [usesFrameCallback] */
    int end_frame;      /* pauses at this cel [attachedPath] */
    int toggles;        /* a click makes it follow the pointer ["tracking"] */
    int fin_off;        /* nobody is told that it finished: a PlayAnimAction took the script's place */
    void (*fin)(ranim *r, void *arg);
    void *fin_arg;
    void (*step)(ranim *r, void *arg);  /* called at each step forward [MoveXAction ...] */
    void *step_arg;
    struct { int id, voice; } snd[6];
};

static void ranim_stop_sounds(ranim *r)
{
    for (int i = 0; i < 6; i++) if (r->snd[i].id) { mixer_stop_voice(r->snd[i].voice, r->snd[i].id); r->snd[i].id = 0; }
}

static void ranim_on_sound(anim *a, int id)
{
    ranim *r = (ranim *)a;
    int v = soundbank_play_ex(id, 100, 0), k = 0;
    if (v < 0) return;
    for (int i = 0; i < 6; i++) if (!r->snd[i].id || !mixer_busy(r->snd[i].id)) { k = i; break; }
    r->snd[k].id = id;
    r->snd[k].voice = v;
}

static void ranim_on_special(anim *a) { fire(((ranim *)a)->obj, "special"); }
static void ranim_on_pause(anim *a) { ranim_stop_sounds((ranim *)a); }

static void ranim_on_finished(anim *a)
{
    ranim *r = (ranim *)a;
    vm_obj *o = r->obj;
    if (r->fin) r->fin(r, r->fin_arg);
    else if (!r->fin_off) fire(o, "finished");
    fire(o, "paused");
}

static void ranim_on_advance(anim *a)
{
    ranim *r = (ranim *)a;
    int cel = a->seqs[a->seq].step[a->cur].cel;
    if (r->end_frame) {
        if (cel == r->end_frame) { anim_pause(a); fire(r->obj, "finished"); }
        return;
    }
    if (r->notify && cel >= 0) fire(r->obj, "frameNotify");
    if (r->step) r->step(r, r->step_arg);
}

static ranim *ranim_new(int id, int x, int y, const char *name)
{
    ranim *r;
    afile *f = afile_get(id);
    if (!f) return NULL;
    r = calloc(1, sizeof *r);
    if (!r || anim_init(&r->a, f->data, f->size, x, y, 1, name) != 0) {
        once("ASEQ %d is broken", id);
        if (r) anim_free(&r->a);
        free(r);
        afile_release(f);
        return NULL;
    }
    r->f = f;
    r->id = id;
    r->a.on_sound = ranim_on_sound;
    r->a.on_special = ranim_on_special;
    r->a.on_finished = ranim_on_finished;
    r->a.on_advance = ranim_on_advance;
    r->a.on_pause = ranim_on_pause;
    r->org_x = r->a.t.box.x0;
    r->org_y = r->a.t.box.y0;
    scene_add(&SC, &r->a.t);
    return r;
}

static void ranim_free(ranim *r)
{
    if (!r) return;
    ranim_stop_sounds(r);
    trinket_gone(&r->a.t);
    anim_free(&r->a);
    afile_release(r->f);
    free(r);
}

/* the script's own frame callback setting comes back after a MoveXAction */
static void ranim_set_step(ranim *r, int notify, void (*step)(ranim *, void *), void *arg)
{
    r->notify = notify;
    r->step = step;
    r->step_arg = arg;
}

/* RAnimation id | RAnimation x y id */
static int ranim_create(vm *v, vm_obj *o, int argc, const value *argv)
{
    ranim *r = argc >= 3 ? ranim_new(arg_int(argc, argv, 2, 0), arg_int(argc, argv, 0, 0), arg_int(argc, argv, 1, 0), "RAnimation")
                         : ranim_new(arg_int(argc, argv, 0, 0), ANIM_DEFAULT_POS, ANIM_DEFAULT_POS, "RAnimation");
    (void)v;
    if (!r) return -1;
    r->obj = o;
    r->a.t.obj = o;
    o->data = r;
    return 0;
}

static void rgb_to_hsv(double r, double g, double b, double *h, double *s, double *v)
{
    double hi = r > g ? r : g, lo = r < g ? r : g, d;
    if (b > hi) hi = b;
    if (b < lo) lo = b;
    d = hi - lo;
    *v = hi;
    *s = hi > 0 ? d / hi : 0;
    if (d <= 0) { *h = 0; return; }
    *h = r == hi ? (g - b) / d : g == hi ? 2 + (b - r) / d : 4 + (r - g) / d;
    *h /= 6;
    if (*h < 0) *h += 1;
}

static void hsv_to_rgb(double h, double s, double v, double *r, double *g, double *b)
{
    int i = (int)(h * 6);
    double f = h * 6 - i, p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f));
    switch (i % 6) {
    case 0: *r = v; *g = t; *b = p; break;
    case 1: *r = q; *g = v; *b = p; break;
    case 2: *r = p; *g = v; *b = t; break;
    case 3: *r = p; *g = q; *b = v; break;
    case 4: *r = t; *g = p; *b = v; break;
    default: *r = v; *g = p; *b = q; break;
    }
}

static plat_rgb scene_pal[256];
static double clamp01(double x) { return x < 0 ? 0 : x > 1 ? 1 : x; }

/* The colours of the scene changed by h, s, v, each as the nearest one there is [buildShadeTables] */
static void shade_map(anim_shade *q, double dh, double ds, double dv)
{
    for (int i = 0; i < 256; i++) {
        double h, s, v, r, g, b, best = 1e200;
        rgb_to_hsv(scene_pal[i].r / 255.0, scene_pal[i].g / 255.0, scene_pal[i].b / 255.0, &h, &s, &v);
        hsv_to_rgb(clamp01(h + dh), clamp01(s + ds), clamp01(v + dv), &r, &g, &b);
        for (int k = 0; k < 256; k++) {
            double x = r * 255 - scene_pal[k].r, y = g * 255 - scene_pal[k].g, z = b * 255 - scene_pal[k].b;
            x = x * x + y * y + z * z;
            if (x < best) { best = x; q->map[i] = (uint8_t)k; }
        }
    }
}

/* OMAnimation x y id [n, then n times: colour hue saturation value in 1/100; n < 0: every colour, h s v] */
static int omanim_create(vm *v, vm_obj *o, int argc, const value *argv)
{
    int n = arg_int(argc, argv, 3, 0), k = 4;
    /* x and y are read and not used: this game places every picture where its file says [animationsStartOffscreen] */
    ranim *r = ranim_new(arg_int(argc, argv, 2, 0), ANIM_DEFAULT_POS, ANIM_DEFAULT_POS, "OMAnimation");
    (void)v;
    if (!r) return -1;
    r->obj = o;
    r->a.t.obj = o;
    o->data = r;
    if (n) {
        r->a.nshade = n < 0 ? 1 : n;
        r->a.shade = calloc((size_t)r->a.nshade, sizeof *r->a.shade);
        for (int i = 0; i < r->a.nshade; i++) {
            r->a.shade[i].color = n < 0 ? -1 : arg_int(argc, argv, k++, 0);
            shade_map(&r->a.shade[i], arg_int(argc, argv, k, 0) / 100.0, arg_int(argc, argv, k + 1, 0) / 100.0, arg_int(argc, argv, k + 2, 0) / 100.0);
            k += 3;
        }
        set_z(&r->a.t, Z_MAX);
    }
    return 0;
}

static int ranim_copy(vm *v, vm_obj *o, const vm_obj *src)
{
    const ranim *s = src->data;
    ranim *r;
    (void)v;
    if (!s || !(r = malloc(sizeof *r))) return -1;
    *r = *s;
    anim_copy(&r->a, &s->a);
    r->f = afile_get(s->id);
    memset(r->snd, 0, sizeof r->snd);
    r->obj = o;
    r->a.t.obj = o;
    r->a.t.hook = NULL;
    r->a.t.tracking = 1;
    r->fin = NULL;
    r->step = NULL;
    scene_add(&SC, &r->a.t);
    o->data = r;
    return 0;
}

static void ranim_destroy(vm *v, vm_obj *o) { (void)v; ranim_free(o->data); o->data = NULL; }

static void stamp_anim(const anim *a, int x, int y, int restore)
{
    ranim tmp;
    rect r;
    int w = a->t.box.x1 - a->t.box.x0, h = a->t.box.y1 - a->t.box.y0;
    if (!bg || SC.bg_w != CF6_SCREEN_W) return;
    r.x0 = x; r.y0 = y; r.x1 = x + w; r.y1 = y + h;
    scene_invalidate(&SC, &r);
    if (r.x0 < 0) r.x0 = 0;
    if (r.y0 < 0) r.y0 = 0;
    if (r.x1 > SC.bg_w) r.x1 = SC.bg_w;
    if (r.y1 > SC.bg_h) r.y1 = SC.bg_h;
    if (r.x0 >= r.x1 || r.y0 >= r.y1) return;
    if (restore) {
        for (int k = r.y0; k < r.y1; k++) memcpy(bg + k * SC.bg_w + r.x0, bg + (SC.bg_h + k) * SC.bg_w + r.x0, (size_t)(r.x1 - r.x0));
        return;
    }
    tmp.a = *a;  /* only to draw it at another place */
    tmp.a.t.box.x0 = x;
    tmp.a.t.box.y0 = y;
    tmp.a.dec.pix = tmp.a.dec.mask = NULL;
    tmp.a.dec.cel = -1;
    anim_paint(&tmp.a.t, bg, &r, 0, 0);
    free(tmp.a.dec.pix);
    free(tmp.a.dec.mask);
}

static int ranim_play(vm *v, vm_obj *o, const char *m, int argc, const value *argv)
{
    ranim *r = o->data;
    (void)v;
    if (!r) return VM_OK;
    if (!*m || IS(m, "play")) { anim_resume(&r->a); return VM_OK; }
    if (IS(m, "pause")) { anim_pause(&r->a); return VM_OK; }
    if (IS(m, "forever")) { r->a.repeat = -1; anim_resume(&r->a); return VM_OK; }
    if (IS(m, "stamp")) {
        /* [stamp]: its picture goes into the background, and it goes out */
        stamp_anim(&r->a, r->a.t.box.x0, r->a.t.box.y0, 0);
        r->a.state = ANIM_STOPPED;
        trinket_set_visible(&r->a.t, 0);
        return VM_OK;
    }
    if (IS(m, "unstamp")) {
        stamp_anim(&r->a, r->a.t.box.x0, r->a.t.box.y0, 1);
        trinket_set_visible(&r->a.t, 1);
        return VM_OK;
    }
    if (IS(m, "paint")) {
        trinket_set_visible(&r->a.t, 1);
        if (argc >= 2) stamp_anim(&r->a, arg_int(argc, argv, 0, 0), arg_int(argc, argv, 1, 0), 0);
        else stamp_anim(&r->a, r->a.t.box.x0, r->a.t.box.y0, 0);
        return VM_OK;
    }
    return trinket_play(&r->a.t, m, argc, argv);
}

static void anim_attach(anim *a, const value *val)
{
    /* set a attachSound frame sound [sequence] */
    const value *ex;
    int n = vm_set_extra(V, &ex), frame = vint(val), sound = n > 0 ? vint(&ex[0]) : 0, seq = n > 1 ? vint(&ex[1]) - 1 : 0, was = a->seq;
    int cur = a->cur, shown = a->shown;
    if (seq < 0) seq = 0;
    if (seq != was) anim_select(a, seq, 0);
    anim_attach_sound(a, sound, frame);
    if (seq != was) { anim_select(a, was, 0); a->cur = cur; a->shown = shown; }
}

static void anim_colors(anim *a, const value *val)
{
    /* the words before the last, then it: from to | n from... to...; the scripts count colours from 1 */
    const value *ex;
    int n = vm_set_extra(V, &ex), w[64], k = 0;
    w[k++] = vint(val);
    for (int i = 0; i < n && k < 64; i++) w[k++] = vint(&ex[i]);
    if (k == 2) anim_replace_color(a, w[0] - 1, w[1] - 1);
    else if (k > 2 && (k & 1) && w[0] == k / 2) for (int i = 0; i < w[0]; i++) anim_replace_color(a, w[1 + i] - 1, w[1 + w[0] + i] - 1);
}

static int ranim_set(vm *v, vm_obj *o, const char *p, const value *val)
{
    ranim *r = o->data;
    anim *a;
    int n = vint(val);
    (void)v;
    if (is_signal(p)) return VM_PROP_STORE;
    if (!r) return VM_OK;
    a = &r->a;
    if (IS(p, "frame")) { anim_set_frame(a, n); return VM_OK; }
    if (IS(p, "sequence")) { anim_select(a, n - 1, 0); anim_restart(a); return VM_OK; }
    if (IS(p, "repeatCount")) { a->repeat = n; return VM_OK; }
    if (IS(p, "drawDirection")) { anim_set_dir(a, n & 7); return VM_OK; }
    if (IS(p, "framerate")) { a->fps = n; return VM_OK; }
    if (IS(p, "soundOn")) { a->sound_on = n; return VM_OK; }
    if (IS(p, "frameNotification")) { ranim_set_step(r, n == 1, NULL, NULL); return VM_OK; }
    if (IS(p, "endFrame")) { r->end_frame = n < 1 ? 0 : n; return VM_OK; }
    if (IS(p, "attachSound")) { anim_attach(a, val); return VM_OK; }
    if (IS(p, "replaceColor")) { anim_colors(a, val); return VM_OK; }
    if (IS(p, "reverseSequence")) { anim_reverse(a, (n < 1 || n > a->nseq ? a->nseq : n) - 1); anim_set_frame(a, anim_frame_number(a)); return VM_OK; }
    if (IS(p, "tracking")) { char b[16]; r->toggles = *vtext(val, b, sizeof b) != 0; return VM_OK; }
    if (IS(p, "cursor")) { set_cursors(&a->t, val); return VM_OK; }
    if (IS(p, "orgX")) { r->org_x = n; return VM_OK; }
    if (IS(p, "orgY")) { r->org_y = n; return VM_OK; }
    if (IS(p, "param")) {
        const value *ex;
        aseq_step *s = &a->seqs[a->seq].step[a->cur];
        switch (vm_set_extra(V, &ex) > 0 ? vint(&ex[0]) : 0) {
        case 0: case 1: s->cel = n; break;
        case 2: s->x = n; break;
        case 3: s->y = n; break;
        case 4: s->extra = n; break;
        }
        return VM_OK;
    }
    return trinket_set(&a->t, p, val);
}

static int ranim_get(vm *v, vm_obj *o, const char *p, int argc, const value *argv, value *out)
{
    ranim *r = o->data;
    const anim *a;
    (void)v;
    if (is_signal(p)) return VM_PROP_STORE;
    if (!r) { val_int(out, 0); return VM_OK; }
    a = &r->a;
    if (IS(p, "frame")) { val_int(out, anim_frame_number(a)); return VM_OK; }
    if (IS(p, "frameCount")) { val_int(out, anim_frame_count(a)); return VM_OK; }
    if (IS(p, "sequence")) { val_int(out, a->seq + 1); return VM_OK; }
    if (IS(p, "repeatCount")) { val_int(out, a->repeat); return VM_OK; }
    if (IS(p, "drawDirection")) { val_int(out, a->dir); return VM_OK; }
    if (IS(p, "framerate")) { val_int(out, a->fps); return VM_OK; }
    if (IS(p, "soundOn")) { val_int(out, a->sound_on); return VM_OK; }
    if (IS(p, "frameNotification")) { val_int(out, r->notify); return VM_OK; }
    if (IS(p, "param")) {
        const aseq_step *s = &a->seqs[a->seq].step[a->cur];
        int k = arg_int(argc, argv, 0, 0);
        val_int(out, k == 2 ? s->x : k == 3 ? s->y : k == 4 ? s->extra : s->cel);
        return VM_OK;
    }
    return trinket_get(&a->t, p, out);
}

static const vm_class c_ranimation = { "RAnimation", ranim_create, ranim_destroy, ranim_play, ranim_set, ranim_get, ranim_copy };
static const vm_class c_omanimation = { "OMAnimation", omanim_create, ranim_destroy, ranim_play, ranim_set, ranim_get, ranim_copy };

/* a click on an animation with "tracking" makes it follow the pointer, the next one lets it go [toggleTracking] */
static void ranim_clicked(ranim *r)
{
    if (!r->toggles) return;
    if (r->a.t.tracking == 1) { track_trinket(&r->a.t, 1, 0); fire(r->obj, "startTracking"); }
    else { track_trinket(&r->a.t, 0, 0); fire(r->obj, "endTracking"); }
}

/* ---------------------------------------------------------------- RHotSpot l t r b z */

typedef struct { trinket t; int outlined; } hotspot;

static void hotspot_paint(trinket *t, uint8_t *fb, const rect *c, int dx, int dy)
{
    const hotspot *h = (hotspot *)t;
    if (!h->outlined) return;
    for (int y = c->y0; y < c->y1; y++)
        for (int x = c->x0; x < c->x1; x++)
            if (x == t->box.x0 - dx || x == t->box.x1 - dx - 1 || y == t->box.y0 - dy || y == t->box.y1 - dy - 1) fb[y * CF6_SCREEN_W + x] = 0;
}

static const trinket_class hotspot_class = { hotspot_paint, NULL, NULL };

static int hotspot_create(vm *v, vm_obj *o, int argc, const value *argv)
{
    hotspot *h = calloc(1, sizeof *h);
    (void)v;
    h->t.cls = &hotspot_class;
    h->t.name = "RHotSpot";
    h->t.box.x0 = arg_int(argc, argv, 0, 0);
    h->t.box.y0 = arg_int(argc, argv, 1, 0);
    h->t.box.x1 = arg_int(argc, argv, 2, 0);
    h->t.box.y1 = arg_int(argc, argv, 3, 0);
    h->t.z = arg_int(argc, argv, 4, 0);
    h->t.visible = h->t.touchy = h->t.tracking = 1;
    h->t.obj = o;
    scene_add(&SC, &h->t);
    o->data = h;
    return 0;
}

static void hotspot_destroy(vm *v, vm_obj *o)
{
    hotspot *h = o->data;
    (void)v;
    if (!h) return;
    trinket_gone(&h->t);
    free(h);
    o->data = NULL;
}

static int hotspot_play(vm *v, vm_obj *o, const char *m, int argc, const value *argv)
{
    hotspot *h = o->data;
    (void)v;
    if (IS(m, "setCursor")) { h->t.cursor = arg_int(argc, argv, 0, 0); return VM_OK; }
    return trinket_play(&h->t, m, argc, argv);
}

static int hotspot_set(vm *v, vm_obj *o, const char *p, const value *val)
{
    hotspot *h = o->data;
    (void)v;
    if (is_signal(p) || !h) return VM_PROP_STORE;
    if (IS(p, "outlined")) { h->outlined = vint(val); scene_invalidate(&SC, &h->t.box); return VM_OK; }
    if (IS(p, "cursor")) { set_cursors(&h->t, val); return VM_OK; }
    return trinket_set(&h->t, p, val);
}

static int hotspot_get(vm *v, vm_obj *o, const char *p, int argc, const value *argv, value *out)
{
    hotspot *h = o->data;
    (void)v; (void)argc; (void)argv;
    if (is_signal(p) || !h) return VM_PROP_STORE;
    return trinket_get(&h->t, p, out);
}

static const vm_class c_hotspot = { "RHotSpot", hotspot_create, hotspot_destroy, hotspot_play, hotspot_set, hotspot_get, NULL };

/* ---------------------------------------------------------------- RPButton x y id | RPButton id
 * An animation whose frames are the button up, down and disabled. */

typedef struct pbutton {
    ranim r;            /* first */
    int up, enabled, pressed, over;
    int click_sound, blink;
    int waiting;        /* released: "hit" comes when the click sound has ended */
    uint32_t hit_at;
    void (*on_hit)(struct pbutton *b);  /* a dialog's */
    void *arg;
    int id;             /* a dialog's button number */
    struct pbutton *next;
} pbutton;

static pbutton *pbuttons;

static void pbutton_show(pbutton *b, int frame)
{
    anim_set_frame(&b->r.a, frame > anim_frame_count(&b->r.a) ? 1 : frame);
}
static int pbutton_rest(const pbutton *b) { return b->enabled ? b->up : 3; }

static void pbutton_hook(trinket *t, int event, int dx, int dy)
{
    pbutton *b = (pbutton *)t;
    (void)dx; (void)dy;
    if (event != TE_DOWN && event != TE_DBLCLICK) return;
    if (!b->enabled || b->waiting) return;
    b->pressed = b->over = 1;
    held = t;
    pbutton_show(b, 2);
    if (b->click_sound > 0) soundbank_play_ex(b->click_sound, 100, 0);
}

/* the pointer moves, or lets go, with the button pressed */
static void pbutton_track(pbutton *b, int x, int y, int released)
{
    const rect *r = &b->r.a.t.box;
    int over = x >= r->x0 && x < r->x1 && y >= r->y0 && y < r->y1;
    if (over != b->over) { b->over = over; pbutton_show(b, over ? 2 : pbutton_rest(b)); }
    if (!released) return;
    b->pressed = 0;
    held = NULL;
    pbutton_show(b, pbutton_rest(b));
    if (over) b->waiting = 1;
}

static void pbuttons_update(void)
{
    for (pbutton *b = pbuttons, *next; b; b = next) {
        next = b->next;
        if (!b->waiting || (b->click_sound > 0 && mixer_busy(b->click_sound))) continue;
        b->waiting = 0;
        if (b->on_hit) { b->on_hit(b); return; }  /* it may free any of them */
        fire(b->r.obj, "hit");
    }
}

static pbutton *pbutton_init(ranim *r, vm_obj *o)
{
    pbutton *b;
    if (!r) return NULL;
    scene_remove(&SC, &r->a.t);
    if (!(b = calloc(1, sizeof *b))) return NULL;
    b->r = *r;
    free(r);
    b->r.obj = o;
    b->r.a.t.obj = o;
    b->r.a.t.name = "RPButton";
    b->r.a.t.hook = pbutton_hook;
    b->r.a.t.movable = 0;
    b->r.a.t.cursor = b->r.a.t.grab = 1002;
    b->up = b->enabled = 1;
    b->blink = 250;
    anim_set_frame(&b->r.a, 1);
    scene_add(&SC, &b->r.a.t);
    b->next = pbuttons;
    pbuttons = b;
    return b;
}

static void pbutton_free(pbutton *b)
{
    pbutton **pp = &pbuttons;
    if (!b) return;
    while (*pp && *pp != b) pp = &(*pp)->next;
    if (*pp) *pp = b->next;
    ranim_free(&b->r);
}

static int pbutton_create(vm *v, vm_obj *o, int argc, const value *argv)
{
    pbutton *b = pbutton_init(argc >= 3 ? ranim_new(arg_int(argc, argv, 2, 0), arg_int(argc, argv, 0, 0), arg_int(argc, argv, 1, 0), "RPButton")
                                        : ranim_new(arg_int(argc, argv, 0, 0), ANIM_DEFAULT_POS, ANIM_DEFAULT_POS, "RPButton"), o);
    (void)v;
    if (!b) return -1;
    o->data = b;
    return 0;
}

static int pbutton_copy(vm *v, vm_obj *o, const vm_obj *src)
{
    const pbutton *s = src->data;
    pbutton *b;
    (void)v;
    if (!s || !(b = malloc(sizeof *b))) return -1;
    *b = *s;
    anim_copy(&b->r.a, &s->r.a);
    b->r.f = afile_get(s->r.id);
    memset(b->r.snd, 0, sizeof b->r.snd);
    b->r.obj = o;
    b->r.a.t.obj = o;
    b->pressed = b->waiting = 0;
    scene_add(&SC, &b->r.a.t);
    b->next = pbuttons;
    pbuttons = b;
    o->data = b;
    return 0;
}

static void pbutton_destroy(vm *v, vm_obj *o) { (void)v; pbutton_free(o->data); o->data = NULL; }

static int pbutton_play(vm *v, vm_obj *o, const char *m, int argc, const value *argv)
{
    return o->data ? ranim_play(v, o, m, argc, argv) : VM_OK;
}

static int pbutton_set(vm *v, vm_obj *o, const char *p, const value *val)
{
    pbutton *b = o->data;
    if (is_signal(p) || !b) return VM_PROP_STORE;
    if (IS(p, "enabled")) {
        b->enabled = vint(val) != 0;
        set_touchy(&b->r.a.t, b->enabled);
        if (!b->enabled) b->pressed = 0;
        pbutton_show(b, pbutton_rest(b));
        return VM_OK;
    }
    if (IS(p, "clickSoundID")) { b->click_sound = vint(val); return VM_OK; }
    if (IS(p, "playDelay")) { b->blink = vint(val); return VM_OK; }
    if (IS(p, "startFrame")) { b->up = vint(val); if (!b->pressed) pbutton_show(b, pbutton_rest(b)); return VM_OK; }
    return ranim_set(v, o, p, val);
}

static int pbutton_get(vm *v, vm_obj *o, const char *p, int argc, const value *argv, value *out)
{
    pbutton *b = o->data;
    if (is_signal(p) || !b) return VM_PROP_STORE;
    if (IS(p, "enabled")) { val_int(out, b->enabled); return VM_OK; }
    if (IS(p, "clickSoundID")) { val_int(out, b->click_sound); return VM_OK; }
    if (IS(p, "playDelay")) { val_int(out, b->blink); return VM_OK; }
    if (IS(p, "startFrame")) { val_int(out, b->up); return VM_OK; }
    return ranim_get(v, o, p, argc, argv, out);
}

static const vm_class c_pbutton = { "RPButton", pbutton_create, pbutton_destroy, pbutton_play, pbutton_set, pbutton_get, pbutton_copy };
