#include "vm.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define VAL_INIT { VAL_NONE, 0, 0, NULL, NULL }

static void default_log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
}
void (*vm_log)(const char *fmt, ...) = default_log;

/* ---------------------------------------------------------------- values */

void val_free(value *x)
{
    if (x->t == VAL_STR) free(x->s);
    memset(x, 0, sizeof *x);
    x->t = VAL_NONE;
}

void val_int(value *x, int32_t i) { val_free(x); x->t = VAL_INT; x->i = i; x->f = i; }
static void val_flt(value *x, double f) { val_free(x); x->t = VAL_FLT; x->f = f; x->i = (int32_t)f; }
void val_obj(value *x, vm_obj *o) { val_free(x); x->t = VAL_OBJ; x->o = o; }

void val_str(value *x, const char *s)
{
    char *c = strdup(s ? s : "");
    val_free(x);
    x->t = VAL_STR;
    x->s = c;
}

void val_copy(value *dst, const value *src)
{
    if (dst == src) return;
    if (src->t == VAL_STR) { val_str(dst, src->s); return; }
    val_free(dst);
    *dst = *src;
}

static int is_num(const value *x)
{
    /* YVariable::set(char *): text starting with a digit, '.', '-' or '+' is also a number (the value
     * sscanf reads from its start), and YVariable::operate does arithmetic on it */
    if (x->t == VAL_STR && x->s) {
        char c = x->s[0];
        return (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '+';
    }
    return x->t == VAL_INT || x->t == VAL_FLT;
}

double val_num(const value *x)
{
    switch (x->t) {
    case VAL_INT: return x->i;
    case VAL_FLT: return x->f;
    case VAL_STR: return atof(x->s);
    case VAL_OBJ: return x->o ? x->o->id : 0;
    default: return 0;
    }
}

const char *val_text(const value *x, char *buf, size_t n)
{
    switch (x->t) {
    case VAL_STR: return x->s;
    case VAL_INT: snprintf(buf, n, "%ld", (long)x->i); return buf;
    case VAL_FLT: snprintf(buf, n, "%g", x->f); return buf;
    case VAL_OBJ: snprintf(buf, n, "<%s #%d>", x->o ? x->o->class_name : "?", x->o ? x->o->id : 0); return buf;
    default: return "";
    }
}

/* a number if the text is one ("12", "-3", "4.5"), as the engine's compiler types literals */
static void val_from_text(value *x, const char *s)
{
    char *end;
    if (s && *s) {
        long l = strtol(s, &end, 10);
        if (*end == 0) { val_int(x, (int32_t)l); return; }
        double d = strtod(s, &end);
        if (*end == 0) { val_flt(x, d); return; }
    }
    val_str(x, s);
}

/* what does not begin with a "0" is true, an unset variable (its name) and any other text too [executeStatement, 0xc] */
static int truthy(const value *x)
{
    double d;
    if (x->t == VAL_STR) return x->s[0] != '0';
    if (!is_num(x)) return 1;
    d = val_num(x);
    return d < 0 || d >= 1;
}

/* ---------------------------------------------------------------- variables (YHeap) */

typedef struct { char *name; value val; int count; } var;  /* count: array size (elements name.1 ..) */

#define MAX_CLASSES  96
#define MAX_COMMANDS 128
#define MAX_FRAMES   64

typedef struct { int ret_pc; int interrupt; int call_stmt; } frame;  /* call_stmt: the calling "call" statement, or -1 */

struct vm {
    mps_script s;
    char script_name[64];
    var *vars;
    int nvars, cap;
    var **symvar;         /* identifier symbols bound to their variable */
    const vm_class *classes[MAX_CLASSES];
    int nclasses;
    struct { const char *name; vm_command_fn fn; } commands[MAX_COMMANDS];
    int ncommands;
    vm_obj *objects;
    int next_obj_id;
    /* the main thread */
    int pc, state, entering, cond;
    uint32_t wake_ms;
    frame stack[MAX_FRAMES];
    int sp;
    struct for_loop { int cur, to, step; } *loops;  /* by the pc of the loop's test */
    char *relay;
    int quit;             /* the script said "quit": leave the game */
    /* events waiting to run (vm_post_event) */
    struct { char *proc; vm_obj *receiver; int has_result, result; } events[64];
    int nevents;
    vm_stats stats;
    /* the extra words of the "set" being run (vm_set_extra) */
    const value *set_argv;
    int set_argc;
    /* names already reported as unknown, so each is logged once */
    char *reported[256];
    int nreported;
};

static unsigned hash(const char *s) { unsigned h = 2166136261u; while (*s) h = (h ^ (uint8_t)*s++) * 16777619u; return h; }

static var *var_find(vm *v, const char *name, int create)
{
    unsigned h;
    if (v->cap == 0 || (create && v->nvars * 2 >= v->cap)) {
        /* grow and rehash */
        int ncap = v->cap ? v->cap * 2 : 1024;
        var *nv = calloc((size_t)ncap, sizeof *nv);
        if (!nv) return NULL;
        for (int i = 0; i < v->cap; i++)
            if (v->vars[i].name) {
                unsigned k = hash(v->vars[i].name) & (unsigned)(ncap - 1);
                while (nv[k].name) k = (k + 1) & (unsigned)(ncap - 1);
                nv[k] = v->vars[i];
            }
        free(v->vars);
        v->vars = nv;
        v->cap = ncap;
        if (v->symvar) memset(v->symvar, 0, (size_t)v->s.nsyms * sizeof *v->symvar);  /* pointers moved */
    }
    h = hash(name) & (unsigned)(v->cap - 1);
    while (v->vars[h].name) {
        if (strcmp(v->vars[h].name, name) == 0) return &v->vars[h];
        h = (h + 1) & (unsigned)(v->cap - 1);
    }
    if (!create) return NULL;
    v->vars[h].name = strdup(name);
    v->vars[h].val.t = VAL_NONE;
    v->nvars++;
    return &v->vars[h];
}

const value *vm_var_get(vm *v, const char *name)
{
    var *x = var_find(v, name, 0);
    return x ? &x->val : NULL;
}

/* keeps array sizes: setting "a.5" makes a's size at least 5 */
static void note_element(vm *v, const char *name)
{
    const char *dot = strrchr(name, '.');
    char base[128];
    long k;
    char *end;
    if (!dot || dot == name || (size_t)(dot - name) >= sizeof base) return;
    k = strtol(dot + 1, &end, 10);
    if (*end || k <= 0) return;
    memcpy(base, name, (size_t)(dot - name));
    base[dot - name] = 0;
    var *b = var_find(v, base, 1);
    if (b && b->count < k) b->count = (int)k;
}

void vm_var_set(vm *v, const char *name, const value *x)
{
    var *d = var_find(v, name, 1);
    if (!d) return;
    val_copy(&d->val, x);
    note_element(v, name);
}

static void report_once(vm *v, const char *what, const char *name)
{
    char key[160];
    snprintf(key, sizeof key, "%s %s", what, name);
    for (int i = 0; i < v->nreported; i++)
        if (strcmp(v->reported[i], key) == 0) return;
    if (v->nreported < 256) v->reported[v->nreported++] = strdup(key);
    vm_log("vm: %s: %s\n", what, name);
}

/* ---------------------------------------------------------------- symbols to values */

static const mps_symbol *sym(vm *v, int i) { return (i >= 0 && i < v->s.nsyms) ? &v->s.syms[i] : NULL; }
static const char *sym_name(vm *v, int i) { const mps_symbol *y = sym(v, i); return y && y->name ? y->name : "?"; }

static void eval(vm *v, int i, value *out);
static void eval_named(vm *v, int i, value *out);

static uint32_t random_state = 1;
static uint32_t random_next(void) { random_state = random_state * 1103515245u + 12345u; return random_state >> 8; }

/* The variable a symbol names: identifiers by their text; paths (kind 2, "charHelp.i") by substituting
 * each non-numeric component after the base with the value of the next operand. */
static void lvalue_name(vm *v, int i, char *buf, size_t n)
{
    const mps_symbol *y = sym(v, i);
    if (!y || !y->name) { snprintf(buf, n, "?%d", i); return; }
    if ((y->kind == SYM_PATH || y->kind == SYM_INDEXED) && y->operands) {
        const char *p = y->name, *dot = strchr(p, '.');
        size_t len = dot ? (size_t)(dot - p) : strlen(p);
        int op = 0;
        if (len >= n) len = n - 1;
        memcpy(buf, p, len);
        buf[len] = 0;
        while (dot) {
            const char *comp = dot + 1, *next = strchr(comp, '.');
            size_t clen = next ? (size_t)(next - comp) : strlen(comp);
            char part[96], tmp[32];
            int numeric = clen > 0;
            for (size_t k = 0; k < clen; k++) if (comp[k] < '0' || comp[k] > '9') numeric = 0;
            if (numeric || op >= y->noperands) {
                snprintf(part, sizeof part, "%.*s", (int)clen, comp);
            } else {
                value x = VAL_INIT;
                eval_named(v, y->operands[op++], &x);  /* "relay signin.mps" */
                snprintf(part, sizeof part, "%s", val_text(&x, tmp, sizeof tmp));
                val_free(&x);
            }
            size_t have = strlen(buf);
            snprintf(buf + have, n - have, ".%s", part);
            dot = next;
        }
        return;
    }
    snprintf(buf, n, "%s", y->name);
}

static var *sym_var(vm *v, int i, int create)
{
    const mps_symbol *y = sym(v, i);
    char name[160];
    if (!y) return NULL;
    if (y->kind == SYM_IDENT) {
        if (!v->symvar[i]) v->symvar[i] = var_find(v, y->name ? y->name : "?", create);
        return v->symvar[i];
    }
    lvalue_name(v, i, name, sizeof name);
    return var_find(v, name, create);
}

/* operate: the engine's YVariable::operate. `a` is the left operand, `b` the right. */
static void operate(vm *v, value *out, char op, const value *a, const value *b)
{
    char ta[64], tb[64];
    int num = is_num(a) && is_num(b);
    if (!num && strchr("-*/\\%^", op) && op) {
        /* arithmetic on text is a script error in the engine (error 7); the result stays 0 */
        if (!(op == '-' && b->t == VAL_NONE && is_num(a))) {
            v->stats.errors++;
            report_once(v, "arithmetic on text with operator", (char[]){ op, 0 });
            val_int(out, 0);
            return;
        }
    }
    double x = val_num(a), y = val_num(b);
    const char *sa = val_text(a, ta, sizeof ta), *sb = val_text(b, tb, sizeof tb);
    int both_int = a->t != VAL_FLT && b->t != VAL_FLT && x == (double)(int32_t)x && y == (double)(int32_t)y;
    switch (op) {
    case '+':
        if (num) { if (both_int) val_int(out, (int32_t)(x + y)); else val_flt(out, x + y); return; }
        {
            /* text: left then right */
            size_t la = strlen(sa), lb = strlen(sb);
            char *c = malloc(la + lb + 1);
            memcpy(c, sa, la);
            memcpy(c + la, sb, lb + 1);
            val_str(out, c);
            free(c);
        }
        return;
    case '-': if (both_int) val_int(out, (int32_t)(x - y)); else val_flt(out, x - y); return;
    case '*': if (both_int) val_int(out, (int32_t)(x * y)); else val_flt(out, x * y); return;
    case '/':
        if (y * y < 1e-8) { v->stats.errors++; val_int(out, 0); return; }
        val_flt(out, x / y);
        return;
    case '\\':
    case '%':
        if ((int32_t)y == 0) { v->stats.errors++; val_int(out, 0); return; }
        val_int(out, op == '%' ? (int32_t)x % (int32_t)y : (int32_t)x / (int32_t)y);
        return;
    case '^': {
        double r = 1;
        for (int k = 0; k < (int)y && k < 64; k++) r *= x;
        val_flt(out, r);
        return;
    }
    case '=':
        if (a->t == VAL_OBJ || b->t == VAL_OBJ) { val_int(out, a->t == b->t && a->o == b->o); return; }
        val_int(out, num ? x == y : strcmp(sa, sb) == 0);
        return;
    case '#':
        if (a->t == VAL_OBJ || b->t == VAL_OBJ) { val_int(out, !(a->t == b->t && a->o == b->o)); return; }
        val_int(out, num ? x != y : strcmp(sa, sb) != 0);
        return;
    case '<': val_int(out, num ? x < y : strcmp(sa, sb) < 0); return;
    case '>': val_int(out, num ? x > y : strcmp(sa, sb) > 0); return;
    case '@': {
        /* position of a in b, 1-based; 0 if absent (key@"[abc...", "+"@spchString) */
        const char *f = strstr(sb, sa);
        val_int(out, f ? (int32_t)(f - sb) + 1 : 0);
        return;
    }
    default:
        report_once(v, "unknown operator", (char[]){ op, 0 });
        val_int(out, 0);
    }
}

/* The value of a text read as an expression (YHeap::polish, then the evaluation): the operators in three
 * tiers, + - < > = # before * / \\ % @ ^ before the unary ~ $, each tier from left to right; nothing to the
 * left of an operator is 0; a leaf is a number, a quoted text or a variable's name. */
static void eval_text(vm *v, const char *s, int n, int depth, value *out)
{
    static const char *const tier[3] = { "+-<>=#", "*/\\%@^", "~$" };
    if (n <= 0) { val_int(out, 0); return; }
    if (depth > 32) { v->stats.errors++; val_int(out, 0); return; }
    for (int t = 0; t < 3; t++) {
        int at = -1, nest = 0;
        char quote = 0;
        for (int i = 0; i < n; i++) {
            char c = s[i];
            if (c == '"' || c == '\'') { if (!quote) quote = c; else if (quote == c) quote = 0; }
            else if (c == '(') nest++;
            else if (c == ')') nest--;
            else if (!quote && !nest && c && strchr(tier[t], c) && (t < 2 || at < 0)) at = i;
        }
        if (at < 0) continue;
        value a = VAL_INIT, b = VAL_INIT;
        char tmp[64];
        eval_text(v, s + at + 1, n - at - 1, depth + 1, &b);
        if (t < 2) {
            eval_text(v, s, at, depth + 1, &a);
            operate(v, out, s[at], &a, &b);
        } else {
            const char *x = val_text(&b, tmp, sizeof tmp);
            if (s[at] == '~') val_int(out, (int32_t)strlen(x));
            else eval_text(v, x, (int)strlen(x), depth + 1, out);
        }
        val_free(&a);
        val_free(&b);
        return;
    }
    if (s[0] == '(' && s[n - 1] == ')') { eval_text(v, s + 1, n - 2, depth + 1, out); return; }
    {
        char *c = malloc((size_t)n + 1), *end;
        double f;
        memcpy(c, s, (size_t)n);
        c[n] = 0;
        f = strtod(c, &end);
        if (n >= 2 && c[0] == '"' && c[n - 1] == '"') { c[n - 1] = 0; val_str(out, c + 1); }
        else if (end != c && !*end) { if (f == (double)(int32_t)f && !strchr(c, '.')) val_int(out, (int32_t)f); else val_flt(out, f); }
        else {
            const value *x = vm_var_get(v, c);
            if (x) val_copy(out, x); else val_int(out, 0);
        }
        free(c);
    }
}

/* the value of symbol i in an expression or as an argument: that of an unset variable is its own name
 * (YVariable::value), which scripts test for: kList.i#("kList."+i) */
static void eval_named(vm *v, int i, value *out)
{
    const mps_symbol *y = sym(v, i);
    char name[160];
    eval(v, i, out);
    if (out->t != VAL_NONE || !y || !y->name || y->kind == SYM_LITERAL || y->kind == SYM_EXPR || strchr(y->name, '|')) return;
    lvalue_name(v, i, name, sizeof name);
    val_str(out, name);
}

/* pevaluate: walks the template. "s<op>" evaluates a child, then (unless the operator is unary: ~ $)
 * a second child, and the result is second <op> first; 't' takes operands from the end of the list;
 * 'z' is 0. */
static void pevaluate(vm *v, const mps_symbol *y, const char **tp, int *next_op, value *out)
{
    char c = **tp;
    if (c == 'z') { (*tp)++; val_int(out, 0); return; }
    if (c == 't') {
        (*tp)++;
        (*next_op)--;
        if (*next_op < 0 || *next_op >= y->noperands) { val_int(out, 0); return; }
        eval_named(v, y->operands[*next_op], out);
        return;
    }
    if (c != 's' || !(*tp)[1]) { val_int(out, 0); if (c) (*tp)++; return; }
    char op = (*tp)[1];
    value first = VAL_INIT, second = VAL_INIT;
    *tp += 2;
    pevaluate(v, y, tp, next_op, &first);
    if (op == '~') {
        /* size: an array's element count, else the length of the text */
        var *arr = NULL;
        char tmp[64];
        if (y->noperands > 0) arr = sym_var(v, y->operands[*next_op < y->noperands ? *next_op : 0], 0);
        if (arr && arr->count > 0) val_int(out, arr->count);
        else val_int(out, (int32_t)strlen(val_text(&first, tmp, sizeof tmp)));
    } else if (op == '$') {
        /* the text read as an expression */
        char tmp[64];
        const char *x = val_text(&first, tmp, sizeof tmp);
        eval_text(v, x, (int)strlen(x), 0, out);
    } else {
        pevaluate(v, y, tp, next_op, &second);
        operate(v, out, op, &second, &first);
    }
    val_free(&first);
    val_free(&second);
}

/* the value of symbol i */
/* a part of a "|" name: a number as written, or a variable's value */
static void slice_part(vm *v, const char *p, size_t len, value *out)
{
    char name[96];
    size_t k = 0;
    int numeric = len > 0;
    snprintf(name, sizeof name, "%.*s", (int)len, p);
    for (k = 0; name[k]; k++) if ((name[k] < '0' || name[k] > '9') && !(k == 0 && name[k] == '-')) numeric = 0;
    if (numeric) { val_int(out, atoi(name)); return; }
    if (k >= 2 && name[0] == '"' && name[k - 1] == '"') { name[k - 1] = 0; val_str(out, name + 1); return; }  /* "text"|n|m */
    {
        var *x = var_find(v, name, 0);
        if (x && x->val.t != VAL_NONE) val_copy(out, &x->val);
        else val_free(out);
    }
}

/* YVariable kind 3, a name with "|" (YVariable::classify, YVariable::value): text|n is the text from its
 * n-th character (from 1), text|n|m is m characters from the n-th, text||m the last m characters */
static void eval_slice(vm *v, const char *name, value *out)
{
    const char *b1 = strchr(name, '|'), *b2 = b1 ? strchr(b1 + 1, '|') : NULL;
    value base = VAL_INIT, a = VAL_INIT, b = VAL_INIT;
    char tb[256], *res;
    const char *s;
    int len, start, count;
    slice_part(v, name, (size_t)(b1 - name), &base);
    s = val_text(&base, tb, sizeof tb);
    len = (int)strlen(s);
    if (!b2) {
        slice_part(v, b1 + 1, strlen(b1 + 1), &a);
        start = (int)val_num(&a);
        if (len < start) val_str(out, "");
        else val_str(out, s + (start > 1 ? start - 1 : 0));
    } else {
        slice_part(v, b2 + 1, strlen(b2 + 1), &b);
        count = (int)val_num(&b);
        if (count < 0) count = 0;
        if (count > len) count = len;
        if (b2 == b1 + 1) {
            val_str(out, s + (len - count));
        } else {
            slice_part(v, b1 + 1, (size_t)(b2 - b1 - 1), &a);
            start = (int)val_num(&a);
            if (len < start) { val_str(out, ""); goto done; }
            start = start < 2 ? 0 : start - 1;
            if (len < count + start) count = len - start;
            res = malloc((size_t)count + 1);
            memcpy(res, s + start, (size_t)count);
            res[count] = 0;
            val_str(out, res);
            free(res);
        }
    }
done:
    val_free(&base);
    val_free(&a);
    val_free(&b);
}

static void eval(vm *v, int i, value *out)
{
    const mps_symbol *y = sym(v, i);
    if (!y) { val_int(out, 0); return; }
    if (y->kind != SYM_LITERAL && y->kind != SYM_EXPR && y->name && strchr(y->name, '|')) { eval_slice(v, y->name, out); return; }
    switch (y->kind) {
    case SYM_LITERAL:
        if (y->type == SYMT_INT) val_int(out, y->ival);
        else if (y->type == SYMT_FLOAT) val_flt(out, y->fval);
        else {
            /* string literal: the source text without its quotes */
            const char *n = y->name ? y->name : "";
            size_t len = strlen(n);
            if (n[0] == '?') { val_int(out, (int)(random_next() % 10)); return; }  /* "i=?%5": a random digit */
            if (len >= 2 && n[0] == '"' && n[len - 1] == '"') {
                char *c = malloc(len - 1);
                memcpy(c, n + 1, len - 2);
                c[len - 2] = 0;
                val_str(out, c);
                free(c);
            } else {
                val_str(out, n);
            }
        }
        return;
    case SYM_EXPR: {
        const char *t = y->postfix ? y->postfix : "";
        int next_op = y->noperands;
        pevaluate(v, y, &t, &next_op, out);
        return;
    }
    default: {
        var *x;
        if (y->name && y->name[0] == '?') { val_int(out, (int)(random_next() % 10)); return; }
        if (y->proc_pc >= 0) { val_str(out, y->name); return; }  /* a procedure passes as its name */
        x = sym_var(v, i, 0);
        if (x && x->val.t != VAL_NONE) { val_copy(out, &x->val); return; }
        val_free(out);  /* unset: VAL_NONE */
        return;
    }
    }
}

/* ---------------------------------------------------------------- objects and natives */

static const vm_class *find_class(vm *v, const char *name)
{
    for (int i = 0; i < v->nclasses; i++)
        if (strcmp(v->classes[i]->name, name) == 0) return v->classes[i];
    /* NEST.mps also writes "Ranimation" */
    for (int i = 0; i < v->nclasses; i++)
        if (strcasecmp(v->classes[i]->name, name) == 0) return v->classes[i];
    return NULL;
}

static vm_command_fn find_command(vm *v, const char *name)
{
    for (int i = 0; i < v->ncommands; i++)
        if (strcmp(v->commands[i].name, name) == 0) return v->commands[i].fn;
    return NULL;
}

/* class names are R + a capitalised word (RAnimation, RQueue ...); RESULT, all capitals, is not one */
static int looks_like_class(const char *n)
{
    if (n[0] != 'R' || n[1] < 'A' || n[1] > 'Z') return 0;
    for (const char *p = n + 2; *p; p++) if (*p >= 'a' && *p <= 'z') return 1;
    return 0;
}

static int find_proc(vm *v, const char *name)
{
    for (int i = 3; i < v->s.nsyms; i++)
        if (v->s.syms[i].proc_pc >= 0 && v->s.syms[i].name && strcmp(v->s.syms[i].name, name) == 0) return i;
    return -1;
}

static vm_obj *new_object(vm *v, const char *class_name, int argc, const value *argv)
{
    vm_obj *o = calloc(1, sizeof *o);
    o->class_name = strdup(class_name);
    o->id = ++v->next_obj_id;
    o->cls = find_class(v, class_name);
    o->next = v->objects;
    v->objects = o;
    if (o->cls) {
        /* a registered class with no create hook needs no arguments (RResourcePort !, RWorldPort !) */
        v->stats.native_calls++;
        if (o->cls->create) o->cls->create(v, o, argc, argv);
    } else {
        v->stats.stub_calls++;
        report_once(v, "stub class", class_name);
    }
    return o;
}

/* properties of stub objects live in variables named "#<id>.<prop>" */
static void stub_prop_name(char *buf, size_t n, const vm_obj *o, const char *prop) { snprintf(buf, n, "#%d.%s", o->id, prop); }

/* a member named by a string literal ("set character.i "movable" kFalse" in ICLUE2): the engine reads the
 * word as text, so the quotes are not part of the name */
static const char *member_name(const char *s, char *buf, size_t n)
{
    size_t len = strlen(s);
    if (len >= 2 && s[0] == '"' && s[len - 1] == '"' && len - 1 <= n) {
        memcpy(buf, s + 1, len - 2);
        buf[len - 2] = 0;
        return buf;
    }
    return s;
}

static void do_play(vm *v, vm_obj *o, const char *method, int argc, const value *argv)
{
    char key[96], mb[64];
    if (o->dead) return;
    method = member_name(method, mb, sizeof mb);
    if (o->cls && o->cls->play && o->cls->play(v, o, method, argc, argv) == VM_OK) { v->stats.native_calls++; return; }
    snprintf(key, sizeof key, "%s.%s", o->class_name, method);
    v->stats.stub_calls++;
    report_once(v, "stub method", key);
}

static void do_set(vm *v, vm_obj *o, const char *prop, const value *val)
{
    char name[96], pb[64];
    int r = VM_UNKNOWN;
    if (o->dead) return;
    prop = member_name(prop, pb, sizeof pb);
    if (o->cls && o->cls->set) r = o->cls->set(v, o, prop, val);
    if (r == VM_OK) { v->stats.native_calls++; return; }
    if (r == VM_UNKNOWN) {
        snprintf(name, sizeof name, "%s.%s", o->class_name, prop);
        v->stats.stub_calls++;
        report_once(v, "stub property set", name);
    } else {
        v->stats.native_calls++;
    }
    stub_prop_name(name, sizeof name, o, prop);
    vm_var_set(v, name, val);
}

static void do_get(vm *v, vm_obj *o, const char *prop, int argc, const value *argv, value *out)
{
    char name[96], pb[64];
    int r = VM_UNKNOWN;
    if (o->dead) { val_int(out, 0); return; }
    prop = member_name(prop, pb, sizeof pb);
    /* OMScriptableObject's name: the variable the object was made in (eAnswerDropped slices it) */
    if (strcmp(prop, "name") == 0) { val_str(out, o->var_name ? o->var_name : ""); v->stats.native_calls++; return; }
    if (o->cls && o->cls->get) r = o->cls->get(v, o, prop, argc, argv, out);
    if (r == VM_OK) { v->stats.native_calls++; return; }
    if (r == VM_UNKNOWN) {
        snprintf(name, sizeof name, "%s.%s", o->class_name, prop);
        v->stats.stub_calls++;
        report_once(v, "stub property get", name);
    } else {
        v->stats.native_calls++;
    }
    stub_prop_name(name, sizeof name, o, prop);
    const value *x = vm_var_get(v, name);
    if (x) val_copy(out, x); else val_int(out, 0);
}

void vm_obj_set(vm *v, vm_obj *o, const char *prop, const value *val)
{
    const value *sa = v->set_argv;
    int sn = v->set_argc;
    if (!o) return;
    v->set_argv = NULL;  /* a set made by the engine (PropertyAction) has no extra words */
    v->set_argc = 0;
    do_set(v, o, prop, val);
    v->set_argv = sa;
    v->set_argc = sn;
}

void vm_obj_set_words(vm *v, vm_obj *o, const char *prop, const value *val, int argc, const value *argv)
{
    const value *was = v->set_argv;
    int n = v->set_argc;
    if (!o) return;
    v->set_argv = argv;
    v->set_argc = argc;
    do_set(v, o, prop, val);
    v->set_argv = was;
    v->set_argc = n;
}

int vm_quit_wanted(const vm *v) { return v->quit; }
int vm_set_extra(vm *v, const value **argv) { *argv = v->set_argv; return v->set_argc; }
void vm_obj_play(vm *v, vm_obj *o, const char *method, int argc, const value *argv) { if (o) do_play(v, o, method, argc, argv); }

int vm_obj_prop(vm *v, vm_obj *o, const char *prop, value *out)
{
    char name[96];
    const value *x;
    if (!o || o->dead) return -1;
    stub_prop_name(name, sizeof name, o, prop);
    x = vm_var_get(v, name);
    if (!x || x->t == VAL_NONE) return -1;
    val_copy(out, x);
    return 0;
}

/* YVariable::resolveName: in "container.idx" every part after a dot is a variable (or a number) and is
 * replaced by its value, as in the script's own names. -1 if nothing changed or it doesn't fit. */
static int resolve_name(vm *v, const char *name, char *out, size_t n)
{
    const char *p = strchr(name, '.');
    size_t len;
    int changed = 0;
    if (!p || p == name || (size_t)(p - name) >= n) return -1;
    len = (size_t)(p - name);
    memcpy(out, name, len);
    while (*p == '.') {
        char part[64], tmp[64];
        size_t k = strcspn(++p, ".");
        const value *x;
        int w;
        if (k == 0 || k >= sizeof part) return -1;
        memcpy(part, p, k);
        part[k] = 0;
        p += k;
        x = vm_var_get(v, part);
        if (x && x->t != VAL_NONE && x->t != VAL_OBJ) changed = 1;
        else x = NULL;
        w = snprintf(out + len, n - len, ".%s", x ? val_text(x, tmp, sizeof tmp) : part);
        if (w < 0 || (size_t)w >= n - len) return -1;
        len += (size_t)w;
    }
    return changed ? 0 : -1;
}

vm_obj *vm_find_object(vm *v, const char *var_name)
{
    const value *x = vm_var_get(v, var_name);
    char full[128];
    if ((!x || x->t == VAL_NONE) && resolve_name(v, var_name, full, sizeof full) == 0) x = vm_var_get(v, full);
    return x && x->t == VAL_OBJ && x->o && !x->o->dead ? x->o : NULL;
}

/* "a=b" with b an object: the class's copy (copy constructor + OMScriptableObject::sobClone, which
 * brings the script properties along: event handlers, userData). A class with no copy hook shares. */
static vm_obj *copy_object(vm *v, vm_obj *src)
{
    vm_obj *o;
    char prefix[24];
    size_t pl;
    int nprops = 0;
    struct { char *name; value val; } *props;
    if (!src || src->dead) return src;
    if (!src->cls || !src->cls->copy) {
        report_once(v, "copy of an object with no copy hook (shared)", src->class_name);
        return src;
    }
    o = calloc(1, sizeof *o);
    o->class_name = strdup(src->class_name);
    o->id = ++v->next_obj_id;
    o->cls = src->cls;
    o->next = v->objects;
    v->objects = o;
    v->stats.native_calls++;
    src->cls->copy(v, o, src);
    /* collect first: setting variables may grow the table */
    pl = (size_t)snprintf(prefix, sizeof prefix, "#%d.", src->id);
    props = calloc((size_t)v->nvars + 1, sizeof *props);
    for (int i = 0; i < v->cap; i++)
        if (v->vars[i].name && strncmp(v->vars[i].name, prefix, pl) == 0 && v->vars[i].val.t != VAL_NONE) {
            props[nprops].name = strdup(v->vars[i].name + pl);
            props[nprops].val.t = VAL_NONE;
            val_copy(&props[nprops].val, &v->vars[i].val);
            nprops++;
        }
    for (int i = 0; i < nprops; i++) {
        char name[96];
        stub_prop_name(name, sizeof name, o, props[i].name);
        vm_var_set(v, name, &props[i].val);
        free(props[i].name);
        val_free(&props[i].val);
    }
    free(props);
    return o;
}

static void destroy_object(vm *v, vm_obj *o)
{
    if (!o || o->dead) return;
    if (o->cls && o->cls->destroy) o->cls->destroy(v, o);
    o->dead = 1;
}

/* "drop [ name" (YThread::checkDrop): every element name.x, but not name.x.y, is unset, and the objects
 * they hold are deleted. */
static void drop_array(vm *v, int w)
{
    char base[160];
    size_t n;
    var *d;
    lvalue_name(v, w, base, sizeof base - 1);
    d = var_find(v, base, 0);
    if (d) d->count = 0;
    n = strlen(base);
    base[n++] = '.';
    base[n] = 0;
    for (int i = 0; i < v->cap; i++) {
        var *x = &v->vars[i];
        if (!x->name || strncmp(x->name, base, n) != 0 || !x->name[n] || strchr(x->name + n, '.')) continue;
        if (x->val.t == VAL_OBJ) destroy_object(v, x->val.o);
        val_free(&x->val);
    }
}

void vm_seed(uint32_t seed) { random_state = seed; }

/* RandomNumber a b [except] (Command::RandomNumber): from a to b, whichever is greater; a number that comes
 * out as the one to avoid moves on to the next, and the last to the first (worldport_RandomIndexExcept) */
static int builtin_random(vm *v, int argc, const value *argv, value *result)
{
    int lo = argc > 0 ? (int)val_num(&argv[0]) : 1, hi = argc > 1 ? (int)val_num(&argv[1]) : lo;
    (void)v;
    uint32_t r = random_next();
    if (hi < lo) { int t = lo; lo = hi; hi = t; }
    {
        int n = hi - lo + 1, k = (int)(r % (uint32_t)n);
        if (n > 1 && argc > 2 && argv[2].t != VAL_NONE && k == (int)val_num(&argv[2]) - lo) k = (k + 1) % n;
        val_int(result, lo + k);
    }
    return 0;
}

/* ---------------------------------------------------------------- lifetime */


vm *vm_new(void)
{
    vm *v = calloc(1, sizeof *v);
    vm_register_command(v, "RandomNumber", builtin_random);
    return v;
}

static void free_script(vm *v)
{
    mps_free(&v->s);
    free(v->symvar);
    free(v->loops);
    v->symvar = NULL;
    v->loops = NULL;
}

void vm_free(vm *v)
{
    if (!v) return;
    vm_reset(v, NULL);  /* objects first: their destroy hooks may still look up variables */
    free_script(v);
    for (int i = 0; i < v->cap; i++)
        if (v->vars[i].name) { free(v->vars[i].name); val_free(&v->vars[i].val); }
    free(v->vars);
    while (v->objects) {
        vm_obj *o = v->objects;
        v->objects = o->next;
        if (o->cls && o->cls->destroy) o->cls->destroy(v, o);
        free(o->class_name);
        free(o->var_name);
        free(o);
    }
    for (int i = 0; i < v->nreported; i++) free(v->reported[i]);
    for (int i = 0; i < v->nevents; i++) free(v->events[i].proc);
    free(v->relay);
    free(v);
}

void vm_register_class(vm *v, const vm_class *c) { if (v->nclasses < MAX_CLASSES) v->classes[v->nclasses++] = c; }

void vm_register_command(vm *v, const char *name, vm_command_fn fn)
{
    if (v->ncommands < MAX_COMMANDS) { v->commands[v->ncommands].name = name; v->commands[v->ncommands].fn = fn; v->ncommands++; }
}

const char *vm_relay_target(const vm *v) { return v->relay; }

void vm_reset(vm *v, const char *keep_prefix)
{
    size_t kp = keep_prefix ? strlen(keep_prefix) : 0;
    var *old = v->vars;
    int ocap = v->cap;

    for (vm_obj *o = v->objects; o; o = o->next) destroy_object(v, o);
    while (v->objects) {
        vm_obj *o = v->objects;
        v->objects = o->next;
        free(o->class_name);
        free(o->var_name);
        free(o);
    }
    for (int i = 0; i < v->nevents; i++) free(v->events[i].proc);
    v->nevents = 0;
    free(v->relay);
    v->relay = NULL;

    v->vars = NULL;
    v->cap = v->nvars = 0;
    if (v->symvar) memset(v->symvar, 0, (size_t)v->s.nsyms * sizeof *v->symvar);
    for (int i = 0; i < ocap; i++) {
        var *d = &old[i];
        if (!d->name) continue;
        if (kp && strncmp(d->name, keep_prefix, kp) == 0 && d->val.t != VAL_OBJ) {
            var *n = var_find(v, d->name, 1);
            if (n) { val_copy(&n->val, &d->val); n->count = d->count; }
        }
        free(d->name);
        val_free(&d->val);
    }
    free(old);
    v->sp = 0;
    v->entering = 0;
    v->state = VM_IDLE;
}
void vm_clear_relay(vm *v) { free(v->relay); v->relay = NULL; if (v->state == VM_ENDED) v->state = VM_IDLE; }
const vm_stats *vm_get_stats(const vm *v) { return &v->stats; }

int vm_load(vm *v, const void *data, size_t size, const char *name)
{
    free_script(v);
    free(v->relay);
    v->relay = NULL;
    if (mps_load(&v->s, data, size) != 0) return -1;
    vm_log("vm: %s: %d instructions, %d words, %d symbols\n", name ? name : "?", v->s.ncode, v->s.nwords, v->s.nsyms);
    snprintf(v->script_name, sizeof v->script_name, "%s", name ? name : "?");
    v->symvar = calloc((size_t)v->s.nsyms, sizeof *v->symvar);
    v->loops = calloc((size_t)v->s.ncode + 1, sizeof *v->loops);

    /* SYSTEM is "WIN" in the engine; array initializers ("name=[a b c") are compile-time: each element is
     * an identifier holding its value in the postfix text, and the parent's f5 is the size */
    {
        value x = VAL_INIT;
        val_str(&x, "WIN");
        vm_var_set(v, "SYSTEM", &x);
        val_free(&x);
    }
    for (int i = 3; i < v->s.nsyms; i++) {
        const mps_symbol *y = &v->s.syms[i];
        if (y->kind == SYM_IDENT && y->proc_pc < 0 && y->postfix && y->name) {
            value x = VAL_INIT;
            if (y->type == SYMT_INT) val_int(&x, y->ival);
            else if (y->type == SYMT_FLOAT) val_flt(&x, y->fval);
            else val_from_text(&x, y->postfix);
            vm_var_set(v, y->name, &x);
            val_free(&x);
        }
        if ((y->kind == SYM_IDENT || y->kind == SYM_PATH) && y->f5 > 0 && y->f4 > i && y->name) {
            var *b = var_find(v, y->name, 1);
            if (b && b->count < y->f5) b->count = y->f5;
        }
    }
    v->pc = 0;
    v->sp = 0;
    v->entering = 0;
    v->state = VM_RUNNING;
    return 0;
}

/* ---------------------------------------------------------------- the thread */

#define MAX_WORDS 64

/* Faults in the game's own scripts: the object can't exist in the original either. As YThread::step does, set
 * then does nothing. They are told apart so that "errors" stays a count of what the port may lack. */
static const struct { const char *script, *proc, *word; } script_faults[] = {
    /* "set slotText.i.k visible kFalse" stands after "for k 1 5" instead of inside it, so k is 6 */
    { "IMA.mps", "pClearScreen", "slotText.i.k" },
};

static int script_fault(const vm *v, const char *proc, const char *word)
{
    for (size_t i = 0; i < sizeof script_faults / sizeof *script_faults; i++)
        if (strcasecmp(v->script_name, script_faults[i].script) == 0 && strcmp(proc, script_faults[i].proc) == 0 &&
            strcmp(word, script_faults[i].word) == 0) return 1;
    return 0;
}

static vm_obj *word_object(vm *v, int w)
{
    value x = VAL_INIT;
    vm_obj *o = NULL;
    eval(v, w, &x);
    if (x.t == VAL_OBJ) o = x.o;
    else {
        char name[160], what[240];
        const mps_symbol *in = NULL;
        lvalue_name(v, w, name, sizeof name);
        for (int i = 0; i < v->s.nsyms; i++) {  /* the procedure this is in */
            const mps_symbol *y = &v->s.syms[i];
            if (y->proc_pc >= 0 && y->proc_pc < v->pc && y->name && (!in || y->proc_pc > in->proc_pc)) in = y;
        }
        snprintf(what, sizeof what, "%s (%s) in or after %s", sym_name(v, w), name, in ? in->name : "the start");
        if (in && script_fault(v, in->name, sym_name(v, w))) report_once(v, "the script's own fault, skipped", sym_name(v, w));
        else {
            v->stats.errors++;
            report_once(v, "not an object", what);
        }
    }
    val_free(&x);
    return o;
}

static void eval_arg(vm *v, int w, value *out)
{
    eval_named(v, w, out);
}

static void eval_args(vm *v, const int *w, int n, value *out)
{
    for (int k = 0; k < n; k++) { memset(&out[k], 0, sizeof out[k]); out[k].t = VAL_NONE; eval_arg(v, w[k], &out[k]); }
}

static void free_args(value *a, int n) { for (int k = 0; k < n; k++) val_free(&a[k]); }

static void assign_to(vm *v, int target, const value *x)
{
    var *d = sym_var(v, target, 1);
    vm_obj *old;
    if (!d) return;
    /* YVariable::set (killTrinket): what a variable is given takes the place of the object it owned, which
     * is deleted. It owns the one made for it; others it holds are references. */
    old = d->val.t == VAL_OBJ ? d->val.o : NULL;
    if (old && (old->dead || !old->var_name || strcmp(old->var_name, d->name) != 0 || (x->t == VAL_OBJ && x->o == old))) old = NULL;
    val_copy(&d->val, x);
    if (old) {
        if (vm_trace) vm_log("assigned over: %s (%s)\n", d->name, old->class_name);
        destroy_object(v, old);
    }
    note_element(v, d->name);
}

void vm_set_result(vm *v, int n)
{
    value x = VAL_INIT;
    val_int(&x, n);
    assign_to(v, SYMBOL_RESULT, &x);
}

/* one instruction; returns 0 to keep going, 1 to stop this run (yield, wait, idle, end) */
static int step(vm *v, uint32_t now)
{
    const mps_instr *in;
    int w[MAX_WORDS], n;
    value args[MAX_WORDS];

    if (v->pc < 0 || v->pc >= v->s.ncode) { v->state = VM_IDLE; return 1; }
    in = &v->s.code[v->pc++];
    v->stats.instructions++;
    n = (in->op == OP_BRANCH_FALSE || in->op == OP_JUMP || in->op == OP_END || in->op == OP_RETURN)
            ? 0 : mps_statement(&v->s, in->arg, w, MAX_WORDS);

    switch (in->op) {
    case OP_PROCEDURE:
        if (v->entering) {
            /* YThread::step case 7: entered by a call, each parameter word takes the value of the call's
             * argument in the same place (parameters are ordinary heap variables) */
            v->entering = 0;
            if (v->sp > 0 && v->stack[v->sp - 1].call_stmt >= 0 && n > 1) {
                int cw[MAX_WORDS], cn = mps_statement(&v->s, v->stack[v->sp - 1].call_stmt, cw, MAX_WORDS);
                int np = n < cn ? n : cn;
                /* one at a time, as the engine does: each value is read, then that parameter set */
                for (int k = 1; k < np; k++) {
                    value x = VAL_INIT;
                    eval_arg(v, cw[k], &x);
                    assign_to(v, w[k], &x);
                    val_free(&x);
                }
            }
            return 0;
        }
        /* reached by falling through: skip the body */
        while (v->pc < v->s.ncode && v->s.code[v->pc].op != OP_RETURN && v->s.code[v->pc].op != OP_PROCEDURE) v->pc++;
        if (v->pc < v->s.ncode && v->s.code[v->pc].op == OP_RETURN) v->pc++;
        return 0;

    case OP_CALL: {
        const mps_symbol *y = n ? sym(v, w[0]) : NULL;
        /* "call x" where x holds a procedure's name: follow variables to the procedure (YThread::step case 6) */
        for (int hops = 0; y && y->proc_pc < 0 && hops < 8; hops++) {
            value x = VAL_INIT;
            char tmp[64];
            int p;
            eval(v, (int)(y - v->s.syms), &x);
            p = x.t == VAL_STR ? find_proc(v, val_text(&x, tmp, sizeof tmp)) : -1;
            val_free(&x);
            y = p >= 0 ? &v->s.syms[p] : NULL;
        }
        if ((!y || y->proc_pc < 0) && n) {
            /* "call createText.j": the path, its indexes filled in */
            char name[160];
            int p;
            lvalue_name(v, w[0], name, sizeof name);
            y = (p = find_proc(v, name)) >= 0 ? &v->s.syms[p] : NULL;
        }
        if (!y || y->proc_pc < 0) { v->stats.errors++; report_once(v, "call of a non-procedure", n ? sym_name(v, w[0]) : "?"); return 0; }
        if (v->sp >= MAX_FRAMES) { v->stats.errors++; report_once(v, "call stack full at", y->name); return 0; }
        v->stack[v->sp].ret_pc = v->pc;
        v->stack[v->sp].interrupt = 0;
        v->stack[v->sp].call_stmt = in->arg;
        v->sp++;
        v->pc = y->proc_pc;
        v->entering = 1;
        return 0;
    }

    case OP_RETURN:
        if (v->sp == 0) { v->state = VM_IDLE; return 1; }
        v->sp--;
        v->pc = v->stack[v->sp].ret_pc;
        if (v->stack[v->sp].interrupt) return 1;  /* an event handler finished */
        return 0;

    case OP_IF: {
        value x = VAL_INIT;
        if (n) eval(v, w[0], &x);
        v->cond = truthy(&x);
        val_free(&x);
        return 0;
    }
    case OP_BRANCH_FALSE: if (!v->cond) v->pc = in->arg; return 0;
    case OP_JUMP: v->pc = in->arg; return 0;
    case OP_END: case OP_ELSE: return 0;

    case OP_FOR_INIT:
        /* "for i from to [step]" (YThread::step cases 8 and 9): the loop has its own counter, limit and step,
         * read once here; the test sets i from the counter, so i ends one step past the limit.
         * Not copied: with the limit on the wrong side of the start, the engine runs on until its 16-bit
         * counter wraps; here the body doesn't run. */
        if (n >= 3) {
            struct for_loop *l = &v->loops[v->pc];
            value x[3] = { VAL_INIT, VAL_INIT, VAL_INIT };
            for (int k = 0; k < 3 && k + 1 < n; k++) eval(v, w[k + 1], &x[k]);
            l->step = n >= 4 ? (int)val_num(&x[2]) : 1;
            l->to = (int)val_num(&x[1]);
            l->cur = (int)val_num(&x[0]) - l->step;
            for (int k = 0; k < 3; k++) val_free(&x[k]);
        }
        return 0;

    case OP_FOR_COND:
        if (n >= 3) {
            struct for_loop *l = &v->loops[v->pc - 1];
            value x = VAL_INIT;
            l->cur += l->step;
            val_int(&x, l->cur);
            assign_to(v, w[0], &x);
            val_free(&x);
            v->cond = l->step < 0 ? l->cur >= l->to : l->cur <= l->to;
        } else {
            value x = VAL_INIT;
            if (n) eval(v, w[0], &x);
            v->cond = truthy(&x);
            val_free(&x);
        }
        return 0;

    case OP_ASSIGN: {
        value x = VAL_INIT;
        int made = 0;  /* a new object (constructed or copied): it takes the target's name */
        if (n < 2) return 0;
        if (n == 2 && !looks_like_class(sym_name(v, w[1]))) {
            eval(v, w[1], &x);
            if (x.t == VAL_OBJ && x.o && sym(v, w[0])->f3 != 1) {
                vm_obj *c = copy_object(v, x.o);
                made = c != x.o;
                x.o = c;
            }
        } else {
            /* x=Class args (a zero-argument constructor repeats the class name, or ends with "!"),
             * or x=Command args */
            const char *cname = sym_name(v, w[1]);
            int from = (n >= 3 && w[2] == w[1]) ? 3 : 2, argc = n - from, bang = 0;
            if (argc > 0 && strcmp(sym_name(v, w[n - 1]), "!") == 0) { argc--; bang = 1; }
            vm_command_fn fn = find_command(v, cname);
            eval_args(v, w + from, argc, args);
            if (fn) {
                v->stats.native_calls++;
                fn(v, argc, args, &x);
            } else if (looks_like_class(cname) || argc > 0 || bang) {
                val_obj(&x, new_object(v, cname, argc, args));
                made = 1;
            } else {
                eval(v, w[1], &x);
            }
            free_args(args, argc);
        }
        if (made) {
            char name[160];
            lvalue_name(v, w[0], name, sizeof name);
            free(x.o->var_name);
            x.o->var_name = strdup(name);
        }
        assign_to(v, w[0], &x);
        val_free(&x);
        return 0;
    }

    case OP_CMD: {
        value res = VAL_INIT;
        vm_command_fn fn;
        if (!n) return 0;
        fn = find_command(v, sym_name(v, w[0]));
        eval_args(v, w + 1, n - 1, args);
        if (fn) { v->stats.native_calls++; fn(v, n - 1, args, &res); }
        else { v->stats.stub_calls++; report_once(v, "stub command", sym_name(v, w[0])); }
        if (res.t != VAL_NONE) assign_to(v, SYMBOL_RESULT, &res);  /* most commands leave RESULT as it is */
        free_args(args, n - 1);
        val_free(&res);
        return 0;
    }

    case OP_PLAY: {
        vm_obj *o = n >= 1 ? word_object(v, w[0]) : NULL;
        if (!o) return 0;
        if (n == 1) { do_play(v, o, "", 0, args); return 0; }  /* "play movie" */
        eval_args(v, w + 2, n - 2, args);
        do_play(v, o, sym_name(v, w[1]), n - 2, args);
        free_args(args, n - 2);
        return 0;
    }
    case OP_SET: {
        /* "set obj prop" with no value clears it (set gScenePort effectFinished) */
        vm_obj *o = n >= 2 ? word_object(v, w[0]) : NULL;
        value x = VAL_INIT;
        int extra = n > 3 ? n - 3 : 0;
        if (!o) return 0;
        if (n >= 3) eval_arg(v, w[2], &x);
        eval_args(v, w + 3, extra, args);
        v->set_argv = args;
        v->set_argc = extra;
        do_set(v, o, sym_name(v, w[1]), &x);
        v->set_argv = NULL;
        v->set_argc = 0;
        free_args(args, extra);
        val_free(&x);
        return 0;
    }
    case OP_GET: {
        /* get obj prop [args...] resultVar */
        vm_obj *o = n >= 3 ? word_object(v, w[0]) : NULL;
        value x = VAL_INIT;
        if (!o) return 0;
        eval_args(v, w + 2, n - 3, args);
        do_get(v, o, sym_name(v, w[1]), n - 3, args, &x);
        assign_to(v, w[n - 1], &x);
        free_args(args, n - 3);
        val_free(&x);
        return 0;
    }

    case OP_DROP:
        /* the engine deletes a dropped object (its trinkets leave the screen) */
        for (int k = 0; k < n; k++) {
            var *d;
            if (k + 1 < n && strcmp(sym_name(v, w[k]), "[") == 0) { drop_array(v, w[++k]); continue; }
            d = sym_var(v, w[k], 0);
            if (!d) continue;
            if (d->val.t == VAL_OBJ) destroy_object(v, d->val.o);
            val_free(&d->val);
        }
        return 0;

    case OP_WAIT: {
        value x = VAL_INIT;
        if (n) eval(v, w[0], &x);
        v->wake_ms = now + (uint32_t)val_num(&x);
        v->state = VM_WAITING;
        val_free(&x);
        return 1;
    }
    case OP_YIELD:
        /* "yield off" / "yield on" only change a setting */
        if (n && (strcmp(sym_name(v, w[0]), "off") == 0 || strcmp(sym_name(v, w[0]), "on") == 0)) return 0;
        v->state = VM_YIELDED;
        return 1;

    case OP_RELAY: {
        value x = VAL_INIT;
        char tmp[64];
        if (n) eval_arg(v, w[0], &x);
        free(v->relay);
        v->relay = strdup(val_text(&x, tmp, sizeof tmp));
        vm_log("vm: relay to %s\n", v->relay);
        val_free(&x);
        v->state = VM_ENDED;
        return 1;
    }
    case OP_QUIT:
        v->quit = 1;
        /* fall through */
    case OP_PAUSE: return 0;  /* "pause 1": the picture is drawn anyway */
    case OP_EXIT:
        v->state = VM_ENDED;
        return 1;

    default:
        report_once(v, "unhandled opcode in", v->script_name);
        vm_log("vm: opcode 0x%02x at pc %d not handled yet\n", in->op, v->pc - 1);
        return 0;
    }
}

int vm_run(vm *v, uint32_t now_ms, int budget)
{
    if (v->state == VM_ENDED || v->state == VM_IDLE) return v->state;
    if (v->state == VM_WAITING && (int32_t)(now_ms - v->wake_ms) < 0) return v->state;
    v->state = VM_RUNNING;
    while (budget-- > 0)
        if (step(v, now_ms)) break;
    return v->state;
}

int vm_trace;  /* set: each event is logged as it runs (the PC test build sets it from CF6_TRACE) */

int vm_fire(vm *v, const char *proc, vm_obj *receiver)
{
    if (vm_trace) vm_log("event %s (receiver %s)\n", proc, receiver ? receiver->class_name : "-");
    int saved_pc = v->pc, saved_state = v->state, saved_cond = v->cond, base_sp = v->sp;
    int budget = 200000;
    {
        int i = find_proc(v, proc);
        const mps_symbol *y = i >= 0 ? &v->s.syms[i] : NULL;
        if (!y) goto unknown;
        if (v->sp >= MAX_FRAMES) return -1;
        if (receiver) { value r = VAL_INIT; val_obj(&r, receiver); assign_to(v, SYMBOL_RECEIVER, &r); }
        v->stack[v->sp].ret_pc = saved_pc;
        v->stack[v->sp].interrupt = 1;
        v->stack[v->sp].call_stmt = -1;
        v->sp++;
        v->pc = y->proc_pc;
        v->entering = 1;
        v->state = VM_RUNNING;
        while (budget-- > 0)
            if (step(v, 0)) break;
        if (v->state == VM_RUNNING || v->state == VM_IDLE || v->state == VM_YIELDED) v->state = saved_state;
        v->sp = base_sp;  /* a handler that stopped early (yield, budget) leaves its frames */
        v->entering = 0;
        v->pc = saved_pc;
        v->cond = saved_cond;
        return 0;
    }
unknown:
    report_once(v, "event for unknown procedure", proc);
    return -1;
}

void vm_post_event(vm *v, const char *proc, vm_obj *receiver)
{
    if (!proc || !proc[0]) return;
    if (v->nevents >= 64) { report_once(v, "event queue full, dropped", proc); return; }
    v->events[v->nevents].proc = strdup(proc);
    v->events[v->nevents].receiver = receiver;
    v->events[v->nevents].has_result = 0;
    v->nevents++;
}

/* RESULT for the event posted last */
void vm_event_result(vm *v, int n)
{
    if (!v->nevents) return;
    v->events[v->nevents - 1].has_result = 1;
    v->events[v->nevents - 1].result = n;
}

int vm_dispatch_events(vm *v)
{
    int ran = 0;
    /* events posted by handlers run in the same pass; the bound stops a handler that keeps reposting */
    while (v->nevents > 0 && ran < 256) {
        char *proc = v->events[0].proc;
        vm_obj *r = v->events[0].receiver;
        if (v->events[0].has_result) vm_set_result(v, v->events[0].result);
        memmove(&v->events[0], &v->events[1], (size_t)(v->nevents - 1) * sizeof v->events[0]);
        v->nevents--;
        if (v->state != VM_ENDED) vm_fire(v, proc, r && !r->dead ? r : NULL);
        free(proc);
        ran++;
    }
    return ran;
}
/* ---------------------------------------------------------------- tests */

const char *vm_var_of(vm *v, const void *obj)
{
    if (obj) for (int i = 0; i < v->cap; i++) if (v->vars[i].name && v->vars[i].val.t == VAL_OBJ && v->vars[i].val.o == obj) return v->vars[i].name;
    return "-";
}

void vm_spy(vm *v, const char *names)
{
    char one[80], b[64];
    while (*names) {
        size_t n = strcspn(names, ","), k;
        snprintf(one, sizeof one, "%.*s", (int)n, names);
        names += n + (names[n] == ',');
        k = strcspn(one, "*");
        for (int i = 0; i < v->cap; i++) {
            const var *x = &v->vars[i];
            if (!x->name || (one[k] ? strncmp(x->name, one, k) : strcmp(x->name, one))) continue;
            vm_log("spy: %s = %s\n", x->name, val_text(&x->val, b, sizeof b));
        }
    }
}
