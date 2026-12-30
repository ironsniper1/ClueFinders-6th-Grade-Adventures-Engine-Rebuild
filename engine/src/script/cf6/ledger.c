/* The saved game: RDatFile, WorldPort, RLedger and the commands that describe the map to it. */

/* ---------------------------------------------------------------- files in the player's folder */

static FILE *user_file(const char *name, const char *mode)
{
    char path[400];
    /* the scripts hand full paths back to us */
    if (strchr(name, '/') || strchr(name, '\\')) snprintf(path, sizeof path, "%s", name);
    else snprintf(path, sizeof path, "%s%s", plat_user_dir(), name);
    return fopen(path, mode);
}

static void user_remove(const char *name)
{
    char path[400];
    const char *base = name;
    for (const char *p = name; *p; p++) if (*p == '/' || *p == '\\') base = p + 1;
    /* only files of ours, by their name in our folder */
    if (!*base) return;
    snprintf(path, sizeof path, "%s%s", plat_user_dir(), base);
    remove(path);
}

static int cmd_file_exist(vm *v, int argc, const value *argv, value *result)
{
    char b[300];
    FILE *f = user_file(arg_text(argc, argv, 0, b, sizeof b), "rb");
    (void)v;
    if (f) fclose(f);
    val_int(result, f != NULL);
    return 0;
}

static int cmd_remove_file(vm *v, int argc, const value *argv, value *result)
{
    char b[300];
    (void)v; (void)result;
    user_remove(arg_text(argc, argv, 0, b, sizeof b));
    return 0;
}

/* ---------------------------------------------------------------- RDatFile capacity file
 * Named texts (or 32 bytes) with the time of their last change. */

typedef struct { char name[32]; char text[32]; int32_t time; } dat_slot;
typedef struct { char file[300]; int count; dat_slot *slot; } datfile;

static void slot_clear(dat_slot *s) { memset(s, 0, sizeof *s); strcpy(s->name, "empty"); strcpy(s->text, " "); }
static void put32(uint8_t *p, int32_t x) { for (int i = 0; i < 4; i++) p[i] = (uint8_t)((uint32_t)x >> (8 * i)); }
static int32_t get32(const uint8_t *p) { return (int32_t)(p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24); }

static void dat_store(const datfile *d)
{
    FILE *f = user_file(d->file, "wb");
    uint8_t n[4];
    if (!f) { vm_log("natives: cannot write %s\n", d->file); return; }
    put32(n, d->count);
    fwrite(n, 1, 4, f);
    for (int i = 0; i < d->count; i++) {
        fwrite(d->slot[i].name, 1, 32, f);
        fwrite(d->slot[i].text, 1, 32, f);
        put32(n, d->slot[i].time);
        fwrite(n, 1, 4, f);
    }
    fclose(f);
}

static datfile *dat_open(int capacity, const char *file)
{
    datfile *d = calloc(1, sizeof *d);
    FILE *f;
    uint8_t n[4];
    if (capacity < 1 || capacity > 300) capacity = 300;
    snprintf(d->file, sizeof d->file, "%s", file);
    d->count = capacity;
    if ((f = user_file(file, "rb")) != NULL) {
        int have = fread(n, 1, 4, f) == 4 ? get32(n) : 0;
        if (have > 0 && have <= 300) d->count = have;
        else have = 0;
        d->slot = calloc((size_t)d->count, sizeof *d->slot);
        for (int i = 0; i < d->count; i++) {
            dat_slot *s = &d->slot[i];
            slot_clear(s);
            if (i >= have) continue;
            if (fread(s->name, 1, 32, f) != 32 || fread(s->text, 1, 32, f) != 32 || fread(n, 1, 4, f) != 4) { slot_clear(s); have = i; continue; }
            s->time = get32(n);
            s->name[31] = 0;
        }
        fclose(f);
        return d;
    }
    d->slot = calloc((size_t)d->count, sizeof *d->slot);
    for (int i = 0; i < d->count; i++) slot_clear(&d->slot[i]);
    dat_store(d);
    return d;
}

static void dat_close(datfile *d)
{
    if (!d) return;
    dat_store(d);
    free(d->slot);
    free(d);
}

static dat_slot *dat_find(const datfile *d, const char *name)
{
    for (int i = 0; i < d->count; i++) if (strncasecmp(d->slot[i].name, name, 32) == 0) return &d->slot[i];
    return NULL;
}

static dat_slot *dat_slot_for(datfile *d, const char *name, int always_new)
{
    dat_slot *s = always_new ? NULL : dat_find(d, name);
    if (s) return s;
    if (!(s = dat_find(d, "empty"))) { once("%s is full", d->file); return NULL; }
    memset(s->name, 0, 32);
    snprintf(s->name, 32, "%s", strlen(name) >= 32 ? "empty" : name);
    return s;
}

static void dat_put(datfile *d, const char *name, const void *data, int always_new)
{
    dat_slot *s = dat_slot_for(d, name, always_new);
    if (!s) return;
    memcpy(s->text, data, 32);
    s->time = (int32_t)time(NULL);
}

static void dat_put_text(datfile *d, const char *name, const char *text, int always_new)
{
    char b[32] = "";
    snprintf(b, sizeof b, "%s", strlen(text) >= 32 ? " " : text);
    dat_put(d, name, b, always_new);
}

static int dat_get(const datfile *d, const char *name, void *out)
{
    const dat_slot *s = dat_find(d, name);
    if (!s) return 0;
    memcpy(out, s->text, 32);
    return 1;
}

static int datfile_create(vm *v, vm_obj *o, int argc, const value *argv)
{
    char b[300];
    (void)v;
    o->data = dat_open(arg_int(argc, argv, 0, 300), arg_text(argc, argv, 1, b, sizeof b));
    return 0;
}

static void datfile_destroy(vm *v, vm_obj *o) { (void)v; dat_close(o->data); o->data = NULL; }

static int sub_name(const datfile *d, const char *name, int index, char *out)
{
    /* arrays of characters lie in blocks of 30 */
    int b = index / 30 * 30;
    (void)d;
    snprintf(out, 32, "%s%dto%d", name, b, b + 29);
    return index - b;
}

static void sub_char(datfile *d, const char *name, int i, int set, int add)
{
    char t[33];
    dat_slot *s = dat_find(d, name);
    size_t n;
    if (!s || i < 0 || i >= 32) return;
    memcpy(t, s->text, 32);
    t[32] = 0;
    for (n = strlen(t); n < 32; n++) t[n] = ' ';
    t[i] = (char)(set ? set : t[i] + add);
    memcpy(s->text, t, 32);
    s->time = (int32_t)time(NULL);
}

static int datfile_play(vm *v, vm_obj *o, const char *m, int argc, const value *argv)
{
    datfile *d = o->data;
    char name[64], b[64], full[32];
    (void)v;
    if (!d) return VM_OK;
    snprintf(name, sizeof name, "%s", arg_text(argc, argv, 0, b, sizeof b));
    if (IS(m, "incSubVar") || IS(m, "decSubVar")) { sub_char(d, name, arg_int(argc, argv, 1, 0), 0, *m == 'i' ? 1 : -1); return VM_OK; }
    if (IS(m, "createArray")) {
        int n = arg_int(argc, argv, 1, 0);
        char fill = *arg_text(argc, argv, 2, b, sizeof b), row[32];
        memset(row, fill ? fill : '0', 30);
        row[30] = row[31] = 0;
        for (int i = 0; i <= n / 30; i++) { sub_name(d, name, i * 30, full); dat_put(d, full, row, 1); }
        return VM_OK;
    }
    if (IS(m, "dump")) { dat_store(d); return VM_OK; }
    return VM_UNKNOWN;
}

static int datfile_set(vm *v, vm_obj *o, const char *p, const value *val)
{
    /* set d var name value | set d subVar name index value */
    datfile *d = o->data;
    const value *ex;
    char b[64], n1[64], full[32];
    int n = vm_set_extra(V, &ex), index = n > 1 ? vint(&ex[0]) : 0;
    const char *name = vtext(val, n1, sizeof n1), *text = n > 0 ? vtext(&ex[n - 1], b, sizeof b) : "";
    (void)v;
    if (!d) return VM_OK;
    if (IS(p, "var") || IS(p, "newVar") || IS(p, "hexVar")) { dat_put_text(d, name, text, *p == 'n'); return VM_OK; }
    if (IS(p, "subVar")) { sub_char(d, name, index, *text ? *text : ' ', 0); return VM_OK; }
    if (IS(p, "arrayVar")) { int k = sub_name(d, name, index, full); sub_char(d, full, k, *text ? *text : ' ', 0); return VM_OK; }
    return VM_PROP_STORE;
}

static int datfile_get(vm *v, vm_obj *o, const char *p, int argc, const value *argv, value *out)
{
    datfile *d = o->data;
    char b[64], t[33] = "", full[32];
    const char *name = arg_text(argc, argv, 0, b, sizeof b);
    const dat_slot *s;
    int k = arg_int(argc, argv, 1, 0);
    (void)v;
    if (!d) { val_str(out, "empty"); return VM_OK; }
    if (IS(p, "var") || IS(p, "hexVar") || IS(p, "newVar")) {
        if (dat_get(d, name, t)) val_auto(out, t); else val_str(out, "empty");
        return VM_OK;
    }
    if (IS(p, "subVar") || IS(p, "arrayVar")) {
        if (*p == 'a') { k = sub_name(d, name, k, full); name = full; }
        if (!dat_get(d, name, t) || k < 0 || k > 31) { val_str(out, "empty"); return VM_OK; }
        t[0] = t[k];
        t[1] = 0;
        val_auto(out, t);
        return VM_OK;
    }
    if (IS(p, "varTime") || IS(p, "deltaTime")) {
        s = dat_find(d, name);
        if (!s) { val_str(out, "0"); return VM_OK; }
        if (*p == 'd') { val_int(out, (int32_t)time(NULL) - s->time); return VM_OK; }
        {
            time_t when = s->time;
            const struct tm *g = localtime(&when);
            snprintf(t, sizeof t, "%d/%d", g ? g->tm_mon + 1 : 1, g ? g->tm_mday : 1);
            val_str(out, t);
        }
        return VM_OK;
    }
    return VM_PROP_STORE;
}

static const vm_class c_datfile = { "RDatFile", datfile_create, datfile_destroy, datfile_play, datfile_set, datfile_get, NULL };

/* ---------------------------------------------------------------- WorldPort !: the players, CF6.dat */

#define MAX_PLAYERS 200
static struct { char name[20]; int index; } players[MAX_PLAYERS];
static int nplayers, cur_player;
#define PLAYERS_FILE "CF6.dat"

static void players_load(void)
{
    FILE *f = user_file(PLAYERS_FILE, "rb");
    uint8_t r[24];
    nplayers = cur_player = 0;
    if (!f) return;
    while (nplayers < MAX_PLAYERS && fread(r, 1, 24, f) == 24) {
        memcpy(players[nplayers].name, r, 20);
        players[nplayers].name[19] = 0;
        players[nplayers++].index = get32(r + 20);
    }
    fclose(f);
}

static void players_save(void)
{
    FILE *f = user_file(PLAYERS_FILE, "wb");
    if (!f) { vm_log("natives: cannot write the player list\n"); return; }
    for (int i = 0; i < nplayers; i++) {
        uint8_t r[24] = { 0 };
        memcpy(r, players[i].name, 20);
        put32(r + 20, players[i].index);
        fwrite(r, 1, 24, f);
    }
    fclose(f);
}

static void player_file(int i, char *out, size_t n)
{
    if (i < 0 || i >= nplayers) *out = 0;
    else snprintf(out, n, "%suser%d.dat", plat_user_dir(), players[i].index);
}

static int player_add(const char *name)
{
    if (nplayers == MAX_PLAYERS) return -1;
    memset(players[nplayers].name, 0, 20);
    snprintf(players[nplayers].name, 20, "%s", name);
    players[nplayers].index = nplayers ? players[nplayers - 1].index + 1 : 1;
    return cur_player = nplayers++;
}

static int player_find(const char *name)
{
    for (int i = 0; i < nplayers; i++) if (strcasecmp(players[i].name, name) == 0) return i;
    return -1;
}

static int world_create(vm *v, vm_obj *o, int argc, const value *argv)
{
    (void)v; (void)o; (void)argc; (void)argv;
    if (!nplayers) players_load();
    return 0;
}

static void world_destroy(vm *v, vm_obj *o) { (void)v; (void)o; }

static int world_play(vm *v, vm_obj *o, const char *m, int argc, const value *argv)
{
    char b[64], path[400];
    const char *name = arg_text(argc, argv, 0, b, sizeof b);
    int n = arg_int(argc, argv, 0, 1), i;
    (void)v; (void)o;
    if (IS(m, "load")) { players_load(); return VM_OK; }
    if (IS(m, "save")) { players_save(); return VM_OK; }
    if (IS(m, "head")) { cur_player = 0; return VM_OK; }
    if (IS(m, "tail") || IS(m, "last")) { cur_player = nplayers ? nplayers - 1 : 0; return VM_OK; }
    if (IS(m, "current")) return VM_OK;
    if (IS(m, "forward")) { cur_player += n; if (cur_player >= nplayers) cur_player = nplayers ? nplayers - 1 : 0; return VM_OK; }
    if (IS(m, "backward")) { cur_player -= n; if (cur_player < 0) cur_player = 0; return VM_OK; }
    if (IS(m, "add")) { player_add(name); return VM_OK; }
    if (IS(m, "select")) { if ((i = player_find(name)) >= 0) cur_player = i; return VM_OK; }
    if (IS(m, "remove")) {
        if ((i = player_find(name)) < 0) return VM_OK;
        player_file(i, path, sizeof path);
        user_remove(path);
        nplayers--;
        memmove(&players[i], &players[i + 1], (size_t)(nplayers - i) * sizeof players[0]);
        if (cur_player >= nplayers) cur_player = nplayers ? nplayers - 1 : 0;
        return VM_OK;
    }
    return VM_UNKNOWN;
}

static int world_set(vm *v, vm_obj *o, const char *p, const value *val)
{
    char b[64];
    (void)v; (void)o;
    if (IS(p, "player") && cur_player < nplayers) { snprintf(players[cur_player].name, 20, "%s", vtext(val, b, sizeof b)); return VM_OK; }
    return VM_PROP_STORE;
}

static int world_get(vm *v, vm_obj *o, const char *p, int argc, const value *argv, value *out)
{
    char path[400];
    (void)v; (void)o; (void)argc; (void)argv;
    if (IS(p, "count")) { val_int(out, nplayers); return VM_OK; }
    if (IS(p, "player")) { val_str(out, cur_player < nplayers ? players[cur_player].name : ""); return VM_OK; }
    if (IS(p, "filename") || IS(p, "currentFilename")) { player_file(cur_player, path, sizeof path); val_str(out, path); return VM_OK; }
    return VM_PROP_STORE;
}

static const vm_class c_worldport = { "WorldPort", world_create, world_destroy, world_play, world_set, world_get, NULL };

/* ---------------------------------------------------------------- the map and its activities */

typedef struct { int attempts, correct, state; } act_level;
typedef struct { int id; char name[40]; } act_movie;
typedef struct activity {
    int id;
    char script[32];
    int token, no_show, auto_level, been_here, has_pending;
    int nlevels, level, points, forward, pending;
    act_level lv[16];
    act_movie movie[16];
    int nmovies;
    struct activity *next;
} activity;

typedef struct { int dir, target, movie; } map_link;
typedef struct mapstate {
    int id, type, background, music;
    activity *act;
    int token, visited;
    map_link link[12];
    int nlinks;
    struct mapstate *next;
} mapstate;

typedef struct tokengroup { int type, active, sets, count, rewarded, tile; int *tokens; struct tokengroup *next; } tokengroup;

#define LG_PICKS 64
static activity *activities;
static mapstate *mapstates, *lg_state;
static tokengroup *tokengroups, *lg_tokens;
static struct {
    int first, last, n1, n2, pick1[LG_PICKS], pick2[LG_PICKS];
    int nbuttons, button[65], have_buttons;
    char *file, *player;    /* NULL: no game yet */
    int practice, music, status, super, previous;
    const char *movie;      /* the way into this state */
    int max_walk[8];
} lg = { .music = 1 };

static activity *find_activity(int id) { activity *a = activities; while (a && a->id != id) a = a->next; return a; }
static mapstate *find_state(int id) { mapstate *s = mapstates; while (s && s->id != id) s = s->next; return s; }
static tokengroup *find_group(int type) { tokengroup *g = tokengroups; while (g && g->type != type) g = g->next; return g; }
#define APPEND(list, item) do { void *add_ = (item); __typeof__(&(list)) pp_ = &(list); while (*pp_) pp_ = &(*pp_)->next; *pp_ = add_; } while (0)

#define COMMAND(name) static int name(vm *v, int argc, const value *argv, value *result)
#define NO_RESULT (void)v; (void)argc; (void)argv; (void)result

COMMAND(cmd_token_info)
{
    tokengroup *g = calloc(1, sizeof *g);
    NO_RESULT;
    g->type = arg_int(argc, argv, 0, 0);
    g->active = arg_int(argc, argv, 1, 0);
    g->sets = arg_int(argc, argv, 2, 0);
    g->count = arg_int(argc, argv, 3, 0);
    g->tile = 1;
    if (g->type == 2 && g->sets > 0 && g->count > 0) g->tokens = calloc((size_t)(g->sets * g->count), sizeof *g->tokens);
    APPEND(tokengroups, g);
    return 0;
}

COMMAND(cmd_token_range)
{
    NO_RESULT;
    lg.first = arg_int(argc, argv, 0, 0);
    lg.last = arg_int(argc, argv, 1, 0);
    lg.n1 = arg_int(argc, argv, 2, 0);
    lg.n2 = arg_int(argc, argv, 3, 0);
    if (lg.n1 > LG_PICKS) lg.n1 = LG_PICKS;
    if (lg.n2 > LG_PICKS) lg.n2 = LG_PICKS;
    if (lg.n1 > lg.last - lg.first + 1) lg.n1 = lg.last - lg.first + 1;
    return 0;
}

COMMAND(cmd_labc_set)
{
    tokengroup *g = find_group(arg_int(argc, argv, 0, 0));
    NO_RESULT;
    if (g && g->tokens) for (int i = 0; i < g->sets * g->count; i++) g->tokens[i] = arg_int(argc, argv, i + 1, 0);
    return 0;
}

COMMAND(cmd_lt_button)
{
    NO_RESULT;
    lg.nbuttons = arg_int(argc, argv, 0, 0);
    if (lg.nbuttons > 64) lg.nbuttons = 64;
    lg.have_buttons = 1;
    return 0;
}

/* ActivityInfo id script token levels forwardDirection [movie name]... */
COMMAND(cmd_activity_info)
{
    activity *a = calloc(1, sizeof *a);
    char b[64];
    int t = arg_int(argc, argv, 2, 0);
    NO_RESULT;
    a->id = arg_int(argc, argv, 0, 0);
    snprintf(a->script, sizeof a->script, "%s", arg_text(argc, argv, 1, b, sizeof b));
    a->token = t == 1;
    a->no_show = t == 2;
    a->nlevels = arg_int(argc, argv, 3, 0);
    if (a->nlevels > 16) a->nlevels = 16;
    a->auto_level = 1;
    a->forward = arg_int(argc, argv, 4, 0);
    for (int k = 5; k + 1 < argc && has(argc, argv, k) && a->nmovies < 16; k += 2) {
        a->movie[a->nmovies].id = arg_int(argc, argv, k, 0);
        snprintf(a->movie[a->nmovies++].name, sizeof a->movie[0].name, "%s", arg_text(argc, argv, k + 1, b, sizeof b));
    }
    APPEND(activities, a);
    return 0;
}

/* MapState id activity type background music [direction state movie]... */
COMMAND(cmd_map_state)
{
    mapstate *s = calloc(1, sizeof *s);
    NO_RESULT;
    s->id = arg_int(argc, argv, 0, 0);
    s->act = find_activity(arg_int(argc, argv, 1, 0));
    s->token = s->act && s->act->token;
    s->type = arg_int(argc, argv, 2, 0) & 15;
    s->background = arg_int(argc, argv, 3, 0);
    s->music = arg_int(argc, argv, 4, 0);
    for (int k = 5; k + 2 < argc && s->nlinks < 12; k += 3) {
        map_link *l = &s->link[s->nlinks++];
        l->dir = arg_int(argc, argv, k, 0);
        l->target = arg_int(argc, argv, k + 1, 0);
        l->movie = arg_int(argc, argv, k + 2, 0);
    }
    APPEND(mapstates, s);
    return 0;
}

COMMAND(cmd_max_walk) { NO_RESULT; for (int i = 0; i < 8; i++) lg.max_walk[i] = arg_int(argc, argv, i, 0); return 0; }
COMMAND(cmd_from_laptrap) { NO_RESULT; val_int(result, lg.file != NULL); return 0; }

/* the levels a pre-assessment chose: nine lines "activity level" */
COMMAND(cmd_load_pls)
{
    char b[300];
    const char *name = arg_text(argc, argv, 0, b, sizeof b);
    FILE *f = user_file(name, "r");
    int id, level;
    NO_RESULT;
    if (!f) return 0;
    for (int i = 0; i < 9 && fscanf(f, "%d %d", &id, &level) == 2; i++) {
        activity *a = find_activity(id);
        if (a) a->level = level < 1 ? 0 : level > a->nlevels ? a->nlevels - 1 : level - 1;
    }
    fclose(f);
    user_remove(name);
    return 0;
}

static map_link *link_dir(mapstate *s, int dir) { for (int i = 0; i < s->nlinks; i++) if (s->link[i].dir == dir) return &s->link[i]; return NULL; }
static map_link *link_to(mapstate *s, int id, int not)
{
    for (int i = 0; i < s->nlinks; i++) if ((s->link[i].target == id) != not) return &s->link[i];
    return NULL;
}

/* the way out in a direction; where there is a "forward", it leads back to where one came from [doExit] */
static map_link *link_out(mapstate *s, int dir)
{
    map_link *l;
    if (!s || !s->act) return NULL;
    if (!s->act->forward) return link_dir(s, dir);
    l = link_to(s, lg.previous, dir != s->act->forward);
    return l ? l : link_dir(s, dir);
}

static void ledger_picks(void)
{
    memset(lg.pick1, 0, sizeof lg.pick1);
    memset(lg.pick2, 0, sizeof lg.pick2);
    for (int i = 0; i < lg.n1; i++) {
        int x, k;
        do { x = rand_between(lg.first, lg.last); for (k = 0; k < i && lg.pick1[k] != x; k++) ; } while (k < i);
        lg.pick1[i] = x;
    }
}

static void states_reset(void) { for (mapstate *s = mapstates; s; s = s->next) { s->token = s->act && s->act->token; s->visited = 0; } }
static void groups_reset(void) { for (tokengroup *g = tokengroups; g; g = g->next) { g->rewarded = 0; g->tile = 1; } }

static void ledger_new(const char *file, const char *player, int practice)
{
    free(lg.file);
    free(lg.player);
    lg.file = strdup(file);
    lg.player = strdup(player);
    lg.practice = practice != 0;
    lg.music = 1;
    lg.status = lg.previous = lg.super = 0;
    lg.movie = NULL;
    lg_state = mapstates;
    lg_tokens = lg_state ? find_group(lg_state->type) : NULL;
    for (int i = 0; i <= lg.nbuttons; i++) lg.button[i] = 1;
    states_reset();
    for (activity *a = activities; a; a = a->next) {
        a->level = a->points = a->been_here = a->has_pending = a->pending = 0;
        a->auto_level = !practice;
        memset(a->lv, 0, sizeof a->lv);
    }
    groups_reset();
    ledger_picks();
}

/* a level chosen for the activity one is in takes effect now */
static void pending_level(activity *a)
{
    if (!a || !a->has_pending) return;
    a->level = a->pending;
    a->has_pending = 0;
    a->points = 0;
}

static void ledger_exit(int dir)
{
    map_link *l;
    mapstate *to;
    if (lg.practice) { lg_state = NULL; lg.movie = NULL; return; }
    if (!lg_state) return;
    pending_level(lg_state->act);
    l = link_out(lg_state, dir);
    if (!l || !(to = find_state(l->target))) return;
    lg.movie = NULL;
    if (to->act) for (int i = 0; i < to->act->nmovies; i++) if (to->act->movie[i].id == l->movie) { lg.movie = to->act->movie[i].name; break; }
    lg.previous = lg_state->id;
    lg_state = to;
    lg_tokens = find_group(to->type);
    vm_log("ledger: %d -> %d (%s)\n", lg.previous, to->id, to->act ? to->act->script : "?");
}

static void trans_movie(value *out)
{
    char b[80];
    map_link *l;
    mapstate *from;
    if (!lg.movie || !lg_state) { val_int(out, 0); return; }
    l = link_to(lg_state, lg.previous, 0);
    from = l ? find_state(l->target) : NULL;
    if (!from) {
        if ((lg.previous == 1 && lg_state->id == 21) || (lg.previous == 37 && lg_state->id == 311)) { val_int(out, 0); return; }
        snprintf(b, sizeof b, "%s%s.smk", lg.movie, lg_state->type == 1 ? "a" : "b");
    } else if (from->act == lg_state->act) snprintf(b, sizeof b, "%s", lg_state->id == 35 || from->id == 35 ? "BrdgWalkBG1.smk" : "BrdgWalkBG2.smk");
    else snprintf(b, sizeof b, "%s%s.smk", lg.movie, from->type == 1 ? "a" : "b");
    val_str(out, b);
}

static int pick_row(const mapstate *s) { return s && s->background >= 1 && s->background <= lg.n1 ? lg.pick1[s->background - 1] : 0; }

/* the tokens of the state's own set, and where their slots begin */
static const int *set_tokens(const tokengroup *g, const mapstate *s, int **slot)
{
    int row = pick_row(s), at = s ? (s->background - 1) * g->count : -1;
    if (!g->tokens || row < 1 || row > g->sets || at < 0 || at + g->count > LG_PICKS) return NULL;
    *slot = &lg.pick2[at];
    return g->tokens + (row - 1) * g->count;
}

static void reward_token(void)
{
    const int *t;
    int *slot;
    tokengroup *g = lg_tokens;
    if (!lg_state || lg.practice || !lg_state->token || !g) return;
    if (g->type != 2) { if (g->rewarded < g->count) g->rewarded++; lg_state->token = 0; return; }
    g->rewarded++;
    if (!(t = set_tokens(g, lg_state, &slot))) return;
    for (int i = 0; i < g->count; i++) if (!slot[i]) {
        slot[i] = t[i];
        if (i == g->count - 1) lg_state->token = 0;
        return;
    }
}

static void reward_all(int type)
{
    tokengroup *g = find_group(type);
    const int *t;
    int *slot;
    for (mapstate *s = mapstates; g && s; s = s->next) {
        if (s->type != g->type || !s->act || !s->act->token) continue;
        if (s->type == 2) {
            if (!(t = set_tokens(g, s, &slot))) continue;
            for (int i = 0; i < g->count; i++) if (!slot[i]) { slot[i] = t[i]; g->rewarded++; if (i == g->count - 1) s->token = 0; }
        } else {
            if (s->token && g->rewarded < g->count) g->rewarded++;
            s->token = 0;
        }
    }
}

static void new_token_set(void)
{
    tokengroup *g = lg_tokens;
    int *slot;
    if (!g) return;
    if (g->type == 2) {
        if (lg_state && set_tokens(g, lg_state, &slot)) for (int i = 0; i < g->count; i++) { if (slot[i]) g->rewarded--; slot[i] = 0; }
        return;
    }
    g->rewarded = 0;
    g->tile++;
    for (mapstate *s = mapstates; s; s = s->next) if (s->act && s->act->token && s->type == g->type) s->token = 1;
}

/* ---- the player's file: blocks of 32 bytes in an RDatFile, laid out as the original's */

static void put16(uint8_t *p, int x) { p[0] = (uint8_t)x; p[1] = (uint8_t)(x >> 8); }
static int get16(const uint8_t *p) { return (int16_t)(p[0] | p[1] << 8); }

static void ledger_save(void)
{
    datfile *d;
    char name[32];
    uint8_t b[32];
    int k = 0, block = 0;
    tokengroup *g = find_group(1);
    if (!lg.file || lg.practice || !lg_state) return;
    d = dat_open(300, lg.file);
    for (activity *a = activities; a; a = a->next) {
        if (!a->nlevels) continue;
        memset(b, 0, 32);
        put32(b, a->level); put32(b + 4, a->points); put32(b + 8, a->auto_level); put32(b + 12, a->been_here);
        snprintf(name, sizeof name, "gActivity.%d.1", a->id);
        dat_put(d, name, b, 0);
        memset(b, 0, 32);
        for (int i = 0; i < a->nlevels && i < 4; i++) { put32(b + i * 8, a->lv[i].attempts); put32(b + i * 8 + 4, a->lv[i].correct); }
        snprintf(name, sizeof name, "gActivity.%d.2", a->id);
        dat_put(d, name, b, 0);
        memset(b, 0, 32);
        for (int i = 0; i < a->nlevels && i < 8; i++) put32(b + i * 4, a->lv[i].state);
        snprintf(name, sizeof name, "gActivity.%d.3", a->id);
        dat_put(d, name, b, 0);
    }
    memset(b, 0, 32);
    for (mapstate *s = mapstates; s; s = s->next) {
        put32(b + k * 8, s->id);
        put16(b + k * 8 + 4, s->token);
        put16(b + k * 8 + 6, s->visited);
        if (++k < 4 && s->next) continue;
        snprintf(name, sizeof name, "gState.%d", ++block);
        dat_put(d, name, b, 0);
        memset(b, 0, 32);
        k = 0;
    }
    put32(b, lg_state->id);
    put32(b + 4, lg_tokens ? lg_tokens->type : 0);
    put32(b + 8, g ? g->rewarded : 0);
    put32(b + 12, g ? g->tile : 1);
    put32(b + 16, lg.previous);
    put16(b + 20, lg.music);
    put16(b + 22, lg.status);
    dat_put(d, "gGlobal", b, 0);
    memset(b, 0, 32);
    for (int i = 0; i < lg.n1 + lg.n2 && i < 16; i++) put16(b + i * 2, i < lg.n1 ? lg.pick1[i] : lg.pick2[i - lg.n1]);
    dat_put(d, "gLabCToken", b, 0);
    memset(b, 0, 32);
    for (int i = 0; i < lg.nbuttons && i < 32; i++) b[i] = (uint8_t)lg.button[i];
    dat_put(d, "gLTButnStatus", b, 0);
    dat_close(d);
}

static void ledger_load(void)
{
    datfile *d;
    char name[32];
    uint8_t b[32];
    tokengroup *g;
    if (!lg.file) return;
    d = dat_open(300, lg.file);
    for (activity *a = activities; a; a = a->next) {
        if (!a->nlevels) continue;
        snprintf(name, sizeof name, "gActivity.%d.1", a->id);
        if (dat_get(d, name, b)) {
            a->level = get32(b);
            if (a->level < 0 || a->level >= a->nlevels) a->level = 0;
            a->points = get32(b + 4);
            if (!lg.practice) a->auto_level = b[8] & 1;
            a->been_here = b[12] & 1;
        }
        snprintf(name, sizeof name, "gActivity.%d.2", a->id);
        if (dat_get(d, name, b)) for (int i = 0; i < a->nlevels && i < 4; i++) { a->lv[i].attempts = get32(b + i * 8); a->lv[i].correct = get32(b + i * 8 + 4); }
        snprintf(name, sizeof name, "gActivity.%d.3", a->id);
        if (dat_get(d, name, b)) for (int i = 0; i < a->nlevels && i < 8; i++) a->lv[i].state = get32(b + i * 4);
    }
    for (int block = 1, k = 4; k == 4; block++) {
        snprintf(name, sizeof name, "gState.%d", block);
        if (!dat_get(d, name, b)) break;
        for (k = 0; k < 4 && get32(b + k * 8); k++) {
            mapstate *s = find_state(get32(b + k * 8));
            if (!s) break;
            s->token = b[k * 8 + 4] & 1;
            s->visited = b[k * 8 + 6] & 1;
        }
    }
    if (dat_get(d, "gGlobal", b)) {
        mapstate *s = find_state(get32(b));
        if (s) lg_state = s;
        lg_tokens = find_group(get32(b + 4));
        if ((g = find_group(1)) != NULL) { g->rewarded = get32(b + 8); g->tile = get32(b + 12); }
        lg.previous = get32(b + 16);
        lg.music = get16(b + 20);
        lg.status = get16(b + 22);
    }
    if ((g = find_group(2)) != NULL) { g->rewarded = 0; g->tile = 1; }
    if (dat_get(d, "gLabCToken", b)) {
        for (int i = 0; i < lg.n1 && i < 16; i++) lg.pick1[i] = get16(b + i * 2);
        for (int i = 0; i < lg.n2 && lg.n1 + i < 16; i++) if ((lg.pick2[i] = get16(b + (lg.n1 + i) * 2)) != 0 && g) g->rewarded++;
    }
    if (dat_get(d, "gLTButnStatus", b)) for (int i = 0; i < lg.nbuttons && i < 32; i++) lg.button[i] = b[i];
    dat_close(d);
}

/* ---- RLedger file player practice | RLedger 1: the game there is */

static int ledger_create(vm *v, vm_obj *o, int argc, const value *argv)
{
    char b[300], c[64];
    (void)v; (void)o;
    if (has(argc, argv, 1)) ledger_new(arg_text(argc, argv, 0, b, sizeof b), arg_text(argc, argv, 1, c, sizeof c), arg_int(argc, argv, 2, 0));
    return 0;
}

static int ledger_play(vm *v, vm_obj *o, const char *m, int argc, const value *argv)
{
    activity *a = lg_state ? lg_state->act : NULL;
    (void)v; (void)o;
    if (IS(m, "loadData")) { ledger_load(); return VM_OK; }
    if (IS(m, "saveData")) { ledger_save(); return VM_OK; }
    if (IS(m, "exit")) { ledger_exit(arg_int(argc, argv, 0, 0)); return VM_OK; }
    if (IS(m, "practiceState")) {
        pending_level(a);
        lg_state = find_state(arg_int(argc, argv, 0, 0));
        lg.movie = NULL;
        lg_tokens = lg_state ? find_group(lg_state->type) : NULL;
        return VM_OK;
    }
    if (IS(m, "addAttempt")) {
        if (a && a->nlevels) { a->lv[a->level].attempts += arg_int(argc, argv, 0, 0); a->lv[a->level].correct += arg_int(argc, argv, 1, 0); }
        return VM_OK;
    }
    if (IS(m, "rewardToken")) { reward_token(); return VM_OK; }
    if (IS(m, "newTokenSet")) { new_token_set(); return VM_OK; }
    if (IS(m, "rewardAllTokens")) { if (has(argc, argv, 0)) reward_all(arg_int(argc, argv, 0, 0)); return VM_OK; }
    if (IS(m, "gameFinished")) { if (!lg.status) lg.status = 1; return VM_OK; }
    if (IS(m, "playAgain")) {
        lg.status = lg.previous = 0;
        states_reset();
        groups_reset();
        lg_state = mapstates;
        lg.movie = NULL;
        lg_tokens = find_group(1);
        ledger_picks();
        if (lg.file) user_remove(lg.file);
        return VM_OK;
    }
    return VM_UNKNOWN;
}

static void ledger_set_level(int level, int id, int given)
{
    activity *cur = lg_state ? lg_state->act : NULL, *a = given ? find_activity(id) : cur;
    if (!a || !a->nlevels || (!given && !cur->auto_level)) return;
    level--;
    if (level < 0) level = 0;
    if (level >= a->nlevels) level = a->nlevels - 1;
    if (level != a->level) a->points = 0;
    if (given && a == cur) { a->has_pending = 1; a->pending = level; return; }
    if (!given && level != a->level) a->lv[a->level].state = a->level < level ? 1 : 2;
    a->level = level;
}

static int ledger_set(vm *v, vm_obj *o, const char *p, const value *val)
{
    const value *ex;
    /* set ledger level [activity] value */
    int n = vm_set_extra(V, &ex), id = n > 0 ? vint(val) : 0, k = n > 0 ? vint(&ex[n - 1]) : vint(val);
    activity *a = lg_state ? lg_state->act : NULL;
    (void)v; (void)o;
    if (IS(p, "music")) { lg.music = k != 0; return VM_OK; }
    if (IS(p, "autoLevel")) { if ((a = find_activity(id)) != NULL) a->auto_level = k != 0; return VM_OK; }
    if (IS(p, "level")) { ledger_set_level(k, id, n > 0); return VM_OK; }
    if (IS(p, "point")) { if (a && a->auto_level && !lg.practice) a->points = k; return VM_OK; }
    if (IS(p, "tokenType")) { if ((lg_tokens = find_group(k)) != NULL) { lg_tokens->rewarded = 0; lg_tokens->tile = 1; } return VM_OK; }
    if (IS(p, "dataSet")) {
        if (!lg.practice || !lg_tokens || !lg_tokens->tokens || !pick_row(lg_state)) return VM_OK;
        lg.pick1[lg_state->background - 1] = k < lg.first ? lg.first : k > lg.last ? lg.last : k;
        return VM_OK;
    }
    return VM_PROP_STORE;
}

static int bacteria_id(int argc, const value *argv)
{
    int two = has(argc, argv, 1), i = arg_int(argc, argv, two ? 1 : 0, 0) - 1, bk = (two ? arg_int(argc, argv, 0, 0) : lg_state->background) - 1, at;
    at = bk * lg_tokens->count + i;
    if (bk < 0 || i < 0 || i >= lg_tokens->count) return 0;
    if (!lg.practice) return at < LG_PICKS ? lg.pick2[at] : 0;
    if (bk >= lg.n1 || lg.pick1[bk] < 1 || lg.pick1[bk] > lg_tokens->sets) return 0;
    return lg_tokens->tokens[(lg.pick1[bk] - 1) * lg_tokens->count + i];
}

static int ledger_get(vm *v, vm_obj *o, const char *p, int argc, const value *argv, value *out)
{
    mapstate *s = lg_state;
    activity *cur = s ? s->act : NULL, *a;
    tokengroup *g = lg_tokens;
    int given = has(argc, argv, 0), k = arg_int(argc, argv, 0, 0), r = 0;
    char b[64];
    (void)v; (void)o;
    a = given ? find_activity(k) : cur;
    if (IS(p, "filename")) { if (lg.file) val_str(out, lg.file); else val_int(out, 0); return VM_OK; }
    if (IS(p, "playerName")) { val_str(out, lg.player ? lg.player : ""); return VM_OK; }
    if (IS(p, "transMovie")) { trans_movie(out); return VM_OK; }
    if (IS(p, "script")) {
        if (!cur) { val_int(out, 0); return VM_OK; }
        snprintf(b, sizeof b, "%s.mps", cur->script);
        val_str(out, b);
        return VM_OK;
    }
    if (IS(p, "practice")) r = lg.practice;
    else if (IS(p, "music")) r = lg.music;
    else if (IS(p, "autoLevel")) r = a ? a->auto_level : 0;
    else if (IS(p, "level")) { if (!given) pending_level(cur); r = !a ? 0 : (a->has_pending ? a->pending : a->level) + 1; }
    else if (IS(p, "levelButn")) {
        int lv = arg_int(argc, argv, 1, 1) - 1;
        r = lv * 4 + 1;
        if (a && lv == (a->has_pending ? a->pending : a->level)) r += 2;
        else if (a && lv >= 0 && lv < a->nlevels) r += a->lv[lv].state == 1 ? 0x10 : a->lv[lv].state == 2 ? 0x20 : 0;
    }
    else if (IS(p, "point")) r = cur ? cur->points : 0;
    else if (IS(p, "correct")) r = a && a->nlevels ? a->lv[given && a->has_pending ? a->pending : a->level].correct : 0;
    else if (IS(p, "beenHere")) { if (cur) { r = cur->been_here; cur->been_here = 1; } }
    else if (IS(p, "locationVisited")) {
        if (given) { s = find_state(k); r = s ? s->visited : 0; }
        else if (s) { r = s->visited; s->visited = 1; }
    }
    else if (IS(p, "directionIcon")) {
        map_link *l = link_out(s, k);
        mapstate *t = l ? find_state(l->target) : NULL;
        r = t && t->visited && t->act ? t->act->id : 0;
    }
    else if (IS(p, "background")) r = s ? s->background : 0;
    else if (IS(p, "bgMusic")) r = s ? s->music : 0;
    else if (IS(p, "exitStatus")) r = s && link_dir(s, k) != NULL;
    else if (IS(p, "inDirection")) { map_link *l = s ? link_to(s, lg.previous, 0) : NULL; r = l ? l->dir : 0; }
    else if (IS(p, "location")) r = s ? s->id : 0;
    else if (IS(p, "curActivity")) r = cur ? cur->id : 0;
    else if (IS(p, "gameStatus")) { r = lg.status; if (lg.status == 1) lg.status = 2; }
    else if (IS(p, "tokenStatus")) r = s && s->token && !lg.practice;
    else if (IS(p, "totalRewardTokens")) r = g ? g->rewarded : 0;
    else if (IS(p, "allTokenRewarded")) r = g && g->rewarded == g->count;
    else if (IS(p, "tokenTileIndex")) r = g ? g->tile : 0;
    else if (IS(p, "showToken")) r = cur && g && !cur->no_show;
    else if (IS(p, "LTButnStatus")) { if (lg.have_buttons && k >= 0 && k <= lg.nbuttons) { r = lg.button[k]; lg.button[k] = 0; } }
    else if (IS(p, "tokenType")) r = g ? g->type : 0;
    else if (IS(p, "dataSet")) r = g && g->tokens ? pick_row(s) : 0;
    else if (IS(p, "bacterialID")) r = s && g && g->tokens ? bacteria_id(argc, argv) : 0;
    else if (IS(p, "nextBacterialID")) {
        int *slot;
        const int *t = s && g ? set_tokens(g, s, &slot) : NULL;
        for (int i = 0; t && i < g->count; i++) if (!slot[i]) { r = t[i]; break; }
    }
    else if (IS(p, "superUser")) r = lg.super;
    else if (IS(p, "isSuperUser")) { if (strcasecmp(arg_text(argc, argv, 0, b, sizeof b), "Gopherboy") == 0) r = lg.super = 1; }
    else return VM_PROP_STORE;
    val_int(out, r);
    return VM_OK;
}

static const vm_class c_ledger = { "RLedger", ledger_create, NULL, ledger_play, ledger_set, ledger_get, NULL };
