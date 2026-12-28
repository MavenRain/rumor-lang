/* Test code. `wasm_caps NAME OUT`: the artifact of a program at one cap, for
   NAME = bodies, bytes, locals or nest. Its numbers are in cap-NAME.calls.
   `wasm_caps refused`: a program above a cap of wasm.c gives IR_LIMIT with both
   numbers. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "build/wasm.h"

/* An artifact of `bytes` has 58 bytes and 18 for each store, by hand:
   58 + 58251 * 18 is WASM_BYTES. */
enum { STORES = 58251 };

typedef struct {
    const char *name;
    void (*build)(Ir *p);
} Program;

static const uint64_t whole = (uint64_t)1 << 32;
static const IrList none = {0, 0};

static Ref cell(Ir *p)
{
    return ir_object(p, IR_STATE, "r", 1, whole - 1);
}

static Ref number(Ir *p, uint64_t n)
{
    return ir_expression(p, IR_NUMBER, n, 0, 0, 0);
}

static Ref step(Ir *p, IrStep kind, Ref name, Ref value, Ref first, uint64_t turns)
{
    const IrStatement s = {kind, name, kind == IR_STORE ? number(p, 0) : 0, value, first, 0, 0, turns};
    return ir_statement(p, s);
}

static Ref body(Ir *p, const char *name, int entry, Ref first, IrList tests)
{
    IrBody b;
    memset(&b, 0, sizeof b);
    strcpy(b.name, name);
    b.entry = entry;
    b.tests = tests;
    b.first = first;
    return ir_body(p, b);
}

/* r[0] := r[0] % 1000 + 1 */
static Ref more(Ir *p, Ref r)
{
    const Ref load = ir_expression(p, IR_LOAD, 0, r, number(p, 0), 0);
    const Ref rest = ir_expression(p, IR_REM, 1000, 0, load, 0);
    return step(p, IR_STORE, r, ir_expression(p, IR_ADD, 0, 0, rest, number(p, 1)), 0, 0);
}

/* Each fun calls the one before it and adds 1, so r is IR_BODIES - 1. */
static void bodies(Ir *p)
{
    const Ref r = cell(p);
    Ref last = 0;
    uint32_t i;
    for (i = 1; i < IR_BODIES; i++) {
        char name[16];
        const Ref call = last == 0 ? 0 : step(p, IR_CALL, last, 0, 0, 0);
        const Ref store = more(p, r);
        if (call != 0)
            ir_after(p, call, store);
        sprintf(name, "f%u", (unsigned)i);
        last = body(p, name, 0, call != 0 ? call : store, none);
    }
    body(p, "one", 1, step(p, IR_CALL, last, 0, 0, 0), none);
}

/* r[0] := 2147483648 % 2147483649. Each of the two numbers has 5 bytes. */
static void stores(Ir *p, const char *name)
{
    const Ref r = cell(p);
    Ref first = 0, last = 0;
    uint32_t i;
    for (i = 0; i < STORES; i++) {
        const Ref left = number(p, whole / 2);
        const Ref now = step(p, IR_STORE, r, ir_expression(p, IR_REM, whole / 2 + 1, 0, left, 0), 0, 0);
        if (last == 0)
            first = now;
        else
            ir_after(p, last, now);
        last = now;
    }
    body(p, name, 1, first, none);
}

static void bytes(Ir *p)
{
    stores(p, "one");
}

/* A name with one letter more is one byte more. */
static void bytes_above(Ir *p)
{
    stores(p, "ones");
}

/* let x1 = 1, let x2 = 1 - x1 and so on. The last name has an even number and
   is 0. r[0] := 1 - it. */
static void locals(Ir *p)
{
    const Ref r = cell(p);
    Ref x = ir_local(p), first = step(p, IR_LET, x, number(p, 1), 0, 0), last = first, now;
    uint32_t i;
    for (i = 1; i <= IR_LOCALS; i++) {
        const Ref value = ir_expression(p, IR_FROM, 1, 0, ir_expression(p, IR_LOCAL, 0, x, 0, 0), 0);
        if (i < IR_LOCALS) {
            x = ir_local(p);
            now = step(p, IR_LET, x, value, 0, 0);
        } else
            now = step(p, IR_STORE, r, value, 0, 0);
        ir_after(p, last, now);
        last = now;
    }
    body(p, "one", 1, first, none);
}

/* A loop, an `if 1`, a loop and so on. The braces of the body are the first
   level, so IR_NEST - 1 blocks stand in it. The outer loop has 2 turns, the
   inner one has 3, all others have 1, so r is 6. */
static void nest(Ir *p)
{
    const Ref r = cell(p);
    const Ref x = ir_local(p);
    Ref inner = more(p, r);
    uint32_t i;
    for (i = 1; i < IR_NEST / 2; i++)
        ir_local(p);
    for (i = IR_NEST - 1; i-- > 0;)
        inner = i % 2 == 1 ? step(p, IR_IF, 0, number(p, 1), inner, 0)
                           : step(p, IR_FOR, x + i / 2, 0, inner, i == 0 ? 2 : i == IR_NEST - 2 ? 3 : 1);
    body(p, "one", 1, inner, none);
}

static void input(Ir *p, uint64_t len)
{
    const Ref i = ir_object(p, IR_IN, "i", len, 255);
    body(p, "one", 1, 0, ir_names(p, &i, 1));
}

/* i32.const has no number for a loop of 2^32 turns. */
static void input_at(Ir *p)
{
    input(p, whole - 1);
}

static void input_above(Ir *p)
{
    input(p, whole);
}

static int make(void (*build)(Ir *p), Bytes *out, Refusal *no)
{
    Ir *p = ir_new();
    IrMemory memory;
    int good;
    if (p == NULL)
        return 0;
    build(p);
    good = ir_check(p, whole, &memory, no) && wasm_write(p, &memory, out, no);
    if (!good)
        printf("%s at %.*s: %llu, cap %llu\n", no->why->code, (int)no->name.len, no->name.data,
               (unsigned long long)no->got, (unsigned long long)no->cap);
    ir_free(p);
    return good;
}

static int is_refused(const char *name, void (*build)(Ir *p), uint64_t got, uint64_t cap)
{
    Bytes out = {NULL, 0};
    Refusal no = {0};
    const int good = !make(build, &out, &no) && no.why == &ir_limit && no.got == got && no.cap == cap && out.data == NULL;
    if (!good)
        printf("wrong: %s\n", name);
    free(out.data);
    return good;
}

static int refused(void)
{
    Bytes out = {NULL, 0};
    Refusal no;
    const int at = make(input_at, &out, &no);
    const int above = is_refused("bytes", bytes_above, WASM_BYTES + 1, WASM_BYTES);
    if (!at)
        printf("wrong: input at the cap\n");
    free(out.data);
    return is_refused("input", input_above, whole, whole - 1) && above && at;
}

static int write_program(const char *name, const char *file)
{
    static const Program programs[] = {{"bodies", bodies}, {"bytes", bytes}, {"locals", locals}, {"nest", nest}};
    size_t i;
    for (i = 0; i < sizeof programs / sizeof programs[0]; i++)
        if (strcmp(name, programs[i].name) == 0) {
            Bytes out = {NULL, 0};
            Refusal no;
            FILE *to;
            int good = make(programs[i].build, &out, &no);
            if (!good)
                return 0;
            if (strcmp(name, "bytes") == 0 && out.len != WASM_BYTES) {
                printf("wrong: %lu bytes and not the cap\n", (unsigned long)out.len);
                good = 0;
            }
            to = fopen(file, "wb");
            good = to != NULL && fwrite(out.data, 1, out.len, to) == out.len && good;
            free(out.data);
            return (to == NULL || fclose(to) == 0) && good;
        }
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 2 && strcmp(argv[1], "refused") == 0)
        return !refused();
    return !(argc == 3 && write_program(argv[1], argv[2]));
}
