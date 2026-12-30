/* What every class uses: the scene, the archives, the script's events, and the properties all trinkets have. */

static vm *V;
static scene SC;
static uint8_t *bg;
static uint32_t NOW;        /* the scene's clock: stands still while a movie plays */
static uint32_t real_now;   /* the clock that runs on (timeGetTime) */
static uint32_t rng = 20261220u;

void natives_seed(uint32_t seed) { rng = seed; }

static int rand_between(int lo, int hi)
{
    rng = rng * 1103515245u + 12345u;
    return hi > lo ? lo + (int)((rng >> 8) % (uint32_t)(hi - lo + 1)) : lo;
}

#define IS(a, b) (strcmp((a), (b)) == 0)

/* a value's text; long texts are not cut */
static const char *vtext(const value *x, char *buf, size_t n) { return x->t == VAL_STR && x->s ? x->s : val_text(x, buf, n); }
static int has(int argc, const value *argv, int k) { return k < argc && argv[k].t != VAL_NONE && !(argv[k].t == VAL_STR && !(argv[k].s && argv[k].s[0])); }
static int vint(const value *x) { return x->t == VAL_STR ? atoi(x->s ? x->s : "") : (int)val_num(x); }
static int arg_int(int argc, const value *argv, int k, int dflt) { return has(argc, argv, k) ? vint(&argv[k]) : dflt; }
static const char *arg_text(int argc, const value *argv, int k, char *buf, size_t n) { return k < argc ? vtext(&argv[k], buf, n) : ""; }

/* text the engine hands back (it keeps every value as text): a whole number becomes a number */
static void val_auto(value *out, const char *s)
{
    char *end;
    long n = strtol(s, &end, 10);
    if (*s && !*end && !(s[0] == '0' && s[1]) && !(s[0] == '-' && s[1] == '0') && *s != ' ' && *s != '+' && strlen(s) < 10) val_int(out, (int32_t)n);
    else val_str(out, s);
}

/* the script's signal properties hold a procedure's name: post it with the object as RECEIVER [fireSignal] */
static int fire(vm_obj *o, const char *signal)
{
    value h = { VAL_NONE, 0, 0, NULL, NULL };
    int r = 0;
    if (o && !o->dead && vm_obj_prop(V, o, signal, &h) == 0 && h.t == VAL_STR && h.s[0]) { vm_post_event(V, h.s, o); r = 1; }
    val_free(&h);
    return r;
}

/* the same; the script finds n in RESULT */
static int fire_result(vm_obj *o, const char *signal, int n)
{
    if (!fire(o, signal)) return 0;
    vm_event_result(V, n);
    return 1;
}

static int has_handler(vm_obj *o, const char *signal)
{
    value h = { VAL_NONE, 0, 0, NULL, NULL };
    int r = o && vm_obj_prop(V, o, signal, &h) == 0 && h.t == VAL_STR && h.s[0];
    val_free(&h);
    return r;
}

static void once(const char *fmt, ...)
{
    static char seen[96][64];
    static int n;
    char what[64];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(what, sizeof what, fmt, ap);
    va_end(ap);
    for (int i = 0; i < n; i++) if (IS(seen[i], what)) return;
    if (n < 96) snprintf(seen[n++], sizeof seen[0], "%s", what);
    vm_log("natives: %s\n", what);
}

/* the object a script's word names */
static vm_obj *arg_object(int argc, const value *argv, int k)
{
    char b[96];
    vm_obj *o;
    if (k >= argc) return NULL;
    if (argv[k].t == VAL_OBJ) return argv[k].o && !argv[k].o->dead ? argv[k].o : NULL;
    o = vm_find_object(V, arg_text(argc, argv, k, b, sizeof b));
    return o && !o->dead ? o : NULL;
}

/* ---------------------------------------------------------------- archives
 * The game opens every RSC\*.rsc when it starts, and looks through all of them for a resource
 * [GameResources::startUp, OMResource::load]. ActivateDLL and the cache commands only move files in memory. */

typedef struct { char name[32]; ne_archive a; } archive;
static archive *arcs;
static int narcs;

static int arc_order(const void *a, const void *b) { return strcasecmp(((const archive *)a)->name, ((const archive *)b)->name); }

static void open_archives(void)
{
    char path[320];
    DIR *d;
    struct dirent *e;
    snprintf(path, sizeof path, "%sRSC", plat_data_root());
    if (!(d = opendir(path))) { vm_log("natives: no folder %s\n", path); return; }
    while ((e = readdir(d)) != NULL) {
        size_t n = strlen(e->d_name);
        archive *g;
        if (n < 5 || n > 30 || strcasecmp(e->d_name + n - 4, ".rsc") != 0) continue;
        if (!(g = realloc(arcs, (size_t)(narcs + 1) * sizeof *g))) break;
        arcs = g;
        snprintf(arcs[narcs].name, sizeof arcs[0].name, "%.31s", e->d_name);
        snprintf(path, sizeof path, "%sRSC/%s", plat_data_root(), e->d_name);
        if (ne_open(&arcs[narcs].a, path) == 0) narcs++;
        else vm_log("natives: cannot read RSC/%s\n", e->d_name);
    }
    closedir(d);
    qsort(arcs, (size_t)narcs, sizeof *arcs, arc_order);
    vm_log("natives: %d archives\n", narcs);
}

static void *load_res(const char *type, int id, size_t *size)
{
    for (int i = 0; i < narcs && id > 0; i++) {
        const ne_entry *e = ne_find(&arcs[i].a, type, (uint16_t)id);
        if (!e) continue;
        *size = e->length;
        return ne_load(&arcs[i].a, e);
    }
    return NULL;
}

/* a TEXT resource, closed with a zero; the caller's to free */
static char *load_text(int id)
{
    size_t n;
    char *raw = load_res("TEXT", id, &n), *s;
    if (!raw) { vm_log("natives: no TEXT %d\n", id); return NULL; }
    if ((s = malloc(n + 1)) != NULL) { memcpy(s, raw, n); s[n] = 0; }
    free(raw);
    return s;
}

/* a file in Scripts or the game's folder, closed with a zero; the caller's to free */
static char *read_data_file(const char *name)
{
    static const char *const folder[] = { "Scripts/", "" };
    char path[320];
    for (int i = 0; i < 2; i++) {
        FILE *f;
        char *s = NULL;
        long n;
        snprintf(path, sizeof path, "%s%s%s", plat_data_root(), folder[i], name);
        if (!(f = file_open(path))) continue;
        if (fseek(f, 0, SEEK_END) == 0 && (n = ftell(f)) >= 0 && fseek(f, 0, SEEK_SET) == 0 && (s = malloc((size_t)n + 1)) != NULL)
            s[fread(s, 1, (size_t)n, f)] = 0;
        fclose(f);
        return s;
    }
    return NULL;
}

/* The ASEQ files in memory, shared by the animations that play them; the last ones used stay a while. */
typedef struct afile { struct afile *next; int id, refs; unsigned use; uint8_t *data; size_t size; } afile;
static afile *afiles;
#define AFILES_KEEP (24u << 20)

static void afiles_trim(size_t keep)
{
    for (;;) {
        afile **old = NULL, *f;
        size_t total = 0;
        for (afile **pp = &afiles; *pp; pp = &(*pp)->next) {
            if ((*pp)->refs) continue;
            total += (*pp)->size;
            if (!old || (*pp)->use < (*old)->use) old = pp;
        }
        if (!old || total <= keep) return;
        f = *old;
        *old = f->next;
        free(f->data);
        free(f);
    }
}

static afile *afile_get(int id)
{
    static unsigned clock;
    afile *f;
    for (f = afiles; f; f = f->next) if (f->id == id) break;
    if (!f) {
        if (!(f = calloc(1, sizeof *f))) return NULL;
        if (!(f->data = load_res("ASEQ", id, &f->size))) { free(f); once("no ASEQ %d", id); return NULL; }
        f->id = id;
        f->next = afiles;
        afiles = f;
    }
    f->refs++;
    f->use = ++clock;
    return f;
}

static void afile_release(afile *f) { if (f && --f->refs == 0) afiles_trim(AFILES_KEEP); }

/* ---------------------------------------------------------------- what every trinket has [OMTrinket] */

static const char *const trinket_signals[] = { "mouseDown", "mouseUp", "dblClick", "flyOn", "flyOff", "finished", "paused", "special",
    "frameNotify", "startTracking", "endTracking", "outOfBound", "hit", "execute", "dismissed", NULL };

static int is_signal(const char *p)
{
    for (int i = 0; trinket_signals[i]; i++) if (IS(p, trinket_signals[i])) return 1;
    return 0;
}

/* which trinket the pointer holds, and is over (input.c) */
static trinket *held, *hover;
static void track_trinket(trinket *t, int on, int constrain);

static void leave_group(trinket *t);

static void trinket_gone(trinket *t)
{
    leave_group(t);
    if (held == t) held = NULL;
    if (hover == t) hover = NULL;
    if (t->scene) scene_remove(t->scene, t);
}

#define Z_MAX 0x7ffc
static void set_z(trinket *t, int z) { trinket_set_z(t, z > Z_MAX ? Z_MAX : z); }
static void set_touchy(trinket *t, int on) { t->touchy = on; if (!on && held == t) { t->tracking = 1; held = NULL; } }
static void move_to(trinket *t, int x, int y) { trinket_move(t, x - t->box.x0, y - t->box.y0); }

/* cursor id: while over it; cursor a b: a over it, b while held */
static void set_cursors(trinket *t, const value *val)
{
    const value *ex;
    int n = vm_set_extra(V, &ex), a = vint(val);
    if (n > 0) {
        if (a) t->cursor = a;
        if (vint(&ex[0])) t->grab = vint(&ex[0]);
    } else if (a) t->cursor = a;
}

static int trinket_set(trinket *t, const char *p, const value *val)
{
    if (IS(p, "x")) { move_to(t, vint(val), t->box.y0); return VM_OK; }
    if (IS(p, "y")) { move_to(t, t->box.x0, vint(val)); return VM_OK; }
    if (IS(p, "z")) { set_z(t, vint(val)); return VM_OK; }
    if (IS(p, "visible")) { trinket_set_visible(t, vint(val)); return VM_OK; }
    if (IS(p, "movable")) { t->movable = vint(val); return VM_OK; }
    if (IS(p, "touchy")) { set_touchy(t, vint(val)); return VM_OK; }
    if (IS(p, "tag")) { t->tag = vint(val); return VM_OK; }
    return VM_PROP_STORE;
}

static int trinket_get(const trinket *t, const char *p, value *out)
{
    if (IS(p, "x")) { val_int(out, t->box.x0); return VM_OK; }
    if (IS(p, "y")) { val_int(out, t->box.y0); return VM_OK; }
    if (IS(p, "z")) { val_int(out, t->z); return VM_OK; }
    if (IS(p, "width")) { val_int(out, t->box.x1 - t->box.x0); return VM_OK; }
    if (IS(p, "height")) { val_int(out, t->box.y1 - t->box.y0); return VM_OK; }
    if (IS(p, "visible")) { val_int(out, t->visible); return VM_OK; }
    if (IS(p, "movable")) { val_int(out, t->movable); return VM_OK; }
    if (IS(p, "touchy")) { val_int(out, t->touchy); return VM_OK; }
    if (IS(p, "tag")) { val_int(out, t->tag); return VM_OK; }
    return VM_PROP_STORE;
}

static int trinket_play(trinket *t, const char *m, int argc, const value *argv)
{
    if (IS(m, "place")) { move_to(t, arg_int(argc, argv, 0, 0), arg_int(argc, argv, 1, 0)); return VM_OK; }
    if (IS(m, "offset")) { trinket_move(t, arg_int(argc, argv, 0, 0), arg_int(argc, argv, 1, 0)); return VM_OK; }
    if (IS(m, "hide")) { trinket_set_visible(t, 0); return VM_OK; }
    if (IS(m, "show")) { trinket_set_visible(t, 1); return VM_OK; }
    return VM_UNKNOWN;
}

/* the trinket of a script's object that is one; RCharacter and RMultiTrinket have several (group.c) */
static trinket *object_trinket(vm_obj *o);

/* each running timer, path ... is told of a pass */
static int everything_paused, dialog_up;
static int paths_paused(void) { return everything_paused || dialog_up; }

static void invalidate_all(void)
{
    static const rect all = { 0, 0, CF6_SCREEN_W, CF6_SCREEN_H };
    scene_invalidate_screen(&SC, &all);
}
