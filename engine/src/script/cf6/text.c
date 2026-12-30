/* RText, RTextID, RVText. The texts are drawn with the game's own NFNT fonts, 1151 to 1161 in Com.rsc. */

#define FONT_FIRST 1151
#define FONT_LAST 1161
#define NFONTS 24
static struct { int id; nfnt f; int ok; } fonts[NFONTS];

static const nfnt *font_get(int id)
{
    size_t size;
    void *data;
    int i;
    for (i = 0; i < NFONTS && fonts[i].id; i++) if (fonts[i].id == id) return fonts[i].ok ? &fonts[i].f : NULL;
    if (i == NFONTS) return NULL;
    fonts[i].id = id;
    data = load_res("NFNT", id, &size);
    fonts[i].ok = data && nfnt_init(&fonts[i].f, data, size) == 0;
    if (!fonts[i].ok) { free(data); vm_log("natives: NFNT %d not found\n", id); return NULL; }
    return &fonts[i].f;
}

/* A Windows font by its name: the original takes it from Windows, the port the NFNT nearest in height. */
static int font_named(const char *name, int style, int size)
{
    int best = FONT_FIRST, bd = 1 << 30;
    once("font %.20s style %d size %d", name, style, size);
    for (int id = FONT_FIRST; id <= FONT_LAST; id++) {
        const nfnt *f = font_get(id);
        int d = f ? abs(f->ascent + f->descent - size) : 1 << 30;
        if (d < bd) { bd = d; best = id; }
    }
    return best;
}

typedef struct rtext {
    trinket t;
    char *text;
    int font, color, center, wrap, boxed;  /* boxed: the x y w h form, words wrapped in the box */
    int ax, ay;         /* its point, from the box's corner */
    int vertical;       /* RVText */
} rtext;

/* the lines of the text: in a box, words wrapped at its width */
static int rtext_lines(const rtext *r, const nfnt *f, const char **start, int *len, int max)
{
    const char *s = r->text ? r->text : "";
    int n = 0, width = r->t.box.x1 - r->t.box.x0;
    while (*s && n < max) {
        const char *e = s, *best = NULL;
        while (*e && *e != '\r' && *e != '\n') {
            const char *w = e;
            while (*w == ' ') w++;
            while (*w && *w != ' ' && *w != '\r' && *w != '\n') w++;
            if (r->boxed && r->wrap && best && nfnt_text_width(f, s, (size_t)(w - s)) > width) break;
            best = e = w;
        }
        if (!best) best = e;
        start[n] = s;
        len[n++] = (int)(best - s);
        s = best;
        while (*s == ' ') s++;
        if (*s == '\r') s++;
        if (*s == '\n') s++;
    }
    return n;
}

#define MAX_LINES 64

static void rtext_place(rtext *r, int px, int py)
{
    const nfnt *f = font_get(r->font);
    const char *st[MAX_LINES];
    int ln[MAX_LINES], n, w = 0, h;
    rect b;
    if (r->boxed || !f) {
        if (r->t.visible && r->t.scene) scene_invalidate(&SC, &r->t.box);
        return;
    }
    n = rtext_lines(r, f, st, ln, MAX_LINES);
    for (int i = 0; i < n; i++) { int lw = nfnt_text_width(f, st[i], (size_t)ln[i]); if (lw > w) w = lw; }
    h = n * (f->ascent + f->descent + f->leading);
    b.x0 = r->center ? px - w / 2 : px;
    b.y0 = r->center ? py - h / 2 : py;
    b.x1 = b.x0 + w;
    b.y1 = b.y0 + h;
    r->ax = px - b.x0;
    r->ay = py - b.y0;
    trinket_set_box(&r->t, &b);
    if (r->t.visible && r->t.scene) scene_invalidate(&SC, &r->t.box);
}

static void rtext_again(rtext *r) { rtext_place(r, r->t.box.x0 + r->ax, r->t.box.y0 + r->ay); }

static void rtext_paint(trinket *t, uint8_t *fb, const rect *clip, int dx, int dy)
{
    rtext *r = (rtext *)t;
    const nfnt *f = font_get(r->font);
    const char *st[MAX_LINES];
    int ln[MAX_LINES], n, lh, base;
    if (!f || !r->text) return;
    if (r->vertical) {
        /* drawn lying, then turned to read upwards */
        static uint8_t lying[CF6_SCREEN_W * CF6_SCREEN_H];
        int w = t->box.y1 - t->box.y0, h = t->box.x1 - t->box.x0;
        rect all = { 0, 0, w > CF6_SCREEN_W ? CF6_SCREEN_W : w, h > CF6_SCREEN_H ? CF6_SCREEN_H : h };
        for (int y = 0; y < all.y1; y++) memset(lying + y * CF6_SCREEN_W, 0, (size_t)all.x1);
        nfnt_draw(f, lying, &all, 1, f->ascent - 1, r->text, strlen(r->text), 1);
        for (int y = clip->y0; y < clip->y1; y++)
            for (int x = clip->x0; x < clip->x1; x++) {
                int sx = w - 1 - (y + dy - t->box.y0), sy = x + dx - t->box.x0;
                if (sx >= 0 && sx < all.x1 && sy >= 0 && sy < all.y1 && lying[sy * CF6_SCREEN_W + sx]) fb[y * CF6_SCREEN_W + x] = (uint8_t)r->color;
            }
        return;
    }
    n = rtext_lines(r, f, st, ln, MAX_LINES);
    lh = f->ascent + f->descent + f->leading;
    /* at a point, the first baseline is the ascent below the top; in a box one line is centred in the height by its
     * ascent and descent, wrapped lines by whole line heights */
    base = t->box.y0 + f->ascent;
    if (r->boxed) {
        int h = t->box.y1 - t->box.y0;
        if (!r->wrap) base = t->box.y0 + (h - f->descent + f->ascent) / 2;
        else base = t->box.y0 + h / 2 - lh * ((n - 1) / 2) - (n % 2 == 0 ? lh / 2 : 0);
    }
    for (int i = 0; i < n; i++) {
        int w = nfnt_text_width(f, st[i], (size_t)ln[i]);
        int x = r->center ? (t->box.x0 + t->box.x1 - w) / 2 : t->box.x0;
        nfnt_draw(f, fb, clip, x - dx, base - dy + i * lh, st[i], (size_t)ln[i], (uint8_t)r->color);
    }
}

static const trinket_class rtext_class = { rtext_paint, NULL, NULL };

/* quotation marks around the whole text are taken off */
static void rtext_text(rtext *r, const char *s)
{
    size_t n = strlen(s);
    char *t;
    if (n >= 2 && s[0] == '"' && s[n - 1] == '"') { s++; n -= 2; }
    if ((t = malloc(n + 1)) != NULL) { memcpy(t, s, n); t[n] = 0; }
    free(r->text);
    r->text = t;
}

static void rtext_set_text(rtext *r, const char *s) { rtext_text(r, s); rtext_again(r); }

static rtext *rtext_new(vm_obj *o, const char *text, int color)
{
    rtext *r = calloc(1, sizeof *r);
    if (!r) return NULL;
    r->t.cls = &rtext_class;
    r->t.name = "RText";
    r->t.visible = r->t.touchy = r->t.movable = r->t.tracking = 1;
    r->t.obj = o;
    r->font = FONT_FIRST;
    r->color = color;
    rtext_text(r, text);
    return r;
}

/* the words after text and colour: x y [center] | x y w h [wrap] */
static void rtext_geometry(rtext *r, int argc, const value *argv, int k, int box_center)
{
    int x = arg_int(argc, argv, k, 0), y = arg_int(argc, argv, k + 1, 0);
    if (has(argc, argv, k + 3)) {
        r->boxed = 1;
        r->center = box_center;
        r->wrap = arg_int(argc, argv, k + 4, 0) != 0;
        r->t.box.x0 = x;
        r->t.box.y0 = y;
        r->t.box.x1 = x + arg_int(argc, argv, k + 2, 0);
        r->t.box.y1 = y + arg_int(argc, argv, k + 3, 0);
    } else {
        r->center = arg_int(argc, argv, k + 2, 0) != 0;
        rtext_place(r, x, y);
    }
}

static int rtext_create(vm *v, vm_obj *o, int argc, const value *argv)
{
    char b[64];
    rtext *r = rtext_new(o, arg_text(argc, argv, 0, b, sizeof b), arg_int(argc, argv, 1, 0));
    (void)v;
    rtext_geometry(r, argc, argv, 2, 1);
    scene_add(&SC, &r->t);
    o->data = r;
    return 0;
}

/* RTextID text number, colour ... : the text is a TEXT resource */
static int rtextid_create(vm *v, vm_obj *o, int argc, const value *argv)
{
    char *s = load_text(arg_int(argc, argv, 0, 0));
    rtext *r = rtext_new(o, s ? s : "", arg_int(argc, argv, 1, 0));
    (void)v;
    free(s);
    rtext_geometry(r, argc, argv, 2, 0);
    scene_add(&SC, &r->t);
    o->data = r;
    return 0;
}

/* RVText l t r b "text" colour (font | "name" style size) */
static int rvtext_create(vm *v, vm_obj *o, int argc, const value *argv)
{
    char b[64], n[64];
    rtext *r = rtext_new(o, arg_text(argc, argv, 4, b, sizeof b), arg_int(argc, argv, 5, 0));
    (void)v;
    r->t.name = "RVText";
    r->vertical = r->boxed = 1;
    r->t.touchy = 0;
    r->t.box.x0 = arg_int(argc, argv, 0, 0);
    r->t.box.y0 = arg_int(argc, argv, 1, 0);
    r->t.box.x1 = arg_int(argc, argv, 2, 0);
    r->t.box.y1 = arg_int(argc, argv, 3, 0);
    r->font = has(argc, argv, 8) ? font_named(arg_text(argc, argv, 6, n, sizeof n), arg_int(argc, argv, 7, 0), arg_int(argc, argv, 8, 0))
                                 : arg_int(argc, argv, 6, FONT_FIRST);
    scene_add(&SC, &r->t);
    o->data = r;
    return 0;
}

static int rtext_copy(vm *v, vm_obj *o, const vm_obj *src)
{
    const rtext *s = src->data;
    rtext *r;
    (void)v;
    if (!s || !(r = malloc(sizeof *r))) return -1;
    *r = *s;
    r->t.obj = o;
    r->t.hook = NULL;
    r->t.scene = NULL;
    r->t.next = NULL;
    r->text = strdup(s->text ? s->text : "");
    scene_add(&SC, &r->t);
    o->data = r;
    return 0;
}

static void rtext_free(rtext *r)
{
    if (!r) return;
    trinket_gone(&r->t);
    free(r->text);
    free(r);
}

static void rtext_destroy(vm *v, vm_obj *o) { (void)v; rtext_free(o->data); o->data = NULL; }

static int rtext_play(vm *v, vm_obj *o, const char *m, int argc, const value *argv)
{
    rtext *r = o->data;
    (void)v;
    if (!r) return VM_OK;
    if (IS(m, "stamp") && bg && SC.bg_w == CF6_SCREEN_W) {
        rect c = { 0, 0, SC.bg_w, SC.bg_h };
        rtext_paint(&r->t, bg, &c, 0, 0);
        trinket_set_visible(&r->t, 0);
        scene_invalidate(&SC, &r->t.box);
        return VM_OK;
    }
    if (IS(m, "unstamp")) { trinket_set_visible(&r->t, 1); return VM_OK; }
    return trinket_play(&r->t, m, argc, argv);
}

/* font id | id colour | "name" style size [colour]: "set" hands over the first word as the value and the rest here */
static int font_words(const value *val, int *color)
{
    const value *ex;
    char b[64];
    int n = vm_set_extra(V, &ex);
    if (n == 1) *color = vint(&ex[0]);
    if (n < 2) return vint(val);
    if (n > 2) *color = vint(&ex[2]);
    return font_named(vtext(val, b, sizeof b), vint(&ex[0]), vint(&ex[1]));
}

static int rtext_set(vm *v, vm_obj *o, const char *p, const value *val)
{
    rtext *r = o->data;
    char b[64];
    (void)v;
    if (is_signal(p) || !r) return VM_PROP_STORE;
    if (IS(p, "text")) { rtext_set_text(r, vtext(val, b, sizeof b)); return VM_OK; }
    if (IS(p, "newID")) { char *s = load_text(vint(val)); rtext_set_text(r, s ? s : ""); free(s); return VM_OK; }
    if (IS(p, "colorIndex")) { r->color = vint(val); scene_invalidate(&SC, &r->t.box); return VM_OK; }
    if (IS(p, "center")) {
        int px = r->t.box.x0 + r->ax, py = r->t.box.y0 + r->ay;
        r->center = vint(val) != 0;
        rtext_place(r, px, py);
        return VM_OK;
    }
    if (IS(p, "wrap")) { r->wrap = vint(val) != 0; rtext_again(r); return VM_OK; }
    if (IS(p, "linefeed")) { if (vint(val)) r->wrap = 1; rtext_again(r); return VM_OK; }
    if (IS(p, "pointX")) { rtext_place(r, vint(val), r->t.box.y0 + r->ay); if (r->boxed) move_to(&r->t, vint(val), r->t.box.y0); return VM_OK; }
    if (IS(p, "pointY")) { rtext_place(r, r->t.box.x0 + r->ax, vint(val)); if (r->boxed) move_to(&r->t, r->t.box.x0, vint(val)); return VM_OK; }
    if (IS(p, "font")) { r->font = font_words(val, &r->color); rtext_again(r); return VM_OK; }
    if (IS(p, "cursor")) { set_cursors(&r->t, val); return VM_OK; }
    return trinket_set(&r->t, p, val);
}

static int rtext_get(vm *v, vm_obj *o, const char *p, int argc, const value *argv, value *out)
{
    const rtext *r = o->data;
    const nfnt *f;
    (void)v; (void)argc; (void)argv;
    if (is_signal(p) || !r) return VM_PROP_STORE;
    f = font_get(r->font);
    if (IS(p, "text")) { val_auto(out, r->text ? r->text : ""); return VM_OK; }
    if (IS(p, "colorIndex")) { val_int(out, r->color); return VM_OK; }
    if (IS(p, "center")) { val_int(out, r->center); return VM_OK; }
    if (IS(p, "wrap")) { val_int(out, r->wrap); return VM_OK; }
    if (IS(p, "pointX")) { val_int(out, r->t.box.x0 + r->ax); return VM_OK; }
    if (IS(p, "pointY")) { val_int(out, r->t.box.y0 + r->ay); return VM_OK; }
    if (IS(p, "fontAscent")) { val_int(out, f ? f->ascent : 0); return VM_OK; }
    if (IS(p, "fontDescent")) { val_int(out, f ? f->descent : 0); return VM_OK; }
    if (IS(p, "fontLeading")) { val_int(out, f ? f->leading : 0); return VM_OK; }
    if (IS(p, "textWidth")) { val_int(out, f && r->text ? nfnt_text_width(f, r->text, strlen(r->text)) : 0); return VM_OK; }
    if (IS(p, "textHeight")) {
        const char *st[MAX_LINES];
        int ln[MAX_LINES];
        val_int(out, f ? rtext_lines(r, f, st, ln, MAX_LINES) * (f->ascent + f->descent + f->leading) : 0);
        return VM_OK;
    }
    return trinket_get(&r->t, p, out);
}

static const vm_class c_rtext = { "RText", rtext_create, rtext_destroy, rtext_play, rtext_set, rtext_get, rtext_copy };
static const vm_class c_rtextid = { "RTextID", rtextid_create, rtext_destroy, rtext_play, rtext_set, rtext_get, rtext_copy };
static const vm_class c_rvtext = { "RVText", rvtext_create, rtext_destroy, rtext_play, rtext_set, rtext_get, rtext_copy };
