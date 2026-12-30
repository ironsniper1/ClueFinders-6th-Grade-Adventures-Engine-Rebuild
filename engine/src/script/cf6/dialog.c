/* OMTrinketDialog and RSelList. */

static void fill_rect(uint8_t *fb, const rect *clip, int x0, int y0, int x1, int y1, int c)
{
    if (x0 < clip->x0) x0 = clip->x0;
    if (y0 < clip->y0) y0 = clip->y0;
    if (x1 > clip->x1) x1 = clip->x1;
    if (y1 > clip->y1) y1 = clip->y1;
    for (; y0 < y1 && x0 < x1; y0++) memset(fb + y0 * CF6_SCREEN_W + x0, c, (size_t)(x1 - x0));
}

static int nearest_color(int r, int g, int b)
{
    long best = 1L << 30;
    int k = 0;
    for (int i = 0; i < 256; i++) {
        long x = r - scene_pal[i].r, y = g - scene_pal[i].g, z = b - scene_pal[i].b, d = x * x + y * y + z * z;
        if (d < best) { best = d; k = i; }
    }
    return k;
}

/* ---------------------------------------------------------------- OMTrinketDialog l t r b
 * One at a time. What was there before stands still until it is dropped. */

#define DLG_ITEMS 24
struct dialog {
    trinket t;              /* first: a grey box, mostly under the art the script adds */
    vm_obj *obj;
    trinket *item[DLG_ITEMS];
    int kind[DLG_ITEMS];    /* 0 the script's trinket, 1 button, 2 text */
    int n, up;
    pbutton *dflt, *escape;
    int cursor_was;
};

static void dialog_paint(trinket *t, uint8_t *fb, const rect *c, int dx, int dy)
{
    int x0 = t->box.x0 - dx, y0 = t->box.y0 - dy, x1 = t->box.x1 - dx, y1 = t->box.y1 - dy;
    fill_rect(fb, c, x0, y0, x1, y1, nearest_color(0, 0, 0));
    fill_rect(fb, c, x0, y0, x1 - 1, y1 - 1, nearest_color(192, 192, 192));
    fill_rect(fb, c, x0 + 1, y0 + 1, x1 - 1, y1 - 1, nearest_color(128, 128, 128));
    fill_rect(fb, c, x0 + 1, y0 + 1, x1 - 2, y1 - 2, nearest_color(255, 255, 255));
    fill_rect(fb, c, x0 + 2, y0 + 2, x1 - 2, y1 - 2, nearest_color(192, 192, 192));
}

static const trinket_class dialog_class = { dialog_paint, NULL, NULL };
#define DLG_Z 0x7ff0

static void dialog_hit(pbutton *b)
{
    dialog *d = b->arg;
    for (int i = 0; i < d->n; i++) trinket_set_visible(d->item[i], 0);
    trinket_set_visible(&d->t, 0);
    d->up = 0;
    scene_cursor = d->cursor_was;
    fire_result(d->obj, "dismissed", b->id);
}

static void dialog_push(pbutton *b)
{
    if (b && b->enabled && !b->waiting) { if (b->click_sound > 0) soundbank_play_ex(b->click_sound, 100, 0); b->waiting = 1; }
}

static void dialog_key(const char *key)
{
    dialog *d = open_dialog;
    if (!d->up) return;
    if (IS(key, " ") || IS(key, "Enter")) dialog_push(d->dflt);
    else if (IS(key, "Esc")) dialog_push(d->escape);
}

/* What there is stands still; what is made later runs. */
static void freeze(int bit, int on)
{
#define BIT(f) ((f) = on ? (f) | bit : (f) & ~bit)
    for (trinket *t = SC.first; t; t = t->next) BIT(t->frozen);
    for (action *a = all_actions; a; a = a->next_all) if (a->active || !on) BIT(a->frozen);
    for (rtimer *t = timers; t; t = t->next) BIT(t->frozen);
    for (character *c = characters; c; c = c->next) BIT(c->frozen);
#undef BIT
}

static int dialog_create(vm *v, vm_obj *o, int argc, const value *argv)
{
    dialog *d;
    (void)v;
    if (open_dialog) { once("a second dialog"); return -1; }
    d = calloc(1, sizeof *d);
    d->obj = o;
    d->cursor_was = scene_cursor;
    d->t.cls = &dialog_class;
    d->t.name = "OMTrinketDialog";
    d->t.box.x0 = arg_int(argc, argv, 0, 0);
    d->t.box.y0 = arg_int(argc, argv, 1, 0);
    d->t.box.x1 = arg_int(argc, argv, 2, 0);
    d->t.box.y1 = arg_int(argc, argv, 3, 0);
    d->t.z = DLG_Z;
    d->t.touchy = d->t.tracking = 1;
    freeze(2, 1);
    if (held && held->tracking == 1) held = NULL;
    hover = NULL;
    scene_add(&SC, &d->t);
    open_dialog = d;
    dialog_up = 1;
    mixer_pause_all(1);
    o->data = d;
    return 0;
}

static void dialog_destroy(vm *v, vm_obj *o)
{
    dialog *d = o->data;
    (void)v;
    if (!d) return;
    for (int i = 0; i < d->n; i++) {
        if (d->kind[i] == 1) pbutton_free((pbutton *)d->item[i]);
        if (d->kind[i] == 2) rtext_free((rtext *)d->item[i]);
    }
    trinket_gone(&d->t);
    if (d->up) scene_cursor = d->cursor_was;
    free(d);
    open_dialog = NULL;
    dialog_up = 0;
    freeze(2, 0);
    if (!everything_paused && !movies) mixer_pause_all(0);
    music_hold();
    o->data = NULL;
}

static void dialog_add(dialog *d, trinket *t, int kind)
{
    if (!t || d->n == DLG_ITEMS) return;
    d->item[d->n] = t;
    d->kind[d->n++] = kind;
    t->frozen &= ~2;
    trinket_set_z(t, DLG_Z + d->n);
    trinket_set_visible(t, d->up);
}

static int dialog_play(vm *v, vm_obj *o, const char *m, int argc, const value *argv)
{
    dialog *d = o->data;
    char b[64];
    (void)v;
    if (!d) return VM_OK;
    if (!*m || IS(m, "play") || IS(m, "show")) {
        d->up = 1;
        d->cursor_was = scene_cursor;
        scene_cursor = 0;
        trinket_set_visible(&d->t, 1);
        for (int i = 0; i < d->n; i++) trinket_set_visible(d->item[i], 1);
        return VM_OK;
    }
    if (IS(m, "addTrinket")) { dialog_add(d, object_trinket(arg_object(argc, argv, 0)), 0); return VM_OK; }
    if (IS(m, "addRPButton") || IS(m, "addButton")) {
        int id = arg_int(argc, argv, 2, 0);
        const char *role = arg_text(argc, argv, 3, b, sizeof b);
        pbutton *p = pbutton_init(ranim_new(id, arg_int(argc, argv, 0, 0), arg_int(argc, argv, 1, 0), "RPButton"), NULL);
        if (!p) return VM_OK;
        p->on_hit = dialog_hit;
        p->arg = d;
        p->id = id;
        if (strcasecmp(role, "default") == 0) d->dflt = p;
        if (strcasecmp(role, "escape") == 0) d->escape = p;
        dialog_add(d, &p->r.a.t, 1);
        return VM_OK;
    }
    if (IS(m, "addText")) {
        rtext *t = rtext_new(NULL, arg_text(argc, argv, 4, b, sizeof b), nearest_color(0, 0, 0));
        t->boxed = t->wrap = 1;
        t->t.touchy = t->t.movable = 0;
        t->t.box.x0 = arg_int(argc, argv, 0, 0);
        t->t.box.y0 = arg_int(argc, argv, 1, 0);
        t->t.box.x1 = arg_int(argc, argv, 2, 0);
        t->t.box.y1 = arg_int(argc, argv, 3, 0);
        t->font = font_named("Arial", 0, 16);
        scene_add(&SC, &t->t);
        dialog_add(d, &t->t, 2);
        return VM_OK;
    }
    return VM_UNKNOWN;
}

static int dialog_set(vm *v, vm_obj *o, const char *p, const value *val) { (void)v; (void)o; (void)p; (void)val; return VM_PROP_STORE; }

static const vm_class c_dialog = { "OMTrinketDialog", dialog_create, dialog_destroy, dialog_play, dialog_set, NULL, NULL };

/* ---------------------------------------------------------------- RSelList x y w h
 * A sorted list, one entry highlighted, that also takes typing: typed letters find the first entry that starts with
 * them; when none does they become a new one. */
#define SL_MAX 99
#define SL_LEN 23
enum { SL_BROWSE, SL_MATCH, SL_NEW, SL_EXPLICIT };
typedef struct { char s[SL_LEN + 1]; int points, rank; } sl_entry;
typedef struct sellist {
    trinket t;
    sl_entry entry[SL_MAX + 1];
    int count, hl, top, vis, state, valid, disabled;
    char typed[SL_LEN + 1], deleted[SL_LEN + 1];
    int has_deleted, font;
    int c_list, c_hl, c_normal, c_matched, c_selected;
    int show_points, max_points;
} sellist;

static void sl_changed(sellist *l) { scene_invalidate(&SC, &l->t.box); }
static int sl_line_height(const sellist *l) { const nfnt *f = font_get(l->font); return f ? f->ascent + f->descent + f->leading : 1; }

static void points_text(int n, char *out)
{
    char d[16];
    int len = snprintf(d, sizeof d, "%d", n < 0 ? 0 : n), k = 0;
    for (int i = 0; i < len; i++) { if (i && (len - i) % 3 == 0) out[k++] = ','; out[k++] = d[i]; }
    out[k] = 0;
}

static void sl_paint(trinket *t, uint8_t *fb, const rect *clip, int dx, int dy)
{
    sellist *l = (sellist *)t;
    const nfnt *f = font_get(l->font);
    int lh = sl_line_height(l), x = t->box.x0 - dx, y = t->box.y0 - dy, w = t->box.x1 - t->box.x0;
    fill_rect(fb, clip, clip->x0, clip->y0, clip->x1, clip->y1, l->c_list);
    if (!f) return;
    for (int i = l->top; i < l->count && i < l->top + l->vis; i++) {
        const sl_entry *e = &l->entry[i];
        int base = y + (i - l->top + 1) * lh, c = l->c_normal;
        if (i == l->hl) {
            fill_rect(fb, clip, x, base - lh + f->descent, x + w, base + f->descent, l->c_hl);
            c = l->state == SL_BROWSE || l->state == SL_MATCH ? l->c_selected : l->c_matched;
        }
        nfnt_draw(f, fb, clip, x + 10, base, e->s, strlen(e->s), (uint8_t)c);
        if (i == l->hl && l->state == SL_MATCH) nfnt_draw(f, fb, clip, x + 10, base, l->typed, strlen(l->typed), (uint8_t)l->c_matched);
        if (l->show_points && e->points > 0) {
            char p[24];
            points_text(l->max_points && e->points > l->max_points ? l->max_points : e->points, p);
            nfnt_draw(f, fb, clip, x + w - 10 - nfnt_text_width(f, p, strlen(p)), base, p, strlen(p), (uint8_t)c);
        }
    }
}

static const trinket_class sellist_class = { sl_paint, NULL, NULL };

static void sl_insert(sellist *l, int at, const char *s, int points, int rank)
{
    memmove(&l->entry[at + 1], &l->entry[at], (size_t)(l->count - at) * sizeof l->entry[0]);
    snprintf(l->entry[at].s, sizeof l->entry[at].s, "%s", s);
    l->entry[at].points = points;
    l->entry[at].rank = rank;
    l->count++;
}

static void sl_remove(sellist *l, int at)
{
    l->count--;
    memmove(&l->entry[at], &l->entry[at + 1], (size_t)(l->count - at) * sizeof l->entry[0]);
}

static void sl_clamp_top(sellist *l)
{
    if (l->top > l->count - l->vis) l->top = l->count - l->vis;
    if (l->top < 0) l->top = 0;
}

static void sl_show_highlight(sellist *l)
{
    if (l->hl >= l->top && l->hl < l->top + l->vis && l->top <= l->count - l->vis) return;
    l->top = l->hl - l->vis / 2;
    sl_clamp_top(l);
}

static int sl_is_other(const sellist *l, const char *s)
{
    for (int i = 0; i < l->count; i++) if (i != l->hl && strcmp(l->entry[i].s, s) == 0) return 1;
    return 0;
}

static void sl_hook(trinket *t, int event, int dx, int dy)
{
    sellist *l = (sellist *)t;
    const nfnt *f = font_get(l->font);
    int line = f ? (mouse_y - t->box.y0 - f->descent) / sl_line_height(l) : 0;
    (void)dx; (void)dy;
    if ((event != TE_DOWN && event != TE_DBLCLICK) || l->disabled) return;
    if (l->state != SL_BROWSE && l->state != SL_MATCH) return;
    if (line < 0 || line >= l->vis || l->top + line >= l->count) return;
    l->hl = l->top + line;
    l->state = SL_BROWSE;
    l->typed[0] = 0;
    sl_changed(l);
    if (event == TE_DBLCLICK) fire(t->obj, "entrySelected");
}

static void sl_add_char(sellist *l, char c)
{
    size_t n = strlen(l->typed);
    int i;
    if (!c || n == SL_LEN || (c == ' ' && (n == 0 || l->typed[n - 1] == ' '))) return;
    if (n == 0 || l->typed[n - 1] == ' ') { if (c >= 'a' && c <= 'z') c = (char)(c - 32); }
    else if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
    l->typed[n] = c;
    l->typed[n + 1] = 0;
    if (l->state == SL_BROWSE || l->state == SL_MATCH) {
        for (i = 0; i < l->count && strncmp(l->entry[i].s, l->typed, n + 1) < 0; i++) ;
        if (i < l->count && strncmp(l->entry[i].s, l->typed, n + 1) == 0) l->state = SL_MATCH;
        else if (l->count < SL_MAX) { l->state = SL_NEW; sl_insert(l, i, l->typed, 0, 0); }
        else { l->typed[n] = 0; fire(l->t.obj, "listFull"); return; }
        l->hl = i;
        sl_show_highlight(l);
        l->valid = 1;
    } else {
        strcpy(l->entry[l->hl].s, l->typed);
        l->valid = l->state == SL_NEW || !sl_is_other(l, l->typed);
    }
    sl_changed(l);
}

static void sl_delete_char(sellist *l)
{
    size_t n = strlen(l->typed);
    int i;
    if (n) l->typed[--n] = 0;
    if (l->state == SL_BROWSE) return;
    if (l->state == SL_MATCH) {
        if (!n) l->state = SL_BROWSE;
        else {
            for (i = 0; i < l->count - 1 && strncmp(l->entry[i].s, l->typed, n) != 0; i++) ;
            l->hl = i;
            sl_show_highlight(l);
            l->valid = l->count > 0;
        }
    } else if (!n) {
        int was = l->state;
        l->state = SL_BROWSE;
        sl_remove(l, l->hl);
        if (was == SL_NEW) l->hl = l->top = 0;
        else {
            if (l->hl == l->count && l->count > 0) l->hl--;
            sl_show_highlight(l);
        }
        l->valid = l->count > 0;
    } else if (l->state == SL_NEW) {
        for (i = 0; i < l->count; i++) if (i != l->hl && strncmp(l->entry[i].s, l->typed, n) == 0) break;
        if (i < l->count) {
            l->state = SL_MATCH;
            sl_remove(l, l->hl);
            l->hl = l->hl < i ? i - 1 : i;
            sl_show_highlight(l);
        } else strcpy(l->entry[l->hl].s, l->typed);
        l->valid = 1;
    } else {
        strcpy(l->entry[l->hl].s, l->typed);
        l->valid = !sl_is_other(l, l->typed);
    }
    sl_changed(l);
}

static void sl_delete_entry(sellist *l)
{
    if (!l->count) return;
    l->has_deleted = l->state == SL_BROWSE || l->state == SL_MATCH;
    if (l->has_deleted) strcpy(l->deleted, l->entry[l->hl].s);
    sl_remove(l, l->hl);
    l->state = SL_BROWSE;
    if (l->hl == l->count && l->count > 0) l->hl--;
    sl_show_highlight(l);
    l->typed[0] = 0;
    l->valid = l->count > 0;
    sl_changed(l);
}

static void sl_start_new(sellist *l)
{
    if (l->state == SL_EXPLICIT) return;
    if (l->state != SL_NEW) {
        if (l->count >= SL_MAX) { fire(l->t.obj, "listFull"); return; }
        if (l->state == SL_BROWSE) {
            l->hl = l->top = 0;
            l->typed[0] = 0;
            l->valid = 0;
        } else l->valid = strcmp(l->typed, l->entry[l->hl].s) != 0;
        sl_insert(l, l->hl, l->typed, 0, 0);
    }
    l->state = SL_EXPLICIT;
    sl_changed(l);
}

static void sl_move(sellist *l, int d)
{
    if (l->state != SL_BROWSE || l->hl + d < 0 || l->hl + d >= l->count) return;
    l->hl += d;
    if (l->hl < l->top || l->hl >= l->top + l->vis) { l->top += d * (l->vis > 1 ? l->vis / 2 : 1); sl_clamp_top(l); }
    l->typed[0] = 0;
    sl_changed(l);
}

static void sl_scroll(sellist *l, int d)
{
    if (l->state != SL_BROWSE || !l->count) return;
    l->top += d;
    sl_clamp_top(l);
    if (l->hl < l->top) l->hl = l->top;
    if (l->hl >= l->top + l->vis) l->hl = l->top + l->vis - 1;
    sl_changed(l);
}

static int sellist_create(vm *v, vm_obj *o, int argc, const value *argv)
{
    sellist *l = calloc(1, sizeof *l);
    (void)v;
    l->t.cls = &sellist_class;
    l->t.name = "RSelList";
    l->t.box.x0 = arg_int(argc, argv, 0, 0);
    l->t.box.y0 = arg_int(argc, argv, 1, 0);
    l->t.box.x1 = l->t.box.x0 + arg_int(argc, argv, 2, 0);
    l->t.box.y1 = l->t.box.y0 + arg_int(argc, argv, 3, 0);
    l->t.visible = l->t.touchy = l->t.tracking = 1;
    l->t.obj = o;
    l->t.hook = sl_hook;
    l->vis = 3;
    l->font = FONT_FIRST;
    l->c_hl = l->c_normal = 3;
    l->c_matched = 1;
    l->c_selected = 4;
    l->show_points = 1;
    o->data = l;
    scene_add(&SC, &l->t);
    return 0;
}

static void sellist_destroy(vm *v, vm_obj *o)
{
    sellist *l = o->data;
    (void)v;
    if (!l) return;
    trinket_gone(&l->t);
    free(l);
    o->data = NULL;
}

static int sellist_play(vm *v, vm_obj *o, const char *m, int argc, const value *argv)
{
    sellist *l = o->data;
    char b[64], s[SL_LEN + 1];
    (void)v;
    if (!l) return VM_OK;
    if (IS(m, "addListEntry")) {
        int i = 0;
        if (l->count >= SL_MAX) { fire(o, "listFull"); return VM_OK; }
        snprintf(s, sizeof s, "%s", arg_text(argc, argv, 0, b, sizeof b));
        while (i < l->count && strcmp(l->entry[i].s, s) < 0) i++;
        sl_insert(l, i, s, arg_int(argc, argv, 1, 0), arg_int(argc, argv, 2, 0));
        if (l->state == SL_BROWSE) l->valid = 1;
        sl_changed(l);
        return VM_OK;
    }
    if (IS(m, "addChar")) { sl_add_char(l, arg_text(argc, argv, 0, b, sizeof b)[0]); return VM_OK; }
    if (IS(m, "deleteChar")) { sl_delete_char(l); return VM_OK; }
    if (IS(m, "deleteEntry")) { sl_delete_entry(l); return VM_OK; }
    if (IS(m, "startNewEntry")) { sl_start_new(l); return VM_OK; }
    if (IS(m, "moveHighlightUp")) { sl_move(l, -1); return VM_OK; }
    if (IS(m, "moveHighlightDown")) { sl_move(l, 1); return VM_OK; }
    if (IS(m, "scrollListLineUp")) { sl_scroll(l, -1); return VM_OK; }
    if (IS(m, "scrollListLineDown")) { sl_scroll(l, 1); return VM_OK; }
    if (IS(m, "scrollListPageUp")) { sl_scroll(l, -l->vis); return VM_OK; }
    if (IS(m, "scrollListPageDown")) { sl_scroll(l, l->vis); return VM_OK; }
    return trinket_play(&l->t, m, argc, argv);
}

static int *sl_number(sellist *l, const char *p)
{
    if (IS(p, "listBackgroundColor")) return &l->c_list;
    if (IS(p, "highlightedBackgroundColor")) return &l->c_hl;
    if (IS(p, "normalTextColor")) return &l->c_normal;
    if (IS(p, "matchedTextColor")) return &l->c_matched;
    if (IS(p, "selectedTextColor")) return &l->c_selected;
    if (IS(p, "textFontID")) return &l->font;
    if (IS(p, "visibleLines")) return &l->vis;
    if (IS(p, "disabled")) return &l->disabled;
    if (IS(p, "showScoreAndRank")) return &l->show_points;
    if (IS(p, "maxPoints")) return &l->max_points;
    return NULL;
}

static int sl_signal(const char *p) { return IS(p, "entrySelected") || IS(p, "listFull") || is_signal(p); }

static int sellist_set(vm *v, vm_obj *o, const char *p, const value *val)
{
    sellist *l = o->data;
    char b[64];
    int *n;
    (void)v;
    if (sl_signal(p) || !l) return VM_PROP_STORE;
    if ((n = sl_number(l, p)) != NULL) { *n = vint(val); sl_changed(l); return VM_OK; }
    if (IS(p, "currentEntry")) {
        const char *s = vtext(val, b, sizeof b);
        for (int i = 0; i < l->count; i++) if (strcmp(l->entry[i].s, s) == 0) { l->hl = i; l->state = SL_BROWSE; l->typed[0] = 0; sl_show_highlight(l); sl_changed(l); break; }
        return VM_OK;
    }
    if (IS(p, "cursor")) { set_cursors(&l->t, val); return VM_OK; }
    return trinket_set(&l->t, p, val);
}

static int sellist_get(vm *v, vm_obj *o, const char *p, int argc, const value *argv, value *out)
{
    sellist *l = o->data;
    int *n, line = argc > 0 ? arg_int(argc, argv, 0, 0) : 0;
    size_t len;
    (void)v;
    if (sl_signal(p) || !l) return VM_PROP_STORE;
    if ((n = sl_number(l, p)) != NULL) { val_int(out, *n); return VM_OK; }
    len = strlen(l->typed);
    if (IS(p, "canAddChar")) {
        /* a space only behind another character */
        char b[16];
        char c = *arg_text(argc, argv, 0, b, sizeof b);
        val_int(out, len < SL_LEN && !(c == ' ' && (len == 0 || l->typed[len - 1] == ' ')));
        return VM_OK;
    }
    (void)line;
    if (IS(p, "canDeleteChar")) { val_int(out, l->state == SL_EXPLICIT || len > 0); return VM_OK; }
    if (IS(p, "canMoveHighlightUp")) { val_int(out, l->state == SL_BROWSE && l->hl > 0); return VM_OK; }
    if (IS(p, "canMoveHighlightDown")) { val_int(out, l->state == SL_BROWSE && l->hl + 1 < l->count); return VM_OK; }
    if (IS(p, "canScrollListUp")) { val_int(out, l->state == SL_BROWSE && l->top > 0); return VM_OK; }
    if (IS(p, "canScrollListDown")) { val_int(out, l->state == SL_BROWSE && l->top + l->vis < l->count); return VM_OK; }
    if (IS(p, "entryIsValid")) { val_int(out, l->valid); return VM_OK; }
    if (IS(p, "entryIsNew")) { val_int(out, l->state == SL_NEW || l->state == SL_EXPLICIT); return VM_OK; }
    if (IS(p, "listIsFull")) { val_int(out, l->count == SL_MAX); return VM_OK; }
    if (IS(p, "currentEntry")) { val_str(out, l->valid && l->count ? l->entry[l->hl].s : ""); return VM_OK; }
    if (IS(p, "deletedEntry")) { val_str(out, l->has_deleted ? l->deleted : ""); return VM_OK; }
    return trinket_get(&l->t, p, out);
}

static const vm_class c_sellist = { "RSelList", sellist_create, sellist_destroy, sellist_play, sellist_set, sellist_get, NULL };
