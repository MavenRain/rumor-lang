/* The data of an IR program and its static check, docs/IR.md, sections 2 and
   3. The checker never calls this file. */
#include <stdlib.h>
#include <string.h>
#include "ir.h"

const Fault ir_rule = {"IR_RULE", "the program breaks a rule of the IR", "this is a fault of the build and not of the program: report it"};
const Fault ir_width = {"IR_WIDTH", "a number does not fit in 32 bits or in its object", "use a type with fewer values"};
const Fault ir_loop = {"IR_LOOP", "a loop has too many turns", "use a smaller size"};
const Fault ir_limit = {"IR_LIMIT", "the program is too large for this build", "use smaller sizes or fewer definitions"};
const Fault mem_over = {"MEM_OVER", "the objects need more memory than the build permits", "give a larger number after --memory"};

enum { LOCAL_NEW, LOCAL_OPEN, LOCAL_CLOSED };

/* What ir_check knows. Each call starts with zeros. A list is the list of the
   arguments or of the results of a fun. */
typedef struct {
    Ref body;                 /* the body that it reads now */
    Ref fun[IR_OBJECTS];      /* the fun that has the object in a list */
    Ref owner[IR_OBJECTS];    /* the one body of a work object without a list */
    Ref written[IR_OBJECTS];  /* the last body with a store above this place */
    unsigned char result[IR_OBJECTS];
    unsigned char reads[IR_BODIES][IR_OBJECTS];
    unsigned char statement[IR_STATEMENTS], expression[IR_EXPRESSIONS], local[IR_STATEMENTS];
    uint64_t most[IR_STATEMENTS]; /* the maximum of each local */
} Check;

/* A let or a for defines each local, so there are at most as many locals as
   statements. fresh counts the locals of the next body. */
struct Ir {
    uint32_t objects, bodies, statements, expressions, names, cells, locals, fresh;
    IrObject object[IR_OBJECTS];
    uint32_t filled[IR_OBJECTS];
    IrBody body[IR_BODIES];
    IrStatement statement[IR_STATEMENTS];
    IrExpression expression[IR_EXPRESSIONS];
    Ref name[IR_NAMES];
    uint32_t cell[IR_CELLS];
    Refusal no;
    Check check;
};

/* The funs of other bodies whose arguments (before) and results (after) a
   statement names. bad: it names those of two funs. */
typedef struct {
    Ref before, after;
    int bad;
} Sides;

static Text text_of(const char *s)
{
    return (Text){s, strlen(s)};
}

static Ref refuse(Ir *p, const Fault *why, const char *name, uint64_t got, uint64_t cap)
{
    if (p->no.why == NULL)
        p->no = (Refusal){why, text_of(name), got, cap};
    return 0;
}

/* 1 if there is a place for one more. */
static int room(Ir *p, const char *what, uint64_t count, uint64_t cap)
{
    if (p->no.why == NULL && count >= cap)
        refuse(p, &ir_limit, what, count + 1, cap);
    return p->no.why == NULL;
}

static int within(Ref r, uint32_t count)
{
    return r != 0 && r <= count;
}

/* A name of the grammar with at most IR_NAME bytes. */
static int name_good(const char *name)
{
    size_t i;
    for (i = 0; i <= IR_NAME && name[i] != '\0'; i++)
        if (!((name[i] >= 'a' && name[i] <= 'z') || (name[i] >= 'A' && name[i] <= 'Z') || name[i] == '_' ||
              (i != 0 && name[i] >= '0' && name[i] <= '9')))
            return 0;
    return i != 0 && i <= IR_NAME;
}

Ir *ir_new(void)
{
    return calloc(1, sizeof(Ir));
}

void ir_free(Ir *p)
{
    free(p);
}

const Refusal *ir_refusal(const Ir *p)
{
    return p->no.why == NULL ? NULL : &p->no;
}

Ref ir_object(Ir *p, IrKind kind, const char *name, uint64_t len, uint64_t max)
{
    IrObject *o;
    if (!room(p, "objects", p->objects, IR_OBJECTS))
        return 0;
    if ((unsigned)kind > IR_OUT)
        return refuse(p, &ir_rule, "the kind of an object", 0, 0);
    if (!name_good(name))
        return refuse(p, &ir_rule, "a name of an object", 0, 0);
    if (max > UINT32_MAX)
        return refuse(p, &ir_width, "the max of an object", max, UINT32_MAX);
    o = &p->object[p->objects];
    strcpy(o->name, name);
    o->kind = kind;
    o->len = len;
    o->max = max;
    return ++p->objects;
}

Ref ir_cell(Ir *p, Ref object, uint64_t cell)
{
    IrObject *o;
    if (!room(p, "constant cells", p->cells, IR_CELLS))
        return 0;
    if (!within(object, p->objects))
        return refuse(p, &ir_rule, "a cell without an object", 0, 0);
    o = &p->object[object - 1];
    if (o->cells == 0)
        o->cells = p->cells + 1;
    if (o->kind != IR_CONST || cell > o->max || o->cells + p->filled[object - 1] != p->cells + 1)
        return refuse(p, &ir_rule, o->name, cell, o->max);
    p->filled[object - 1]++;
    p->cell[p->cells] = (uint32_t)cell;
    return ++p->cells;
}

Ref ir_expression(Ir *p, IrOp op, uint64_t number, Ref name, Ref left, Ref right)
{
    IrExpression e = {op, 0, 0, 0, 0, 0};
    int good = 0;
    if (!room(p, "expressions", p->expressions, IR_EXPRESSIONS))
        return 0;
    switch (op) {
    case IR_NUMBER:
        good = 1;
        e.number = number;
        break;
    case IR_LOCAL:
        good = within(name, p->locals);
        e.name = name;
        break;
    case IR_LOAD:
        good = within(name, p->objects) && within(left, p->expressions);
        e.name = name;
        e.left = left;
        break;
    case IR_FROM:
    case IR_REM:
        good = within(left, p->expressions);
        e.number = number;
        e.left = left;
        break;
    case IR_ADD:
    case IR_MUL:
    case IR_SAME:
        good = within(left, p->expressions) && within(right, p->expressions);
        e.left = left;
        e.right = right;
        break;
    }
    if (!good)
        return refuse(p, &ir_rule, "a part of an expression", 0, 0);
    if (e.number > UINT32_MAX)
        return refuse(p, &ir_width, "a constant", e.number, UINT32_MAX);
    p->expression[p->expressions] = e;
    return ++p->expressions;
}

Ref ir_local(Ir *p)
{
    if (!room(p, "locals of one body", p->fresh, IR_LOCALS) || !room(p, "locals", p->locals, IR_STATEMENTS))
        return 0;
    p->fresh++;
    return ++p->locals;
}

Ref ir_statement(Ir *p, IrStatement s)
{
    IrStatement kept = {s.step, s.name, 0, 0, 0, 0, 0, 0};
    int good = 0;
    if (!room(p, "statements", p->statements, IR_STATEMENTS))
        return 0;
    switch (s.step) {
    case IR_LET:
        good = within(s.name, p->locals) && within(s.value, p->expressions);
        kept.value = s.value;
        break;
    case IR_STORE:
        good = within(s.name, p->objects) && within(s.index, p->expressions) && within(s.value, p->expressions);
        kept.index = s.index;
        kept.value = s.value;
        break;
    case IR_IF:
        good = within(s.value, p->expressions) && s.first <= p->statements && s.second <= p->statements;
        kept.name = 0;
        kept.value = s.value;
        kept.first = s.first;
        kept.second = s.second;
        break;
    case IR_FOR:
        good = within(s.name, p->locals) && s.first <= p->statements;
        kept.first = s.first;
        kept.turns = s.turns;
        break;
    case IR_CALL:
        good = s.name != 0;
        break;
    }
    if (!good)
        return refuse(p, &ir_rule, "a part of a statement", 0, 0);
    p->statement[p->statements] = kept;
    return ++p->statements;
}

void ir_after(Ir *p, Ref before, Ref next)
{
    if (before == 0 || next == 0)
        return;
    if (before > p->statements || next > p->statements || p->statement[before - 1].next != 0)
        refuse(p, &ir_rule, "the order of two statements", 0, 0);
    else
        p->statement[before - 1].next = next;
}

static int list_good(const Ir *p, IrList list)
{
    return list.count == 0 || (list.first != 0 && (uint64_t)list.first + list.count <= (uint64_t)p->names + 1);
}

Ref ir_body(Ir *p, IrBody b)
{
    if (!room(p, "functions and entries", p->bodies, IR_BODIES))
        return 0;
    if (!name_good(b.name) || b.first > p->statements || !list_good(p, b.arguments) || !list_good(p, b.results) ||
        !list_good(p, b.tests))
        return refuse(p, &ir_rule, "a part of a function or an entry", 0, 0);
    b.before = p->locals - p->fresh;
    b.locals = p->fresh;
    p->fresh = 0;
    p->body[p->bodies] = b;
    return ++p->bodies;
}

IrList ir_names(Ir *p, const Ref *objects, uint32_t count)
{
    IrList list = {p->names + 1, count};
    uint32_t i;
    if (count > IR_NAMES - p->names)
        refuse(p, &ir_limit, "names in lists", (uint64_t)p->names + count, IR_NAMES);
    for (i = 0; p->no.why == NULL && i < count; i++) {
        if (within(objects[i], p->objects))
            p->name[p->names++] = objects[i];
        else
            refuse(p, &ir_rule, "a name in a list", 0, 0);
    }
    return p->no.why == NULL ? list : (IrList){0, 0};
}

const IrObject *ir_get_object(const Ir *p, Ref r)
{
    return within(r, p->objects) ? &p->object[r - 1] : NULL;
}

const IrExpression *ir_get_expression(const Ir *p, Ref r)
{
    return within(r, p->expressions) ? &p->expression[r - 1] : NULL;
}

const IrStatement *ir_get_statement(const Ir *p, Ref r)
{
    return within(r, p->statements) ? &p->statement[r - 1] : NULL;
}

const IrBody *ir_get_body(const Ir *p, Ref r)
{
    return within(r, p->bodies) ? &p->body[r - 1] : NULL;
}

const uint32_t *ir_get_cell(const Ir *p, Ref r)
{
    return within(r, p->cells) ? &p->cell[r - 1] : NULL;
}

Ref ir_get_name(const Ir *p, Ref r)
{
    return within(r, p->names) ? p->name[r - 1] : 0;
}

/* A rule is broken in the body that ir_check reads now. */
static int broken(Ir *p)
{
    return (int)refuse(p, &ir_rule, p->body[p->check.body - 1].name, 0, 0);
}

/* First pass: each expression and each statement stands at one place only. So
   the second pass has an end. */
static int place_expression(Ir *p, Ref r, unsigned depth)
{
    const IrExpression *e = &p->expression[r - 1];
    if (depth > IR_NEST)
        return (int)refuse(p, &ir_limit, "nesting of an expression", depth, IR_NEST);
    if (p->check.expression[r - 1]++ != 0)
        return broken(p);
    return (e->left == 0 || place_expression(p, e->left, depth + 1)) &&
           (e->right == 0 || place_expression(p, e->right, depth + 1));
}

static int place_list(Ir *p, Ref r, unsigned depth, uint32_t *placed)
{
    if (depth > IR_NEST)
        return (int)refuse(p, &ir_limit, "nesting of braces", depth, IR_NEST);
    for (; r != 0; r = p->statement[r - 1].next) {
        const IrStatement *s = &p->statement[r - 1];
        if (p->check.statement[r - 1]++ != 0)
            return broken(p);
        ++*placed;
        if ((s->index != 0 && !place_expression(p, s->index, 1)) || (s->value != 0 && !place_expression(p, s->value, 1)))
            return 0;
        if ((s->step == IR_IF || s->step == IR_FOR) && !place_list(p, s->first, depth + 1, placed))
            return 0;
        if (s->step == IR_IF && !place_list(p, s->second, depth + 1, placed))
            return 0;
    }
    return 1;
}

static int places(Ir *p)
{
    uint32_t i, placed = 0;
    for (i = 0; i < p->bodies; i++) {
        p->check.body = i + 1;
        if (!place_list(p, p->body[i].first, 1, &placed))
            return 0;
    }
    return placed == p->statements || refuse(p, &ir_rule, "a statement without a place", 0, 0);
}

static const char *name_at(const Ir *p, uint32_t i)
{
    return i < p->objects ? p->object[i].name : p->body[i - p->objects].name;
}

static int names_differ(Ir *p)
{
    uint32_t i, j, all = p->objects + p->bodies;
    for (i = 0; i < all; i++)
        for (j = 0; j < i; j++)
            if (strcmp(name_at(p, i), name_at(p, j)) == 0)
                return (int)refuse(p, &ir_rule, name_at(p, i), 0, 0);
    /* The module exports its memory with this name, and each entry with its own. */
    for (i = 0; i < p->bodies; i++)
        if (p->body[i].entry && strcmp(p->body[i].name, "memory") == 0)
            return (int)refuse(p, &ir_rule, p->body[i].name, 0, 0);
    return 1;
}

static int objects_good(Ir *p)
{
    uint32_t i;
    for (i = 0; i < p->objects; i++) {
        const IrObject *o = &p->object[i];
        if (o->len == 0 || (o->kind == IR_CONST && p->filled[i] != o->len))
            return (int)refuse(p, &ir_rule, o->name, p->filled[i], o->len);
    }
    return 1;
}

/* An object stands in one list of one fun, and it is a work object. */
static int listed(Ir *p, IrList list, unsigned char result)
{
    uint32_t i;
    for (i = 0; i < list.count; i++) {
        Ref o = p->name[list.first - 1 + i];
        if (p->object[o - 1].kind != IR_WORK || p->check.fun[o - 1] != 0)
            return broken(p);
        p->check.fun[o - 1] = p->check.body;
        p->check.result[o - 1] = result;
    }
    return 1;
}

/* All lists are read before the first body, because a body can name an object
   of a fun below it. */
static int lists_good(Ir *p)
{
    uint32_t i, j;
    for (i = 0; i < p->bodies; i++) {
        const IrBody *b = &p->body[i];
        p->check.body = i + 1;
        if (b->entry ? b->arguments.count != 0 || b->results.count != 0 : b->tests.count != 0 || (i != 0 && p->body[i - 1].entry))
            return broken(p);
        if (!listed(p, b->arguments, 0) || !listed(p, b->results, 1))
            return 0;
        for (j = 0; j < b->tests.count; j++)
            if (p->object[p->name[b->tests.first - 1 + j] - 1].kind != IR_IN)
                return broken(p);
    }
    return 1;
}

static void side_of_object(const Ir *p, Ref o, Sides *s)
{
    Ref fun = p->check.fun[o - 1];
    Ref *side = p->check.result[o - 1] ? &s->after : &s->before;
    if (fun == 0 || fun == p->check.body)
        return;
    s->bad |= *side != 0 && *side != fun;
    *side = fun;
}

static void side_of(const Ir *p, Ref r, Sides *s)
{
    const IrExpression *e = &p->expression[r - 1];
    if (e->op == IR_LOAD)
        side_of_object(p, e->name, s);
    if (e->left != 0)
        side_of(p, e->left, s);
    if (e->right != 0)
        side_of(p, e->right, s);
}

/* A loop belongs to a group if each of its statements is a store or a loop of
   this group. A let, an if and a call never do. */
static Sides sides(const Ir *p, Ref r)
{
    const Sides none = {0, 0, 0};
    const IrStatement *s = &p->statement[r - 1];
    Sides all = none;
    if (s->step == IR_STORE) {
        side_of_object(p, s->name, &all);
        side_of(p, s->index, &all);
        side_of(p, s->value, &all);
        return all;
    }
    if (s->step != IR_FOR || s->first == 0)
        return none;
    all = sides(p, s->first);
    for (r = p->statement[s->first - 1].next; r != 0 && !all.bad; r = p->statement[r - 1].next) {
        Sides one = sides(p, r);
        all.bad = one.bad || one.before != all.before || one.after != all.after;
    }
    return all.bad ? none : all;
}

/* The next statement of a list. now holds the group before it: before is the
   fun that must be called next, after is the fun whose results can be read. */
static int in_group(Sides *now, const IrStatement *s, Sides one)
{
    int good = now->before == 0 || now->before == (s->step == IR_CALL ? s->name : one.before);
    good = good && !one.bad && (one.after == 0 || one.after == now->after);
    *now = s->step == IR_CALL ? (Sides){0, s->name, 0} : one;
    return good;
}

/* store: the name stands in a store. Only there a body can name an argument
   or a result of a different fun. */
static int named(Ir *p, Ref o, int store)
{
    Check *c = &p->check;
    if (p->object[o - 1].kind != IR_WORK)
        return 1;
    if (c->fun[o - 1] != 0)
        return c->fun[o - 1] == c->body || store || broken(p);
    if (c->owner[o - 1] == 0)
        c->owner[o - 1] = c->body;
    return c->owner[o - 1] == c->body || broken(p);
}

/* 1 if got is at most cap. If not, the body that ir_check reads now has a
   number that is too large. */
static int fits(Ir *p, uint64_t got, uint64_t cap)
{
    return got <= cap || refuse(p, &ir_width, p->body[p->check.body - 1].name, got, cap);
}

/* The table of section 3. The maxima of the parts are below 2^32, so a sum and
   a product of two of them fit in 64 bits. */
static int most_of(Ir *p, IrExpression *e)
{
    const uint64_t left = e->left != 0 ? p->expression[e->left - 1].most : 0;
    const uint64_t right = e->right != 0 ? p->expression[e->right - 1].most : 0;
    switch (e->op) {
    case IR_NUMBER:
        e->most = e->number;
        return 1;
    case IR_LOCAL:
        e->most = p->check.most[e->name - 1];
        return 1;
    case IR_LOAD:
        e->most = p->object[e->name - 1].max;
        return fits(p, left, p->object[e->name - 1].len - 1);
    case IR_ADD:
        e->most = left + right;
        return fits(p, e->most, UINT32_MAX);
    case IR_MUL:
        e->most = left * right;
        return fits(p, e->most, UINT32_MAX);
    case IR_FROM:
        e->most = e->number;
        return fits(p, left, e->number);
    case IR_REM:
        if (e->number == 0)
            return (int)refuse(p, &ir_width, "a rest by 0", 0, 0);
        e->most = left < e->number ? left : e->number - 1;
        return 1;
    case IR_SAME:
        e->most = 1;
        return 1;
    }
    return broken(p);
}

static int read_expression(Ir *p, Ref r, int store)
{
    Check *c = &p->check;
    IrExpression *e = &p->expression[r - 1];
    if ((e->left != 0 && !read_expression(p, e->left, store)) || (e->right != 0 && !read_expression(p, e->right, store)))
        return 0;
    if (e->op == IR_LOCAL && c->local[e->name - 1] != LOCAL_OPEN)
        return broken(p);
    if (e->op == IR_LOAD) {
        if (!named(p, e->name, store))
            return 0;
        if (p->object[e->name - 1].kind == IR_IN)
            c->reads[c->body - 1][e->name - 1] = 1;
        if (p->object[e->name - 1].kind == IR_WORK && c->written[e->name - 1] != c->body)
            return broken(p);
    }
    return most_of(p, e);
}

/* A local of a different body is not between the two bounds of this one. */
static int open_local(Ir *p, Ref local, uint64_t most)
{
    const IrBody *b = &p->body[p->check.body - 1];
    if (p->check.local[local - 1] != LOCAL_NEW || local <= b->before || local - b->before > b->locals)
        return broken(p);
    p->check.local[local - 1] = LOCAL_OPEN;
    p->check.most[local - 1] = most;
    return 1;
}

static void write_list(Ir *p, IrList list)
{
    uint32_t i;
    for (i = 0; i < list.count; i++)
        p->check.written[p->name[list.first - 1 + i] - 1] = p->check.body;
}

static int read_call(Ir *p, Ref fun)
{
    Check *c = &p->check;
    uint32_t i;
    if (fun >= c->body || p->body[fun - 1].entry)
        return broken(p);
    for (i = 0; i < p->objects; i++)
        c->reads[c->body - 1][i] |= c->reads[fun - 1][i];
    write_list(p, p->body[fun - 1].results);
    return 1;
}

static int read_list(Ir *p, Ref first, int group);

static int read_statement(Ir *p, const IrStatement *s, int group)
{
    Check *c = &p->check;
    switch (s->step) {
    case IR_LET:
        return read_expression(p, s->value, 0) && open_local(p, s->name, p->expression[s->value - 1].most);
    case IR_STORE:
        if (p->object[s->name - 1].kind == IR_CONST || p->object[s->name - 1].kind == IR_IN)
            return broken(p);
        if (!named(p, s->name, 1) || !read_expression(p, s->index, 1) || !read_expression(p, s->value, 1))
            return 0;
        c->written[s->name - 1] = c->body;
        return fits(p, p->expression[s->index - 1].most, p->object[s->name - 1].len - 1) &&
               fits(p, p->expression[s->value - 1].most, p->object[s->name - 1].max);
    case IR_IF:
        return read_expression(p, s->value, 0) && read_list(p, s->first, 0) && read_list(p, s->second, 0);
    case IR_FOR:
        if (s->turns == 0)
            return broken(p);
        if (s->turns > IR_TURNS)
            return (int)refuse(p, &ir_loop, p->body[c->body - 1].name, s->turns, IR_TURNS);
        if (!open_local(p, s->name, s->turns - 1) || !read_list(p, s->first, group))
            return 0;
        c->local[s->name - 1] = LOCAL_CLOSED;
        return 1;
    case IR_CALL:
        return read_call(p, s->name);
    }
    return broken(p);
}

/* Second pass. group: the list is in a loop of a group, and the list around
   this loop has tested the order. */
static int read_list(Ir *p, Ref first, int group)
{
    Sides now = {0, 0, 0};
    Ref r;
    for (r = first; r != 0; r = p->statement[r - 1].next) {
        const IrStatement *s = &p->statement[r - 1];
        Sides one = sides(p, r);
        if (!group && !in_group(&now, s, one))
            return broken(p);
        if (!read_statement(p, s, one.before != 0 || one.after != 0))
            return 0;
    }
    for (r = first; r != 0; r = p->statement[r - 1].next)
        if (p->statement[r - 1].step == IR_LET)
            p->check.local[p->statement[r - 1].name - 1] = LOCAL_CLOSED;
    return now.before == 0 || broken(p);
}

static int in_list(const Ir *p, IrList list, Ref o)
{
    uint32_t i;
    for (i = 0; i < list.count; i++)
        if (p->name[list.first - 1 + i] == o)
            return 1;
    return 0;
}

static int bodies_good(Ir *p)
{
    uint32_t i, j;
    for (i = 0; i < p->bodies; i++) {
        const IrBody *b = &p->body[i];
        p->check.body = i + 1;
        write_list(p, b->arguments);
        if (!read_list(p, b->first, 0))
            return 0;
        for (j = 0; b->entry && j < p->objects; j++)
            if (p->check.reads[i][j] && !in_list(p, b->tests, j + 1))
                return broken(p);
    }
    return 1;
}

uint64_t ir_cell_bytes(uint64_t max)
{
    return max <= 255 ? 1 : max <= 65535 ? 2 : 4;
}

/* An end that does not fit in 64 bits is UINT64_MAX, and so is each end after it. */
static void place_object(IrObject *o, IrMemory *memory)
{
    const uint64_t size = ir_cell_bytes(o->max), left = UINT64_MAX - memory->end;
    const uint64_t space = (size - memory->end % size) % size;
    if (left < space || o->len > (left - space) / size) {
        memory->end = UINT64_MAX;
        return;
    }
    o->address = memory->end + space;
    memory->end = o->address + o->len * size;
}

/* Section 6. The bytes before an object count for its group, so the sum of the
   groups is the end. The memory is the end of the last object, so a refusal gives
   this object and this end, also if an object before it does not fit. */
static int memory_good(Ir *p, uint64_t cap, IrMemory *memory)
{
    const char *last = "";
    int kind;
    uint32_t i;
    for (kind = IR_CONST; kind <= IR_OUT; kind++) {
        const uint64_t before = memory->end;
        for (i = 0; i < p->objects; i++) {
            if ((int)p->object[i].kind != kind)
                continue;
            place_object(&p->object[i], memory);
            last = p->object[i].name;
        }
        memory->group[kind] = memory->end - before;
    }
    return memory->end <= cap || refuse(p, &mem_over, last, memory->end, cap);
}

int ir_check(Ir *p, uint64_t cap, IrMemory *memory, Refusal *no)
{
    const uint64_t whole = (uint64_t)1 << 32;
    int good;
    memset(memory, 0, sizeof *memory);
    memset(&p->check, 0, sizeof p->check);
    good = p->no.why == NULL && names_differ(p) && objects_good(p) && lists_good(p) && places(p) && bodies_good(p) &&
           memory_good(p, cap < whole ? cap : whole, memory);
    *no = p->no;
    return good;
}
