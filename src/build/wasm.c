/* The WASM artifact of an IR program that ir_check accepted: docs/IR.md, "The
   bytes of a WASM artifact". It is written in memory, so a refusal leaves no
   file. */
#include <stdlib.h>
#include <string.h>
#include "wasm.h"

enum { PAGE = 65536 };

typedef struct {
    const Ir *p;
    const IrBody *body; /* the body that it writes now */
    uint32_t tested;    /* the locals of the input test of this body */
    Bytes out;          /* WASM_BYTES places */
    Refusal no;
} Writer;

static void refuse(Writer *w, const Fault *why, const char *name, uint64_t got, uint64_t cap)
{
    if (w->no.why == NULL)
        w->no = (Refusal){why, {name, strlen(name)}, got, cap};
}

static void put(Writer *w, unsigned byte)
{
    if (w->out.len == WASM_BYTES)
        refuse(w, &ir_limit, "bytes of the artifact", (uint64_t)WASM_BYTES + 1, WASM_BYTES);
    else
        w->out.data[w->out.len++] = (unsigned char)byte;
}

/* The shortest form of a number without a sign. */
static void put_number(Writer *w, uint64_t n)
{
    for (; n > 127; n /= 128)
        put(w, (unsigned)(n % 128) + 128);
    put(w, (unsigned)n);
}

/* i32.const with the signed number that has the same 32 bits, in its shortest
   form. Bit 6 of the last byte is the sign. */
static void put_constant(Writer *w, uint64_t n)
{
    int64_t left = n > INT32_MAX ? (int64_t)n - ((int64_t)1 << 32) : (int64_t)n;
    int more = 1;
    put(w, 0x41);
    while (more) {
        const int64_t low = (left % 128 + 128) % 128;
        left = (left - low) / 128;
        more = left != (low > 63 ? -1 : 0);
        put(w, (unsigned)low + (more ? 128 : 0));
    }
}

/* The size of the bytes from start to the end goes before them. */
static void put_size(Writer *w, size_t start)
{
    const size_t size = w->out.len - start;
    size_t width;
    put_number(w, size);
    if (w->no.why != NULL)
        return;
    width = w->out.len - start - size;
    memmove(w->out.data + start + width, w->out.data + start, size);
    w->out.len = start;
    put_number(w, size);
    w->out.len += size;
}

static void put_expression(Writer *w, Ref r);

/* From the number of a cell to its place in the object. */
static void put_scale(Writer *w, uint64_t size)
{
    if (size > 1) {
        put_constant(w, size / 2);
        put(w, 0x74); /* i32.shl */
    }
}

/* The operand of a load or a store. A constant index is a part of the offset
   and not of the operand. */
static uint64_t put_operand(Writer *w, const IrObject *o, Ref index)
{
    const IrExpression *e = ir_get_expression(w->p, index);
    const uint64_t size = ir_cell_bytes(o->max);
    if (e->op == IR_NUMBER) {
        put_constant(w, 0);
        return o->address + e->number * size;
    }
    put_expression(w, index);
    put_scale(w, size);
    return o->address;
}

/* one, two and four: the operator for a cell of this number of bytes. */
static void put_memory(Writer *w, const IrObject *o, uint64_t offset, unsigned one, unsigned two, unsigned four)
{
    const uint64_t size = ir_cell_bytes(o->max);
    put(w, size == 1 ? one : size == 2 ? two : four);
    put_number(w, size / 2);
    put_number(w, offset);
}

/* The locals of the input test come before the names of the body. */
static uint64_t local_of(const Writer *w, Ref name)
{
    return (uint64_t)w->tested + (name - w->body->before - 1);
}

static void put_local(Writer *w, unsigned operator, uint64_t local)
{
    put(w, operator);
    put_number(w, local);
}

/* The text between start_loop and end_loop runs for 0, 1, up to turns - 1. */
static void start_loop(Writer *w, uint64_t local)
{
    put_constant(w, 0);
    put_local(w, 0x21, local); /* local.set */
    put(w, 0x03);              /* loop */
    put(w, 0x40);
}

static void end_loop(Writer *w, uint64_t local, uint64_t turns)
{
    put_local(w, 0x20, local); /* local.get */
    put_constant(w, 1);
    put(w, 0x6a);
    put_local(w, 0x22, local); /* local.tee */
    put_constant(w, turns);
    put(w, 0x49); /* i32.lt_u */
    put(w, 0x0d); /* br_if */
    put(w, 0);
    put(w, 0x0b);
}

static void put_two(Writer *w, const IrExpression *e, unsigned operator)
{
    put_expression(w, e->left);
    put_expression(w, e->right);
    put(w, operator);
}

/* The left operand goes first. */
static void put_expression(Writer *w, Ref r)
{
    const IrExpression *e = ir_get_expression(w->p, r);
    switch (e->op) {
    case IR_NUMBER:
        put_constant(w, e->number);
        return;
    case IR_LOCAL:
        put_local(w, 0x20, local_of(w, e->name)); /* local.get */
        return;
    case IR_LOAD: {
        const IrObject *o = ir_get_object(w->p, e->name);
        put_memory(w, o, put_operand(w, o, e->left), 0x2d, 0x2f, 0x28); /* without a sign */
        return;
    }
    case IR_ADD:
        put_two(w, e, 0x6a);
        return;
    case IR_MUL:
        put_two(w, e, 0x6c);
        return;
    case IR_FROM:
        put_constant(w, e->number);
        put_expression(w, e->left);
        put(w, 0x6b); /* i32.sub */
        return;
    case IR_REM:
        put_expression(w, e->left);
        put_constant(w, e->number);
        put(w, 0x70); /* i32.rem_u */
        return;
    case IR_SAME:
        put_two(w, e, 0x46);
        return;
    }
}

/* The number of the function. ir_check refuses a fun after an entry, so the
   funs come first. */
static uint64_t place_of(Ref body)
{
    return (uint64_t)body - 1;
}

static void put_store(Writer *w, const IrStatement *s)
{
    const IrObject *o = ir_get_object(w->p, s->name);
    const uint64_t offset = put_operand(w, o, s->index);
    put_expression(w, s->value);
    put_memory(w, o, offset, 0x3a, 0x3b, 0x36);
}

static void put_list(Writer *w, Ref first)
{
    const IrStatement *s;
    for (s = ir_get_statement(w->p, first); s != NULL; s = ir_get_statement(w->p, s->next))
        switch (s->step) {
        case IR_LET:
            put_expression(w, s->value);
            put_local(w, 0x21, local_of(w, s->name)); /* local.set */
            break;
        case IR_STORE:
            put_store(w, s);
            break;
        case IR_IF:
            put_expression(w, s->value);
            put(w, 0x04); /* if */
            put(w, 0x40);
            put_list(w, s->first);
            put(w, 0x05); /* else */
            put_list(w, s->second);
            put(w, 0x0b);
            break;
        case IR_FOR:
            start_loop(w, local_of(w, s->name));
            put_list(w, s->first);
            end_loop(w, local_of(w, s->name), s->turns);
            break;
        case IR_CALL:
            put(w, 0x10);
            put_number(w, place_of(s->name));
            break;
        }
}

static int is_tested(const Writer *w, Ref object)
{
    const IrList tests = w->body->tests;
    uint32_t i;
    for (i = 0; i < tests.count; i++)
        if (ir_get_name(w->p, tests.first + i) == object)
            return 1;
    return 0;
}

/* An entry returns 1 if a cell of this object is above its max. A constant has
   32 bits, so it cannot hold 2^32 turns. */
static void put_test(Writer *w, const IrObject *o, uint64_t local)
{
    static const unsigned char leave[] = {0x4b, 0x04, 0x40, 0x41, 1, 0x0f, 0x0b}; /* i32.gt_u, if, 1, return, end */
    size_t i;
    if (o->len > UINT32_MAX)
        refuse(w, &ir_limit, "cells of an input object", o->len, UINT32_MAX);
    start_loop(w, local);
    put_local(w, 0x20, local);
    put_scale(w, ir_cell_bytes(o->max));
    put_memory(w, o, o->address, 0x2d, 0x2f, 0x28);
    put_constant(w, o->max);
    for (i = 0; i < sizeof leave; i++)
        put(w, leave[i]);
    end_loop(w, local, o->len);
}

/* All `in` objects have one kind, so their order here is their order in memory.
   The list `tests` can have a different order, or one name two times. */
static uint32_t each_test(Writer *w, void (*each)(Writer *w, const IrObject *o, uint64_t local))
{
    const IrObject *o;
    uint32_t count = 0;
    Ref r;
    for (r = 1; (o = ir_get_object(w->p, r)) != NULL; r++)
        if (is_tested(w, r))
            each(w, o, count++);
    return count;
}

static void no_test(Writer *w, const IrObject *o, uint64_t local)
{
    (void)w;
    (void)o;
    (void)local;
}

static void put_body(Writer *w, const IrBody *b)
{
    const size_t start = w->out.len;
    w->body = b;
    w->tested = each_test(w, no_test);
    if (b->locals == 0 && w->tested == 0)
        put(w, 0);
    else {
        put(w, 1);
        put_number(w, (uint64_t)w->tested + b->locals);
        put(w, 0x7f);
    }
    each_test(w, put_test);
    put_list(w, b->first);
    if (b->entry)
        put_constant(w, 0);
    put(w, 0x0b);
    put_size(w, start);
}

static void put_export(Writer *w, const char *name, unsigned kind, uint64_t place)
{
    const size_t len = strlen(name);
    size_t i;
    put_number(w, len);
    for (i = 0; i < len; i++)
        put(w, (unsigned char)name[i]);
    put(w, kind);
    put_number(w, place);
}

static void each_body(Writer *w, void (*each)(Writer *w, const IrBody *b, uint64_t place))
{
    const IrBody *b;
    Ref r;
    for (r = 1; (b = ir_get_body(w->p, r)) != NULL; r++)
        each(w, b, place_of(r));
}

static void type_of(Writer *w, const IrBody *b, uint64_t place)
{
    (void)place;
    put(w, b->entry ? 1 : 0);
}

static void export_of(Writer *w, const IrBody *b, uint64_t place)
{
    if (b->entry)
        put_export(w, b->name, 0, place);
}

static void code_of(Writer *w, const IrBody *b, uint64_t place)
{
    (void)place;
    put_body(w, b);
}

static uint64_t count_bodies(const Ir *p, int entries)
{
    const IrBody *b;
    uint64_t count = 0;
    Ref r;
    for (r = 1; (b = ir_get_body(p, r)) != NULL; r++)
        count += !entries || b->entry;
    return count;
}

/* One segment: its address, then its bytes. The low byte of a cell is first. */
static void put_segment(Writer *w, const IrObject *o)
{
    const uint64_t size = ir_cell_bytes(o->max);
    uint32_t i;
    put(w, 0);
    put_constant(w, o->address);
    put(w, 0x0b);
    put_number(w, o->len * size);
    for (i = 0; i < o->len; i++) {
        uint32_t cell = *ir_get_cell(w->p, o->cells + i);
        uint64_t left;
        for (left = size; left > 0; left--, cell /= 256)
            put(w, cell % 256);
    }
}

static void put_data(Writer *w)
{
    const IrObject *o;
    uint64_t count = 0;
    size_t start;
    Ref r;
    for (r = 1; (o = ir_get_object(w->p, r)) != NULL; r++)
        count += o->kind == IR_CONST;
    if (count == 0)
        return;
    put(w, 11);
    start = w->out.len;
    put_number(w, count);
    for (r = 1; (o = ir_get_object(w->p, r)) != NULL; r++)
        if (o->kind == IR_CONST)
            put_segment(w, o);
    put_size(w, start);
}

static void put_sections(Writer *w, uint64_t pages)
{
    static const unsigned char head[] = {0, 0x61, 0x73, 0x6d, 1, 0, 0, 0, 1, 8, 2, 0x60, 0, 0, 0x60, 0, 1, 0x7f};
    size_t start;
    memcpy(w->out.data, head, sizeof head);
    w->out.len = sizeof head;
    put(w, 3);
    start = w->out.len;
    put_number(w, count_bodies(w->p, 0));
    each_body(w, type_of);
    put_size(w, start);
    put(w, 5);
    start = w->out.len;
    put(w, 1);
    put(w, 1);
    put_number(w, pages);
    put_number(w, pages);
    put_size(w, start);
    put(w, 7);
    start = w->out.len;
    put_number(w, 1 + count_bodies(w->p, 1));
    put_export(w, "memory", 2, 0);
    each_body(w, export_of);
    put_size(w, start);
    put(w, 10);
    start = w->out.len;
    put_number(w, count_bodies(w->p, 0));
    each_body(w, code_of);
    put_size(w, start);
    put_data(w);
}

int wasm_write(const Ir *p, const IrMemory *memory, Bytes *out, Refusal *no)
{
    Writer w = {p, NULL, 0, {NULL, 0}, {NULL, {NULL, 0}, 0, 0}};
    w.out.data = malloc(WASM_BYTES);
    if (w.out.data == NULL)
        refuse(&w, &ir_limit, "memory for the artifact", WASM_BYTES, 0);
    else
        put_sections(&w, (memory->end + PAGE - 1) / PAGE);
    *no = w.no;
    *out = w.out;
    if (w.no.why == NULL)
        return 1;
    free(w.out.data);
    *out = (Bytes){NULL, 0};
    return 0;
}
