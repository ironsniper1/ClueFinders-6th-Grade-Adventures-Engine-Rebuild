/* RMultiTrinket, RCharacter and RList. */

/* ---------------------------------------------------------------- RMultiTrinket !
 * Trinkets that move, show and get the mouse as one. */

typedef struct { trinket *t; int own, takes_tag; } member;
typedef struct group group;
struct group {
    vm_obj *obj;
    member *m;
    int n, cap;
    int movable, touchy, tracking, z, tag, cursor, grab;
    void (*on)(group *g, int event);  /* a puzzle's, instead of the script's signals */
};

static rect union_box(const rect *a, const rect *b)
{
    rect r = *a;
    if (b->x0 >= b->x1 || b->y0 >= b->y1) return r;
    if (a->x0 >= a->x1 || a->y0 >= a->y1) return *b;
    if (b->x0 < r.x0) r.x0 = b->x0;
    if (b->y0 < r.y0) r.y0 = b->y0;
    if (b->x1 > r.x1) r.x1 = b->x1;
    if (b->y1 > r.y1) r.y1 = b->y1;
    return r;
}

static rect group_box(const group *g)
{
    rect r = { 0, 0, 0, 0 };
    for (int i = 0; i < g->n; i++) r = union_box(&r, &g->m[i].t->box);
    return r;
}

static void group_move(group *g, int dx, int dy) { for (int i = 0; i < g->n; i++) trinket_move(g->m[i].t, dx, dy); }

static void group_hook(trinket *t, int event, int dx, int dy)
{
    static const char *const signal[] = { "mouseDown", "mouseUp", "dblClick", "flyOn", "flyOff", NULL };
    group *g = t->hook_arg;
    if (event == TE_DRAG) {
        rect u = group_box(g);
        int x = mouse_x, y = mouse_y, l = t->box.x0 - u.x0, r = CF6_SCREEN_W - (u.x1 - t->box.x1);
        int a = t->box.y0 - u.y0, b = CF6_SCREEN_H - (u.y1 - t->box.y1);
        group_move(g, dx, dy);
        if (g->tracking && (x < l || x > r || y < a || y > b)) fire(g->obj, "outOfBound");
        return;
    }
    if (g->on) { g->on(g, event); return; }
    fire(g->obj, signal[event]);
}

static group *trinket_group(const trinket *t) { return t->hook == group_hook ? t->hook_arg : NULL; }
static int group_carried(const trinket *t) { const group *g = trinket_group(t); return g && g->tracking; }

static void leave_group(trinket *t)
{
    group *g = trinket_group(t);
    if (!g) return;
    for (int i = 0; i < g->n; i++) if (g->m[i].t == t) { memmove(&g->m[i], &g->m[i + 1], (size_t)(--g->n - i) * sizeof *g->m); break; }
    t->hook = NULL;
    t->hook_arg = NULL;
}

static void group_add(group *g, trinket *t, int takes_tag, int own)
{
    if (!t) return;
    leave_group(t);
    if (g->n == g->cap) { g->cap = g->cap ? g->cap * 2 : 4; g->m = realloc(g->m, (size_t)g->cap * sizeof *g->m); }
    g->m[g->n].t = t;
    g->m[g->n].own = own;
    g->m[g->n++].takes_tag = takes_tag;
    t->hook = group_hook;
    t->hook_arg = g;
    t->cursor = g->cursor;
    t->grab = g->grab;
    t->movable = g->movable;
    set_touchy(t, g->touchy);
    if (!g->z || t->z < g->z) g->z = t->z;
}

/* detachCallbacks: it is a trinket by itself again; the ones the group made go */
static void group_let_go(group *g, int i)
{
    member m = g->m[i];
    leave_group(m.t);
    m.t->cursor = m.t->grab = 1000;
    if (m.own) { if (m.t->cls == &rtext_class) rtext_free((rtext *)m.t); else ranim_free((ranim *)m.t); }
}

static int group_create(vm *v, vm_obj *o, int argc, const value *argv)
{
    group *g = calloc(1, sizeof *g);
    (void)v; (void)argc; (void)argv;
    g->obj = o;
    g->movable = g->touchy = 1;
    g->cursor = g->grab = 1000;
    o->data = g;
    return 0;
}

static void group_destroy(vm *v, vm_obj *o)
{
    group *g = o->data;
    (void)v;
    if (!g) return;
    while (g->n) group_let_go(g, g->n - 1);
    free(g->m);
    free(g);
    o->data = NULL;
}

static int group_play(vm *v, vm_obj *o, const char *m, int argc, const value *argv)
{
    group *g = o->data;
    char b[64];
    (void)v;
    if (!g) return VM_OK;
    if (IS(m, "addTrinket")) {
        trinket *t = object_trinket(arg_object(argc, argv, 0));
        if (t) group_add(g, t, arg_int(argc, argv, 1, 0), 0);
        else once("group: no trinket %s", arg_text(argc, argv, 0, b, sizeof b));
        return VM_OK;
    }
    if (IS(m, "addAO")) {
        int x = arg_int(argc, argv, 1, 0), y = arg_int(argc, argv, 2, 0);
        ranim *r = x < 1 || y < 1 ? ranim_new(arg_int(argc, argv, 0, 0), ANIM_DEFAULT_POS, ANIM_DEFAULT_POS, "RAnimation")
                                  : ranim_new(arg_int(argc, argv, 0, 0), x, y, "RAnimation");
        if (!r) return VM_OK;
        set_z(&r->a.t, arg_int(argc, argv, 3, 0));
        group_add(g, &r->a.t, arg_int(argc, argv, 4, 0), 1);
        return VM_OK;
    }
    if (IS(m, "addText")) {
        rtext *r = rtext_new(NULL, arg_text(argc, argv, 0, b, sizeof b), arg_int(argc, argv, 3, 0));
        r->center = 1;
        if (arg_int(argc, argv, 4, 0)) r->font = arg_int(argc, argv, 4, 0);
        rtext_place(r, arg_int(argc, argv, 1, 0), arg_int(argc, argv, 2, 0));
        scene_add(&SC, &r->t);
        group_add(g, &r->t, 0, 1);
        return VM_OK;
    }
    if (IS(m, "remove")) {
        trinket *t = object_trinket(arg_object(argc, argv, 0));
        for (int i = 0; t && i < g->n; i++) if (g->m[i].t == t) { group_let_go(g, i); break; }
        return VM_OK;
    }
    if (IS(m, "removeAll")) { while (g->n) group_let_go(g, g->n - 1); return VM_OK; }
    if (IS(m, "hide") || IS(m, "show")) {
        for (int i = 0; i < g->n; i++) {
            trinket_set_visible(g->m[i].t, *m == 's');
            if (*m == 's' && g->m[i].takes_tag && g->tag) g->m[i].t->tag = g->tag;
        }
        return VM_OK;
    }
    if (IS(m, "pause") || IS(m, "resume")) {
        for (int i = 0; i < g->n; i++) if (g->m[i].t->cls != &rtext_class) {
            if (*m == 'p') anim_pause((anim *)g->m[i].t); else anim_resume((anim *)g->m[i].t);
        }
        return VM_OK;
    }
    if (IS(m, "move")) { group_move(g, arg_int(argc, argv, 0, 0), arg_int(argc, argv, 1, 0)); return VM_OK; }
    return VM_UNKNOWN;
}

static int group_set(vm *v, vm_obj *o, const char *p, const value *val)
{
    group *g = o->data;
    const value *ex;
    int n = vm_set_extra(V, &ex);
    (void)v;
    if (is_signal(p) || !g) return VM_PROP_STORE;
    if (IS(p, "movable")) { g->movable = vint(val) & 1; for (int i = 0; i < g->n; i++) g->m[i].t->movable = g->movable; return VM_OK; }
    if (IS(p, "touchy")) { g->touchy = vint(val) & 1; for (int i = 0; i < g->n; i++) set_touchy(g->m[i].t, g->touchy); return VM_OK; }
    if (IS(p, "cursor")) {
        g->cursor = vint(val) ? vint(val) : 1000;
        g->grab = n > 0 && vint(&ex[0]) ? vint(&ex[0]) : 1000;
        for (int i = 0; i < g->n; i++) { g->m[i].t->cursor = g->cursor; g->m[i].t->grab = g->grab; }
        return VM_OK;
    }
    if (IS(p, "tag")) { g->tag = vint(val); return VM_OK; }
    if (IS(p, "tracking")) {
        char b[16];
        int on = *vtext(val, b, sizeof b) != '0';
        if (on != g->tracking) for (int i = 0; i < g->n; i++) { track_trinket(g->m[i].t, on, 0); if (on) held = g->m[0].t; }
        g->tracking = on;
        return VM_OK;
    }
    if (IS(p, "moveTo")) {
        rect r = group_box(g);
        group_move(g, vint(val) - r.x0, (n > 0 ? vint(&ex[0]) : 0) - r.y0);
        return VM_OK;
    }
    if (IS(p, "z")) {
        int d = vint(val) - g->z;
        g->z = vint(val);
        for (int i = 0; i < g->n; i++) set_z(g->m[i].t, g->m[i].t->z + d);
        return VM_OK;
    }
    return VM_PROP_STORE;
}

static int group_get(vm *v, vm_obj *o, const char *p, int argc, const value *argv, value *out)
{
    group *g = o->data;
    (void)v; (void)argc; (void)argv;
    if (is_signal(p) || !g) return VM_PROP_STORE;
    if (IS(p, "x")) { val_int(out, group_box(g).x0); return VM_OK; }
    if (IS(p, "y")) { val_int(out, group_box(g).y0); return VM_OK; }
    return VM_PROP_STORE;
}

static const vm_class c_group = { "RMultiTrinket", group_create, group_destroy, group_play, group_set, group_get, NULL };

/* ---------------------------------------------------------------- RCharacter x y z | RCharacter z
 * A head, an arm and a body whose frames are mouth and arm positions; the LIPS resources with a sound's number say
 * which to show while it is spoken. Between that it fidgets. */

enum { CH_IDLE, CH_SPEECH, CH_ANIM, CH_FIDGET };
typedef struct fidget { int id, part, hide, dx, dy, speech; char other[48]; ranim *r; struct fidget *next; } fidget;  /* part 3: all of it */
typedef struct fgroup { int id, lo, hi, all; uint32_t next_at; int is_speech; fidget *first; struct fgroup *next; } fgroup;

typedef struct character {
    int frozen;
    vm_obj *obj;
    ranim *part[3];         /* head, arm, body */
    int settle[3];
    int x, y, z;            /* where the files put it; dx, dy: how far it has moved since [numberId, operatorId] */
    int dx, dy;
    int shown, movable, touchy, paused, hide, activity;
    int cursor, grab;
    int number_id, operator_id;
    int say[24], nsay, cur; /* the sounds to speak */
    int voice;
    int full_done;          /* the whole-body animation has ended; its sounds may go on */
    ranim *full;
    fgroup *groups, *active;
    action *link;           /* the action that waits for it */
    struct character *next;
} character;

static character *characters, *speaking, *finishing;
static int fidgets_suspended;
static int char_z[3] = { 1, 2, 0 };  /* head, arm, body: the arm in front */
static void action_finished(action *a);

static uint32_t fidget_time(const fgroup *g) { return NOW + (uint32_t)(g->lo * 1000 + (g->hi > g->lo ? rand_between(0, (g->hi - g->lo) * 1000 - 1) : 0)); }
static void reschedule(character *c) { for (fgroup *g = c->groups; g; g = g->next) g->next_at = fidget_time(g); }
static void parts_show(character *c, int on) { for (int i = 0; i < 3; i++) if (c->part[i]) trinket_set_visible(&c->part[i]->a.t, on); }

static void ch_stop(character *c);
static void ch_stop_speech(character *c);
static void ch_stop_fidget(character *c);

static void ch_hook(trinket *t, int event, int dx, int dy)
{
    character *c = t->hook_arg;
    if (event != TE_DRAG) return;
    for (int i = 0; i < 3; i++) if (c->part[i]) trinket_move(&c->part[i]->a.t, dx, dy);
    if (c->full) trinket_move(&c->full->a.t, dx, dy);
}

static ranim *ch_make(character *c, int id, int visible)
{
    ranim *r = ranim_new(id, ANIM_DEFAULT_POS, ANIM_DEFAULT_POS, "RCharacter");
    if (!r) return NULL;
    r->a.t.obj = c->obj;
    r->a.t.hook = ch_hook;
    r->a.t.hook_arg = c;
    r->a.t.movable = c->movable;
    r->a.t.touchy = c->touchy;
    r->a.t.cursor = c->cursor;
    r->a.t.grab = c->grab;
    trinket_set_visible(&r->a.t, visible);
    return r;
}

static rect ch_box(const character *c)
{
    rect r = { 0, 0, 0, 0 };
    for (int i = 0; i < 3; i++) if (c->part[i]) r = union_box(&r, &c->part[i]->a.t.box);
    return r;
}

/* back to the pose it rests in [hideParts] */
static void ch_settle(character *c)
{
    if (!c->shown) return;
    if (c->activity == CH_FIDGET) ch_stop_fidget(c);
    for (int i = 0; i < 3; i++) if (c->part[i]) {
        anim_set_frame(&c->part[i]->a, 1);
        anim_select(&c->part[i]->a, 0, 0);
        anim_set_frame(&c->part[i]->a, c->settle[i]);
    }
    parts_show(c, 1);
}

static void ch_link_done(character *c)
{
    action *a = c->link;
    c->link = NULL;
    if (a) action_finished(a);
}

static void ch_set_part(character *c, int i, int id)
{
    rect u;
    if (c->part[i]) { ranim_free(c->part[i]); c->part[i] = NULL; }
    if (!(c->part[i] = ch_make(c, id, c->shown))) return;
    if (c->settle[i] < 1 || c->settle[i] > anim_frame_count(&c->part[i]->a)) c->settle[i] = 1;
    anim_set_frame(&c->part[i]->a, c->settle[i]);
    set_z(&c->part[i]->a.t, c->z + char_z[i]);
    trinket_set_visible(&c->part[i]->a.t, c->shown);
    u = ch_box(c);
    c->x = u.x0;
    c->y = u.y0;
}

/* one sound's mouth, arm and body positions as a sequence behind the file's own [loadLipSync] */
static void ch_lips(character *c, int i, int id, int settle_after)
{
    static const char *const type[] = { "LIPS", "LIP3", "LIP2" };
    anim *a = &c->part[i]->a;
    size_t size, n = 0;
    uint8_t *d = load_res(type[i], id, &size);
    aseq_step *s, frame[2] = { { 0, 0, 0, 0 }, { 0, 0, 0, 0 } };
    const anim_steps *own = &a->seqs[0];
    int count = 0, big, frames = anim_frame_count(a);
    if (d && size >= 6) {
        big = d[0] | d[1] << 8;
        big = big > 0x1ff;
        count = big ? d[4] << 8 | d[5] : d[4] | d[5] << 8;
        if (count > 1) count--;
        if ((size_t)count * 6 + 6 > size) count = (int)((size - 6) / 6);
    } else big = 0;
    if (!(s = calloc((size_t)count + 5, sizeof *s))) { free(d); return; }
    s[n++].cel = -4;
    for (int k = 0; k < count || (count == 0 && k < 1); k++) {
        const uint8_t *p = d + 6 + k * 6;
        int f = count ? (big ? p[0] << 8 | p[1] : p[0] | p[1] << 8) : c->settle[i] - 1, seen = 0;
        if (count && (f >= frames || f < 0 || k == 0)) f = 0;
        /* the file's step for that frame */
        for (int j = 0; j < own->count; j++) if (own->step[j].cel >= 0 && seen++ == f) { frame[0] = own->step[j]; break; }
        s[n] = frame[0];
        s[n++].extra = 0;
    }
    if (settle_after && count) {
        int seen = 0;
        for (int j = 0; j < own->count; j++) if (own->step[j].cel >= 0 && seen++ == c->settle[i] - 1) { frame[1] = own->step[j]; break; }
        s[n] = frame[1];
        s[n++].extra = 0;
    }
    s[n++].cel = -2;
    s[n++].cel = -1;
    anim_add_sequence(a, s, (int)n);
    free(s);
    free(d);
}

/* the sound starts, and the parts with it [showPartsAtSequence] */
static void ch_say(character *c)
{
    for (int i = 0; i < 3; i++) if (c->part[i]) {
        anim *a = &c->part[i]->a;
        anim_restart(a);
        anim_select(a, c->cur + 1 < a->nseq ? c->cur + 1 : a->nseq - 1, 0);
        anim_set_frame(a, 1);
        anim_resume(a);
    }
    c->voice = soundbank_play_ex(c->say[c->cur], 100, 0);
}

static void ch_start_saying(character *c)
{
    speaking = c;
    for (int k = 0; k < c->nsay; k++) for (int i = 0; i < 3; i++) if (c->part[i]) ch_lips(c, i, c->say[k], c->nsay > 1);
    c->cur = 0;
    ch_say(c);
}

static void ch_stop_speech(character *c)
{
    if (c->nsay && c->cur < c->nsay) mixer_stop_voice(c->voice, c->say[c->cur]);
    c->nsay = 0;
    for (int i = 0; i < 3; i++) if (c->part[i]) {
        anim *a = &c->part[i]->a;
        anim_set_frame(a, 1);
        anim_select(a, 0, 0);
        while (a->nseq > 1) anim_delete_sequence(a, a->nseq - 1);
    }
    if (c->activity == CH_FIDGET && c->active) { c->active = NULL; c->activity = CH_IDLE; }
    ch_settle(c);
    c->activity = CH_IDLE;
    reschedule(c);
    if (speaking == c) speaking = NULL;
    finishing = c;
    ch_link_done(c);
}

/* it ended by itself: the object hears of it too */
static void ch_speech_ended(character *c)
{
    if (++c->cur < c->nsay) { ch_say(c); return; }
    ch_stop_speech(c);
    if (finishing == c) fire(c->obj, "finished");
}

static void ch_speak(character *c, const int *ids, int n, action *link)
{
    ch_stop(c);
    c->link = link;
    if (!c->shown || c->paused || n < 1) {
        if (link || n < 1) { ch_stop_speech(c); if (finishing == c) fire(c->obj, "finished"); }
        return;
    }
    if (speaking) ch_stop_speech(speaking);
    memcpy(c->say, ids, (size_t)n * sizeof *ids);
    c->nsay = n;
    c->activity = CH_SPEECH;
    ch_start_saying(c);
}

static void ch_full_over(ranim *r, void *arg) { (void)r; ((character *)arg)->full_done = 1; }

static void ch_stop_anim(character *c)
{
    if (c->activity == CH_ANIM) { ranim_free(c->full); c->full = NULL; }
    if (c->hide) parts_show(c, 1);
    c->activity = CH_IDLE;
    reschedule(c);
    finishing = c;
    ch_link_done(c);
}

static void ch_anim_ended(character *c)
{
    ch_stop_anim(c);
    if (finishing == c) fire(c->obj, "finished");
}

static void ch_play_anim(character *c, int id, int repeat, int hide, int sound, int sound_frame, action *link)
{
    if (!c->shown || c->paused) {
        c->link = link;
        if (link) ch_anim_ended(c);
        return;
    }
    ch_stop(c);
    c->link = link;
    c->full = ch_make(c, id, 1);
    if (!c->full) { ch_anim_ended(c); return; }
    c->activity = CH_ANIM;
    c->hide = hide & 1;
    if (c->hide) parts_show(c, 0);
    c->full_done = 0;
    trinket_move(&c->full->a.t, c->dx, c->dy);
    c->full->a.repeat = repeat;
    if (sound) anim_attach_sound(&c->full->a, sound, sound_frame);
    set_z(&c->full->a.t, c->z);
    c->full->fin = ch_full_over;
    c->full->fin_arg = c;
    anim_restart(&c->full->a);
    anim_resume(&c->full->a);
}

/* ---- fidgets */

static void fidget_over(ranim *r, void *arg) { (void)r; ch_stop_fidget(arg); }

static void fidget_stop(character *c, fidget *f)
{
    vm_obj *o = f->other[0] ? vm_find_object(V, f->other) : NULL;
    trinket *t = o && !o->dead ? object_trinket(o) : NULL;
    ranim_free(f->r);
    f->r = NULL;
    if (t) trinket_set_visible(t, 1);
    else if (!f->other[0] && f->id && f->part < 3 && c->part[f->part]) trinket_set_visible(&c->part[f->part]->a.t, c->shown);
}

static void ch_stop_fidget(character *c)
{
    fgroup *g = c->active;
    if (!g) return;
    c->active = NULL;
    if (c->activity != CH_FIDGET) return;
    if (c->hide) parts_show(c, 1);
    for (fidget *f = g->first; f; f = f->next) fidget_stop(c, f);
    g->next_at = fidget_time(g);
    c->activity = CH_IDLE;
}

/* 0 when it can't: then the group is over at once */
static int fidget_start(character *c, fidget *f)
{
    int z = c->z;
    trinket *t = NULL;
    if (f->other[0]) {
        vm_obj *o = vm_find_object(V, f->other);
        t = o && !o->dead ? object_trinket(o) : NULL;
        if (!t) return 0;
        z = t->z;
        trinket_set_visible(t, 0);
        if (!f->id) return 1;
    } else if (!f->id) return 0;
    else if (f->part < 3 && c->part[f->part]) { z = c->part[f->part]->a.t.z; trinket_set_visible(&c->part[f->part]->a.t, 0); }
    if (!(f->r = ch_make(c, f->id, 1))) return 0;
    if (f->dx && f->dy) move_to(&f->r->a.t, f->dx + c->dx, f->dy + c->dy);
    else if (!t || f->other[0] == 0) trinket_move(&f->r->a.t, c->dx, c->dy);
    set_z(&f->r->a.t, z);
    f->r->fin = fidget_over;
    f->r->fin_arg = c;
    anim_resume(&f->r->a);
    return 1;
}

static void ch_fidget(character *c)
{
    fgroup *g;
    fidget *f = NULL;
    int n = 0;
    for (g = c->groups; g; g = g->next) if ((int32_t)(NOW - g->next_at) >= 0) break;
    if (!g) return;
    if (fidgets_suspended || c->paused || !c->shown || c->activity != CH_IDLE) { g->next_at = fidget_time(g); return; }
    for (f = g->first; f; f = f->next) n++;
    if (!n) return;
    f = g->first;
    if (n > 1 && !g->all) for (int k = rand_between(0, n - 1); k > 0; k--) f = f->next;
    if (n > 1 && g->all) f = NULL;
    if (f && f->speech && speaking) { g->next_at = fidget_time(g); return; }
    c->active = g;
    g->is_speech = f && f->speech;
    c->hide = f ? f->hide : 1;
    c->activity = CH_FIDGET;
    if (c->hide) parts_show(c, 0);
    if (f && f->speech) {
        c->link = NULL;
        c->say[0] = f->id;
        c->nsay = 1;
        ch_start_saying(c);
    } else if (f) {
        if (!fidget_start(c, f)) ch_stop_fidget(c);
    } else {
        for (f = g->first; f; f = f->next) if (!fidget_start(c, f)) { ch_stop_fidget(c); break; }
    }
}

static void fgroup_free(fgroup *g)
{
    for (fidget *f = g->first, *next; f; f = next) { next = f->next; ranim_free(f->r); free(f); }
    free(g);
}

/* [stopCurrentActivity] */
static void ch_stop(character *c)
{
    if (c->activity == CH_SPEECH) ch_stop_speech(c);
    else if (c->activity == CH_ANIM) ch_stop_anim(c);
    else if (c->activity == CH_FIDGET && c->active) { if (c->active->is_speech) ch_stop_speech(c); else ch_stop_fidget(c); }
    c->activity = CH_IDLE;
}

static void ch_pause(character *c, int pause)
{
    if (c->paused == pause) return;
    c->paused = pause;
    if (c->activity == CH_SPEECH || (c->activity == CH_FIDGET && c->active && c->active->is_speech)) {
        mixer_pause_voice(c->voice, c->say[c->cur], pause);
    } else if (c->activity == CH_FIDGET && c->active) {
        for (fidget *f = c->active->first; f; f = f->next) if (f->r) { if (pause) anim_pause(&f->r->a); else anim_resume(&f->r->a); }
    }
    if (c->activity == CH_SPEECH || c->activity == CH_ANIM)
        for (int i = 0; i < 3; i++) if (c->part[i]) { if (pause) anim_pause(&c->part[i]->a); else anim_resume(&c->part[i]->a); }
    if (!pause) reschedule(c);
}

static void characters_update(void)
{
    for (character *c = characters, *next; c; c = next) {
        next = c->next;
        if (c->frozen) continue;
        if (c->nsay && !c->paused && !mixer_busy(c->say[c->cur])) {
            if (c->activity == CH_FIDGET) { ch_stop_speech(c); return; }
            ch_speech_ended(c);
            return;  /* the queue behind it may have dropped any of them */
        }
        if (c->activity == CH_ANIM && c->full_done) {
            int busy = 0;
            for (int i = 0; c->full && i < 6; i++) if (c->full->snd[i].id && mixer_busy(c->full->snd[i].id)) busy = 1;
            if (!busy) { ch_anim_ended(c); return; }
        }
        ch_fidget(c);
    }
}

/* numbers as the sounds of their words [numberTextToSpeechIds] */
static int number_words(const character *c, const char *s, int *id, int max)
{
    static const char ops[] = "+-*/=#><";
    int n = 0;
    while (*s && n < max - 4) {
        int d[8], k = 0;
        const char *op;
        while (*s >= '0' && *s <= '9') { if (k < 8) d[k++] = *s - '0'; s++; }
        if (k == 1 && d[0] == 0) id[n++] = c->number_id;
        else for (int i = 0; i < k; i++) {
            int left = k - i;
            if (!d[i]) continue;
            if (left == 1) id[n++] = c->number_id + d[i];
            else if (left == 2 && d[i] == 1 && d[i + 1]) { id[n++] = c->number_id + 9 + d[i + 1]; break; }
            else if (left == 2) id[n++] = c->number_id + 0x12 + d[i];
            else if (left == 3) id[n++] = c->number_id + 0x1b + d[i];
        }
        if (!*s) break;
        if ((op = strchr(ops, *s)) != NULL) id[n++] = c->operator_id + (int)(op - ops);
        s++;
    }
    return n;
}

static int character_create(vm *v, vm_obj *o, int argc, const value *argv)
{
    character *c = calloc(1, sizeof *c);
    (void)v;
    c->obj = o;
    c->z = argc >= 3 ? arg_int(argc, argv, 2, 0) : arg_int(argc, argv, 0, 0);
    if (argc >= 3) { c->x = arg_int(argc, argv, 0, 0); c->y = arg_int(argc, argv, 1, 0); }
    c->touchy = 1;
    c->cursor = c->grab = 1000;
    c->settle[0] = c->settle[1] = c->settle[2] = 1;
    c->next = characters;
    characters = c;
    o->data = c;
    return 0;
}

static void character_destroy(vm *v, vm_obj *o)
{
    character *c = o->data, **pp = &characters;
    (void)v;
    if (!c) return;
    c->link = NULL;
    if (c->nsay) mixer_stop_voice(c->voice, c->say[c->cur]);
    if (speaking == c) speaking = NULL;
    if (finishing == c) finishing = NULL;
    ranim_free(c->full);
    for (fgroup *g = c->groups, *next; g; g = next) { next = g->next; fgroup_free(g); }
    for (int i = 0; i < 3; i++) ranim_free(c->part[i]);
    while (*pp && *pp != c) pp = &(*pp)->next;
    if (*pp) *pp = c->next;
    free(c);
    o->data = NULL;
}

static int character_play(vm *v, vm_obj *o, const char *m, int argc, const value *argv)
{
    character *c = o->data;
    char b[64];
    (void)v;
    if (!c) return VM_OK;
    if (IS(m, "show")) { c->shown = 1; parts_show(c, 1); return VM_OK; }
    if (IS(m, "hide")) { c->shown = 0; ch_stop(c); parts_show(c, 0); return VM_OK; }
    if (IS(m, "stop")) { ch_stop(c); return VM_OK; }
    if (IS(m, "pause")) { ch_pause(c, 1); return VM_OK; }
    if (IS(m, "resume")) { ch_pause(c, 0); return VM_OK; }
    if (IS(m, "playSpeech")) { int id = arg_int(argc, argv, 0, 0); ch_speak(c, &id, 1, NULL); return VM_OK; }
    if (IS(m, "sayNumber")) {
        int id[24], n = number_words(c, arg_text(argc, argv, 0, b, sizeof b), id, 24);
        ch_speak(c, id, n, NULL);
        return VM_OK;
    }
    if (IS(m, "playAnim")) {
        int rep = arg_int(argc, argv, 1, 1);
        ch_play_anim(c, arg_int(argc, argv, 0, 0), rep, argc > 2 ? rep : 1, 0, 2, NULL);
        return VM_OK;
    }
    if (IS(m, "addFidgetGroup")) {
        fgroup *g = calloc(1, sizeof *g), **pp = &c->groups;
        g->id = arg_int(argc, argv, 0, 0);
        g->lo = arg_int(argc, argv, 1, 0);
        g->hi = arg_int(argc, argv, 2, 0);
        if (!g->lo) g->lo = 30;
        if (!g->hi) g->hi = 30;
        if (g->hi < g->lo) { int t = g->lo; g->lo = g->hi; g->hi = t; }
        g->all = has(argc, argv, 3);
        g->next_at = fidget_time(g);
        while (*pp) pp = &(*pp)->next;
        *pp = g;
        return VM_OK;
    }
    if (IS(m, "addFidget") || IS(m, "addFidgetSpeech")) {
        fidget *f, **pp;
        fgroup *g = c->groups;
        while (g && g->id != arg_int(argc, argv, 0, 0)) g = g->next;
        if (!g) return VM_OK;
        f = calloc(1, sizeof *f);
        f->part = 3;
        if (m[9]) { f->id = arg_int(argc, argv, 1, 0); f->speech = 1; }
        else {
            vm_obj *other = argc > 1 && argv[1].t == VAL_STR ? arg_object(argc, argv, 1) : NULL;
            if (other) {
                snprintf(f->other, sizeof f->other, "%s", arg_text(argc, argv, 1, b, sizeof b));
                f->id = arg_int(argc, argv, 2, 0);
                f->hide = 1;
            } else if (arg_int(argc, argv, 1, 0) < 4) {
                int part = arg_int(argc, argv, 1, 0);
                f->part = part == 1 ? 0 : part == 3 ? 1 : 2;
                f->id = arg_int(argc, argv, 2, 0);
            } else {
                f->id = arg_int(argc, argv, 1, 0);
                f->hide = arg_int(argc, argv, 2, 0) != 1;
                f->dx = arg_int(argc, argv, 3, 0);
                f->dy = arg_int(argc, argv, 4, 0);
            }
        }
        for (pp = &g->first; *pp; pp = &(*pp)->next) ;
        *pp = f;
        return VM_OK;
    }
    if (IS(m, "removeFidgetGroup")) {
        ch_stop(c);
        for (fgroup **pp = &c->groups; *pp; pp = &(*pp)->next) if ((*pp)->id == arg_int(argc, argv, 0, 0)) {
            fgroup *g = *pp;
            *pp = g->next;
            fgroup_free(g);
            break;
        }
        return VM_OK;
    }
    return VM_UNKNOWN;
}

static void ch_shift(character *c, int x, int y, int with_y)
{
    rect u = ch_box(c);
    int dx = x - u.x0, dy = with_y ? y - u.y0 : 0;
    for (int i = 0; i < 3; i++) if (c->part[i]) trinket_move(&c->part[i]->a.t, dx, dy);
    c->dx = x - c->x;
    if (with_y) c->dy = y - c->y;
}

static int character_set(vm *v, vm_obj *o, const char *p, const value *val)
{
    character *c = o->data;
    const value *ex;
    int n = vm_set_extra(V, &ex), k = vint(val);
    (void)v;
    if (is_signal(p) || !c) return VM_PROP_STORE;
    if (IS(p, "setHead")) { ch_set_part(c, 0, k); return VM_OK; }
    if (IS(p, "setArm")) { ch_set_part(c, 1, k); return VM_OK; }
    if (IS(p, "setBody")) { ch_set_part(c, 2, k); return VM_OK; }
    if (IS(p, "setSettlePose")) {
        /* setSettlePose head body arm: the value is the last word */
        c->settle[0] = n > 0 ? k : 1;
        c->settle[2] = n > 0 ? vint(&ex[0]) : 1;
        c->settle[1] = n > 1 ? vint(&ex[1]) : 1;
        for (int i = 0; i < 3; i++) if (c->part[i]) {
            anim_select(&c->part[i]->a, 0, 0);
            if (c->settle[i] < 1 || c->settle[i] > anim_frame_count(&c->part[i]->a)) c->settle[i] = 1;
            anim_set_frame(&c->part[i]->a, c->settle[i]);
        }
        return VM_OK;
    }
    if (IS(p, "z")) {
        if (n < 2) { for (int i = 0; i < 3; i++) if (c->part[i]) set_z(&c->part[i]->a.t, c->part[i]->a.t.z + k - c->z); c->z = k; }
        else {
            int z[3];
            z[0] = k; z[2] = vint(&ex[0]); z[1] = vint(&ex[1]);
            c->z = 0x7fff;
            for (int i = 0; i < 3; i++) if (c->part[i]) { set_z(&c->part[i]->a.t, z[i]); if (z[i] < c->z) c->z = z[i]; }
        }
        return VM_OK;
    }
    if (IS(p, "movable") || IS(p, "touchy")) {
        if (*p == 'm') c->movable = k & 1; else c->touchy = k & 1;
        for (int i = 0; i < 3; i++) if (c->part[i]) { c->part[i]->a.t.movable = c->movable; set_touchy(&c->part[i]->a.t, c->touchy); }
        return VM_OK;
    }
    if (IS(p, "cursor")) {
        c->cursor = k ? k : 1000;
        c->grab = n > 0 && vint(&ex[0]) ? vint(&ex[0]) : c->cursor;
        for (int i = 0; i < 3; i++) if (c->part[i]) { c->part[i]->a.t.cursor = c->cursor; c->part[i]->a.t.grab = c->grab; }
        return VM_OK;
    }
    if (IS(p, "setNumberID")) { c->number_id = k; return VM_OK; }
    if (IS(p, "setOperatorID")) { c->operator_id = k; return VM_OK; }
    if (IS(p, "moveXTo")) { ch_shift(c, k, 0, 0); return VM_OK; }
    if (IS(p, "moveTo")) { ch_shift(c, k, n > 0 ? vint(&ex[0]) : 0, 1); return VM_OK; }
    return VM_PROP_STORE;
}

static const vm_class c_character = { "RCharacter", character_create, character_destroy, character_play, character_set, NULL, NULL };

static character *object_character(vm_obj *o) { return o && !o->dead && o->cls == &c_character ? o->data : NULL; }

static int cmd_char_z(vm *v, int argc, const value *argv, value *result)
{
    /* CharZLayer head body arm: how far each is above the character's z. The parts are head, arm, body
     * [cmdSetDefaults stores the second word third] */
    (void)v;
    char_z[0] = arg_int(argc, argv, 0, char_z[0]);
    char_z[2] = arg_int(argc, argv, 1, char_z[2]);
    char_z[1] = arg_int(argc, argv, 2, char_z[1]);
    (void)result;
    return 0;
}

/* ---------------------------------------------------------------- RList: groups, to be asked which one lies at a place */

typedef struct { vm_obj *obj; vm_obj *item[64]; int n, index; } rlist;

static int rlist_create(vm *v, vm_obj *o, int argc, const value *argv)
{
    rlist *l = calloc(1, sizeof *l);
    (void)v; (void)argc; (void)argv;
    l->obj = o;
    o->data = l;
    return 0;
}

static void rlist_destroy(vm *v, vm_obj *o) { (void)v; free(o->data); o->data = NULL; }

static group *object_group(vm_obj *o);

static int object_box(vm_obj *o, rect *r)
{
    trinket *t;
    if (!o || o->dead) return 0;
    if (object_group(o)) { *r = group_box(object_group(o)); return 1; }
    if (o->cls == &c_character) { *r = ch_box(o->data); return 1; }
    if (!(t = object_trinket(o))) return 0;
    *r = t->box;
    return 1;
}

static int rlist_play(vm *v, vm_obj *o, const char *m, int argc, const value *argv)
{
    rlist *l = o->data;
    if (IS(m, "add")) { vm_obj *x = arg_object(argc, argv, 0); if (x && l->n < 64) l->item[l->n++] = x; return VM_OK; }
    if (IS(m, "remove")) {
        vm_obj *x = arg_object(argc, argv, 0);
        for (int i = 0; i < l->n; i++) if (l->item[i] == x) { memmove(&l->item[i], &l->item[i + 1], (size_t)(--l->n - i) * sizeof *l->item); break; }
        return VM_OK;
    }
    if (IS(m, "isCollided")) {
        int a = arg_int(argc, argv, 0, 0), b = arg_int(argc, argv, 1, 0), c = arg_int(argc, argv, 2, 0), d = arg_int(argc, argv, 3, 0), hit = 0;
        rect q = { a, b, c, d }, r;
        if (!d) { c /= 2; q.x0 = a - c; q.y0 = b - c; q.x1 = a + c; q.y1 = b + c; }
        l->index = 0;
        for (int i = 0; i < l->n && !hit; i++) {
            if (!object_box(l->item[i], &r)) continue;
            if (r.x0 < q.x1 && q.x0 < r.x1 && r.y0 < q.y1 && q.y0 < r.y1) {
                const char *dot = l->item[i]->var_name ? strchr(l->item[i]->var_name, '.') : NULL;
                hit = 1;
                l->index = dot ? atoi(dot + 1) : 0;
            }
        }
        vm_set_result(v, hit);
        return VM_OK;
    }
    return VM_UNKNOWN;
}

static int rlist_get(vm *v, vm_obj *o, const char *p, int argc, const value *argv, value *out)
{
    const rlist *l = o->data;
    (void)v; (void)argc; (void)argv;
    if (IS(p, "index")) { val_int(out, l->index); return VM_OK; }
    if (IS(p, "total")) { val_int(out, l->n); return VM_OK; }
    return VM_PROP_STORE;
}

static const vm_class c_list = { "RList", rlist_create, rlist_destroy, rlist_play, NULL, rlist_get, NULL };
