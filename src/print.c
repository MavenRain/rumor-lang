/* The canonical printer keeps its output within the parser depth limit. */
#include <string.h>
#include "syntax.h"

typedef enum { ANY, APPLIED, ATOMIC } Rank;

static void put(Output *out, const char *data, size_t len)
{
    out->full = out->full || len > MAX_BYTES - out->len;
    if (!out->full) {
        memcpy(out->data + out->len, data, len);
        out->len += len;
    }
}

static void word(Output *out, const char *text)
{
    put(out, text, strlen(text));
}

static void text(Output *out, Text value)
{
    put(out, value.data, value.len);
}

static void lower(Output *out, Text value)
{
    size_t i;
    for (i = 0; i < value.len; i++) {
        char c = value.data[i];
        c = (c >= 'A' && c <= 'F') ? (char)(c - 'A' + 'a') : c;
        put(out, &c, 1);
    }
}

static void token(Output *out, const Token *value)
{
    if (value->kind == HASH)
        lower(out, value->text);
    else
        text(out, value->text);
}

static int is_zero(Text number)
{
    return number.len == 1 && number.data[0] == '0';
}

static Rank rank(const Term *t)
{
    switch (t->form) {
    case ATOM: return ATOMIC;
    case UNIVERSE: return is_zero(t->as.number) ? ATOMIC : APPLIED;
    case LAMBDA: case PI: case FUNCTION: case LINE_TERM: case LET_TERM: return ANY;
    case FINITE: case APPLY: case SIMPLE_PATH: case DEPENDENT_PATH:
    case MEET_TERM: case JOIN_TERM: case QUOTIENT:
    case AT_TERM: case TRANSPORT_TERM: case HCOMP_TERM: return APPLIED;
    }
    return ANY;
}

static void body(Output *out, const Term *t);

static void term(Output *out, const Term *t, Rank least)
{
    int wrap = rank(t) < least;
    /* A full term or a pair of parentheses enters term in the parser.
       The head and plain operands of an application share its depth. */
    int nested = least == ANY || wrap;
    out->depth += nested;
    if (wrap)
        word(out, "(");
    body(out, t);
    if (wrap)
        word(out, ")");
    out->depth -= nested;
}

static void operand(Output *out, const Term *t)
{
    word(out, " ");
    term(out, t, ATOMIC);
}

static void binder(Output *out, const Term *t)
{
    word(out, "(");
    text(out, t->as.binder.name);
    word(out, " : ");
    term(out, t->as.binder.domain, ANY);
    word(out, ")");
}

/* Distinguish a numeric argument from a level. At the depth limit the
   explicit zero keeps the head unambiguous without another nested term. */
static void apply(Output *out, const Term *t)
{
    const Term *head = t->as.app.head;
    const Term *first = t->as.app.first->term;
    const Arg *arg;
    if (head->form == UNIVERSE && is_zero(head->as.number)
        && first->form == ATOM && first->as.atom.kind == NUMBER)
        word(out, out->depth == MAX_DEPTH ? "Type 0" : "(Type)");
    else
        term(out, head, APPLIED);
    for (arg = t->as.app.first; arg != NULL; arg = arg->next)
        operand(out, arg->term);
}

static void quotient(Output *out, const Term *t)
{
    const Field *field;
    word(out, t->as.quotient.kind == CELL ? "quot (cell {" : "quot (cocell {");
    for (field = t->as.quotient.fields; field != NULL; field = field->next) {
        text(out, field->name);
        word(out, " : ");
        term(out, field->type, ANY);
        if (field->next != NULL)
            word(out, ", ");
    }
    word(out, "}) by");
    operand(out, t->as.quotient.monoid);
}

static void path(Output *out, const char *name, const Term *t)
{
    word(out, name);
    operand(out, t->as.path.family);
    operand(out, t->as.path.left);
    operand(out, t->as.path.right);
}

static void interval(Output *out, const char *name, const Term *t)
{
    word(out, name);
    operand(out, t->as.pair.left);
    operand(out, t->as.pair.right);
}

static void lambda(Output *out, const char *name, const Term *t)
{
    word(out, name);
    binder(out, t);
    word(out, " => ");
    term(out, t->as.binder.body, ANY);
}

static void local(Output *out, const Term *t)
{
    word(out, "let ");
    text(out, t->as.local.name);
    word(out, " : ");
    term(out, t->as.local.type, ANY);
    word(out, " := ");
    term(out, t->as.local.value, ANY);
    word(out, " in ");
    term(out, t->as.local.body, ANY);
}

static void use(Output *out, const Term *t)
{
    word(out, "at");
    operand(out, t->as.use.path);
    operand(out, t->as.use.index);
}

static void move(Output *out, const Term *t)
{
    word(out, "transport");
    operand(out, t->as.move.family);
    operand(out, t->as.move.from);
    operand(out, t->as.move.to);
    operand(out, t->as.move.value);
}

static void box(Output *out, const Term *t)
{
    const Face *face;
    word(out, "hcomp");
    operand(out, t->as.box.type);
    operand(out, t->as.box.base);
    word(out, " {");
    for (face = t->as.box.faces; face != NULL; face = face->next) {
        token(out, &face->dimension);
        word(out, " = ");
        token(out, &face->end);
        word(out, " => ");
        term(out, face->tube, ANY);
        if (face->next != NULL)
            word(out, ", ");
    }
    word(out, "}");
}

static void body(Output *out, const Term *t)
{
    switch (t->form) {
    case ATOM:
        token(out, &t->as.atom);
        break;
    case UNIVERSE:
        word(out, is_zero(t->as.number) ? "Type" : "Type ");
        if (!is_zero(t->as.number))
            text(out, t->as.number);
        break;
    case FINITE:
        word(out, "Fin ");
        text(out, t->as.number);
        break;
    case APPLY:
        apply(out, t);
        break;
    case LAMBDA:
        lambda(out, "fun ", t);
        break;
    case PI:
        binder(out, t);
        word(out, " -> ");
        term(out, t->as.binder.body, ANY);
        break;
    case FUNCTION:
        term(out, t->as.pair.left, APPLIED);
        word(out, " -> ");
        term(out, t->as.pair.right, ANY);
        break;
    case SIMPLE_PATH:
        path(out, "Path", t);
        break;
    case DEPENDENT_PATH:
        path(out, "PathP", t);
        break;
    case MEET_TERM:
        interval(out, "meet", t);
        break;
    case JOIN_TERM:
        interval(out, "join", t);
        break;
    case QUOTIENT:
        quotient(out, t);
        break;
    case LET_TERM:
        local(out, t);
        break;
    case LINE_TERM:
        lambda(out, "line ", t);
        break;
    case AT_TERM:
        use(out, t);
        break;
    case TRANSPORT_TERM:
        move(out, t);
        break;
    case HCOMP_TERM:
        box(out, t);
        break;
    }
}

static void import(Output *out, const Item *item)
{
    const Selection *name;
    word(out, " ");
    token(out, &item->as.import.source);
    if (item->as.import.source.kind == HASH) {
        word(out, " as ");
        text(out, item->name);
    }
    for (name = item->as.import.names; name != NULL; name = name->next) {
        word(out, name == item->as.import.names ? " (" : ", ");
        text(out, name->name);
        if (name->next == NULL)
            word(out, ")");
    }
}

static void declaration(Output *out, const Item *item)
{
    word(out, " ");
    text(out, item->name);
    word(out, " : ");
    term(out, item->as.decl.type, ANY);
    word(out, " := ");
    term(out, item->as.decl.body, ANY);
}

/* A comment belongs to an item when it is above it, inside it, or after
   it on its last line. */
static int belongs(const Comment *comment, const Item *item)
{
    return comment->token.at.line <= item->end_line
        && (item->next == NULL || comment->token.text.data < item->next->start.text.data);
}

static const Comment *comment_line(Output *out, const Comment *comment)
{
    text(out, comment->token.text);
    word(out, "\n");
    return comment->next;
}

void print_file(Output *out, const File *file)
{
    const Comment *comment = file->comments;
    const Item *item;
    for (item = file->items; item != NULL; item = item->next) {
        if (item != file->items && item->start.kind != IMPORT)
            word(out, "\n");
        while (comment != NULL && belongs(comment, item))
            comment = comment_line(out, comment);
        text(out, item->start.text);
        if (item->start.kind == IMPORT)
            import(out, item);
        else
            declaration(out, item);
        word(out, "\n");
    }
    if (comment != NULL && file->items != NULL)
        word(out, "\n");
    while (comment != NULL)
        comment = comment_line(out, comment);
}
