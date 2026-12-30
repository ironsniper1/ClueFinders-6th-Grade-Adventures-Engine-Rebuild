/* The background music, the sound effects, the movies, the scene's picture. */

typedef struct action action;
typedef struct rmovie rmovie;
static rmovie *movies;
static void movie_action_over(action *a);

/* ---------------------------------------------------------------- music [SoundFX] */

static struct { int id, volume, on, pauses, fade_from, fade_to; uint32_t fade_start, fade_ms; int fading, stop_after; } music = { 0, 40, 0, 0, 0, 0, 0, 0, 0, 0 };
static int default_volume = 40;

static void music_hold(void) { if (music.on && (music.pauses > 0 || movies)) mixer_pause_tag(music.id, 1); }

static void music_stop(void)
{
    if (music.on) mixer_stop_tag(music.id);
    music.on = music.fading = 0;
}

static void music_fade(int from, int to, int seconds, int stop_after)
{
    music.fade_from = from;
    music.fade_to = to;
    music.fade_start = real_now;
    music.fade_ms = (uint32_t)seconds * 1000u;
    music.fading = 1;
    music.stop_after = stop_after;
}

/* StartBackgroundMusic id [volume [seconds to fade in]] */
static int cmd_start_music(vm *v, int argc, const value *argv, value *result)
{
    int fade = arg_int(argc, argv, 2, 0);
    (void)v;
    music_stop();
    music.id = arg_int(argc, argv, 0, 0);
    music.volume = arg_int(argc, argv, 1, 0);
    if (music.volume < 1) music.volume = default_volume;
    if (music.id > 0 && soundbank_play_ex(music.id, fade ? 0 : music.volume, 1) >= 0) {
        music.on = 1;
        if (fade) music_fade(0, music.volume, fade, 0);
        music_hold();
    }
    (void)result;
    return 0;
}

static int cmd_stop_music(vm *v, int argc, const value *argv, value *result)
{
    int fade = arg_int(argc, argv, 0, 0);
    (void)v;
    if (fade > 0 && music.on) music_fade(music.volume, 0, fade, 1);
    else music_stop();
    (void)result;
    return 0;
}

static int cmd_pause_music(vm *v, int argc, const value *argv, value *result)
{
    (void)v; (void)argc; (void)argv;
    music.pauses = 1;
    music_hold();
    (void)result;
    return 0;
}

static int cmd_resume_music(vm *v, int argc, const value *argv, value *result)
{
    (void)v; (void)argc; (void)argv;
    music.pauses = 0;
    if (music.on && !movies) mixer_pause_tag(music.id, 0);
    (void)result;
    return 0;
}

static int cmd_default_volume(vm *v, int argc, const value *argv, value *result)
{
    (void)v;
    default_volume = arg_int(argc, argv, 0, 0);
    (void)result;
    return 0;
}

static void music_update(void)
{
    uint32_t t = real_now - music.fade_start;
    if (!music.fading || !music.on) return;
    if (t >= music.fade_ms) {
        music.fading = 0;
        if (music.stop_after) music_stop();
        else mixer_set_volume(music.id, music.fade_to);
        return;
    }
    mixer_set_volume(music.id, music.fade_from + (music.fade_to - music.fade_from) * (int)t / (int)music.fade_ms);
}

/* PlaySFX id [n [loop]]: a second word that is not 0 lets it start in its own time; the third repeats it */
static int cmd_play_sfx(vm *v, int argc, const value *argv, value *result)
{
    int id = arg_int(argc, argv, 0, 0);
    (void)v;
    if (id > 0) soundbank_play_ex(id, 100, has(argc, argv, 2));
    (void)result;
    return 0;
}

static int cmd_stop_sfx(vm *v, int argc, const value *argv, value *result)
{
    int id = arg_int(argc, argv, 0, 0);
    (void)v;
    if (id > 0 && !(music.on && id == music.id)) mixer_stop_tag(id);
    (void)result;
    return 0;
}

static int cmd_stop_all_sfx(vm *v, int argc, const value *argv, value *result)
{
    (void)v; (void)argc; (void)argv;
    mixer_stop_all_but(music.on ? music.id : -1);
    (void)result;
    return 0;
}

/* ---------------------------------------------------------------- the scene's picture */

static int scene_pal_due;

static int load_scene_palette(int id)
{
    size_t size;
    void *raw = load_res("RRGB", id, &size);
    if (!raw) return 0;
    rrgb_to_palette(raw, size, scene_pal);
    palette_to_screen(scene_pal, 256);
    scene_pal_due = 1;  /* natives_render sets it, with the picture it belongs to */
    free(raw);
    return 1;
}

/* The background, and below it a clean copy, from which "unstamp" takes back what was there. */
static void set_scene(int id, int pal)
{
    size_t size;
    void *raw;
    if (!load_scene_palette(pal)) vm_log("natives: no RRGB %d for the scene\n", pal);
    if ((raw = load_res("ASEQ", id, &size)) != NULL) {
        aseq a;
        aseq_cel c;
        if (aseq_parse(&a, raw, size) == 0 && aseq_cel_info(&a, 0, &c) == 0) {
            size_t n = (size_t)c.width * (size_t)c.height;
            uint8_t *nb = calloc(2, n);
            if (nb && aseq_draw_cel(&a, 0, nb, c.width, c.height, 0, 0, NULL) == 0) {
                memcpy(nb + n, nb, n);
                free(bg);
                bg = nb;
                SC.bg = bg;
                SC.bg_gen++;
                SC.bg_w = c.width;
                SC.bg_h = c.height;
            } else free(nb);
        }
        free(raw);
    } else {
        vm_log("natives: no background ASEQ %d\n", id);
    }
    SC.black = 0;
    invalidate_all();
}

/* ---------------------------------------------------------------- RSmackerMovie "name.smk" x y [buffer [its palette 1 [collect]]]
 * While one plays nothing in the scene moves, draws or gets the mouse. As long as a movie object exists, the sounds
 * that were playing are paused. */

struct rmovie {
    movie *m;           /* NULL: no such file */
    vm_obj *obj;        /* the script's object */
    action *act;        /* or the MovieAction */
    int x, y, set_palette;
    int on;             /* started and not over */
    int paused;
    int fresh, fresh_pal;  /* a picture, a palette not shown yet */
    int sig[16], nsig;  /* pictures that send "signal" */
    int last;           /* the last picture checked for that */
    rmovie *next;
};

static rmovie *movie_on(void)
{
    for (rmovie *r = movies; r; r = r->next) if (r->on) return r;
    return NULL;
}

static rmovie *rmovie_new(const char *name, int x, int y, int set_palette, vm_obj *obj, action *act)
{
    rmovie *r = calloc(1, sizeof *r);
    if (!r) return NULL;
    r->x = x;
    r->y = y;
    r->set_palette = set_palette;
    r->obj = obj;
    r->act = act;
    r->last = -1;
    r->m = movie_open(name);
    if (r->m) vm_log("movie %s: %d pictures\n", name, movie_frames(r->m));
    else vm_log("natives: no movie %s\n", name);
    if (!movies) mixer_pause_all(1);
    r->next = movies;
    movies = r;
    return r;
}

static int rmovie_start(rmovie *r)
{
    if (r->paused && r->on) { r->paused = 0; movie_pause(r->m, 0); return 1; }
    if (r->on) return 1;
    r->on = 1;
    if (r->m) movie_play(r->m);  /* a missing one is over at the next update */
    return 1;
}

static void rmovie_over(rmovie *r)
{
    if (!r->on) return;
    r->on = 0;
    scene_pal_due = 1;
    invalidate_all();
}

static void rmovie_free(rmovie *r)
{
    rmovie **pp = &movies;
    if (!r) return;
    rmovie_over(r);
    while (*pp && *pp != r) pp = &(*pp)->next;
    if (*pp) *pp = r->next;
    if (r->m) movie_close(r->m);
    free(r);
    if (!movies) { if (!everything_paused) mixer_pause_all(0); music_hold(); }
}

static void rmovie_pause(rmovie *r, int pause) { if (r->on && r->m) { r->paused = pause; movie_pause(r->m, pause); } }

static void rmovie_update(rmovie *r, uint32_t real_ms)
{
    int f = r->m ? movie_update(r->m, real_ms) : MOVIE_END;
    if (f & MOVIE_PICTURE) {
        r->fresh = 1;
        for (int i = 0; i < r->nsig; i++)
            if (r->sig[i] - 1 > r->last && r->sig[i] - 1 <= movie_frame(r->m)) fire(r->obj, "signal");
        r->last = movie_frame(r->m);
    }
    if (f & MOVIE_PALETTE) r->fresh_pal = 1;
    if (!(f & MOVIE_END)) return;
    if (r->act) movie_action_over(r->act);
    else {
        rmovie_over(r);
        fire(r->obj, "finished");
    }
}

static int rmovie_create(vm *v, vm_obj *o, int argc, const value *argv)
{
    char b[64];
    (void)v;
    o->data = rmovie_new(arg_text(argc, argv, 0, b, sizeof b), arg_int(argc, argv, 1, 0), arg_int(argc, argv, 2, 0),
                         arg_int(argc, argv, 4, 1) != 0, o, NULL);
    return o->data ? 0 : -1;
}

static void rmovie_destroy(vm *v, vm_obj *o) { (void)v; rmovie_free(o->data); o->data = NULL; }

static int rmovie_play(vm *v, vm_obj *o, const char *m, int argc, const value *argv)
{
    rmovie *r = o->data;
    (void)v;
    if (!r) return VM_OK;
    if (!*m || IS(m, "start") || IS(m, "play")) { rmovie_start(r); return VM_OK; }
    if (IS(m, "stop") || IS(m, "release")) {
        int was = r->on;
        rmovie_over(r);
        if (r->m) movie_pause(r->m, 1);
        if (*m == 'r' && r->m) { movie_close(r->m); r->m = NULL; }
        if (was) fire(o, "finished");
        return VM_OK;
    }
    if (IS(m, "addSignals")) { for (int i = 0; i < argc && r->nsig < 16; i++) r->sig[r->nsig++] = arg_int(argc, argv, i, 0); return VM_OK; }
    if (IS(m, "removeSignals")) { r->nsig = 0; return VM_OK; }
    return VM_UNKNOWN;
}

static int rmovie_set(vm *v, vm_obj *o, const char *p, const value *val)
{
    rmovie *r = o->data;
    (void)v;
    if (r && IS(p, "x")) { r->x = vint(val); return VM_OK; }
    if (r && IS(p, "y")) { r->y = vint(val); return VM_OK; }
    return VM_PROP_STORE;
}

static int rmovie_get(vm *v, vm_obj *o, const char *p, int argc, const value *argv, value *out)
{
    const rmovie *r = o->data;
    (void)v; (void)argc; (void)argv;
    if (!r) return VM_PROP_STORE;
    if (IS(p, "x")) { val_int(out, r->x); return VM_OK; }
    if (IS(p, "y")) { val_int(out, r->y); return VM_OK; }
    if (IS(p, "width")) { val_int(out, r->m ? movie_width(r->m) : 0); return VM_OK; }
    if (IS(p, "height")) { val_int(out, r->m ? movie_height(r->m) : 0); return VM_OK; }
    if (IS(p, "frames")) { val_int(out, r->m ? movie_frames(r->m) : 0); return VM_OK; }
    if (IS(p, "frame")) { val_int(out, r->m ? movie_frame(r->m) + 1 : 0); return VM_OK; }
    return VM_PROP_STORE;
}

static const vm_class c_movie = { "RSmackerMovie", rmovie_create, rmovie_destroy, rmovie_play, rmovie_set, rmovie_get, NULL };

static int cmd_pause_movie(vm *v, int argc, const value *argv, value *result)
{
    rmovie *r = movie_on();
    (void)v; (void)argc; (void)argv;
    if (r) rmovie_pause(r, 1);
    (void)result;
    return 0;
}

static int cmd_resume_movie(vm *v, int argc, const value *argv, value *result)
{
    rmovie *r = movie_on();
    (void)v; (void)argc; (void)argv;
    if (r) rmovie_pause(r, 0);
    (void)result;
    return 0;
}
