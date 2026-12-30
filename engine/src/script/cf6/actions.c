/* RQueue, RCompositeAction, RRandomAction and the actions they hold. */

enum { A_QUEUE, A_COMPOSITE, A_RANDOM, A_WRAP, A_DELAY, A_SOUND, A_PLAYANIM, A_PROPERTY, A_VERB, A_SPEECH, A_CHARANIM, A_ANIM, A_MOVIE, A_NOTHING };

struct action {
    int kind, active, interruptible, paused, pending;
    int frozen;             /* as the trinkets' */
    action *parent;         /* told when this one finishes */
    vm_obj *obj;            /* a container's object: gets "finished" */
    action *next_all;
    /* the single ones */
    vm_obj *target;
    int n1, n2, n3, n4, n5;
    int x, y;
    uint32_t due, left;
    char word[32];
    value val, *args;
    int nargs;
    ranim *anim;
    int voice;
    rmovie *movie;
    /* containers */
    action **kids;
    int nkids, cap, cur, loops, repeat, done;
    uint32_t used[4];       /* RRandomAction: those already picked */
};

static action *all_actions;
static int depth;
static int scene_ending;    /* the script's objects are going: stopping an action does nothing to them */

static void action_start(action *a);
static void action_stop(action *a);
static void action_pause(action *a, int pause);

static action *action_new(int kind, int interruptible)
{
    action *a = calloc(1, sizeof *a);
    a->kind = kind;
    a->interruptible = interruptible;
    a->cur = -1;
    a->val.t = VAL_NONE;
    a->next_all = all_actions;
    all_actions = a;
    return a;
}

static ranim *action_anim(const action *a)
{
    vm_obj *o = a->target;
    return o && !o->dead && (o->cls == &c_ranimation || o->cls == &c_omanimation || o->cls == &c_pbutton) ? o->data : NULL;
}

static void anim_done(ranim *r, void *arg);

static void action_unhook(action *a)
{
    ranim *r = action_anim(a);
    if (a->kind == A_PLAYANIM && r && r->fin == anim_done && r->fin_arg == a) { r->fin = NULL; r->fin_arg = NULL; r->fin_off = 1; }
}

static void action_free(action *a)
{
    action **pp = &all_actions;
    if (!a) return;
    if (a->active && !scene_ending) action_stop(a);
    if (!scene_ending) {
        action_unhook(a);
        if (a->kind == A_PLAYANIM && action_anim(a)) {
            ranim *r = action_anim(a);
            anim_select(&r->a, 0, 0);
            move_to(&r->a.t, r->org_x, r->org_y);
            anim_set_frame(&r->a, 1);
        }
        for (character *c = characters; c; c = c->next) if (c->link == a) c->link = NULL;
    }
    while (*pp && *pp != a) pp = &(*pp)->next_all;
    if (*pp) *pp = a->next_all;
    if (a->kind == A_ANIM && a->anim) ranim_free(a->anim);
    if (a->movie) rmovie_free(a->movie);
    if (a->kind != A_WRAP && !scene_ending) for (int i = 0; i < a->nkids; i++) action_free(a->kids[i]);
    free(a->kids);
    for (int i = 0; i < a->nargs; i++) val_free(&a->args[i]);
    free(a->args);
    val_free(&a->val);
    free(a);
}

static int action_alive(const action *a)
{
    for (const action *p = all_actions; p; p = p->next_all) if (p == a) return 1;
    return 0;
}

/* a verb may free the action itself ("clear" on its own queue): 0 if it did */
static int action_apply(action *a)
{
    vm_obj *o = a->target;
    if (!o || o->dead) return 1;
    if (a->kind == A_PROPERTY) vm_obj_set_words(V, o, a->word, &a->val, a->nargs, a->args);
    else {
        value args[8];
        char method[32];
        int n = a->nargs;
        for (int i = 0; i < n; i++) { memset(&args[i], 0, sizeof args[i]); args[i].t = VAL_NONE; val_copy(&args[i], &a->args[i]); }
        snprintf(method, sizeof method, "%s", a->word);
        vm_obj_play(V, o, method, n, args);
        for (int i = 0; i < n; i++) val_free(&args[i]);
    }
    return action_alive(a);
}

static void child_done(action *parent, action *child);

static void action_finished(action *a)
{
    vm_obj *o = a->obj;
    a->active = 0;
    if (a->parent) child_done(a->parent, a);
    if (o) fire(o, "finished");
}

static int action_interruptible(const action *a)
{
    switch (a->kind) {
    case A_QUEUE: case A_WRAP: case A_RANDOM: case A_COMPOSITE:
        for (int i = 0; i < a->nkids; i++) if (!action_interruptible(a->kids[i])) return 0;
        return 1;
    }
    return a->interruptible;
}

static void start_kid(action *a, action *kid)
{
    kid->parent = a;
    if (depth > 40) { kid->pending = 1; return; }  /* a long chain of instant actions: go on next frame */
    depth++;
    action_start(kid);
    depth--;
}

static void child_done(action *a, action *child)
{
    if (!a->active) return;
    switch (a->kind) {
    case A_QUEUE:
        if (a->cur < 0 || a->kids[a->cur] != child) return;
        if (++a->cur >= a->nkids) {
            if (a->repeat != -1 && ++a->loops >= a->repeat) { a->cur = -1; action_finished(a); return; }
            a->cur = 0;
        }
        start_kid(a, a->kids[a->cur]);
        break;
    case A_COMPOSITE:
        if (++a->done == a->nkids) action_finished(a);
        break;
    case A_WRAP:
        action_finished(a);
        break;
    case A_RANDOM:
        if (a->cur < 0 || a->kids[a->cur] != child) return;
        a->cur = -1;
        action_finished(a);
        break;
    }
}

static void random_start(action *a)
{
    int n = a->nkids > 128 ? 128 : a->nkids, left = 0, pick;
    if (n == 0) { a->cur = -1; action_finished(a); return; }
    for (int i = 0; i < n; i++) if (!a->n1 || !(a->used[i >> 5] & (1u << (i & 31)))) left++;
    if (left == 0) { memset(a->used, 0, sizeof a->used); left = n; }
    pick = rand_between(0, left - 1);
    for (int i = 0; i < n; i++) {
        if (a->n1 && (a->used[i >> 5] & (1u << (i & 31)))) continue;
        if (pick-- == 0) { a->cur = i; break; }
    }
    if (a->n1) a->used[a->cur >> 5] |= 1u << (a->cur & 31);
    start_kid(a, a->kids[a->cur]);
}

static void container_add(action *a, action *kid)
{
    if (!kid) return;
    if (a->nkids == a->cap) {
        a->cap = a->cap ? a->cap * 2 : 8;
        a->kids = realloc(a->kids, (size_t)a->cap * sizeof *a->kids);
    }
    a->kids[a->nkids++] = kid;
    kid->parent = a;
}

static void anim_done(ranim *r, void *arg)
{
    action *a = arg;
    r->fin = NULL;
    r->fin_arg = NULL;
    if (a->kind == A_PLAYANIM) { r->fin_off = 1; action_finished(a); }
    else a->n5 = 1;  /* AnimAction: its animation goes once this pass is over */
}

static void action_start(action *a)
{
    a->pending = a->frozen = 0;
    if (a->active) action_stop(a);
    a->active = 1;
    a->paused = 0;
    switch (a->kind) {
    case A_QUEUE:
        a->loops = 0;
        if (a->nkids == 0) { a->cur = -1; return; }
        a->cur = 0;
        start_kid(a, a->kids[0]);
        return;
    case A_COMPOSITE:
        a->done = 0;
        if (a->nkids == 0) { action_finished(a); return; }
        for (int i = 0; i < a->nkids && a->active; i++) start_kid(a, a->kids[i]);
        return;
    case A_RANDOM:
        random_start(a);
        return;
    case A_WRAP:
        if (!a->nkids) { action_finished(a); return; }
        a->kids[0]->parent = a;
        action_start(a->kids[0]);
        return;
    case A_DELAY:
        a->due = NOW + (uint32_t)(a->n2 > a->n1 ? rand_between(a->n1, a->n2 - 1) : a->n1);
        return;
    case A_SOUND:
        a->voice = soundbank_play_ex(a->n1, 100, 0);
        if (a->voice < 0) action_finished(a);
        return;
    case A_PLAYANIM: {
        ranim *r = action_anim(a);
        if (!r) { action_finished(a); return; }
        anim_select(&r->a, a->n2 - 1 < r->a.nseq && a->n2 > 0 ? a->n2 - 1 : 0, 1);
        move_to(&r->a.t, r->org_x, r->org_y);
        anim_set_frame(&r->a, 1);
        r->fin = anim_done;
        r->fin_arg = a;
        anim_resume(&r->a);
        return;
    }
    case A_PROPERTY: case A_VERB:
        if (action_apply(a)) action_finished(a);
        return;
    case A_SPEECH: {
        character *c = object_character(a->target);
        if (!c) { action_finished(a); return; }
        ch_speak(c, &a->n1, 1, a);
        return;
    }
    case A_CHARANIM: {
        character *c = object_character(a->target);
        if (!c) { action_finished(a); return; }
        ch_play_anim(c, a->n1, a->n2 ? a->n2 : 1, a->n3, a->n4, a->n5, a);
        return;
    }
    case A_ANIM:
        a->anim = ranim_new(a->n1, a->n4 ? a->x : ANIM_DEFAULT_POS, a->n4 ? a->y : ANIM_DEFAULT_POS, "AnimAction");
        if (!a->anim) { action_finished(a); return; }
        a->n5 = 0;
        set_z(&a->anim->a.t, a->n2);
        a->anim->a.t.movable = 0;
        anim_restart(&a->anim->a);
        if (a->n3) a->anim->a.repeat = a->n3;
        a->anim->fin = anim_done;
        a->anim->fin_arg = a;
        anim_resume(&a->anim->a);
        return;
    case A_MOVIE:
        a->movie = rmovie_new(a->word, 0, 0, a->n1, NULL, a);
        rmovie_start(a->movie);
        return;
    default:
        action_finished(a);
        return;
    }
}

/* the movie of a MovieAction has ended */
static void movie_action_over(action *a)
{
    rmovie *r = a->movie;
    a->movie = NULL;
    rmovie_free(r);
    action_finished(a);
}

static uint32_t pass_at;  /* the pass before this one */

static void action_update(action *a)
{
    if (a->pending && a->parent && a->parent->active) { depth = 0; action_start(a); return; }
    if (a->frozen) { a->due += real_now - pass_at; return; }
    if (!a->active || a->paused) return;
    switch (a->kind) {
    case A_DELAY:
        if ((int32_t)(NOW - a->due) >= 0) action_finished(a);
        break;
    case A_SOUND:
        if (!mixer_busy(a->n1)) action_finished(a);
        break;
    case A_ANIM:
        if (a->n5 && a->anim) { ranim *r = a->anim; a->anim = NULL; ranim_free(r); action_finished(a); }
        break;
    }
}

static void stop_kid(action *k)
{
    /* the property and verb ones act also when they have not started, so that a queue skipped by a click leaves
     * things as if it had run; a queue or random inside only if it runs */
    if (k->kind == A_WRAP && !k->active && k->nkids && k->kids[0]->kind != A_COMPOSITE) return;
    action_stop(k);
}

/* [stop, "halt"]: without "finished" */
static void action_stop(action *a)
{
    character *c;
    if (a->kind == A_RANDOM) {
        a->active = 0;
        if (a->cur >= 0 && a->cur < a->nkids && action_interruptible(a->kids[a->cur])) {
            int k = a->cur;
            a->cur = -1;
            action_stop(a->kids[k]);
        }
        return;
    }
    if (a->kind == A_QUEUE) {
        int advanced = 0;
        a->active = 0;
        while (a->cur >= 0 && a->cur < a->nkids) {
            action *k = a->kids[a->cur];
            if (!action_interruptible(k)) break;
            a->cur++;  /* first: a verb may stop or clear this queue */
            advanced = 1;
            stop_kid(k);
            if (a->cur < 0) return;
        }
        if (a->cur < 0 || a->cur >= a->nkids) a->cur = -1;
        else { a->active = 1; if (advanced) start_kid(a, a->kids[a->cur]); }
        return;
    }
    a->active = a->pending = 0;
    switch (a->kind) {
    case A_COMPOSITE:
        for (int i = 0; i < a->nkids; i++) if (action_interruptible(a->kids[i])) { stop_kid(a->kids[i]); a->done++; }
        break;
    case A_WRAP:
        if (a->nkids) action_stop(a->kids[0]);
        break;
    case A_PROPERTY: case A_VERB:
        action_apply(a);
        break;
    case A_SOUND:
        if (a->voice > 0 || mixer_busy(a->n1)) mixer_stop_voice(a->voice, a->n1);
        break;
    case A_PLAYANIM: {
        ranim *r = action_anim(a);
        action_unhook(a);
        if (r) anim_pause(&r->a);
        break;
    }
    case A_SPEECH: case A_CHARANIM:
        if ((c = object_character(a->target)) != NULL) { c->link = NULL; ch_stop(c); }
        break;
    case A_ANIM: { ranim *r = a->anim; a->anim = NULL; ranim_free(r); break; }
    case A_MOVIE: { rmovie *r = a->movie; a->movie = NULL; rmovie_free(r); break; }
    }
}

static void action_pause(action *a, int pause)
{
    character *c;
    ranim *r;
    if (!a->active) return;
    switch (a->kind) {
    case A_QUEUE: case A_RANDOM:
        if (a->cur >= 0 && a->cur < a->nkids) action_pause(a->kids[a->cur], pause);
        return;
    case A_COMPOSITE: case A_WRAP:
        for (int i = 0; i < a->nkids; i++) action_pause(a->kids[i], pause);
        return;
    case A_DELAY:
        if (pause && !a->paused) a->left = a->due - NOW;
        if (!pause && a->paused) a->due = NOW + a->left;
        break;
    case A_PLAYANIM: case A_ANIM:
        if ((r = a->kind == A_ANIM ? a->anim : action_anim(a)) != NULL) { if (pause) anim_pause(&r->a); else anim_resume(&r->a); }
        break;
    case A_MOVIE: if (a->movie) rmovie_pause(a->movie, pause); break;
    case A_SPEECH: case A_CHARANIM: if ((c = object_character(a->target)) != NULL) ch_pause(c, pause); break;
    case A_SOUND: mixer_pause_voice(a->voice, a->n1, pause); break;
    }
    a->paused = pause;
}

static void actions_update(void)
{
    depth = 0;
    /* one may free any other: start again after each that did something is not needed, as those made during the pass
     * go to the front, but the next one must still be there */
    for (action *a = all_actions; a; ) {
        action *next = a->next_all;
        action_update(a);
        if (next && !action_alive(next)) break;
        a = next;
    }
    pass_at = real_now;
}

static const vm_class c_queue, c_composite, c_random;
static action *object_action(vm_obj *o) { return o && !o->dead && (o->cls == &c_queue || o->cls == &c_composite || o->cls == &c_random) ? o->data : NULL; }

static void action_args(action *a, int argc, const value *argv, int from)
{
    if (argc <= from) return;
    a->args = calloc(8, sizeof *a->args);
    for (int i = from; i < argc && a->nargs < 8; i++) { a->args[a->nargs].t = VAL_NONE; val_copy(&a->args[a->nargs++], &argv[i]); }
}

/* add ActionType words... | add "a queue or another container" */
static action *make_action(int argc, const value *argv, int dflt)
{
    char t[64], b[64];
    const char *type = arg_text(argc, argv, 0, t, sizeof t);
    vm_obj *o = arg_object(argc, argv, 0);
    action *a;
#define ARG(k, d) arg_int(argc, argv, (k), (d))
    if (object_action(o)) {
        a = action_new(A_WRAP, dflt);
        container_add(a, object_action(o));
        a->kids[0]->parent = NULL;
        return a;
    }
    if (IS(type, "DelayAction")) { a = action_new(A_DELAY, ARG(2, dflt)); a->n1 = ARG(1, 0); return a; }
    if (IS(type, "RandomDelayAction")) { a = action_new(A_DELAY, ARG(3, dflt)); a->n1 = ARG(1, 0); a->n2 = ARG(2, a->n1); return a; }
    if (IS(type, "SoundAction")) { a = action_new(A_SOUND, ARG(3, dflt)); a->n1 = ARG(1, 0); return a; }
    if (IS(type, "MovieAction")) {
        /* name [buffer [its palette 1 [the world stops [interruptible]]]] */
        a = action_new(A_MOVIE, ARG(5, dflt));
        snprintf(a->word, sizeof a->word, "%s", arg_text(argc, argv, 1, b, sizeof b));
        a->n1 = ARG(3, 1) != 0;
        return a;
    }
    if (IS(type, "AnimAction")) {
        /* id z repeat [interruptible] | id x y z repeat [interruptible] */
        int at = has(argc, argv, 5), i = at ? 4 : 2;
        a = action_new(A_ANIM, ARG(i + 2, dflt));
        a->n1 = ARG(1, 0);
        a->n2 = ARG(i, 0);
        a->n3 = ARG(i + 1, 1);
        if (at) { a->n4 = 1; a->x = ARG(2, 0); a->y = ARG(3, 0); }
        return a;
    }
    o = arg_object(argc, argv, 1);
    if (!o && strstr(type, "Action")) { vm_log("natives: %s: no object %s\n", type, arg_text(argc, argv, 1, b, sizeof b)); return NULL; }
    if (IS(type, "PlayAnimAction")) { a = action_new(A_PLAYANIM, ARG(2, dflt)); a->target = o; a->n2 = ARG(3, 1); return a; }
    if (IS(type, "PropertyAction")) {
        a = action_new(A_PROPERTY, ARG(4, dflt));
        a->target = o;
        snprintf(a->word, sizeof a->word, "%s", arg_text(argc, argv, 2, b, sizeof b));
        if (argc > 3) val_copy(&a->val, &argv[3]);
        action_args(a, argc, argv, 5);
        return a;
    }
    if (IS(type, "VerbAction")) {
        /* "object" interruptible verb words... */
        a = action_new(A_VERB, ARG(2, 0));
        a->target = o;
        snprintf(a->word, sizeof a->word, "%s", arg_text(argc, argv, 3, b, sizeof b));
        action_args(a, argc, argv, 4);
        return a;
    }
    if (IS(type, "CharacterSpeechAction")) { a = action_new(A_SPEECH, !has(argc, argv, 4)); a->target = o; a->n1 = ARG(2, 0); return a; }
    if (IS(type, "CharacterAnimAction")) {
        /* "character" id [repeat [the rest hides 1 [interruptible 1 [sound [frame]]]]] */
        a = action_new(A_CHARANIM, ARG(5, 1) == 1);
        a->target = o;
        a->n1 = ARG(2, 0);
        a->n2 = ARG(3, 0);
        a->n3 = ARG(4, 1) == 1;
        a->n4 = ARG(6, 0);
        a->n5 = ARG(7, 2);
        return a;
    }
#undef ARG
    once("no action %s", type);
    return NULL;
}

static int container_new(vm_obj *o, int kind, int interruptible)
{
    action *a = action_new(kind, interruptible);
    a->obj = o;
    a->repeat = 1;
    o->data = a;
    return 0;
}

/* RQueue [repeat 1 [interruptible 1]]; repeat -1: for ever */
static int queue_create(vm *v, vm_obj *o, int argc, const value *argv)
{
    int n = arg_int(argc, argv, 0, 1);
    (void)v;
    container_new(o, A_QUEUE, arg_int(argc, argv, 1, 1));
    ((action *)o->data)->repeat = n ? n : 1;
    return 0;
}

static int composite_create(vm *v, vm_obj *o, int argc, const value *argv) { (void)v; return container_new(o, A_COMPOSITE, arg_int(argc, argv, 0, 1)); }

static int random_create(vm *v, vm_obj *o, int argc, const value *argv)
{
    (void)v;
    container_new(o, A_RANDOM, arg_int(argc, argv, 1, 1));
    ((action *)o->data)->n1 = arg_int(argc, argv, 0, 0);
    return 0;
}

/* The object is dropped: what is left of a queue is stopped, also what is not interruptible [stopRemaining]. Its
 * memory goes with the scene, or its owner: a verb of its own may have dropped it. */
static void container_destroy(vm *v, vm_obj *o)
{
    action *a = o->data;
    (void)v;
    if (!a || scene_ending) { o->data = NULL; return; }
    a->obj = NULL;
    o->data = NULL;
    if (a->kind == A_QUEUE) {
        a->active = 0;
        while (a->cur >= 0 && a->cur < a->nkids) { action *k = a->kids[a->cur++]; stop_kid(k); }
        a->cur = -1;
    } else if (a->active) action_stop(a);
    a->active = 0;
    for (action *w = all_actions; w; w = w->next_all) if (w->kind == A_WRAP && w->nkids && w->kids[0] == a) w->nkids = 0;
    for (int i = 0; i < a->nkids; i++) if (a->kids[i]->kind == A_PLAYANIM) action_unhook(a->kids[i]);
}

static int container_play(vm *v, vm_obj *o, const char *m, int argc, const value *argv)
{
    action *a = o->data;
    (void)v;
    if (!a) return VM_OK;
    if (IS(m, "add")) { container_add(a, make_action(argc, argv, a->interruptible)); return VM_OK; }
    if (IS(m, "start") || !*m) { depth = 0; action_start(a); return VM_OK; }
    if (IS(m, "halt")) { action_stop(a); return VM_OK; }
    if (IS(m, "clear") && a->kind == A_QUEUE) {
        action_stop(a);
        if (a->cur < 0) { int n = a->nkids; a->nkids = 0; for (int i = 0; i < n; i++) action_free(a->kids[i]); }
        return VM_OK;
    }
    if (IS(m, "pause")) { action_pause(a, 1); return VM_OK; }
    if (IS(m, "resume")) { action_pause(a, 0); return VM_OK; }
    return VM_UNKNOWN;
}

static int container_set(vm *v, vm_obj *o, const char *p, const value *val)
{
    action *a = o->data;
    (void)v;
    if (is_signal(p) || !a) return VM_PROP_STORE;
    if (IS(p, "repeatCount") && a->kind == A_QUEUE) { a->repeat = vint(val); if (!a->repeat) a->repeat = 1; return VM_OK; }
    if (IS(p, "useAllBeforeRepeat") && a->kind == A_RANDOM) { a->n1 = vint(val); return VM_OK; }
    return VM_PROP_STORE;
}

static int container_get(vm *v, vm_obj *o, const char *p, int argc, const value *argv, value *out)
{
    action *a = o->data;
    (void)v; (void)argc; (void)argv;
    if (is_signal(p) || !a) return VM_PROP_STORE;
    if (IS(p, "actionCount")) { val_int(out, a->nkids); return VM_OK; }
    if (IS(p, "isActive")) { val_int(out, a->kind == A_COMPOSITE ? a->active && a->done < a->nkids : a->cur >= 0); return VM_OK; }
    if (IS(p, "isInterruptible")) { val_int(out, action_interruptible(a)); return VM_OK; }
    if (IS(p, "repeatCount")) { val_int(out, a->repeat); return VM_OK; }
    if (IS(p, "useAllBeforeRepeat")) { val_int(out, a->n1); return VM_OK; }
    return VM_PROP_STORE;
}

static const vm_class c_queue = { "RQueue", queue_create, container_destroy, container_play, container_set, container_get, NULL };
static const vm_class c_composite = { "RCompositeAction", composite_create, container_destroy, container_play, container_set, container_get, NULL };
static const vm_class c_random = { "RRandomAction", random_create, container_destroy, container_play, container_set, container_get, NULL };
