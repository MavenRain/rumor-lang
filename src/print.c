/* The canonical printer keeps its output within the parser depth limit. */
#include <stdio.h>
#include <string.h>
#include "identity.h"

typedef enum { ANY, APPLIED, ATOMIC } Rank;

static void put(Output *out, const char *data, size_t len)
{
    if (out->digest != NULL) {
        sha3_feed(out->digest, data, len);
        out->len += len;
        return;
    }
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

/* The index of the next binder. */
static unsigned next_index(const Output *out)
{
    return out->bound == NULL ? 0 : out->bound->index + 1;
}

/* A resolved text has an index in place of a bound name. */
static void bound_name(Output *out, Text name, unsigned index)
{
    char indexed[32];
    if (out->known == NULL) {
        text(out, name);
        return;
    }
    snprintf(indexed, sizeof indexed, "%s%u", out->naming != NULL ? out->naming->prefix : "_v", index);
    word(out, indexed);
}

/* Pays for one step of a search. A search without a limit is free. */
static int step(Output *out)
{
    if (out->search == NULL)
        return 1;
    if (*out->search == 0) {
        out->doubt |= CUT_SHORT;
        return 0;
    }
    *out->search -= 1;
    return 1;
}

/* A name in a resolved text is the innermost bound name, then an earlier
   item, then a built-in name. An unchecked item can also have an undeclared
   name. It is printed as it is, so it can look like an index. A dotted name
   is never bound, but it needs the hash of its item as each name does. */
static void reference(Output *out, const Token *value, int after_fin)
{
    const Bound *bound = value->kind == NAME ? out->bound : NULL;
    const Naming *naming = out->naming;
    const Identity *item;
    if (naming != NULL && value->kind == HASH) {
        Text name = naming->name_of(naming->view, value->text);
        int wrap = after_fin && (name.data[0] == '#' || memchr(name.data, '.', name.len) != NULL);
        if (wrap)
            word(out, "(");
        text(out, name);
        if (wrap)
            word(out, ")");
        return;
    }
    if (out->known == NULL || (value->kind != NAME && value->kind != QUALIFIED)) {
        out->doubt |= out->known != NULL && value->kind == HASH ? HAS_HASH : 0;
        token(out, value);
        return;
    }
    while (bound != NULL && step(out) && !same_text(bound->name, value->text))
        bound = bound->outer;
    if (bound != NULL) {
        bound_name(out, value->text, bound->index);
        return;
    }
    item = out->known->names[name_bucket(value->text)];
    while (item != NULL && step(out) && !same_text(item->name, value->text))
        item = item->newer;
    if (item == NULL || (out->before != NULL && item >= out->before)) {
        out->doubt |= value->text.data[0] == '_' ? OPEN_NAME : 0;
        if (naming != NULL && naming->free_name != NULL)
            naming->free_name(naming->view, value->text);
        token(out, value);
        return;
    }
    /* An earlier item can turn a bare size name into a parenthesized hash. */
    if (after_fin && out->depth >= MAX_DEPTH)
        out->too_deep = 1;
    word(out, after_fin ? "(#" : "#");
    word(out, item->hash);
    if (after_fin)
        word(out, ")");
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
    case FINITE: case SIZED_FINITE: case APPLY: case SIMPLE_PATH: case DEPENDENT_PATH:
    case MEET_TERM: case JOIN_TERM: case QUOTIENT:
    case AT_TERM: case TRANSPORT_TERM: case HCOMP_TERM:
    case MONOID_TERM: case PRESENT_TERM: case PUSH_TERM:
    case OBSERVE_TERM: case SELECT_TERM: case TRUNC_TERM: return APPLIED;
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

/* Fin takes only a number or a simple name without parentheses. A hash
   can become a simple name on export, and a name can resolve to a hash. */
static void finite_size(Output *out, const Term *size)
{
    if (size->form == ATOM && (size->as.atom.kind == NUMBER || size->as.atom.kind == NAME
        || (size->as.atom.kind == HASH && out->naming != NULL))) {
        reference(out, &size->as.atom, 1);
        return;
    }
    word(out, "(");
    term(out, size, ANY);
    word(out, ")");
}

/* Prints the body of a binder with its name in scope. */
static void scope(Output *out, Text name, const Term *t)
{
    Bound inner = {name, next_index(out), out->bound};
    out->bound = &inner;
    term(out, t, ANY);
    out->bound = inner.outer;
}

static void binder(Output *out, const Term *t)
{
    word(out, "(");
    bound_name(out, t->as.binder.name, next_index(out));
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

/* Each entry prints the parts that the parser gave it. */
static void entries(Output *out, const TableEntry *first)
{
    const TableEntry *entry;
    word(out, " {");
    for (entry = first; entry != NULL; entry = entry->next) {
        int query = entry->first.kind == NAME;
        if (entry->first.kind != BAD)
            token(out, &entry->first);
        if (entry->second.kind == NUMBER) {
            word(out, " -> ");
            token(out, &entry->second);
        }
        if (query)
            operand(out, entry->arg);
        else if (entry->arg != NULL)
            term(out, entry->arg, ANY);
        if (entry->next != NULL)
            word(out, ", ");
    }
    word(out, "}");
}

static void monoid(Output *out, const Term *t)
{
    word(out, "monoid ");
    token(out, &t->as.table.size);
    word(out, " ");
    token(out, &t->as.table.unit);
    if (t->as.table.depth.kind == NUMBER) {
        word(out, " ");
        token(out, &t->as.table.depth);
    }
    entries(out, t->as.table.rows);
}

static void push(Output *out, const Term *t)
{
    word(out, "push ");
    token(out, &t->as.operation.name);
    operand(out, t->as.operation.arg);
    operand(out, t->as.operation.target);
}

static void inspect(Output *out, const char *name, const Term *t)
{
    word(out, name);
    operand(out, t->as.operation.target);
    entries(out, t->as.operation.entries);
}

static void truncation(Output *out, const Term *t)
{
    word(out, t->as.trunc.negative ? "trunc -" : "trunc ");
    text(out, t->as.trunc.level);
    operand(out, t->as.trunc.type);
}

static void quotient(Output *out, const char *name, const Term *t)
{
    const Field *field;
    word(out, name);
    if (t->as.quotient.presentation != NULL) {
        operand(out, t->as.quotient.presentation);
        return;
    }
    word(out, t->as.quotient.kind == CELL ? " (cell {" : " (cocell {");
    for (field = t->as.quotient.fields; field != NULL; field = field->next) {
        token(out, &field->name);
        word(out, " : ");
        term(out, field->type, ANY);
        if (field->image != NULL) {
            word(out, " := ");
            term(out, field->image, ANY);
        } else if (field->mapped) {
            word(out, " :=");
            entries(out, field->rows);
        }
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
    scope(out, t->as.binder.name, t->as.binder.body);
}

static void local(Output *out, const Term *t)
{
    word(out, "let ");
    bound_name(out, t->as.local.name, next_index(out));
    word(out, " : ");
    term(out, t->as.local.type, ANY);
    word(out, " := ");
    term(out, t->as.local.value, ANY);
    word(out, " in ");
    scope(out, t->as.local.name, t->as.local.body);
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
        reference(out, &face->dimension, 0);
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
        reference(out, &t->as.atom, 0);
        break;
    case UNIVERSE:
        word(out, is_zero(t->as.number) ? "Type" : "Type ");
        if (!is_zero(t->as.number))
            text(out, t->as.number);
        break;
    case SIZED_FINITE:
        word(out, "Fin ");
        finite_size(out, t->as.size);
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
        scope(out, t->as.binder.name, t->as.binder.body);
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
        quotient(out, "quot", t);
        break;
    case PRESENT_TERM:
        quotient(out, "present", t);
        break;
    case MONOID_TERM:
        monoid(out, t);
        break;
    case PUSH_TERM:
        push(out, t);
        break;
    case OBSERVE_TERM:
        inspect(out, "observe", t);
        break;
    case SELECT_TERM:
        inspect(out, "select", t);
        break;
    case TRUNC_TERM:
        truncation(out, t);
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
    text(out, item->start.text);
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
    word(out, "\n");
}

/* The part of an item after its name, or only its type. The sizes of a family
   are bound names in both. A type starts without a space. */
static void sized(Output *out, const Item *item, const Selection *size, int whole)
{
    if (size != NULL) {
        Bound inner = {size->name, next_index(out), out->bound};
        word(out, whole || size != item->as.decl.sizes ? " (" : "(");
        bound_name(out, size->name, inner.index);
        word(out, " : Size)");
        out->bound = &inner;
        out->depth++;
        sized(out, item, size->next, whole);
        out->depth--;
        out->bound = inner.outer;
        return;
    }
    if (whole || item->as.decl.sizes != NULL)
        word(out, " : ");
    term(out, item->as.decl.type, ANY);
    if (!whole)
        return;
    word(out, " := ");
    term(out, item->as.decl.body, ANY);
}

static void declaration(Output *out, const Item *item, Text name)
{
    text(out, item->start.text);
    word(out, " ");
    text(out, name);
    sized(out, item, item->as.decl.sizes, 1);
    word(out, "\n");
}

void print_resolved_item(Output *out, const Item *item)
{
    static const Text hidden = {"_", 1};
    declaration(out, item, hidden);
}

void print_resolved_type(Output *out, const Item *item)
{
    sized(out, item, item->as.decl.sizes, 0);
    word(out, "\n");
}

void print_named_item(Output *out, const Item *item, Text name)
{
    declaration(out, item, name);
}

void print_text(Output *out, Text value)
{
    text(out, value);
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
        if (item->start.kind == IMPORT)
            import(out, item);
        else
            declaration(out, item, item->name);
    }
    if (comment != NULL && file->items != NULL)
        word(out, "\n");
    while (comment != NULL)
        comment = comment_line(out, comment);
}
