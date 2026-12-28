/* Prints an IR program as the text of docs/IR.md, section 2: one object or
   statement on each line. The locals of a body are x1, x2 and so on, in the
   order of ir_local. An operand gets braces if its operator does not bind more
   than the operator around it, also where the grammar does not need them. */
#include <inttypes.h>
#include "ir.h"

enum { LEVEL_NONE, LEVEL_SAME, LEVEL_SUM, LEVEL_PRODUCT, LEVEL_ATOM };

typedef struct {
    const Ir *p;
    const IrBody *body;
    FILE *out;
} Printer;

static int level_of(IrOp op)
{
    switch (op) {
    case IR_NUMBER:
    case IR_LOCAL:
    case IR_LOAD:
        return LEVEL_ATOM;
    case IR_MUL:
    case IR_REM:
        return LEVEL_PRODUCT;
    case IR_ADD:
    case IR_FROM:
        return LEVEL_SUM;
    case IR_SAME:
        return LEVEL_SAME;
    }
    return LEVEL_NONE;
}

static void print_local(const Printer *t, Ref local)
{
    fprintf(t->out, "x%" PRIu32, local - t->body->before);
}

static void print_expression(const Printer *t, Ref r, int around);

static void print_pair(const Printer *t, const IrExpression *e, const char *sign, int level)
{
    print_expression(t, e->left, level);
    fputs(sign, t->out);
    print_expression(t, e->right, level);
}

static void print_operator(const Printer *t, const IrExpression *e, int level)
{
    switch (e->op) {
    case IR_NUMBER:
        fprintf(t->out, "%" PRIu64, e->number);
        break;
    case IR_LOCAL:
        print_local(t, e->name);
        break;
    case IR_LOAD:
        fprintf(t->out, "%s[", ir_get_object(t->p, e->name)->name);
        print_expression(t, e->left, LEVEL_NONE);
        fputs("]", t->out);
        break;
    case IR_ADD:
        print_pair(t, e, " + ", level);
        break;
    case IR_MUL:
        print_pair(t, e, " * ", level);
        break;
    case IR_SAME:
        print_pair(t, e, " == ", level);
        break;
    case IR_FROM:
        fprintf(t->out, "%" PRIu64 " - ", e->number);
        print_expression(t, e->left, level);
        break;
    case IR_REM:
        print_expression(t, e->left, level);
        fprintf(t->out, " %% %" PRIu64, e->number);
        break;
    }
}

static void print_expression(const Printer *t, Ref r, int around)
{
    const IrExpression *e = ir_get_expression(t->p, r);
    int level = level_of(e->op);
    fputs(level <= around ? "(" : "", t->out);
    print_operator(t, e, level);
    fputs(level <= around ? ")" : "", t->out);
}

static void print_list(const Printer *t, Ref first, int depth);

static void print_statement(const Printer *t, const IrStatement *s, int depth)
{
    fprintf(t->out, "%*s", 2 * depth, "");
    switch (s->step) {
    case IR_LET:
        fputs("let ", t->out);
        print_local(t, s->name);
        fputs(" = ", t->out);
        print_expression(t, s->value, LEVEL_NONE);
        break;
    case IR_STORE:
        fprintf(t->out, "%s[", ir_get_object(t->p, s->name)->name);
        print_expression(t, s->index, LEVEL_NONE);
        fputs("] := ", t->out);
        print_expression(t, s->value, LEVEL_NONE);
        break;
    case IR_IF:
        fputs("if ", t->out);
        print_expression(t, s->value, LEVEL_NONE);
        fputs(" {\n", t->out);
        print_list(t, s->first, depth + 1);
        fprintf(t->out, "%*s} else {\n", 2 * depth, "");
        print_list(t, s->second, depth + 1);
        fprintf(t->out, "%*s}", 2 * depth, "");
        break;
    case IR_FOR:
        fputs("for ", t->out);
        print_local(t, s->name);
        fprintf(t->out, " < %" PRIu64 " {\n", s->turns);
        print_list(t, s->first, depth + 1);
        fprintf(t->out, "%*s}", 2 * depth, "");
        break;
    case IR_CALL:
        fprintf(t->out, "call %s", ir_get_body(t->p, s->name)->name);
        break;
    }
    fputs("\n", t->out);
}

static void print_list(const Printer *t, Ref first, int depth)
{
    const IrStatement *s;
    for (s = ir_get_statement(t->p, first); s != NULL; s = ir_get_statement(t->p, s->next))
        print_statement(t, s, depth);
}

static void print_names(const Printer *t, IrList list)
{
    uint32_t i;
    fputs(" (", t->out);
    for (i = 0; i < list.count; i++)
        fprintf(t->out, " %s", ir_get_object(t->p, ir_get_name(t->p, list.first + i))->name);
    fputs(" )", t->out);
}

static void print_body(const Printer *t)
{
    const IrBody *b = t->body;
    fprintf(t->out, "%s %s", b->entry ? "entry" : "fun", b->name);
    if (b->entry) {
        fputs(" tests", t->out);
        print_names(t, b->tests);
    } else {
        print_names(t, b->arguments);
        print_names(t, b->results);
    }
    fputs(" {\n", t->out);
    print_list(t, b->first, 1);
    fputs("}\n", t->out);
}

static void print_object(const Ir *p, const IrObject *o, FILE *out)
{
    static const char *const kinds[] = {"const", "state", "work", "in", "out"};
    uint64_t i;
    fprintf(out, "%s %s %" PRIu64 " %" PRIu64, kinds[o->kind], o->name, o->len, o->max);
    fputs(o->kind == IR_CONST ? " {" : "", out);
    for (i = 0; o->kind == IR_CONST && i < o->len; i++)
        fprintf(out, " %" PRIu32, *ir_get_cell(p, o->cells + (Ref)i));
    fputs(o->kind == IR_CONST ? " }\n" : "\n", out);
}

int ir_print(const Ir *p, FILE *out)
{
    Printer t = {p, NULL, out};
    const IrObject *o;
    int kind;
    Ref i;
    for (kind = IR_CONST; kind <= IR_OUT; kind++)
        for (i = 1; (o = ir_get_object(p, i)) != NULL; i++)
            if ((int)o->kind == kind)
                print_object(p, o, out);
    for (i = 1; (t.body = ir_get_body(p, i)) != NULL; i++)
        print_body(&t);
    return !ferror(out);
}
