/* Test code. `ir_same FILE`: reads one IR program that ir_check must accept, and
   prints it with new names for its const and work objects, its functions and its
   locals, each in its order. So the outputs of two programs have the same bytes
   when only such names are different. The names of the state, of the ports and of
   the entries stay, because a caller sees them. */
#include <stdio.h>
#include <string.h>
#include "ir_read.h"

enum { BYTES = 1048576 };

static char bytes[BYTES];
static Ref names[IR_NAMES];

static int has_new_name(IrKind kind)
{
    return kind == IR_CONST || kind == IR_WORK;
}

/* Objects and bodies share one list of names. */
static int public_name(const Ir *p, const char *name)
{
    const IrObject *o;
    const IrBody *b;
    Ref r;
    for (r = 1; (o = ir_get_object(p, r)) != NULL; r++)
        if (!has_new_name(o->kind) && strcmp(o->name, name) == 0)
            return 1;
    for (r = 1; (b = ir_get_body(p, r)) != NULL; r++)
        if (b->entry && strcmp(b->name, name) == 0)
            return 1;
    return 0;
}

static void next_name(const Ir *p, char *name, const char *prefix, unsigned *number)
{
    do {
        snprintf(name, IR_NAME + 1, "%s%u", prefix, (*number)++);
    } while (public_name(p, name));
}

static int copy_objects(const Ir *p, Ir *q)
{
    const IrObject *o;
    char name[IR_NAME + 1];
    uint64_t i;
    Ref r;
    unsigned number = 1;
    int good = 1;
    for (r = 1; good && (o = ir_get_object(p, r)) != NULL; r++) {
        if (has_new_name(o->kind))
            next_name(p, name, "object", &number);
        else {
            memcpy(name, o->name, sizeof name);
            number++;
        }
        good = ir_object(q, o->kind, name, o->len, o->max) == r;
        for (i = 0; good && o->kind == IR_CONST && i < o->len; i++)
            good = ir_cell(q, r, *ir_get_cell(p, o->cells + (Ref)i)) != 0;
    }
    return good;
}

/* The next expression, the next statement and the next body to copy, and the
   locals that the copy has. Each place stays, so each reference stays good. */
typedef struct {
    Ref expression, statement, body, locals;
} Next;

static int copy_expressions(const Ir *p, Ir *q, Next *n)
{
    const IrExpression *e;
    int good = 1;
    for (; good && (e = ir_get_expression(p, n->expression)) != NULL; n->expression++) {
        if (e->op == IR_LOCAL && e->name > n->locals)
            return 1;
        good = ir_expression(q, e->op, e->number, e->name, e->left, e->right) == n->expression;
    }
    return good;
}

/* A statement of a later body needs a local, an expression or a function that
   the copy does not have yet. */
static int is_later(const IrStatement *s, const Next *n)
{
    int local = s->step == IR_LET || s->step == IR_FOR;
    return (local && s->name > n->locals) || (s->step == IR_CALL && s->name >= n->body) ||
           s->index >= n->expression || s->value >= n->expression;
}

static int copy_statements(const Ir *p, Ir *q, Next *n)
{
    const IrStatement *s;
    int good = 1;
    for (; good && (s = ir_get_statement(p, n->statement)) != NULL && !is_later(s, n); n->statement++)
        good = ir_statement(q, *s) == n->statement;
    return good;
}

static void copy_order(const Ir *p, Ir *q)
{
    const IrStatement *s;
    Ref r;
    for (r = 1; (s = ir_get_statement(p, r)) != NULL; r++)
        if (s->next != 0)
            ir_after(q, r, s->next);
}

static IrList copy_names(const Ir *p, Ir *q, IrList list)
{
    uint32_t i;
    for (i = 0; i < list.count; i++)
        names[i] = ir_get_name(p, list.first + i);
    return ir_names(q, names, list.count);
}

static int copy_bodies(const Ir *p, Ir *q)
{
    const IrBody *old;
    Next n = {1, 1, 1, 0};
    IrBody b;
    unsigned number = 1;
    uint32_t i;
    int good = 1;
    for (; good && (old = ir_get_body(p, n.body)) != NULL; n.body++) {
        b = *old;
        if (!b.entry)
            next_name(p, b.name, "function", &number);
        else
            number++;
        b.arguments = copy_names(p, q, old->arguments);
        b.results = copy_names(p, q, old->results);
        b.tests = copy_names(p, q, old->tests);
        for (i = 0; good && i < old->locals; i++)
            good = ir_local(q) == ++n.locals;
        good = good && copy_expressions(p, q, &n) && copy_statements(p, q, &n) && ir_body(q, b) == n.body;
    }
    copy_order(p, q);
    return good;
}

static int is_checked(Ir *p)
{
    IrMemory memory;
    Refusal no;
    return ir_check(p, (uint64_t)1 << 32, &memory, &no);
}

/* Names the step that failed. */
static int done(const char *step, int good)
{
    if (!good)
        fprintf(stderr, "ir_same: no %s\n", step);
    return good;
}

int main(int argc, char **argv)
{
    FILE *in = argc == 2 ? fopen(argv[1], "r") : NULL;
    Ir *p, *q;
    size_t len;
    int good;
    if (in == NULL)
        return 2;
    len = fread(bytes, 1, BYTES, in);
    good = !ferror(in) && len != BYTES;
    if (fclose(in) != 0 || !good)
        return 2;
    p = ir_new();
    q = ir_new();
    good = p != NULL && q != NULL && done("read", ir_read((Text){bytes, len}, p)) && done("check", is_checked(p));
    good = good && done("copy", copy_objects(p, q) && copy_bodies(p, q));
    good = good && done("check of the copy", is_checked(q)) && done("print", ir_print(q, stdout));
    ir_free(p);
    ir_free(q);
    return good ? 0 : 2;
}
