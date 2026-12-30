/* The remaining commands, and what the game loop calls. */

static trinket *object_trinket(vm_obj *o)
{
    if (!o || o->dead || !o->data) return NULL;
    if (o->cls == &c_ranimation || o->cls == &c_omanimation || o->cls == &c_pbutton) return &((ranim *)o->data)->a.t;
    if (o->cls == &c_hotspot) return &((hotspot *)o->data)->t;
    if (o->cls == &c_rtext || o->cls == &c_rtextid || o->cls == &c_rvtext) return &((rtext *)o->data)->t;
    if (o->cls == &c_sellist) return &((sellist *)o->data)->t;
    if (o->cls == &c_fraction || o->cls == &c_chemical || o->cls == &c_equation) return &((formula *)o->data)->t;
    return NULL;
}

/* RMultiTrinket and the paths, which are such too */
static group *object_group(vm_obj *o)
{
    if (!o || o->dead || !o->data) return NULL;
    return o->cls == &c_group || o->cls == &c_line || o->cls == &c_simpleline || o->cls == &c_curve || o->cls == &c_bounce ? o->data : NULL;
}

/* ---------------------------------------------------------------- PauseEverything [the music goes on], counted */

static int pause_count;

static int cmd_pause_everything(vm *v, int argc, const value *argv, value *result)
{
    (void)v; (void)result;
    if (pause_count++) return 0;
    mixer_pause_all(1);
    if (arg_int(argc, argv, 0, 0) && music.on && !music.pauses) mixer_pause_tag(music.id, 0);
    everything_paused = 1;
    fidgets_suspended++;
    freeze(1, 1);
    return 0;
}

static int cmd_resume_everything(vm *v, int argc, const value *argv, value *result)
{
    (void)v; (void)argc; (void)argv; (void)result;
    if (!pause_count || --pause_count) return 0;
    everything_paused = 0;
    fidgets_suspended--;
    freeze(1, 0);
    if (!movies && !open_dialog) mixer_pause_all(0);
    music_hold();
    return 0;
}

/* ---------------------------------------------------------------- small commands */

static int black_due;

static int cmd_go_black(vm *v, int argc, const value *argv, value *result)
{
    (void)v; (void)argc; (void)argv; (void)result;
    SC.black = black_due = 1;
    return 0;
}

/* Scene picture [palette] */
static int cmd_scene(vm *v, int argc, const value *argv, value *result)
{
    int id = arg_int(argc, argv, 0, 0);
    (void)v; (void)result;
    set_scene(id, arg_int(argc, argv, 1, id));
    return 0;
}

/* Random lo hi [numbers it must not be]... */
static int cmd_random(vm *v, int argc, const value *argv, value *result)
{
    int lo = arg_int(argc, argv, 0, 0), hi = arg_int(argc, argv, 1, 0), n = 0, left = 0;
    (void)v;
    if (hi < lo) { int t = lo; lo = hi; hi = t; }
    for (int pass = 0; pass < 2; pass++) {
        int pick = pass ? rand_between(0, left - 1) : 0;
        for (n = lo; n <= hi; n++) {
            int k = 2;
            while (k < argc && !(has(argc, argv, k) && vint(&argv[k]) == n)) k++;
            if (k < argc) continue;
            if (!pass) left++;
            else if (pick-- == 0) { val_int(result, n); return 0; }
        }
        if (!left) break;
    }
    val_int(result, rand_between(lo, hi));
    return 0;
}

static int cmd_overlaps(vm *v, int argc, const value *argv, value *result)
{
    rect a, b;
    (void)v;
    val_int(result, object_box(arg_object(argc, argv, 0), &a) && object_box(arg_object(argc, argv, 1), &b) ? overlap(&a, &b) : 0);
    return 0;
}

static int cmd_stamp(vm *v, int argc, const value *argv, value *result)
{
    ranim *r = ranim_new(arg_int(argc, argv, 0, 0), arg_int(argc, argv, 1, ANIM_DEFAULT_POS), arg_int(argc, argv, 2, ANIM_DEFAULT_POS), "Stamp");
    (void)v; (void)result;
    if (!r) return 0;
    stamp_anim(&r->a, r->a.t.box.x0, r->a.t.box.y0, 0);
    ranim_free(r);
    return 0;
}

/* PrintScreen n "name"...: the picture without those buttons. The port saves it in the player's folder. */
static struct { int due; vm_obj *o[8]; int was[8], n; } print;

static int cmd_print(vm *v, int argc, const value *argv, value *result)
{
    int n = arg_int(argc, argv, 0, 0);
    (void)v; (void)result;
    print.n = 0;
    for (int i = 0; i < n && i < 8; i++) {
        vm_obj *o = arg_object(argc, argv, i + 1);
        trinket *t = object_trinket(o);
        if (!t) continue;
        print.o[print.n] = o;
        print.was[print.n++] = t->visible;
        trinket_set_visible(t, 0);
    }
    print.due = 1;
    return 0;
}

static void print_now(const uint8_t *fb)
{
    char name[40], msg[90];
    uint8_t h[54] = { 'B', 'M' };
    FILE *f = NULL;
    print.due = 0;
    for (int i = 1; i < 1000; i++) {
        snprintf(name, sizeof name, "CF6 picture %d.bmp", i);
        if ((f = user_file(name, "rb")) == NULL) break;
        fclose(f);
    }
    if ((f = user_file(name, "wb")) != NULL) {
        put32(h + 2, 54 + 1024 + CF6_SCREEN_W * CF6_SCREEN_H);
        put32(h + 10, 54 + 1024);
        put32(h + 14, 40);
        put32(h + 18, CF6_SCREEN_W);
        put32(h + 22, CF6_SCREEN_H);
        h[26] = 1;
        h[28] = 8;
        fwrite(h, 1, 54, f);
        for (int i = 0; i < 256; i++) { uint8_t q[4] = { scene_pal[i].b, scene_pal[i].g, scene_pal[i].r, 0 }; fwrite(q, 1, 4, f); }
        for (int y = CF6_SCREEN_H - 1; y >= 0; y--) fwrite(fb + y * CF6_SCREEN_W, 1, CF6_SCREEN_W, f);
        fclose(f);
        snprintf(msg, sizeof msg, "Saved as \"%s\"", name);
        natives_notice(msg, 4000);
    } else natives_notice("The picture could not be saved", 4000);
    for (int i = 0; i < print.n; i++) { trinket *t = object_trinket(print.o[i]); if (t) trinket_set_visible(t, print.was[i]); }
    print.n = 0;
}

/* everything is loaded on demand; the pictures' own places are always known */
static int cmd_nothing(vm *v, int argc, const value *argv, value *result) { (void)v; (void)argc; (void)argv; (void)result; return 0; }

/* ---------------------------------------------------------------- the game loop's side */

void natives_init(vm *v)
{
    static const vm_class *const cls[] = { &c_ranimation, &c_omanimation, &c_hotspot, &c_pbutton, &c_movie, &c_event, &c_timer, &c_rtext, &c_rtextid,
        &c_rvtext, &c_group, &c_character, &c_list, &c_queue, &c_composite, &c_random, &c_dialog, &c_sellist, &c_datfile, &c_worldport, &c_ledger,
        &c_dsbank, &c_bridge, &c_locket, &c_fraction, &c_chemical, &c_equation, &c_fracmath, &c_epamatch, &c_paragraph, &c_line, &c_simpleline,
        &c_curve, &c_bounce, &c_nestdata, &c_cliffdata };
    static const struct { const char *name; vm_command_fn fn; } cmd[] = {
        { "Scene", cmd_scene }, { "GoToBlack", cmd_go_black }, { "Random", cmd_random }, { "Overlaps", cmd_overlaps }, { "Stamp", cmd_stamp },
        { "PrintScreen", cmd_print }, { "PauseEverything", cmd_pause_everything }, { "ResumeEverything", cmd_resume_everything },
        { "StartBackgroundMusic", cmd_start_music }, { "StopBackgroundMusic", cmd_stop_music }, { "PauseBackgroundMusic", cmd_pause_music },
        { "ResumeBackgroundMusic", cmd_resume_music }, { "DefaultVolume", cmd_default_volume }, { "PlaySFX", cmd_play_sfx }, { "StopSFX", cmd_stop_sfx },
        { "StopAllSFX", cmd_stop_all_sfx }, { "PauseMovie", cmd_pause_movie }, { "ResumeMovie", cmd_resume_movie }, { "HotSpot", cmd_hotspot },
        { "SceneCursor", cmd_scene_cursor }, { "CharZLayer", cmd_char_z }, { "FileExist", cmd_file_exist }, { "RemoveFile", cmd_remove_file },
        { "SetTokenInfo", cmd_token_info }, { "PreSelectTokenRange", cmd_token_range }, { "LabCDataSet", cmd_labc_set }, { "NewTokenGroup", cmd_nothing },
        { "SetLapTrapButton", cmd_lt_button }, { "ActivityInfo", cmd_activity_info }, { "MapState", cmd_map_state }, { "MaxWalkMovie", cmd_max_walk },
        { "IsFromLapTrap", cmd_from_laptrap }, { "LoadPLS", cmd_load_pls }, { "UseEmbeddedXYZ", cmd_nothing }, { "ActivateDLL", cmd_nothing },
        { "DeactivateDLL", cmd_nothing }, { "DeactivateAllDLLs", cmd_nothing }, { "CacheDLL", cmd_nothing }, { "UncacheDLL", cmd_nothing },
        { "UncacheAllDLLs", cmd_nothing } };
    V = v;
    scene_init(&SC, NULL, CF6_SCREEN_W, CF6_SCREEN_H);
    open_archives();
    soundbank_set_finder(load_res);
    for (size_t i = 0; i < sizeof cls / sizeof *cls; i++) vm_register_class(v, cls[i]);
    for (size_t i = 0; i < sizeof cmd / sizeof *cmd; i++) vm_register_command(v, cmd[i].name, cmd[i].fn);
}

scene *natives_scene(void) { return &SC; }
int natives_movie_on(void) { return movie_on() != NULL; }
int natives_quit_wanted(void) { return close_asked; }
void natives_save(void) { if (lg.file && lg.file[0]) ledger_save(); }

/* the script is over: its objects go, the music stays */
void natives_end_scene(void)
{
    for (character *c = characters; c; c = c->next) c->link = NULL;
    for (action *a = all_actions; a; a = a->next_all) { action_unhook(a); a->active = 0; }
    scene_ending = 1;
    mixer_stop_all_but(music.on ? music.id : -1);
    soundbank_flush_except(music.on ? music.id : -1);
    vm_reset(V, "world.");
    while (all_actions) action_free(all_actions);
    scene_ending = 0;
    if (movies) once("a movie outlives its scene");
    while (movies) rmovie_free(movies);
    held = hover = click_on = NULL;
    pause_count = everything_paused = dialog_up = fidgets_suspended = 0;
    print.due = print.n = 0;
    scene_cursor = 0;
    music_hold();
    invalidate_all();
}

/* The scene's clock stands still while a movie plays. */
void natives_set_time(uint32_t now_ms)
{
    uint32_t d = now_ms - real_now;
    if (!movie_on()) NOW += d;
    real_now = now_ms;
}

void natives_update(uint32_t now_ms)
{
    rmovie *r = movie_on();
    if (r) { rmovie_update(r, now_ms); return; }
    music_update();
    events_update();
    timers_update();
    paths_update();
    lockets_update();
    match_update();
    characters_update();
    actions_update();
    scene_update(&SC, NOW);
    pbuttons_update();
}

void natives_render(uint8_t *fb)
{
    rmovie *r = movie_on();
    cursor_lift(fb);
    if (!r) {
        if (black_due) { black_due = 0; if (SC.black) memset(fb, 0, CF6_SCREEN_W * CF6_SCREEN_H); }
        if (scene_pal_due) { plat_set_palette(0, 256, scene_pal); scene_pal_due = 0; }
        scene_render(&SC, fb);
        if (print.due) print_now(fb);
        return;
    }
    /* until the first picture the last one stays up, as nothing else draws */
    if (r->fresh) {
        int w = movie_width(r->m), h = movie_height(r->m), x = r->x, y = r->y;
        int x0 = x < 0 ? 0 : x, x1 = x + w > CF6_SCREEN_W ? CF6_SCREEN_W : x + w;
        const uint8_t *pic = movie_picture(r->m);
        for (int row = 0; row < h && x0 < x1; row++)
            if (y + row >= 0 && y + row < CF6_SCREEN_H)
                memcpy(fb + (y + row) * CF6_SCREEN_W + x0, pic + row * w + (x0 - x), (size_t)(x1 - x0));
        r->fresh = 0;
    }
    if (r->fresh_pal) {
        if (r->set_palette) {
            static plat_rgb pal[256];
            memcpy(pal, movie_palette(r->m), sizeof pal);
            palette_to_screen(pal, 257);
            plat_set_palette(0, 256, pal);
        }
        r->fresh_pal = 0;
    }
}

/* ---------------------------------------------------------------- the port's own lines, and tests */

static struct { char text[96]; uint32_t ms, until; int up; } notice;

void natives_notice(const char *text, uint32_t ms)
{
    vm_log("notice: %s\n", text);
    snprintf(notice.text, sizeof notice.text, "%s", text);
    notice.ms = ms;
    notice.up = 0;
}

void natives_draw_notice(uint8_t *fb)
{
    const nfnt *f;
    rect r;
    size_t n = strlen(notice.text);
    if (!n || SC.black || movie_on() || !(f = font_get(font_named("Arial", 1, 14)))) return;
    if (!notice.up) { notice.up = 1; notice.until = real_now + notice.ms; }
    r.x0 = (CF6_SCREEN_W - nfnt_text_width(f, notice.text, n)) / 2 - 8;
    if (r.x0 < 0) r.x0 = 0;
    r.x1 = CF6_SCREEN_W - r.x0;
    r.y1 = CF6_SCREEN_H - 8;
    r.y0 = r.y1 - f->ascent - f->descent - 8;
    scene_invalidate_screen(&SC, &r);
    if ((int32_t)(real_now - notice.until) >= 0) { notice.text[0] = 0; notice.up = 0; return; }
    fill_rect(fb, &r, r.x0, r.y0, r.x1, r.y1, nearest_color(0, 0, 0));
    nfnt_draw(f, fb, &r, r.x0 + 8, r.y0 + 4 + f->ascent, notice.text, n, (uint8_t)nearest_color(255, 255, 255));
}

/* the first player's game moved to a state of the map, for tests; its script, or NULL */
const char *natives_test_state(int state, int level, int practice)
{
    static char script[40];
    mapstate *s = find_state(state);
    char file[300];
    if (!s || !s->act) return NULL;
    players_load();
    if (!nplayers) player_add("Tester");
    player_file(0, file, sizeof file);
    ledger_new(file, players[0].name, practice);
    ledger_load();
    lg_state = s;
    lg_tokens = find_group(s->type);
    if (level > 0 && level <= s->act->nlevels) s->act->level = level - 1;
    snprintf(script, sizeof script, "%s.mps", s->act->script);
    return script;
}

void natives_give_player(const char *name) { if (!nplayers) players_load(); if (player_find(name) < 0) player_add(name); }

void natives_spy(const char *vars)
{
    for (trinket *t = SC.first; t; t = t->next) {
        const char *text = t->cls == &rtext_class && ((rtext *)t)->text ? ((rtext *)t)->text : "";
        int id = !t->cls || t->cls->paint != anim_paint ? 0 : ((ranim *)t)->id;
        if (!t->visible) continue;
        vm_log("spy: %s %s %d z %d at %d %d %d %d%s%s%s %.60s\n", vm_var_of(V, t->obj), t->name ? t->name : "?", id, t->z,
                 t->box.x0, t->box.y0, t->box.x1, t->box.y1, t->touchy ? " touchy" : "", t->movable ? " movable" : "", t->frozen ? " frozen" : "", text);
    }
    for (locket *l = lockets; l; l = l->next) {
        int k = 0;
        while (k < l->n && strcmp(l->line[k]->text, l->answer)) k++;
        vm_log("spy: locket %s: \"%s\" is at %d of %d, answer %d %s\n", vm_var_of(V, l->obj), l->question, l->cur, l->n, k, l->answer);
    }
    for (trinket *t = SC.first; t; t = t->next) {  /* how much of a hot spot can be clicked */
        int all = 0, hit = 0;
        if (t->cls != &hotspot_class) continue;
        for (int y = t->box.y0 + 1; y < t->box.y1; y += 4)
            for (int x = t->box.x0 + 1; x < t->box.x1; x += 4) if (x < CF6_SCREEN_W && y < CF6_SCREEN_H) { all++; hit += scene_hit(&SC, x, y) == t; }
        vm_log("spy: hotspot %s cursor %d %s%d%% open\n", vm_var_of(V, t->obj), t->cursor, t->visible ? "" : "hidden ", all ? hit * 100 / all : 0);
    }
    vm_log("spy: cursor %d at %d %d\n", cursor_id(), mouse_x, mouse_y);
    if (vars) vm_spy(V, vars);
}

void natives_call(const char *proc) { vm_post_event(V, proc, NULL); }
