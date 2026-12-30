#include "mps.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { const uint8_t *b; size_t n, p; int be, bad; } reader;

static uint32_t rd32(reader *r)
{
    uint32_t v;
    if (r->p + 4 > r->n) { r->bad = 1; return 0; }
    const uint8_t *b = r->b + r->p;
    v = r->be ? (uint32_t)b[0] << 24 | (uint32_t)b[1] << 16 | (uint32_t)b[2] << 8 | b[3]
              : (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
    r->p += 4;
    return v;
}

static uint16_t rd16(reader *r)
{
    uint16_t v;
    if (r->p + 2 > r->n) { r->bad = 1; return 0; }
    v = r->be ? (uint16_t)(r->b[r->p] << 8 | r->b[r->p + 1]) : (uint16_t)(r->b[r->p] | r->b[r->p + 1] << 8);
    r->p += 2;
    return v;
}

/* The "none" marker 0xFFFFFFFF, tested on the bytes: on the PS2 (EE GCC 15.2, -O2) "len == 0xffffffffu" was
 * false for that value read by rd32, and the loader then copied 4 GB. */
static int next_is_none(reader *r)
{
    const uint8_t *b = r->b + r->p;
    if (r->p + 4 > r->n) return 0;
    if (b[0] != 0xff || b[1] != 0xff || b[2] != 0xff || b[3] != 0xff) return 0;
    r->p += 4;
    return 1;
}

/* u32 length (0xFFFFFFFF = none) then the bytes */
static char *rdstr(reader *r)
{
    uint32_t len;
    char *s;
    if (r->bad || next_is_none(r)) return NULL;
    len = rd32(r);
    if (r->bad || len > r->n - r->p) { r->bad = 1; return NULL; }
    s = malloc(len + 1);
    if (!s) { r->bad = 1; return NULL; }
    memcpy(s, r->b + r->p, len);
    s[len] = 0;
    r->p += len;
    return s;
}

static const char *builtin_names[3] = { "SYSTEM", "RECEIVER", "RESULT" };

int mps_load(mps_script *s, const void *data, size_t size)
{
    reader r = { data, size, 0, 0, 0 };
    uint32_t n;

    memset(s, 0, sizeof *s);
    if (size < 1 || (r.b[0] != 1 && r.b[0] != 2)) return -1;  /* 1 = big-endian (Mac), 2 = little-endian */
    r.be = r.b[0] == 1;
    r.p = 1;

    n = rd32(&r);
    if (r.bad || n > 1000000) return -1;
    s->code = calloc(n ? n : 1, sizeof *s->code);
    s->ncode = (int)n;
    for (uint32_t i = 0; i < n && !r.bad; i++) {
        if (r.p >= r.n) { r.bad = 1; break; }
        s->code[i].op = r.b[r.p++];
        s->code[i].arg = (int16_t)rd16(&r);
    }

    n = rd32(&r);
    if (r.bad || n > 4000000) goto fail;
    s->words = calloc(n ? n : 1, sizeof *s->words);
    s->nwords = (int)n;
    for (uint32_t i = 0; i < n && !r.bad; i++) s->words[i] = rd16(&r);

    n = rd32(&r);
    if (r.bad || n < 3 || n > 1000000) goto fail;
    s->nsyms = (int)n;
    s->syms = calloc(n, sizeof *s->syms);
    for (int i = 0; i < 3; i++) {
        s->syms[i].name = strdup(builtin_names[i]);
        s->syms[i].proc_pc = -1;
        s->syms[i].f0 = -1;
    }
    for (uint32_t i = 3; i < n && !r.bad; i++) {
        mps_symbol *y = &s->syms[i];
        uint32_t c;
        y->kind = (int)rd32(&r);
        y->type = (int)rd32(&r);
        if (y->type == SYMT_INT) {
            y->ival = (int32_t)rd32(&r);
        } else if (y->type == SYMT_FLOAT) {
            /* stored as text, parsed with atof */
            uint16_t len = rd16(&r);
            char tmp[64];
            if (r.p + len > r.n || len >= sizeof tmp) { r.bad = 1; break; }
            memcpy(tmp, r.b + r.p, len);
            tmp[len] = 0;
            r.p += len;
            y->fval = atof(tmp);
        }
        y->f5 = (int)rd32(&r);
        y->f4 = (int)rd32(&r);
        y->f0 = (int)rd32(&r);
        y->f3 = (int)rd32(&r);
        y->name = rdstr(&r);
        y->postfix = rdstr(&r);
        if (!next_is_none(&r) && !r.bad) {
            c = rd32(&r);
            if (c > 4096 || c * 2 > r.n - r.p) { r.bad = 1; break; }
            y->operands = malloc((c ? c : 1) * sizeof *y->operands);
            y->noperands = (int)c;
            for (uint32_t k = 0; k < c; k++) y->operands[k] = rd16(&r);
        }
        /* a procedure: identifier with an int value and postfix "+<pc>" */
        y->proc_pc = (y->kind == SYM_IDENT && y->type == SYMT_INT && y->postfix && y->postfix[0] == '+' &&
                      atoi(y->postfix + 1) == y->ival) ? y->ival : -1;
    }
    if (r.bad || r.p != r.n) goto fail;
    return 0;

fail:
    mps_free(s);
    return -1;
}

void mps_free(mps_script *s)
{
    for (int i = 0; i < s->nsyms; i++) {
        free(s->syms[i].name);
        free(s->syms[i].postfix);
        free(s->syms[i].operands);
    }
    free(s->syms);
    free(s->words);
    free(s->code);
    memset(s, 0, sizeof *s);
}

int mps_statement(const mps_script *s, int w, int *out, int max)
{
    int n = 0;
    if (w < 0) return 0;
    while (w < s->nwords && s->words[w] != 0xffff && n < max) out[n++] = s->words[w++];
    return n;
}
