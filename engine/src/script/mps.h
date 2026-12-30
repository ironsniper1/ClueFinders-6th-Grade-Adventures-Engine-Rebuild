/* Compiled trinkets scripts (scripts\*.mps): code, statement word stream and symbol table.
 * Format: original\decomp\tools\MpsTool.cs (reader reversed from the engine's file reader). */
#ifndef CF6_MPS_H
#define CF6_MPS_H

#include <stdint.h>
#include <stddef.h>

enum {
    OP_CALL = 0x06, OP_PROCEDURE = 0x07, OP_FOR_INIT = 0x08, OP_FOR_COND = 0x09, OP_BRANCH_FALSE = 0x0A,
    OP_JUMP = 0x0B, OP_IF = 0x0C, OP_END = 0x0D, OP_SAY = 0x0E, OP_RETURN = 0x0F, OP_ELSE = 0x11,
    OP_ASSIGN = 0x12, OP_DROP = 0x13, OP_CMD = 0x15, OP_WAIT = 0x16, OP_IDLE = 0x17, OP_SCHEDULE = 0x18,
    OP_EXIT = 0x19, OP_SUSPEND = 0x1A, OP_RESUME = 0x1B, OP_PAUSE = 0x1C, OP_DEBUG = 0x1D, OP_SET = 0x23,
    OP_GET = 0x24, OP_YIELD = 0x25, OP_PLAY = 0x28, OP_RELAY = 0x2D, OP_QUIT = 0x2E
};

/* symbol kinds and types as stored */
enum { SYM_IDENT = 0, SYM_LITERAL = 1, SYM_PATH = 2, SYM_INDEXED = 3, SYM_EXPR = 4 };
enum { SYMT_NONE = 0, SYMT_STRING = 2, SYMT_INT = 3, SYMT_FLOAT = 4 };

/* the engine creates symbols 0..2 itself */
enum { SYMBOL_SYSTEM = 0, SYMBOL_RECEIVER = 1, SYMBOL_RESULT = 2 };

typedef struct {
    int kind, type;
    int32_t ival;
    double fval;
    int f5, f4, f0, f3;  /* f5: array size, f0: path index count, f3: 1 = "&" reference target */
    char *name;          /* source text */
    char *postfix;       /* expressions: template ('s' op, 't', 'z'); procedures "+pc"; array elements: value */
    uint16_t *operands;
    int noperands;
    int proc_pc;         /* procedures: instruction index, else -1 */
} mps_symbol;

typedef struct { uint8_t op; int16_t arg; } mps_instr;

typedef struct {
    mps_instr *code;
    int ncode;
    uint16_t *words;     /* statements: symbol indices ending in 0xFFFF */
    int nwords;
    mps_symbol *syms;    /* indices 0..nsyms-1; 0..2 are the built-ins */
    int nsyms;
} mps_script;

int  mps_load(mps_script *s, const void *data, size_t size);  /* 0 on success; data is not kept */
void mps_free(mps_script *s);
/* statement at word offset `w`: fills out[] (up to max) and returns the count */
int  mps_statement(const mps_script *s, int w, int *out, int max);

#endif
