/* ---------------------------------------------------------------- RDatasetBank */

/* A word splitter (Class_004c96a4): words are runs of characters outside the delimiter set; a space in
 * the set stands for all white space (isspace). parse 0 is Class_004c96b4, which does not split: no
 * words, and a count of 1. */
typedef struct { int parse, white; char delims[24]; } ds_filter;

static void filter_parse(ds_filter *f, const char *spec)
{
    const char *q1, *q2;
    int n = 0;
    memset(f, 0, sizeof *f);
    if (!strstr(spec, "parse")) return;
    f->parse = 1;
    q1 = strchr(spec, '"');
    q2 = strrchr(spec, '"');
    if (!q1 || q2 <= q1) return;
    for (const char *p = q1 + 1; p < q2; p++) {
        if (*p == ' ') f->white = 1;
        else if (n < (int)sizeof f->delims - 1) f->delims[n++] = *p;
    }
}

static int filter_delim(const ds_filter *f, char c)
{
    if (f->white && (c == ' ' || (c >= '\t' && c <= '\r'))) return 1;
    return c && strchr(f->delims, c) != NULL;
}

/* tokenizer_GetWord: the n-th word (from 1), at most 0x4f characters */
static void filter_word(const ds_filter *f, const char *s, int n, char *out, size_t cap)
{
    int in = 0;
    size_t k = 0;
    out[0] = 0;
    if (!f->parse || n <= 0) return;
    for (; *s; s++) {
        if (filter_delim(f, *s)) { in = 0; continue; }
        if (!in && --n == 0) break;
        in = 1;
    }
    if (n) return;
    while (*s && !filter_delim(f, *s) && k < 0x4f && k + 1 < cap) out[k++] = *s++;
    out[k] = 0;
}

static int filter_count(const ds_filter *f, const char *s)
{
    int words = 0, in = 0;
    if (!f->parse) return 1;
    for (; *s; s++) {
        if (filter_delim(f, *s)) in = 0;
        else { if (!in) words++; in = 1; }
    }
    return words;
}

typedef struct { int nlines; char **lines; } ds_set;
typedef struct { int nsets, cur; ds_set *sets; } ds_level;
typedef struct {
    ds_level *levels;
    int nlevels, cur;   /* cur -1: nothing loaded */
    ds_filter *filters; /* one for each line of a dataset: as many as the longest dataset has */
    int nfilters;
} dsbank;

static void dsbank_free_tables(dsbank *d)
{
    for (int l = 0; l < d->nlevels; l++) {
        for (int s = 0; s < d->levels[l].nsets; s++) {
            for (int k = 0; k < d->levels[l].sets[s].nlines; k++) free(d->levels[l].sets[s].lines[k]);
            free(d->levels[l].sets[s].lines);
        }
        free(d->levels[l].sets);
    }
    free(d->levels);
    free(d->filters);
    d->levels = NULL;
    d->filters = NULL;
    d->nlevels = d->nfilters = 0;
    d->cur = -1;
}

/* RDatasetBank::play_load. The engine reads the text in passes (levels, then each level's datasets, then
 * each dataset's lines); in one pass here, with the same results: a line holding the comment marker is
 * skipped, the end-of-level marker ("&&") is looked for before the end-of-dataset one ("&"), lines after
 * a level's last "&" and levels after the last "&&" are dropped, and every other non-empty line is a
 * field. Directives (comment=, endOfDataset=, endOfLevel=, defaultFilter=, lineFilter n parse "...")
 * are matched anywhere in a line, before the markers. */
static void dsbank_parse(dsbank *d, const char *text, size_t size)
{
    char comment[80] = ";", end_set[80] = "&", end_level[80] = "&&", deflt[80] = "parse \" \"";
    struct { int n; char spec[80]; } lf[32];
    int nlf = 0, run = 0, maxlines = 0;
    const char *p = text, *end = text + size;
    ds_level lv = { 0, 0, NULL };
    ds_set cur = { 0, NULL };

    dsbank_free_tables(d);
    while (p < end) {
        char line[1024];
        size_t k = 0;
        const char *eq;
        while (p < end && *p != '\r' && *p != '\n') { if (k + 1 < sizeof line) line[k++] = *p; p++; }
        line[k] = 0;
        while (p < end && (*p == '\r' || *p == '\n')) p++;  /* text_CopyLine skips the line breaks */
        eq = strchr(line, '=');
        if (strstr(line, "comment") && eq) { snprintf(comment, sizeof comment, "%s", eq + 1); continue; }
        if (strstr(line, "endOfDataset") && eq) { snprintf(end_set, sizeof end_set, "%s", eq + 1); continue; }
        if (strstr(line, "endOfLevel") && eq) { snprintf(end_level, sizeof end_level, "%s", eq + 1); continue; }
        if (strstr(line, "defaultFilter") && eq) { snprintf(deflt, sizeof deflt, "%s", eq + 1); continue; }
        if (strstr(line, "lineFilter")) {
            int n = 0;
            char word[80] = "";
            if (sscanf(line, "lineFilter %d %79s", &n, word) >= 1 && nlf < 32) {
                lf[nlf].n = n;
                snprintf(lf[nlf].spec, sizeof lf[nlf].spec, "%s", strcmp(word, "parse") == 0 ? strstr(line, "parse") : "");
                nlf++;
            }
            continue;
        }
        if (comment[0] && strstr(line, comment)) continue;
        if (end_level[0] && strstr(line, end_level)) {
            /* the level ends; lines since its last dataset are dropped */
            for (int i = 0; i < cur.nlines; i++) free(cur.lines[i]);
            free(cur.lines);
            cur.nlines = 0;
            cur.lines = NULL;
            d->levels = realloc(d->levels, (size_t)(d->nlevels + 1) * sizeof *d->levels);
            d->levels[d->nlevels++] = lv;
            memset(&lv, 0, sizeof lv);
            continue;
        }
        if (end_set[0] && strstr(line, end_set)) {
            if (run > maxlines) maxlines = run;
            run = 0;
            lv.sets = realloc(lv.sets, (size_t)(lv.nsets + 1) * sizeof *lv.sets);
            lv.sets[lv.nsets++] = cur;
            cur.nlines = 0;
            cur.lines = NULL;
            continue;
        }
        if (!line[0]) continue;
        run++;  /* the engine's first pass counts lines from one "&" to the next, across "&&" */
        cur.lines = realloc(cur.lines, (size_t)(cur.nlines + 1) * sizeof *cur.lines);
        cur.lines[cur.nlines++] = strdup(line);
    }
    for (int i = 0; i < cur.nlines; i++) free(cur.lines[i]);
    free(cur.lines);
    for (int s = 0; s < lv.nsets; s++) {
        for (int i = 0; i < lv.sets[s].nlines; i++) free(lv.sets[s].lines[i]);
        free(lv.sets[s].lines);
    }
    free(lv.sets);
    if (d->nlevels < 1) return;
    d->nfilters = maxlines;
    d->filters = calloc((size_t)(maxlines > 0 ? maxlines : 1), sizeof *d->filters);
    for (int i = 0; i < maxlines; i++) filter_parse(&d->filters[i], deflt);
    for (int i = 0; i < nlf; i++)
        if (lf[i].n >= 1 && lf[i].n <= maxlines) filter_parse(&d->filters[lf[i].n - 1], lf[i].spec);
    d->cur = 0;
}

static ds_set *dsbank_cur_set(dsbank *d)
{
    ds_level *l;
    if (d->cur < 0 || d->cur >= d->nlevels) return NULL;
    l = &d->levels[d->cur];
    return l->cur >= 0 && l->cur < l->nsets ? &l->sets[l->cur] : NULL;
}

/* an optional level argument (from 1); -1 when it is given but out of range */
static int dsbank_level_arg(dsbank *d, int argc, const value *argv, int k)
{
    char b[24];
    int l;
    if (k >= argc || argv[k].t == VAL_NONE || !val_text(&argv[k], b, sizeof b)[0]) return d->cur;
    l = (int)val_num(&argv[k]) - 1;
    return l >= 0 && l < d->nlevels ? l : -1;
}

static int dsbank_create(vm *v, vm_obj *o, int argc, const value *argv)
{
    dsbank *d = calloc(1, sizeof *d);
    (void)v; (void)argc; (void)argv;
    d->cur = -1;
    o->data = d;
    return 0;
}

static void dsbank_destroy(vm *v, vm_obj *o)
{
    (void)v;
    if (o->data) { dsbank_free_tables(o->data); free(o->data); }
    o->data = NULL;
}

static int dsbank_play(vm *v, vm_obj *o, const char *m, int argc, const value *argv)
{
    dsbank *d = o->data;
    char b[64], t[16];
    (void)v;
    if (!d) return VM_OK;
    if (strcmp(m, "load") == 0) {
        /* load "file", or load id type (a resource, through datasetBank's resource loader) */
        size_t size = 0;
        void *data;
        const char *type = arg_text(argc, argv, 1, t, sizeof t);
        if (type[0]) data = load_res(type, arg_int(argc, argv, 0, 0), &size);
        else { data = read_data_file(arg_text(argc, argv, 0, b, sizeof b)); size = data ? strlen(data) : 0; }
        if (!data) { vm_log("natives: RDatasetBank: cannot load %s\n", arg_text(argc, argv, 0, b, sizeof b)); return VM_OK; }
        dsbank_parse(d, data, size);
        free(data);
        return VM_OK;
    }
    if (strcmp(m, "incrementDataset") == 0) {
        int l = dsbank_level_arg(d, argc, argv, 0);
        if (d->cur < 0 || l < 0) return VM_OK;
        if (++d->levels[l].cur == d->levels[l].nsets) d->levels[l].cur = 0;
        return VM_OK;
    }
    return VM_UNKNOWN;
}

static int dsbank_set(vm *v, vm_obj *o, const char *p, const value *val)
{
    dsbank *d = o->data;
    const value *ex;
    int nex = vm_set_extra(v, &ex), k = (int)val_num(val) - 1;
    if (!d) return VM_OK;
    if (strcmp(p, "currentLevel") == 0) { if (k >= 0 && k < d->nlevels) d->cur = k; return VM_OK; }
    if (strcmp(p, "currentDataset") == 0) {
        /* set currentDataset n [level] */
        int l = dsbank_level_arg(d, nex, ex, 0);
        if (d->cur < 0 || l < 0) return VM_OK;
        if (k >= 0 && k < d->levels[l].nsets) d->levels[l].cur = k;
        return VM_OK;
    }
    return VM_UNKNOWN;
}

static int dsbank_get(vm *v, vm_obj *o, const char *p, int argc, const value *argv, value *out)
{
    dsbank *d = o->data;
    ds_set *s;
    char b[24];
    (void)v;
    if (!d) { val_str(out, ""); return VM_OK; }
    s = dsbank_cur_set(d);
    if (strcmp(p, "isDataLoaded") == 0) { val_int(out, d->cur != -1); return VM_OK; }
    if (strcmp(p, "numLevels") == 0) { val_int(out, d->nlevels); return VM_OK; }
    if (strcmp(p, "currentLevel") == 0) { val_int(out, d->cur + 1); return VM_OK; }
    if (strcmp(p, "numLines") == 0) { if (s) val_int(out, s->nlines); else val_str(out, ""); return VM_OK; }
    if (strcmp(p, "currentDataset") == 0 || strcmp(p, "numDatasets") == 0) {
        int l = dsbank_level_arg(d, argc, argv, 0);
        if (d->cur < 0 || l < 0) val_str(out, "");
        else val_int(out, p[0] == 'c' ? d->levels[l].cur + 1 : d->levels[l].nsets);
        return VM_OK;
    }
    if (strcmp(p, "data") == 0 || strcmp(p, "numFields") == 0) {
        int line = arg_int(argc, argv, 0, 0) - 1;
        const char *word = arg_text(argc, argv, 1, b, sizeof b);
        if (!s || line < 0 || line >= s->nlines) { val_str(out, ""); return VM_OK; }
        if (p[0] == 'n') { val_int(out, line < d->nfilters ? filter_count(&d->filters[line], s->lines[line]) : 1); return VM_OK; }
        if (!word[0]) { val_auto(out, s->lines[line]); return VM_OK; }
        {
            char w[0x50];
            if (line < d->nfilters) filter_word(&d->filters[line], s->lines[line], atoi(word), w, sizeof w);
            else w[0] = 0;
            val_auto(out, w);
        }
        return VM_OK;
    }
    return VM_UNKNOWN;
}

static const vm_class c_dsbank = { "RDatasetBank", dsbank_create, dsbank_destroy, dsbank_play, dsbank_set, dsbank_get, NULL };
