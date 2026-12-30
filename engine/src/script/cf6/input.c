/* The pointer, the keys, REvent and the cursor. */

/* ---------------------------------------------------------------- REvent !
 * The newest one gets the keys and the clicks on nothing, once started; the one before it is back when it is dropped. */

typedef struct revent {
    vm_obj *obj;
    int running, x, y;
    uint32_t time_out, last;
    char key[24];
    struct revent *next;
} revent;
static revent *events;

static int revent_create(vm *v, vm_obj *o, int argc, const value *argv)
{
    revent *e = calloc(1, sizeof *e);
    (void)v; (void)argc; (void)argv;
    e->obj = o;
    e->next = events;
    events = e;
    o->data = e;
    return 0;
}

static int scene_cursor;

static void revent_destroy(vm *v, vm_obj *o)
{
    revent *e = o->data, **pp = &events;
    (void)v;
    if (!e) return;
    while (*pp && *pp != e) pp = &(*pp)->next;
    if (*pp) *pp = e->next;
    free(e);
    o->data = NULL;
    scene_cursor = 0;
}

static int revent_play(vm *v, vm_obj *o, const char *m, int argc, const value *argv)
{
    revent *e = o->data;
    (void)v; (void)argc; (void)argv;
    if (!e) return VM_OK;
    if (!*m || IS(m, "start")) { e->running = 1; e->last = real_now; return VM_OK; }
    if (IS(m, "pause")) { e->running = 0; return VM_OK; }
    if (IS(m, "resetTimeOut")) { e->last = real_now; return VM_OK; }
    return VM_UNKNOWN;
}

static int revent_set(vm *v, vm_obj *o, const char *p, const value *val)
{
    revent *e = o->data;
    (void)v;
    if (e && IS(p, "timeOut")) { e->time_out = (uint32_t)vint(val); e->last = real_now; return VM_OK; }
    return VM_PROP_STORE;
}

static int revent_get(vm *v, vm_obj *o, const char *p, int argc, const value *argv, value *out)
{
    const revent *e = o->data;
    (void)v; (void)argc; (void)argv;
    if (!e) return VM_PROP_STORE;
    if (IS(p, "cursorX")) { val_int(out, e->x); return VM_OK; }
    if (IS(p, "cursorY")) { val_int(out, e->y); return VM_OK; }
    if (IS(p, "key")) { val_str(out, e->key); return VM_OK; }
    return VM_PROP_STORE;
}

static const vm_class c_event = { "REvent", revent_create, revent_destroy, revent_play, revent_set, revent_get, NULL };

static void events_update(void)
{
    for (revent *e = events; e; e = e->next) {
        if (!e->time_out) continue;
        if (!e->running) { e->last = real_now; continue; }
        if (real_now - e->last < e->time_out) continue;
        e->last = real_now;
        fire(e->obj, "timeOutEvent");
    }
}

typedef struct dialog dialog;
static dialog *open_dialog;
static void dialog_key(const char *key);

/* A key by its name in the scripts; the platform's own names for some are others. */
static void key_pressed(const char *k)
{
    static const struct { const char *key, *signal; } special[] = { { "Esc", "chooseESC" }, { " ", "spaceBar" }, { "Left", "leftArrow" },
        { "Right", "rightArrow" }, { "F2", "chooseF2" }, { "F3", "chooseF3" }, { "F4", "chooseF4" }, { "F5", "chooseF5" } };
    revent *e = events;
    if (IS(k, "Return")) k = "Enter";
    if (IS(k, "Space")) k = " ";
    if (open_dialog) { dialog_key(k); return; }
    if (!e || !e->running) return;
    snprintf(e->key, sizeof e->key, "%s", k);
    e->last = real_now;
    for (size_t i = 0; i < sizeof special / sizeof *special; i++) if (IS(k, special[i].key)) { fire(e->obj, special[i].signal); return; }
    fire(e->obj, "keyPressed");
}

static int close_asked;  /* nobody listens: the game ends */

/* the window's close box [REvent::onSpaceBar] */
void natives_close(void)
{
    revent *e = events;
    if (open_dialog) return;
    if (!e) { close_asked = 1; return; }
    e->last = real_now;
    if (!fire(e->obj, movie_on() ? "spaceBar" : "quit")) close_asked = 1;
}

/* ---------------------------------------------------------------- the pointer */

static int mouse_x, mouse_y, buttons_down;
static int slip_x, slip_y;  /* how far the pointer has gone past the point where a trinket had to stop [dragOffset] */
static uint32_t click_time;
static trinket *click_on;

static void tell_trinket(trinket *t, int event, int dx, int dy)
{
    static const char *const signal[] = { "mouseDown", "mouseUp", "dblClick", "flyOn", "flyOff", NULL };
    vm_obj *o = t->obj;
    if (event == TE_DOWN && o && (o->cls == &c_ranimation || o->cls == &c_omanimation)) ranim_clicked((ranim *)t);
    if (signal[event]) fire(o, signal[event]);
    if (t->hook) t->hook(t, event, dx, dy);  /* last: it may free t */
}

static void track_trinket(trinket *t, int on, int constrain)
{
    t->tracking = on ? (constrain ? 3 : 2) : 1;
    if (on) held = t;
    else if (held == t) held = NULL;
    slip_x = slip_y = 0;
}

static void find_hover(void)
{
    trinket *t = scene_hit(&SC, mouse_x, mouse_y);
    if (t == hover) return;
    if (hover) { trinket *was = hover; hover = NULL; tell_trinket(was, TE_FLY_OFF, 0, 0); }
    /* the hook may have changed the scene */
    t = scene_hit(&SC, mouse_x, mouse_y);
    hover = t;
    if (t) tell_trinket(t, TE_FLY_ON, 0, 0);
}

/* moves what is held as the pointer moved, but keeps it on the screen; what is missing is made up later */
static void drag_held(int dx, int dy)
{
    trinket *t = held;
    int w = t->box.x1 - t->box.x0, h = t->box.y1 - t->box.y0, x, y, nx, ny;
    if (!t->movable) return;
    x = nx = t->box.x0 + dx + slip_x;
    y = ny = t->box.y0 + dy + slip_y;
    if (t->tracking != 2 && !t->hook) {
        if (nx > CF6_SCREEN_W - w) nx = CF6_SCREEN_W - w;
        if (ny > CF6_SCREEN_H - h) ny = CF6_SCREEN_H - h;
        if (nx < 0) nx = 0;
        if (ny < 0) ny = 0;
    }
    slip_x = x - nx;
    slip_y = y - ny;
    dx = nx - t->box.x0;
    dy = ny - t->box.y0;
    if (!dx && !dy) return;
    if (t->hook && !(t->cls == &hotspot_class)) { t->hook(t, TE_DRAG, dx, dy); return; }
    trinket_move(t, dx, dy);
}

static void button_down(void)
{
    trinket *t;
    if (held && held->touchy && !held->frozen) {
        /* one that follows the pointer gets the click, wherever that is [handleMouseDown] */
        slip_x = slip_y = 0;
        tell_trinket(held, TE_DOWN, 0, 0);
        return;
    }
    t = scene_hit(&SC, mouse_x, mouse_y);
    if (!t) {
        revent *e = events;
        if (e && e->running && !open_dialog) { e->x = mouse_x; e->y = mouse_y; e->last = real_now; fire(e->obj, "mouseDown"); }
        click_on = NULL;
        return;
    }
    slip_x = slip_y = 0;
    if (t->movable) {
        /* to the front of those with its z */
        scene *s = t->scene;
        scene_remove(s, t);
        scene_add(s, t);
        held = t;
    }
    if (click_on == t && real_now - click_time < 500 && has_handler(t->obj, "dblClick")) { click_on = NULL; tell_trinket(t, TE_DBLCLICK, 0, 0); return; }
    click_on = t;
    click_time = real_now;
    tell_trinket(t, TE_DOWN, 0, 0);
}

static void button_up(void)
{
    trinket *t = held;
    if (t) {
        if (t->tracking == 1) held = NULL;
        slip_x = slip_y = 0;
        tell_trinket(t, TE_UP, 0, 0);
    }
}

void natives_pointer(const plat_pointer *p)
{
    int dx = p->x - mouse_x, dy = p->y - mouse_y;
    rmovie *r = movie_on();
    mouse_x = p->x;
    mouse_y = p->y;
    buttons_down = (p->buttons & PLAT_BUTTON_LEFT) != 0;
    if (p->key) key_pressed(p->key);
    else if (p->keys & PLAT_KEY_SPACE) key_pressed(" ");
    else if (p->keys & PLAT_KEY_RETURN) key_pressed("Enter");
    if (r) {
        if ((p->pressed & PLAT_BUTTON_LEFT) && r->obj) fire(r->obj, "mouseDown");
        return;
    }
    if (held && held->hook == pbutton_hook) {
        pbutton_track((pbutton *)held, mouse_x, mouse_y, (p->released & PLAT_BUTTON_LEFT) || !buttons_down);
        return;
    }
    if (dx || dy) {
        for (revent *e = events; e; e = e->next) { e->x = mouse_x; e->y = mouse_y; }
        if (held) drag_held(dx, dy);
    }
    if (!held) find_hover();
    if (p->pressed & PLAT_BUTTON_LEFT) button_down();
    if (held && held->hook == pbutton_hook) return;
    if ((p->released & PLAT_BUTTON_LEFT) || (held && held->tracking == 1 && !buttons_down)) button_up();
}

/* ---------------------------------------------------------------- the cursor
 * An ASEQ of the same number as the cursor; its hot spot comes from the script's HotSpot commands. */

static struct { int id, x, y; } hot[48];
static int nhot;

static int cmd_hotspot(vm *v, int argc, const value *argv, value *result)
{
    int id = arg_int(argc, argv, 0, 0), i;
    (void)v;
    for (i = 0; i < nhot; i++) if (hot[i].id == id) break;
    if (i < 48) {
        if (i == nhot) nhot++;
        hot[i].id = id;
        hot[i].x = arg_int(argc, argv, 1, 0);
        hot[i].y = arg_int(argc, argv, 2, 0);
    }
    (void)result;
    return 0;
}

static int cmd_scene_cursor(vm *v, int argc, const value *argv, value *result)
{
    (void)v;
    scene_cursor = arg_int(argc, argv, 0, 0);
    (void)result;
    return 0;
}

static struct { int on; rect r; uint8_t pix[128 * 128]; } under;  /* what lies under the cursor in the picture */

static void cursor_lift(uint8_t *fb)
{
    int w = under.r.x1 - under.r.x0;
    if (!under.on) return;
    under.on = 0;
    if (movie_on()) { scene_invalidate_screen(&SC, &under.r); return; }
    for (int y = under.r.y0, k = 0; y < under.r.y1; y++, k += w) memcpy(fb + y * CF6_SCREEN_W + under.r.x0, under.pix + k, (size_t)w);
}

static int cursor_id(void)
{
    const trinket *t = held ? held : hover;
    if (!t) return scene_cursor > 0 ? scene_cursor : 1000;  /* SceneCursor: where there is nothing to click [worldCursor] */
    if (held && t->grab) return t->grab;
    return t->cursor ? t->cursor : 1000;
}

static int group_carried(const trinket *t);

void natives_draw_cursor(uint8_t *fb, const plat_pointer *p)
{
    if (held && group_carried(held)) return;  /* [RMultiTrinket::setTracking] */
    static int id;
    static uint32_t since;
    static afile *f;
    static aseq a;
    aseq_step s;
    aseq_cel c;
    int want = cursor_id(), frames = 0, k, hx = 0, hy = 0, w, h;
    rect r;
    if (movie_on()) return;
    if (want != id) {
        afile *g = afile_get(want);
        if (!g) { once("no cursor %d", want); want = 1000; if (id == 1000 || !(g = afile_get(1000))) goto have; }
        if (f) afile_release(f);
        f = g;
        id = want;
        since = real_now;
        aseq_parse(&a, f->data, f->size);
    }
have:
    if (!f) return;
    for (int i = 0; i < aseq_step_count(&a, 0); i++) if (aseq_get_step(&a, 0, i, &s) == 0 && s.cel >= 0) frames++;
    if (!frames) return;
    k = a.fps ? (int)((real_now - since) * (uint32_t)a.fps / 1000u) % frames : 0;
    for (int i = 0; i < aseq_step_count(&a, 0); i++) if (aseq_get_step(&a, 0, i, &s) == 0 && s.cel >= 0 && k-- == 0) break;
    if (aseq_cel_info(&a, s.cel, &c) != 0) return;
    if (id == 1002) hx = 7;
    else for (int i = 0; i < nhot; i++) if (hot[i].id == id) { hx = hot[i].x; hy = hot[i].y; }
    r.x0 = p->x - hx;
    r.y0 = p->y - hy;
    w = c.width;
    h = c.height;
    r.x1 = r.x0 + w;
    r.y1 = r.y0 + h;
    {
        rect q = { r.x0 < 0 ? 0 : r.x0, r.y0 < 0 ? 0 : r.y0, r.x1 > CF6_SCREEN_W ? CF6_SCREEN_W : r.x1, r.y1 > CF6_SCREEN_H ? CF6_SCREEN_H : r.y1 };
        if (q.x0 >= q.x1 || q.y0 >= q.y1 || w > 128 || h > 128) return;
        under.on = 1;
        under.r = q;
        for (int y = q.y0, n = 0; y < q.y1; y++, n += q.x1 - q.x0) memcpy(under.pix + n, fb + y * CF6_SCREEN_W + q.x0, (size_t)(q.x1 - q.x0));
        aseq_draw_cel(&a, s.cel, fb, CF6_SCREEN_W, CF6_SCREEN_H, r.x0, r.y0, &q);
    }
}

/* ---------------------------------------------------------------- RTimer ms */

typedef struct rtimer { vm_obj *obj; int interval, running; uint32_t last; int first, count, step, frozen; struct rtimer *next; } rtimer;
static rtimer *timers;

static int rtimer_create(vm *v, vm_obj *o, int argc, const value *argv)
{
    rtimer *t = calloc(1, sizeof *t);
    (void)v;
    t->obj = o;
    t->interval = arg_int(argc, argv, 0, 0);
    t->last = real_now;
    t->next = timers;
    timers = t;
    o->data = t;
    return 0;
}

static void timer_destroy(vm *v, vm_obj *o)
{
    rtimer **pp = &timers;
    (void)v;
    while (*pp && *pp != o->data) pp = &(*pp)->next;
    if (*pp) *pp = (*pp)->next;
    free(o->data);
    o->data = NULL;
}

static int timer_play(vm *v, vm_obj *o, const char *m, int argc, const value *argv)
{
    rtimer *t = o->data;
    (void)v;
    if (!t) return VM_OK;
    if (!*m || IS(m, "start")) { t->running = 1; t->last = real_now; return VM_OK; }
    if (IS(m, "pause")) { t->running = 0; return VM_OK; }
    if (IS(m, "colorCycling")) { t->first = arg_int(argc, argv, 0, 0); t->count = arg_int(argc, argv, 1, 0); t->step = arg_int(argc, argv, 2, 0); return VM_OK; }
    return VM_UNKNOWN;
}

static int timer_set(vm *v, vm_obj *o, const char *p, const value *val)
{
    rtimer *t = o->data;
    (void)v;
    if (t && IS(p, "frameCount")) { t->interval = vint(val); return VM_OK; }
    return VM_PROP_STORE;
}

static const vm_class c_timer = { "RTimer", rtimer_create, timer_destroy, timer_play, timer_set, NULL, NULL };

/* [cycleColors]: count groups of step colours each move up by one group, the last goes to the front */
static void cycle_colors(const rtimer *t)
{
    plat_rgb last[256];
    int n = t->count * t->step;
    if (t->step < 1 || t->count < 2 || t->first < 0 || t->first + n > 256) return;
    memcpy(last, &scene_pal[t->first + n - t->step], (size_t)t->step * sizeof *last);
    memmove(&scene_pal[t->first + t->step], &scene_pal[t->first], (size_t)(n - t->step) * sizeof *last);
    memcpy(&scene_pal[t->first], last, (size_t)t->step * sizeof *last);
    scene_pal_due = 1;
}

static void timers_update(void)
{
    for (rtimer *t = timers; t; t = t->next) {
        if (t->frozen) { t->last = real_now; continue; }
        if (!t->running || real_now - t->last <= (uint32_t)t->interval) continue;
        if (t->step) cycle_colors(t);
        else fire(t->obj, "execute");
        t->last = real_now;
    }
}
