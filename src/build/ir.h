#ifndef RUMOR_IR_H
#define RUMOR_IR_H

#include <stdint.h>
#include <stdio.h>
#include "../syntax.h"

/* The data of an IR program, docs/IR.md. Each add function gives 0 after the
   first refusal and keeps this refusal for ir_check, so a caller that forgets
   to test a result cannot write outside an array. */
enum { IR_OBJECTS = 1024, IR_BODIES = 256, IR_STATEMENTS = 65536, IR_EXPRESSIONS = 262144, IR_LOCALS = 32768,
       IR_CELLS = 65536, IR_NAMES = 4096, IR_NEST = 64, IR_TURNS = 4096, IR_NAME = 31 };

typedef uint32_t Ref; /* place + 1, 0 is none */
typedef enum { IR_CONST, IR_STATE, IR_WORK, IR_IN, IR_OUT } IrKind;
typedef enum { IR_NUMBER, IR_LOCAL, IR_LOAD, IR_ADD, IR_MUL, IR_FROM, IR_REM, IR_SAME } IrOp;
typedef enum { IR_LET, IR_STORE, IR_IF, IR_FOR, IR_CALL } IrStep;

/* Numbers have 64 bits, so no call cuts one before ir.c compares it. */
typedef struct {
    char name[IR_NAME + 1];
    IrKind kind;
    uint64_t len, address, max;
    Ref cells;
} IrObject;

/* c: number. x: name. NAME[e]: name, left. c - e and e % c: number, left.
   All others: left, right. most is the maximum of section 3. */
typedef struct {
    IrOp op;
    uint64_t number, most;
    Ref name, left, right;
} IrExpression;

/* let: name, value. A store: name, index, value. if: value, first, second.
   for: name, turns, first. call: name. */
typedef struct {
    IrStep step;
    Ref name, index, value, first, second, next;
    uint64_t turns;
} IrStatement;

/* A part of the names of the program. */
typedef struct {
    Ref first;
    uint32_t count;
} IrList;

/* ir_body sets before and locals: the locals of the body are the places from
   before + 1 to before + locals. */
typedef struct {
    char name[IR_NAME + 1];
    int entry;
    IrList arguments, results, tests;
    Ref first;
    uint32_t before, locals;
} IrBody;

/* The bytes of each kind, and the end of the last object. */
typedef struct {
    uint64_t group[5], end;
} IrMemory;

/* The name is not a copy: print it before the Ir and the Kernel are freed. Only
   a file that the checker refuses has a place, and the name is then that of the
   item. The path is NULL for the build file. Without a place the line is 0. */
typedef struct {
    const Fault *why;
    Text name;
    uint64_t got, cap;
    Position at;
    const char *path;
} Refusal;

typedef struct Ir Ir;

extern const Fault ir_rule, ir_width, ir_loop, ir_limit, mem_over;

Ir *ir_new(void);
void ir_free(Ir *p);
/* The first refusal while building the program, before ir_check. */
const Refusal *ir_refusal(const Ir *p);
Ref ir_object(Ir *p, IrKind kind, const char *name, uint64_t len, uint64_t max);
/* The next cell of a const object. All cells of one object come together. */
Ref ir_cell(Ir *p, Ref object, uint64_t cell);
Ref ir_expression(Ir *p, IrOp op, uint64_t number, Ref name, Ref left, Ref right);
/* A new local name of the next body. */
Ref ir_local(Ir *p);
Ref ir_statement(Ir *p, IrStatement s);
void ir_after(Ir *p, Ref before, Ref next);
Ref ir_body(Ir *p, IrBody b);
IrList ir_names(Ir *p, const Ref *objects, uint32_t count);
/* The bytes of a cell with this max. */
uint64_t ir_cell_bytes(uint64_t max);
/* 1 is good. It sets each address and each most. A cap above 2^32 is 2^32. */
int ir_check(Ir *p, uint64_t cap, IrMemory *memory, Refusal *no);
/* ir_text.c, only after ir_check. 0 if a write failed. */
int ir_print(const Ir *p, FILE *out);

/* NULL or 0 for 0 and above the count, so a reader counts up from 1. */
const IrObject *ir_get_object(const Ir *p, Ref r);
const IrExpression *ir_get_expression(const Ir *p, Ref r);
const IrStatement *ir_get_statement(const Ir *p, Ref r);
const IrBody *ir_get_body(const Ir *p, Ref r);
const uint32_t *ir_get_cell(const Ir *p, Ref r);
Ref ir_get_name(const Ir *p, Ref r);

#endif
