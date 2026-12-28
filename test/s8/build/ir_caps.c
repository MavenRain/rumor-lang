/* Test code. `ir_caps READY`: each cap of ir.h at the cap (accepted) and at the
   cap + 1 (IR_LIMIT with both numbers), and the addresses of section 6 of
   docs/IR.md. READY is the file ready.ir. */
#include <stdio.h>
#include <string.h>
#include "ir_read.h"

enum { BYTES = 65536 };

typedef struct {
    const char *name;
    uint32_t cap;
    void (*build)(Ir *p, uint32_t count);
} Cap;

typedef struct {
    const char *name;
    uint64_t address;
} Place;

static const uint64_t whole = (uint64_t)1 << 32;
static char bytes[BYTES];

static int wrong(const char *name, int good)
{
    if (!good)
        printf("wrong: %s\n", name);
    return !good;
}

static Ref number(Ir *p, uint64_t n)
{
    return ir_expression(p, IR_NUMBER, n, 0, 0, 0);
}

static void entry(Ir *p, const char *name, Ref first, IrList tests)
{
    IrBody b;
    memset(&b, 0, sizeof b);
    strcpy(b.name, name);
    b.entry = 1;
    b.tests = tests;
    b.first = first;
    ir_body(p, b);
}

static const IrList none = {0, 0};

static void objects(Ir *p, uint32_t count)
{
    uint32_t i;
    for (i = 0; i < count; i++) {
        char name[16];
        sprintf(name, "o%u", (unsigned)i);
        ir_object(p, IR_OUT, name, 1, 1);
    }
}

static void bodies(Ir *p, uint32_t count)
{
    uint32_t i;
    for (i = 0; i < count; i++) {
        char name[16];
        sprintf(name, "f%u", (unsigned)i);
        entry(p, name, 0, none);
    }
}

static void statements(Ir *p, uint32_t count)
{
    Ref r = ir_object(p, IR_OUT, "r", 1, 1), first = 0, last = 0;
    uint32_t i;
    for (i = 0; i < count; i++) {
        IrStatement s = {IR_STORE, r, number(p, 0), number(p, 1), 0, 0, 0, 0};
        Ref now = ir_statement(p, s);
        ir_after(p, last, now);
        first = i == 0 ? now : first;
        last = now;
    }
    entry(p, "go", first, none);
}

static void expressions(Ir *p, uint32_t count)
{
    uint32_t i;
    for (i = 0; i < count; i++)
        number(p, i);
}

static void cells(Ir *p, uint32_t count)
{
    Ref k = ir_object(p, IR_CONST, "k", count, 1);
    uint32_t i;
    for (i = 0; i < count; i++)
        ir_cell(p, k, i % 2);
}

static void names(Ir *p, uint32_t count)
{
    static Ref list[IR_NAMES + 1];
    Ref i = ir_object(p, IR_IN, "i", 1, 1);
    uint32_t n;
    for (n = 0; n < count; n++)
        list[n] = i;
    entry(p, "go", 0, ir_names(p, list, count));
}

static Ref lets(Ir *p, uint32_t count)
{
    Ref first = 0, last = 0;
    uint32_t i;
    for (i = 0; i < count; i++) {
        IrStatement s = {IR_LET, ir_local(p), 0, number(p, 1), 0, 0, 0, 0};
        Ref now = ir_statement(p, s);
        ir_after(p, last, now);
        first = i == 0 ? now : first;
        last = now;
    }
    return first;
}

/* The locals of an earlier entry do not count. */
static void locals(Ir *p, uint32_t count)
{
    entry(p, "one", lets(p, 32000), none);
    entry(p, "two", lets(p, count), none);
}

static void braces(Ir *p, uint32_t count)
{
    Ref first = 0;
    uint32_t i;
    for (i = 1; i < count; i++) {
        IrStatement s = {IR_IF, 0, 0, number(p, 1), 0, 0, 0, 0};
        s.second = first;
        first = ir_statement(p, s);
    }
    entry(p, "go", first, none);
}

static void levels(Ir *p, uint32_t count)
{
    Ref e = number(p, 1);
    IrStatement s = {IR_IF, 0, 0, 0, 0, 0, 0, 0};
    uint32_t i;
    for (i = 1; i < count; i++)
        e = ir_expression(p, IR_REM, 7, 0, e, 0);
    s.value = e;
    entry(p, "go", ir_statement(p, s), none);
}

static const Cap caps[] = {
    {"objects", IR_OBJECTS, objects},
    {"functions and entries", IR_BODIES, bodies},
    {"statements", IR_STATEMENTS, statements},
    {"expressions", IR_EXPRESSIONS, expressions},
    {"constant cells", IR_CELLS, cells},
    {"names in lists", IR_NAMES, names},
    {"locals of one body", IR_LOCALS, locals},
    {"nesting of braces", IR_NEST, braces},
    {"nesting of an expression", IR_NEST, levels},
};

static int cap_wrong(const Cap *c, uint32_t count)
{
    Ir *p = ir_new();
    IrMemory memory;
    Refusal no;
    int good, bad;
    if (p == NULL)
        return 1;
    c->build(p, count);
    good = ir_check(p, whole, &memory, &no);
    bad = count == c->cap ? !good : good || no.why != &ir_limit || no.got != count || no.cap != c->cap ||
          no.name.len != strlen(c->name) || memcmp(no.name.data, c->name, no.name.len) != 0;
    ir_free(p);
    return wrong(c->name, !bad);
}

static uint64_t address_of(const Ir *p, const char *name)
{
    const IrObject *o;
    Ref i;
    for (i = 1; (o = ir_get_object(p, i)) != NULL; i++)
        if (strcmp(o->name, name) == 0)
            return o->address;
    return UINT64_MAX;
}

/* The memory is the end of the last object, also if an object before it does not
   fit. So each refusal names the last object and its end. A program keeps its
   first refusal, so each cap has a program of its own. */
static int over_wrong(Text text, const char *last, uint64_t end, uint64_t cap)
{
    Ir *p = ir_new();
    IrMemory memory;
    Refusal no;
    int bad;
    if (p == NULL || !ir_read(text, p)) {
        ir_free(p);
        return 1;
    }
    bad = ir_check(p, cap, &memory, &no) || no.why != &mem_over || no.got != end || no.cap != cap ||
          no.name.len != strlen(last) || memcmp(no.name.data, last, no.name.len) != 0;
    ir_free(p);
    return bad;
}

/* The program has all these addresses and groups at a cap equal to its end, also
   in a second call. It is refused at one byte less and at 0. */
static int places_wrong(const char *what, Text text, const Place *place, unsigned count, const uint64_t *group, uint64_t end)
{
    Ir *p = ir_new();
    IrMemory memory;
    Refusal no;
    unsigned i;
    int bad;
    if (p == NULL || !ir_read(text, p)) {
        ir_free(p);
        return wrong(what, 0);
    }
    bad = !ir_check(p, end, &memory, &no) || !ir_check(p, end, &memory, &no) || memory.end != end;
    for (i = 0; i < 5; i++)
        bad |= memory.group[i] != group[i];
    for (i = 0; i < count; i++)
        bad |= wrong(place[i].name, address_of(p, place[i].name) == place[i].address);
    bad |= over_wrong(text, place[count - 1].name, end, end - 1) || over_wrong(text, place[count - 1].name, end, 0);
    ir_free(p);
    return wrong(what, !bad);
}

static int ready_wrong(const char *path)
{
    static const Place place[] = {{"span", 0}, {"sub", 8}, {"mesh", 9}, {"over", 13}, {"seed_a", 14}, {"seed_b", 16},
                                  {"w1", 18}, {"w2", 19}, {"w3", 20}, {"w4", 21}, {"w5", 22}, {"edge", 23}, {"answer", 24}};
    static const uint64_t group[5] = {0, 18, 5, 1, 1};
    FILE *in = fopen(path, "r");
    size_t len;
    if (in == NULL)
        return wrong(path, 0);
    len = fread(bytes, 1, BYTES, in);
    fclose(in);
    return len == BYTES || places_wrong(path, (Text){bytes, len}, place, 13, group, 25);
}

/* The groups have the order of section 6, whatever the order in the text is.
   The bytes before an object count for the group of the object. */
static int order_wrong(void)
{
    static const char text[] = "out r 1 65536 in i 3 1 state s 1 256 const k 1 1 { 1 } work w 1 4294967295 state t 1 1";
    static const Place place[] = {{"k", 0}, {"s", 2}, {"t", 4}, {"w", 8}, {"i", 12}, {"r", 16}};
    static const uint64_t group[5] = {1, 4, 7, 3, 5};
    return places_wrong("order", (Text){text, sizeof text - 1}, place, 6, group, 20);
}

/* A cap above 2^32 is 2^32. */
static int highest_cap_wrong(void)
{
    Ir *p = ir_new();
    IrMemory memory;
    Refusal no;
    int good;
    if (p == NULL)
        return 1;
    ir_object(p, IR_STATE, "s", whole + 1, 1);
    good = ir_check(p, UINT64_MAX, &memory, &no);
    ir_free(p);
    return wrong("a cap above 2^32", !good && no.why == &mem_over && no.cap == whole);
}

/* The text gives the constant of c - e to a number first, so only a call can
   show the test of the operator itself. */
static int operator_wrong(IrOp op, const char *what)
{
    Ir *p = ir_new();
    IrMemory memory;
    Refusal no;
    int good;
    if (p == NULL)
        return 1;
    good = ir_expression(p, op, UINT32_MAX, 0, number(p, 0), 0) != 0 && ir_expression(p, op, whole, 0, 1, 0) == 0 &&
           !ir_check(p, whole, &memory, &no) && no.why == &ir_width;
    ir_free(p);
    return wrong(what, good);
}

/* Each object must belong to a group of the memory. */
static int kind_wrong(void)
{
    Ir *p = ir_new();
    IrMemory memory;
    Refusal no;
    int good;
    if (p == NULL)
        return 1;
    good = ir_object(p, (IrKind)(IR_OUT + 1), "s", 1, 1) == 0 &&
           !ir_check(p, whole, &memory, &no) && no.why == &ir_rule;
    ir_free(p);
    return wrong("an object without a memory group", good);
}

/* A local belongs to the body that is added next. */
static int foreign_local_wrong(void)
{
    Ir *p = ir_new();
    IrStatement s = {IR_LET, 0, 0, 0, 0, 0, 0, 0};
    IrMemory memory;
    Refusal no;
    int good;
    if (p == NULL)
        return 1;
    s.name = ir_local(p);
    entry(p, "one", 0, none);
    s.value = number(p, 1);
    entry(p, "two", ir_statement(p, s), none);
    good = !ir_check(p, whole, &memory, &no) && no.why == &ir_rule;
    ir_free(p);
    return wrong("a local of a different body", good);
}

int main(int argc, char **argv)
{
    int bad = argc != 2 || ready_wrong(argv[1]);
    size_t i;
    for (i = 0; i < sizeof caps / sizeof caps[0]; i++)
        bad |= cap_wrong(&caps[i], caps[i].cap) | cap_wrong(&caps[i], caps[i].cap + 1);
    bad |= order_wrong() | highest_cap_wrong() | foreign_local_wrong() | kind_wrong();
    bad |= operator_wrong(IR_FROM, "the constant of a minus") | operator_wrong(IR_REM, "the constant of a rest");
    return bad;
}
