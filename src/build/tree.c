/* The text of an item as a tree. The checker gives the type of each part. The
   text was accepted before, so a refusal here is for a form without a tree, or
   for a tree that is too large. */
#include <stdlib.h>
#include <string.h>
#include "cells.h"
#include "tree.h"

/* The names in scope at a term, the innermost one first, with their numbers. */
typedef struct Numbered Numbered;
struct Numbered {
    const Numbered *outer;
    const Scope *local;
    unsigned name;
};

/* The sizes are in the scope and not in the bound names. */
typedef struct {
    Scope *scope;
    const Numbered *bound;
    unsigned depth;
} Place;

/* The names that a term binds itself. */
typedef struct Hidden Hidden;
struct Hidden {
    const Hidden *outer;
    Text name;
};

static Tree *term(Trees *t, const Place *p, Term *e, Value *expected);

static Text words(const char *text)
{
    return (Text){text, strlen(text)};
}

Trees *trees_new(Kernel *k, Refusal *no)
{
    Trees *t = calloc(1, sizeof *t);
    if (t == NULL) {
        *no = (Refusal){&ir_limit, words("memory for the tree"), sizeof *t, 0};
        return NULL;
    }
    t->k = k;
    t->no = no;
    t->stored.known = &t->known;
    return t;
}

/* The checker can stop while the store is open. */
void trees_free(Trees *t)
{
    StoredItem *s = t != NULL ? t->texts : NULL;
    if (t != NULL)
        store_done();
    while (s != NULL) {
        StoredItem *older = s->older;
        free((char *)s->row.text.data);
        free(s->slots);
        free(s);
        s = older;
    }
    free(t);
}

Tree *tree_refuse(Trees *t, const Fault *why, Text name, uint64_t got, uint64_t cap)
{
    if (t->no->why == NULL)
        *t->no = (Refusal){why, name, got, cap};
    return NULL;
}

Tree *tree_node(Trees *t, TreeKind kind, Position at)
{
    Tree *n;
    if (t->count == TREE_NODES)
        return tree_refuse(t, &ir_limit, words("nodes of the tree"), (uint64_t)TREE_NODES + 1, TREE_NODES);
    n = &t->node[t->count++];
    n->kind = kind;
    n->at = at;
    return n;
}

/* The cap of the texts from the store and of their slots, in bytes. */
enum { STORED_TEXTS = 33554432 };

/* The hash of a definition is that of the prefix and its text. */
static int text_is(Text text, const char *hash)
{
    static const char prefix[] = "rumor-v1\n";
    Sha3 digest = {{0}, 0};
    char actual[HASH_LEN + 1];
    sha3_feed(&digest, prefix, sizeof prefix - 1);
    sha3_feed(&digest, text.data, text.len);
    sha3_finish(&digest, actual);
    return strcmp(actual, hash) == 0;
}

static int more_bytes(Trees *t, uint64_t size)
{
    if (size > STORED_TEXTS - t->text_bytes) {
        tree_refuse(t, &ir_limit, words("texts from the store"), t->text_bytes + size, STORED_TEXTS);
        return 0;
    }
    t->text_bytes += size;
    return 1;
}

static int one_item(File *file, Slot *slots, Text source)
{
    memset(file, 0, sizeof *file);
    file->arena = slots;
    file->source = source;
    return parse_file(file) && file->items != NULL && file->items->next == NULL && file->items->start.kind != IMPORT;
}

/* The scope `stored` has each item under its hash. The hash then is a name with
   the kind QUALIFIED, which is never a local name, a size or a built-in name. The
   token is in slots of our own. */
static void bring_use(void *to, const Token *name)
{
    Trees *t = to;
    Item want = {0};
    if (name->kind != HASH)
        return;
    if (visible_global(t->k, name->text) == NULL) {
        want.name = name->text;
        want.as.import.source = *name;
        import_stored(t->k, &want);
    }
    ((Token *)name)->kind = QUALIFIED;
}

static void bring_uses(Trees *t, StoredItem *s)
{
    Kernel *k = t->k;
    Unit *unit = k->unit;
    File *file = t->stored.file;
    unsigned limit = k->limit;
    Position start = k->start;
    refuel(k);
    t->stored.file = &s->file;
    k->unit = &t->stored;
    k->limit = 0;
    tree_names(s->file.items->as.decl.type, bring_use, t);
    tree_names(s->file.items->as.decl.body, bring_use, t);
    store_done();
    t->stored.file = file;
    k->unit = unit;
    k->limit = limit;
    k->start = start;
}

/* The first parse gives the number of the slots that the item gets. */
static const Item *parsed(Trees *t, StoredItem *s, Text name)
{
    int good = one_item(&s->file, t->arena, s->row.text);
    size_t used = s->file.used;
    const Fault *why = s->file.error.fault;
    memset(t->arena, 0, used * sizeof *t->arena);
    if (good && !more_bytes(t, used * sizeof *s->slots))
        return NULL;
    s->slots = good ? calloc(used, sizeof *s->slots) : NULL;
    if (good && s->slots == NULL)
        tree_refuse(t, &ir_limit, words("memory for a text"), used * sizeof *s->slots, 0);
    else if (!good || !one_item(&s->file, s->slots, s->row.text))
        tree_refuse(t, why != NULL ? why : &store_invalid, name, 0, 0);
    else
        return s->file.items;
    return NULL;
}

/* The text can be different from the one that the checker read. The entry is in
   the list first, so trees_free frees it on each way out. */
static StoredItem *read_again(Trees *t, const Global *g)
{
    StoredItem *s = calloc(1, sizeof *s);
    const Fault *why;
    const Item *item;
    if (s == NULL) {
        tree_refuse(t, &ir_limit, words("memory for a text"), sizeof *s, 0);
        return NULL;
    }
    s->hash = g->identity->hash;
    s->older = t->texts;
    t->texts = s;
    why = store_read(t->k->root.file->store);
    if (why == NULL)
        why = store_text(s->hash, &s->row);
    store_done();
    if (why == NULL && (s->row.text.data == NULL || !text_is(s->row.text, s->hash)))
        why = &store_invalid;
    if (why != NULL)
        tree_refuse(t, why, g->name, 0, 0);
    item = why == NULL && more_bytes(t, s->row.text.len) ? parsed(t, s, g->name) : NULL;
    if (item != NULL)
        bring_uses(t, s);
    s->item = item;
    return s;
}

static StoredItem *stored_of(Trees *t, const Global *g)
{
    StoredItem *s = t->texts;
    while (s != NULL && strcmp(s->hash, g->identity->hash) != 0)
        s = s->older;
    return s != NULL ? s : read_again(t, g);
}

/* An item from the store has no home. */
const Item *tree_text(Trees *t, const Global *g)
{
    const Item *item;
    if (g->home == NULL) {
        const StoredItem *s = stored_of(t, g);
        return s != NULL ? s->item : NULL;
    }
    if (g->family != 0) {
        const Family *family = &t->k->cells[g->family - 1].family;
        return family->text == family->home->file ? family->item : NULL;
    }
    item = g->serial != 0 ? g->home->file->items : NULL;
    while (item != NULL && (item->start.kind == IMPORT || !same_text(item->name, g->name)))
        item = item->next;
    return item;
}

static int is_hidden(const Hidden *h, Text name)
{
    while (h != NULL && !same_text(h->name, name))
        h = h->outer;
    return h != NULL;
}

/* `left` is NULL, or the walk goes past the terms that are constants in it. */
typedef struct {
    NameUse use;
    void *to;
    const Trees *left;
} Names;

/* The place of the term in `closed`, or the free place for it. */
static unsigned term_place(const Trees *t, const Term *e)
{
    unsigned i = (unsigned)((uintptr_t)e / sizeof(void *) % TREE_TERMS);
    while (t->closed[i] != NULL && t->closed[i] != e)
        i = (i + 1) % TREE_TERMS;
    return i;
}

static void name_use(const Token *name, const Hidden *h, const Names *u)
{
    if (name->kind == QUALIFIED || name->kind == HASH || (name->kind == NAME && !is_hidden(h, name->text)))
        u->use(u->to, name);
}

static void walk(const Term *e, const Hidden *h, const Names *u);

static void walk_entries(const TableEntry *entry, const Hidden *h, const Names *u)
{
    for (; entry != NULL; entry = entry->next)
        walk(entry->arg, h, u);
}

static void walk_fields(const Field *field, const Hidden *h, const Names *u)
{
    for (; field != NULL; field = field->next) {
        walk(field->type, h, u);
        walk(field->image, h, u);
        walk_entries(field->rows, h, u);
    }
}

/* The parts of a term in the order of the text. */
static void walk(const Term *e, const Hidden *h, const Names *u)
{
    const Arg *arg;
    const Face *face;
    Hidden own = {h, {"", 0}};
    if (e == NULL || (u->left != NULL && u->left->closed[term_place(u->left, e)] == e))
        return;
    switch (e->form) {
    case ATOM:
        name_use(&e->as.atom, h, u);
        break;
    case UNIVERSE:
    case FINITE:
    case MONOID_TERM:
        break;
    case SIZED_FINITE:
        walk(e->as.size, h, u);
        break;
    case APPLY:
        walk(e->as.app.head, h, u);
        for (arg = e->as.app.first; arg != NULL; arg = arg->next)
            walk(arg->term, h, u);
        break;
    case LAMBDA:
    case PI:
    case LINE_TERM:
        own.name = e->as.binder.name;
        walk(e->as.binder.domain, h, u);
        walk(e->as.binder.body, &own, u);
        break;
    case FUNCTION:
    case MEET_TERM:
    case JOIN_TERM:
        walk(e->as.pair.left, h, u);
        walk(e->as.pair.right, h, u);
        break;
    case SIMPLE_PATH:
    case DEPENDENT_PATH:
        walk(e->as.path.family, h, u);
        walk(e->as.path.left, h, u);
        walk(e->as.path.right, h, u);
        break;
    case QUOTIENT:
    case PRESENT_TERM:
        walk_fields(e->as.quotient.fields, h, u);
        walk(e->as.quotient.monoid, h, u);
        walk(e->as.quotient.presentation, h, u);
        break;
    case LET_TERM:
        own.name = e->as.local.name;
        walk(e->as.local.type, h, u);
        walk(e->as.local.value, h, u);
        walk(e->as.local.body, &own, u);
        break;
    case AT_TERM:
        walk(e->as.use.path, h, u);
        walk(e->as.use.index, h, u);
        break;
    case TRANSPORT_TERM:
        walk(e->as.move.family, h, u);
        walk(e->as.move.from, h, u);
        walk(e->as.move.to, h, u);
        walk(e->as.move.value, h, u);
        break;
    case HCOMP_TERM:
        walk(e->as.box.type, h, u);
        for (face = e->as.box.faces; face != NULL; face = face->next) {
            name_use(&face->dimension, h, u);
            walk(face->tube, h, u);
        }
        walk(e->as.box.base, h, u);
        break;
    case PUSH_TERM:
    case OBSERVE_TERM:
    case SELECT_TERM:
        walk(e->as.operation.arg, h, u);
        walk(e->as.operation.target, h, u);
        walk_entries(e->as.operation.entries, h, u);
        break;
    case TRUNC_TERM:
        walk(e->as.trunc.type, h, u);
        break;
    }
}

void tree_names(const Term *e, NameUse use, void *to)
{
    tree_names_left(NULL, e, use, to);
}

void tree_names_left(const Trees *t, const Term *e, NameUse use, void *to)
{
    Names u = {use, to, t};
    walk(e, NULL, &u);
}

/* As local_binding of the checker, without fuel. */
static const Scope *binding(const Scope *s, const Token *name)
{
    while (s != NULL && (name->kind != NAME || !same_text(s->name, name->text)))
        s = s->outer;
    return s;
}

typedef struct {
    const Scope *scope;
    int found, bound;
} SizeUse;

static void size_use(void *to, const Token *name)
{
    SizeUse *u = to;
    const Scope *s = binding(u->scope, name);
    u->found |= s != NULL && is_size_entry(s);
    u->bound |= s != NULL;
}

static int names_size(const Scope *s, const Term *e)
{
    SizeUse u = {s, 0, 0};
    tree_names(e, size_use, &u);
    return u.found;
}

/* No size and no name from outside of the term, also in a written type. */
static int stands_alone(const Scope *s, const Term *e)
{
    SizeUse u = {s, 0, 0};
    tree_names(e, size_use, &u);
    return !u.bound;
}

static Tree *no_tree(Trees *t, Text name)
{
    return tree_refuse(t, &ir_rule, name, 0, 0);
}

/* A node with the type and the mark `open` of the term. */
static Tree *begin(Trees *t, const Place *p, TreeKind kind, const Term *e, Value *type)
{
    Tree *n;
    if (p->depth > TREE_NEST)
        return tree_refuse(t, &ir_limit, words("nesting of the tree"), p->depth, TREE_NEST);
    n = tree_node(t, kind, e->at);
    if (n != NULL) {
        n->type = type;
        n->open = names_size(p->scope, e);
    }
    return n;
}

static Place below(const Place *p)
{
    return (Place){p->scope, p->bound, p->depth + 1};
}

static Place bind(Trees *t, const Place *p, Numbered *own, Scope *local)
{
    *own = (Numbered){p->bound, local, ++t->names};
    return (Place){local, own, p->depth + 1};
}

/* The node with these two parts. The second one can be absent, and then `two`
   is 0. A part of NULL is a refusal. */
static Tree *with_parts(Tree *n, Tree *a, Tree *b, int two)
{
    if (n == NULL || a == NULL || (two && b == NULL))
        return NULL;
    n->first = a;
    a->next = b;
    return n;
}

static Tree *inferred(Trees *t, const Place *p, Term *e)
{
    return term(t, p, e, infer(t->k, p->scope, e).type);
}

static Tree *function(Trees *t, const Place *p, Term *e, Value *expected)
{
    Kernel *k = t->k;
    Tree *n = begin(t, p, TREE_FUN, e, expected);
    Judgement domain;
    Numbered own;
    Place in;
    if (n == NULL)
        return NULL;
    if (expected->op != K_PI)
        return no_tree(t, e->as.binder.name);
    domain = formation(k, p->scope, e->as.binder.domain);
    in = bind(t, p, &own,
        bind_local(k, p->scope, e->as.binder.name, domain.code, eval(k, domain.code, environment(p->scope)), NULL));
    n->name = own.name;
    return with_parts(n, term(t, &in, e->as.binder.body, apply(k, expected, in.scope->env->value)), NULL, 0);
}

/* A type that does not start with a local name or an item. It is one node without
   parts, because no value is in it. */
static int is_written_type(Trees *t, const Place *p, const Term *e, const Value *type)
{
    const Term *head = e->form == APPLY ? e->as.app.head : e;
    int named = head->form == ATOM && (head->as.atom.kind == NAME || head->as.atom.kind == QUALIFIED);
    return type->op == K_TYPE &&
           !(named && (binding(p->scope, &head->as.atom) != NULL || visible_global(t->k, head->as.atom.text) != NULL));
}

static Tree *local(Trees *t, const Place *p, Term *e, Value *expected)
{
    Kernel *k = t->k;
    Tree *n = begin(t, p, TREE_LET, e, expected), *value;
    Place out = below(p), in;
    Judgement domain;
    Value *type;
    Code *definition;
    Numbered own;
    if (n == NULL)
        return NULL;
    domain = formation(k, p->scope, e->as.local.type);
    type = eval(k, domain.code, environment(p->scope));
    definition = check(k, p->scope, e->as.local.value, type);
    value = term(t, &out, e->as.local.value, type);
    if (value == NULL)
        return NULL;
    in = bind(t, p, &own, bind_local(k, p->scope, e->as.local.name, domain.code, type, definition));
    n->name = own.name;
    return with_parts(n, value, term(t, &in, e->as.local.body, expected), 1);
}

static Tree *choice(Trees *t, const Place *p, Term *e, Value *expected)
{
    Tree *n = begin(t, p, TREE_SELECT, e, expected), **end;
    const TableEntry *arm = e->as.operation.entries;
    Place in = below(p);
    if (n == NULL)
        return NULL;
    n->first = inferred(t, &in, e->as.operation.target);
    for (end = &n->first; *end != NULL && arm != NULL; arm = arm->next) {
        end = &(*end)->next;
        *end = term(t, &in, arm->arg, expected);
    }
    return *end != NULL ? n : NULL;
}

/* The built-in names without arguments that are values. */
static const struct {
    const char *word;
    Builtin fn;
} plain[] = {
    {"unit", B_UNIT}, {"false", B_FALSE}, {"true", B_TRUE}, {"none", B_NONE}, {"blank", B_BLANK}, {"void", B_VOID}
};

static Tree *plain_builtin(Trees *t, const Place *p, Term *e, Value *expected)
{
    size_t i = 0, count = sizeof plain / sizeof plain[0];
    Text word = e->as.atom.text;
    Tree *n;
    while (i < count && !same_text(words(plain[i].word), word))
        i++;
    if (i == count)
        return no_tree(t, word);
    n = begin(t, p, TREE_BUILTIN, e, expected);
    if (n != NULL) {
        n->fn = plain[i].fn;
        n->text = word;
    }
    return n;
}

/* The type of a part of a type, from its schema. */
static Tree *part(Trees *t, const Place *p, Term *e, Schema *schema)
{
    return schema != NULL ? term(t, p, e, quotient(t->k, schema)) : no_tree(t, words("a part without a type"));
}

/* The key x of a store m, in the order x, m. */
static Tree *keyed(Trees *t, const Place *p, Tree *n, Term *x, Term *m)
{
    Value *type = infer(t->k, p->scope, m).type;
    Schema *store = schema_of(type);
    Tree *key;
    if (store == NULL || (store->shape != MAPPING && store->shape != SUBSET))
        return no_tree(t, n->text);
    key = part(t, p, x, store->a);
    return key != NULL ? with_parts(n, key, term(t, p, m, type), 1) : NULL;
}

/* The type of the numbers below n, or NULL after a refusal. */
static Value *rank_type(Trees *t, Position at, Text name, uint64_t n)
{
    if (n > UINT32_MAX) {
        tree_refuse(t, &ir_limit, name, n, UINT32_MAX);
        return NULL;
    }
    return eval(t->k, finite_type(t->k, at, natural(t->k, (unsigned)n)->digits).code, NULL);
}

/* The parts x and y, with their types. */
static Tree *two_parts(Trees *t, const Place *p, Tree *n, Term *x, Value *a, Term *y, Value *b)
{
    Tree *first = term(t, p, x, a);
    return first != NULL ? with_parts(n, first, term(t, p, y, b), 1) : NULL;
}

static Tree *paired(Trees *t, const Place *p, Tree *n, Term *x, Term *y)
{
    Schema *type = schema_of(n->type);
    if (type == NULL || type->shape != PRODUCT)
        return no_tree(t, n->text);
    return two_parts(t, p, n, x, quotient(t->k, type->a), y, quotient(t->k, type->b));
}

/* As items_type of the checker: a function from the numbers below the length. */
static Tree *table(Trees *t, const Place *p, Tree *n, Term *f)
{
    Kernel *k = t->k;
    Schema *row = row_schema(k, f->at, n->type);
    Value *ranks = rank_type(t, f->at, n->text, row->monoid->length);
    Code *items;
    unsigned key;
    if (ranks == NULL)
        return NULL;
    key = fresh(k, ranks)->key;
    items = constant(k, box_of(k, row->monoid->base, row->as.most));
    return with_parts(n, term(t, p, f, eval(k, binder_code(k, K_PI, key, constant(k, ranks), items), NULL)), NULL, 0);
}

static Tree *item(Trees *t, const Place *p, Tree *n, Term *x, Term *i)
{
    Value *type = infer(t->k, p->scope, x).type;
    Value *ranks = rank_type(t, i->at, n->text, row_schema(t->k, x->at, type)->monoid->length);
    return ranks != NULL ? two_parts(t, p, n, x, type, i, ranks) : NULL;
}

static Tree *joined(Trees *t, const Place *p, Tree *n, Term *x, Term *y)
{
    Kernel *k = t->k;
    Schema *row = row_schema(k, x->at, n->type);
    uint64_t all = row->monoid->length, a = vector_length(k, p->scope, x);
    if (a > all)
        return no_tree(t, n->text);
    return two_parts(t, p, n, x, vector_type(k, x->at, a, row), y, vector_type(k, y->at, all - a, row));
}

static Tree *picked(Trees *t, const Place *p, Tree *n, Term **args)
{
    Term *start = numeral_term(t->k, p->scope, args[1]), *length = numeral_term(t->k, p->scope, args[3]);
    if (start == NULL || length == NULL)
        return no_tree(t, n->text);
    n->start = digits_of(start->as.atom.text);
    n->length = digits_of(length->as.atom.text);
    n->down = minus_numeral(t->k, p->scope, args[2]) != NULL;
    return with_parts(n, inferred(t, p, args[0]), NULL, 0);
}

/* `repeat g x`: g is a number of the modulus below each power. */
static Tree *repeated(Trees *t, const Place *p, Tree *n, Term *g, Term *x)
{
    Schema *row = schema_of(n->type);
    Monoid *m = row != NULL && row->shape == BOX ? row->monoid : NULL;
    while (m != NULL && m->form == M_POWER)
        m = m->base;
    return m != NULL ? two_parts(t, p, n, g, modular_carrier(t->k, m), x, n->type) : no_tree(t, n->text);
}

/* A built-in name that no step lowers yet is refused with IR_FORM. */
static Tree *builtin(Trees *t, const Place *p, Term *e, Value *expected)
{
    Term *args[BUILTIN_ARGUMENTS] = {NULL, NULL, NULL, NULL};
    Text word = e->as.app.head->as.atom.text;
    Place in = below(p);
    Builtin fn;
    Tree *n;
    if (!builtin_parts(t->k, p->scope, e, &fn, args))
        return no_tree(t, word);
    n = begin(t, p, TREE_BUILTIN, e, expected);
    if (n == NULL)
        return NULL;
    n->fn = fn;
    n->text = word;
    if (fn == B_ONE)
        return n;
    if (fn == B_FIRST || fn == B_SECOND)
        return with_parts(n, inferred(t, &in, args[0]), NULL, 0);
    switch (fn) {
    case B_GET:
    case B_MEMBER:
        return keyed(t, &in, n, args[0], args[1]);
    case B_SOME:
    case B_LEFT:
    case B_RIGHT:
    case B_ONLY:
        return with_parts(n, part(t, &in, args[0], fn == B_RIGHT ? schema_of(n->type)->b : schema_of(n->type)->a), NULL, 0);
    case B_INDEX:
        return with_parts(n, inferred(t, &in, args[0]), NULL, 0);
    case B_TABLE:
        return table(t, &in, n, args[0]);
    case B_NTH:
        return item(t, &in, n, args[0], args[1]);
    case B_CONCAT:
        return joined(t, &in, n, args[0], args[1]);
    case B_PICK:
        return picked(t, &in, n, args);
    case B_TIMES:
        return two_parts(t, &in, n, args[1], expected, args[2], expected);
    case B_REPEAT:
        return repeated(t, &in, n, args[0], args[1]);
    case B_MINUS:
        return with_parts(n, term(t, &in, args[0], expected), NULL, 0);
    case B_PAIR:
        return paired(t, &in, n, args[0], args[1]);
    default:
        return tree_refuse(t, &ir_form, word, 0, 0);
    }
}

static Tree *number(Trees *t, const Place *p, const Term *e, Text digits, Value *expected)
{
    Tree *n = begin(t, p, TREE_NUMBER, e, expected);
    if (n != NULL)
        n->text = digits;
    return n;
}

/* A name of the scope that is not a size. */
static Tree *local_name(Trees *t, const Place *p, const Term *e, const Scope *local)
{
    const Numbered *b = p->bound;
    Tree *n = begin(t, p, TREE_NAME, e, local->type);
    while (b != NULL && b->local != local)
        b = b->outer;
    if (b == NULL)
        return no_tree(t, local->name);
    if (n != NULL)
        n->name = b->name;
    return n;
}

/* The use of an item. `rest` goes past the sizes of a family. Only the head and
   the sizes make this node open. */
static Tree *item_use(Trees *t, const Place *p, const Term *head, const Global *g, Arg **rest)
{
    const Arg *arg = *rest;
    Tree *n = begin(t, p, TREE_USE, head, g->type);
    if (n == NULL)
        return NULL;
    n->item = g;
    if (g->family != 0) {
        const Expansion *made = family_use(t->k, p->scope, head->as.atom, g, rest);
        n->sizes = made->sizes;
        n->type = made->type;
    }
    for (; arg != *rest; arg = arg->next)
        n->open |= names_size(p->scope, arg->term);
    return n;
}

static Tree *atom(Trees *t, const Place *p, Term *e, Value *expected)
{
    const Token *name = &e->as.atom;
    const Scope *s = binding(p->scope, name);
    const Global *g;
    Arg *none = NULL;
    if (name->kind == NUMBER)
        return number(t, p, e, name->text, expected);
    if (name->kind != NAME && name->kind != QUALIFIED)
        return no_tree(t, name->text);
    if (s != NULL && is_size_entry(s))
        return number(t, p, e, size_numeral(t->k, name->at, s->size).text, expected);
    if (s != NULL)
        return local_name(t, p, e, s);
    g = visible_global(t->k, name->text);
    return g != NULL ? item_use(t, p, e, g, &none) : plain_builtin(t, p, e, expected);
}

/* The arguments of a head that has its tree. The type of the head goes from one
   argument to the next one. */
static Tree *applied(Trees *t, const Place *p, Term *e, Tree *head, Arg *arg, Value *expected)
{
    Kernel *k = t->k;
    Tree *n = begin(t, p, TREE_APPLY, e, expected), **end;
    Place in = below(p);
    Value *type;
    if (n == NULL || head == NULL)
        return NULL;
    n->first = head;
    end = &head->next;
    for (type = head->type; arg != NULL; arg = arg->next) {
        if (type->op != K_PI)
            return no_tree(t, words("an argument without a function"));
        *end = term(t, &in, arg->term, type->a);
        if (*end == NULL)
            return NULL;
        end = &(*end)->next;
        type = apply(k, type, eval(k, check(k, p->scope, arg->term, type->a), environment(p->scope)));
    }
    return n;
}

static Tree *application(Trees *t, const Place *p, Term *e, Value *expected)
{
    Term *head = e->as.app.head;
    Arg *rest = e->as.app.first;
    Place in = below(p);
    int named = head->form == ATOM && (head->as.atom.kind == NAME || head->as.atom.kind == QUALIFIED);
    const Global *g;
    Tree *fn;
    if (!named || binding(p->scope, &head->as.atom) != NULL)
        return applied(t, p, e, inferred(t, &in, head), rest, expected);
    g = visible_global(t->k, head->as.atom.text);
    if (g == NULL && is_size_word(head->as.atom.text))
        return number(t, p, e, size_digits(t->k, p->scope, e), expected);
    if (g == NULL)
        return builtin(t, p, e, expected);
    fn = item_use(t, &in, head, g, &rest);
    if (fn != NULL && rest == NULL)
        return fn;
    return applied(t, p, e, fn, rest, expected);
}

/* One cell, or a vector of numbers of `mod p`. */
static int is_numeric(Value *type)
{
    const Schema *s = schema_of(type);
    const Monoid *m = s != NULL && s->shape == BOX ? s->monoid : NULL;
    while (m != NULL && m->form == M_POWER)
        m = m->base;
    return m != NULL ? m->form == M_MOD : s != NULL && (s->shape == INDEXED || s->shape == LOGICAL);
}

/* A number of `mod p` is a dyadic number with the scale 0. Each other cell is the
   rank of its value. */
int tree_cell(Trees *t, const Value *v, uint64_t max, uint64_t *out)
{
    int literal = v->op == K_LITERAL;
    int number = literal && v->key == L_GRID && v->literal.dyadic->scale == 0 && v->literal.dyadic->n >= 0;
    int rank = literal && v->key == L_NUMBER && v->literal.number->form == DECIMAL;
    *out = number ? (uint64_t)v->literal.dyadic->n : UINT64_MAX;
    if (rank)
        *out = digits_of(v->literal.number->digits);
    if ((number || rank) && *out <= max && *out <= UINT32_MAX)
        return 1;
    tree_refuse(t, &ir_form, words("the value of a constant"), 0, 0);
    return 0;
}

int equal_sizes(const Scope *a, const Scope *b)
{
    while (a != NULL && b != NULL && a->size == b->size) {
        a = a->outer;
        b = b->outer;
    }
    return a == NULL && b == NULL;
}

static int same_constant(const Constant *a, const Constant *b)
{
    if (a->item == NULL || b->item == NULL)
        return a->item == b->item && a->term == b->term;
    return equal_sizes(a->sizes, b->sizes) && strcmp(a->item->identity->hash, b->item->identity->hash) == 0;
}

static int constant_place(Trees *t, const Constant *want, unsigned *at)
{
    unsigned i = 0;
    while (i < t->constants && !same_constant(&t->constant[i], want))
        i++;
    if (i == TREE_CONSTANTS) {
        tree_refuse(t, &ir_limit, words("constants of the tree"), (uint64_t)TREE_CONSTANTS + 1, TREE_CONSTANTS);
        return 0;
    }
    if (i == t->constants)
        t->constant[t->constants++] = *want;
    *at = i;
    return 1;
}

static int close_term(Trees *t, const Term *e)
{
    unsigned i = term_place(t, e);
    if (t->closed[i] == NULL && t->terms == TREE_TERMS / 2) {
        tree_refuse(t, &ir_limit, words("closed terms"), (uint64_t)TREE_TERMS / 2 + 1, TREE_TERMS / 2);
        return 0;
    }
    t->terms += t->closed[i] == NULL;
    t->closed[i] = e;
    return 1;
}

/* The node n of a closed term gets its value: the digits of a number, or the
   place of a vector in `constant`. `whole`: the term is a name with its sizes. */
static int give_value(Trees *t, const Place *p, Tree *n, Term *e, Value *type, const CellPart *shape, int whole)
{
    Constant c = {NULL, NULL, NULL};
    uint64_t cell;
    c.value = eval(t->k, check(t->k, p->scope, e, type), environment(p->scope));
    c.shape = *shape;
    c.term = whole ? NULL : e;
    c.item = whole ? n->item : NULL;
    c.sizes = whole ? n->sizes : NULL;
    n->kind = shape->depth == 0 ? TREE_NUMBER : TREE_CLOSED;
    n->type = type;
    n->item = NULL;
    n->sizes = NULL;
    if (shape->depth != 0)
        return constant_place(t, &c, &n->name);
    if (!tree_cell(t, c.value, shape->max, &cell))
        return 0;
    n->text = natural(t->k, (unsigned)cell)->digits;
    return 1;
}

/* Step 2. The trees are made from the root to the parts, so the first closed term
   on the way is the largest one. `out` gets NULL for a term that stays. A number,
   `true`, `false` and a sum of sizes are constants already. */
static int constant_term(Trees *t, const Place *p, Term *e, Value *type, Tree **out)
{
    Term *head = e->form == APPLY ? e->as.app.head : e;
    Arg *rest = e->form == APPLY ? e->as.app.first : NULL;
    int named = head->form == ATOM && (head->as.atom.kind == NAME || head->as.atom.kind == QUALIFIED);
    const Global *g;
    Cells cells;
    Tree *n;
    *out = NULL;
    if (!is_numeric(type) || !stands_alone(p->scope, e))
        return 1;
    g = named ? visible_global(t->k, head->as.atom.text) : NULL;
    if (g == NULL && (e->form == ATOM || (named && is_size_word(head->as.atom.text))))
        return 1;
    if (!cells_of(t->k, type, &cells, t->no))
        return 0;
    if (cells.count != 1)
        return 1;
    n = g != NULL ? item_use(t, p, head, g, &rest) : begin(t, p, TREE_CLOSED, e, type);
    if (n == NULL || !close_term(t, e) || !give_value(t, p, n, e, type, &cells.part[0], g != NULL && rest == NULL))
        return 0;
    *out = n;
    return 1;
}

static Tree *term(Trees *t, const Place *p, Term *e, Value *expected)
{
    Tree *constant;
    if (expected->op == K_PATH || is_written_type(t, p, e, expected))
        return begin(t, p, TREE_TYPE, e, expected);
    if (!constant_term(t, p, e, expected, &constant) || constant != NULL)
        return constant;
    switch (e->form) {
    case ATOM: return atom(t, p, e, expected);
    case APPLY: return application(t, p, e, expected);
    case LAMBDA: return function(t, p, e, expected);
    case LET_TERM: return local(t, p, e, expected);
    case SELECT_TERM: return choice(t, p, e, expected);
    case UNIVERSE:
    case FINITE:
    case SIZED_FINITE:
    case PI:
    case FUNCTION:
    case SIMPLE_PATH:
    case DEPENDENT_PATH:
    case MEET_TERM:
    case JOIN_TERM:
    case QUOTIENT:
    case LINE_TERM:
    case AT_TERM:
    case TRANSPORT_TERM:
    case HCOMP_TERM:
    case MONOID_TERM:
    case PRESENT_TERM:
    case PUSH_TERM:
    case OBSERVE_TERM:
    case TRUNC_TERM:
        break;
    }
    return no_tree(t, words("a term that is not a value"));
}

/* Each node has the item of its text, for the name in a refusal. A use keeps the
   item that it names. */
static void of_item(Tree *n, const Global *g)
{
    Tree *part = n->first;
    if (n->kind != TREE_USE)
        n->item = g;
    for (; part != NULL; part = part->next)
        of_item(part, g);
}

/* The text has the scope that it had in the check: the items before it. This is
   also right for an item without sizes, because a later item can have the name
   of a built-in. */
Tree *tree_of(Trees *t, const Global *g, const Scope *sizes)
{
    Kernel *k = t->k;
    const Item *item = tree_text(t, g);
    Unit *unit = k->unit;
    File *file = t->stored.file;
    unsigned limit = k->limit;
    Place p = {(Scope *)sizes, NULL, 1};
    Judgement type;
    Tree *n;
    if (item == NULL)
        return no_tree(t, g->name);
    refuel(k);
    if (g->home == NULL)
        t->stored.file = &stored_of(t, g)->file;
    k->unit = g->home != NULL ? (Unit *)g->home : &t->stored;
    k->limit = g->serial;
    type = formation(k, p.scope, item->as.decl.type);
    n = term(t, &p, item->as.decl.body, eval(k, type.code, environment(p.scope)));
    if (n != NULL)
        of_item(n, g);
    t->stored.file = file;
    k->unit = unit;
    k->limit = limit;
    return n;
}

/* The new numbers of the names that the copy binds. */
typedef struct Renamed Renamed;
struct Renamed {
    const Renamed *outer;
    unsigned from, to;
};

static unsigned renamed(const Renamed *names, unsigned name)
{
    while (names != NULL && names->from != name)
        names = names->outer;
    return names != NULL ? names->to : name;
}

/* The value of a `let` is outside its name. */
static Tree *copied(Trees *t, const Tree *from, const Renamed *names)
{
    Tree *n = tree_node(t, from->kind, from->at), **end;
    int binds = from->kind == TREE_FUN || from->kind == TREE_LET;
    Renamed own = {names, from->name, 0};
    const Tree *part;
    if (n == NULL)
        return NULL;
    *n = *from;
    n->first = NULL;
    n->next = NULL;
    if (binds)
        own.to = n->name = ++t->names;
    if (from->kind == TREE_NAME)
        n->name = renamed(names, from->name);
    end = &n->first;
    for (part = from->first; part != NULL; part = part->next) {
        int inside = binds && (from->kind == TREE_FUN || part != from->first);
        *end = copied(t, part, inside ? &own : names);
        if (*end == NULL)
            return NULL;
        end = &(*end)->next;
    }
    return n;
}

Tree *tree_copy(Trees *t, const Tree *from)
{
    return copied(t, from, NULL);
}
