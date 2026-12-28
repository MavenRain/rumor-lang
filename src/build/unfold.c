/* The list of the definitions that an item reaches, and step 3 of section 7 of
   docs/IR.md: the body of each definition goes to each place of its use. */
#include <string.h>
#include "cells.h"
#include "tree.h"

/* Two items with one hash are one definition. */
static int same_item(const Global *a, const Global *b)
{
    return a == b || strcmp(a->identity->hash, b->identity->hash) == 0;
}

static int holds(const Global *const *items, unsigned count, const Global *g)
{
    unsigned i = 0;
    while (i < count && !same_item(items[i], g))
        i++;
    return i < count;
}

/* `seen` has the items that the text of `item` names and that are not in the
   list, in the order of the text. */
typedef struct {
    Trees *t;
    Reached *list;
    const Global *item;
    const Selection *sizes;
    unsigned count;
    const Global *seen[TREE_ITEMS];
} Search;

/* The item with this name in the text, or NULL for a size and for a built-in
   name. This takes no fuel. A text from the store names only items before it. */
static const Global *item_named(const Search *w, const Token *name)
{
    const Selection *size = w->sizes;
    const Unit *home = w->item->home;
    const Global *g = (home != NULL ? home : &w->t->stored)->names[name_bucket(name->text)];
    while (size != NULL && !(name->kind == NAME && same_text(size->name, name->text)))
        size = size->next;
    while (g != NULL && !same_text(g->name, name->text))
        g = g->next;
    return size == NULL && g != NULL && (home == NULL || g->serial < w->item->serial) ? g : NULL;
}

static void found(void *to, const Token *name)
{
    Search *w = to;
    const Global *g = item_named(w, name);
    unsigned known = w->count < TREE_ITEMS ? w->count : TREE_ITEMS;
    if (g == NULL || holds(w->list->item, w->list->count, g) || holds(w->seen, known, g))
        return;
    if (w->count < TREE_ITEMS)
        w->seen[w->count] = g;
    w->count++;
}

static int too_many(Search *w, unsigned got)
{
    static const char name[] = "items of the tree";
    tree_refuse(w->t, &ir_limit, (Text){name, sizeof name - 1}, got, TREE_ITEMS);
    return 0;
}

static int uses(const Tree *n, const Global *g)
{
    return n->kind == TREE_USE && same_item(n->item, g);
}

/* The first use of g in the tree, or NULL. */
static const Tree *use_of(const Tree *n, const Global *g)
{
    const Tree *part = n->first, *use = uses(n, g) ? n : NULL;
    for (; part != NULL && use == NULL; part = part->next)
        use = use_of(part, g);
    return use;
}

/* The tree of the item at these sizes after step 2. It is made one time. */
static const Tree *made_tree(Trees *t, const Global *item, const Scope *sizes)
{
    Tree *n = t->made;
    while (n != NULL && !(equal_sizes(n->sizes, sizes) && same_item(n->item, item)))
        n = n->next;
    if (n == NULL) {
        n = tree_node(t, TREE_USE, (Position){0});
        if (n == NULL)
            return NULL;
        n->item = item;
        n->sizes = sizes;
        n->first = tree_of(t, item, sizes);
        n->next = t->made;
        t->made = n;
    }
    return n->first;
}

Tree *item_tree(Trees *t, const Global *item, const Scope *sizes)
{
    const Tree *n = made_tree(t, item, sizes);
    return n != NULL ? tree_copy(t, n) : NULL;
}

/* A definition of a type or of a proof, also one with arguments, has no tree of
   values. */
static int gives_type(Kernel *k, Value *type)
{
    while (type->op == K_PI)
        type = apply(k, type, fresh(k, type->a));
    return type->op == K_TYPE || type->op == K_PATH;
}

/* The text names its items again after each one that is placed. The last one that
   is not in the list is then the next one of the reverse order. A name in a term
   that is a constant does not count, so the tree of the item is made first. `by`
   is the tree of the item that names g, and its use of g has the sizes. An item
   that has its names only in types has no use, and then all its names count. The
   same holds for a definition of a type. */
static int place(Search *w, const Global *g, const Tree *by, unsigned depth)
{
    const Item *text = tree_text(w->t, g);
    const Tree *use = by != NULL ? use_of(by, g) : NULL, *own;
    if (text == NULL) {
        tree_refuse(w->t, &ir_rule, g->name, 0, 0);
        return 0;
    }
    if (use != NULL && gives_type(w->t->k, use->type))
        use = NULL;
    own = use != NULL ? made_tree(w->t, g, use->sizes) : NULL;
    if (use != NULL && own == NULL)
        return 0;
    if (depth > TREE_ITEMS)
        return too_many(w, depth);
    for (;;) {
        w->item = g;
        w->sizes = text->as.decl.sizes;
        w->count = 0;
        tree_names_left(w->t, text->as.decl.type, found, w);
        tree_names_left(w->t, text->as.decl.body, found, w);
        if (w->count > TREE_ITEMS)
            return too_many(w, w->count);
        if (w->count == 0)
            break;
        if (!place(w, w->seen[w->count - 1], own, depth + 1))
            return 0;
    }
    if (w->list->count == TREE_ITEMS)
        return too_many(w, TREE_ITEMS + 1);
    w->list->item[w->list->count++] = g;
    return 1;
}

int reached_items(Trees *t, const Global *item, Reached *list)
{
    Search w;
    w.t = t;
    w.list = list;
    return holds(list->item, list->count, item) || place(&w, item, NULL, 1);
}

int reached_by(Trees *t, const Global *entry, Reached *list)
{
    const Item *text = tree_text(t, entry);
    const Tree *own;
    Search w;
    if (text == NULL) {
        tree_refuse(t, &ir_rule, entry->name, 0, 0);
        return 0;
    }
    own = made_tree(t, entry, NULL);
    if (own == NULL)
        return 0;
    w.t = t;
    w.list = list;
    for (;;) {
        w.item = entry;
        w.sizes = text->as.decl.sizes;
        w.count = 0;
        tree_names_left(t, text->as.decl.body, found, &w);
        if (w.count > TREE_ITEMS)
            return too_many(&w, w.count);
        if (w.count == 0)
            return 1;
        if (!place(&w, w.seen[w.count - 1], own, 1))
            return 0;
    }
}

static const Fault ir_order = {
    "IR_ORDER", "a function, a type or a size is left after all definitions are in their places",
    "give the function all its arguments"
};

static Tree *bound(Trees *t, unsigned name, Tree *value, Tree *body, Value *type);
static Tree *settled(Trees *t, Tree *n);

static int is_form(const Tree *n, Builtin fn)
{
    return n->kind == TREE_BUILTIN && n->fn == fn;
}

/* The type is an argument of a definition, or it has one in it. */
static int is_open(const Value *type)
{
    return type->op == K_VAR || type->op == K_APP ||
           (type->op == K_FINITE && type->key == F_QUOT && schema_of((Value *)type) == NULL);
}

/* A type that is known never changes. */
static Value *known_type(Value *type, Value *more)
{
    return more != NULL && is_open(type) && !is_open(more) ? more : type;
}

/* A name and a constant of one cell are read where they are. `none` stores its
   cells, and a word with more than one cell needs an object. */
static int is_read(Trees *t, const Tree *n)
{
    Cells cells;
    if (n->first != NULL || n->kind == TREE_USE || is_form(n, B_NONE))
        return 0;
    return n->kind != TREE_BUILTIN ||
           (schema_of(n->type) != NULL && cells_of(t->k, n->type, &cells, t->no) &&
            (cells.count == 0 || (cells.count == 1 && cells.part[0].depth == 0)));
}

/* The value is calculated one time, in a `let` of its own. A `let` in it stays
   in it. So does a value whose type is not known yet: it is never lost, and it
   never has two places. A function, a type and a proof go to each place. */
static int is_calculated(Trees *t, const Tree *n)
{
    while (n->kind == TREE_LET)
        n = n->first->next;
    return !is_form(n, B_PAIR) && (schema_of(n->type) != NULL || is_open(n->type)) && !is_read(t, n);
}

/* A copy of the value goes to each place of the name. */
static int put(Trees *t, Tree *n, unsigned name, const Tree *value)
{
    Tree *part = n->first;
    if (n->kind == TREE_NAME && n->name == name) {
        const Tree *copy = value->first != NULL ? tree_copy(t, value) : value;
        Tree *next = n->next;
        if (copy == NULL)
            return 0;
        *n = *copy;
        n->next = next;
        return 1;
    }
    while (part != NULL && put(t, part, name, value))
        part = part->next;
    return part == NULL;
}

static Tree *named(Trees *t, unsigned name, const Tree *value)
{
    Tree *n = tree_node(t, TREE_NAME, value->at);
    if (n == NULL)
        return NULL;
    n->name = name;
    n->type = value->type;
    n->item = value->item;
    return n;
}

static Tree *let_of(Trees *t, unsigned name, Tree *value, Tree *body, Value *type)
{
    Tree *n = tree_node(t, TREE_LET, value->at);
    if (n == NULL)
        return NULL;
    n->name = name;
    n->type = type;
    n->item = value->item;
    n->open = value->open || body->open;
    n->first = value;
    value->next = body;
    body->next = NULL;
    return n;
}

/* The first part is calculated before the second one. */
static Tree *bound_pair(Trees *t, unsigned name, Tree *pair, Tree *body, Value *type)
{
    Tree *a = pair->first, *b = a->next;
    unsigned x = ++t->names, y = ++t->names;
    Tree *left = named(t, x, a), *right = named(t, y, b);
    if (left == NULL || right == NULL)
        return NULL;
    pair->first = left;
    left->next = right;
    body = put(t, body, name, pair) ? settled(t, body) : NULL;
    body = body != NULL ? bound(t, y, b, body, type) : NULL;
    return body != NULL ? bound(t, x, a, body, type) : NULL;
}

/* A use whose arguments get names first. With `let`, the function of the use
   starts with this `let`, and its value comes after the arguments. Without it,
   the use is a function that goes to each place of `name` in `body`. */
typedef struct {
    Tree *use, *let, *body;
    unsigned name;
    Value *type;
} Call;

static Tree *finished(Trees *t, const Call *c)
{
    if (c->let != NULL) {
        Tree *value = c->let->first, *body = settled(t, c->use);
        return body != NULL ? bound(t, c->let->name, value, body, c->type) : NULL;
    }
    return put(t, c->body, c->name, c->use) ? settled(t, c->body) : NULL;
}

static Tree *arguments(Trees *t, const Call *c, Tree **end, Tree *arg)
{
    Tree *next, *name, *rest;
    unsigned own;
    if (arg == NULL)
        return finished(t, c);
    own = ++t->names;
    next = arg->next;
    name = named(t, own, arg);
    if (name == NULL)
        return NULL;
    *end = name;
    rest = arguments(t, c, &name->next, next);
    return rest != NULL ? bound(t, own, arg, rest, c->type) : NULL;
}

/* `let name = value in body`. Both are settled. `type` is the type of the body
   with all its arguments. */
static Tree *bound(Trees *t, unsigned name, Tree *value, Tree *body, Value *type)
{
    Call c = {value, NULL, body, name, type};
    if (is_calculated(t, value))
        return let_of(t, name, value, body, type);
    if (value->kind == TREE_LET) {
        Tree *first = value->first, *rest = bound(t, name, first->next, body, type);
        return rest != NULL ? let_of(t, value->name, first, rest, type) : NULL;
    }
    if (is_form(value, B_PAIR))
        return bound_pair(t, name, value, body, type);
    if (is_read(t, value))
        return put(t, body, name, value) ? body : NULL;
    if (value->kind != TREE_APPLY)
        return finished(t, &c);
    return arguments(t, &c, &value->first->next, value->first->next);
}

/* A use with a head that is a function in the tree. */
static Tree *called(Trees *t, Tree *n)
{
    Tree *head = n->first, *arg = head->next, *body = head->first;
    if (arg == NULL)
        return head;
    if (head->kind == TREE_APPLY) {
        while (body->next != NULL)
            body = body->next;
        body->next = arg;
        n->first = head->first;
        return called(t, n);
    }
    if (head->kind == TREE_FUN) {
        unsigned name = head->name;
        Tree *rest = arg->next;
        if (rest != NULL) {
            n->first = body;
            body->next = rest;
            body = called(t, n);
        } else {
            Tree *tail = body;
            for (; tail->kind == TREE_LET; tail = tail->first->next)
                tail->type = known_type(tail->type, n->type);
            tail->type = known_type(tail->type, n->type);
        }
        return body != NULL ? bound(t, name, arg, body, n->type) : NULL;
    }
    if (head->kind == TREE_LET) {
        Call c = {n, head, NULL, 0, n->type};
        n->first = body->next;
        return arguments(t, &c, &n->first->next, arg);
    }
    return n;
}

/* `first` or `second` of a pair or of a `let`. */
static Tree *half(Trees *t, Tree *n)
{
    Tree *whole = n->first, *a = whole->first, *name;
    unsigned own;
    if (is_form(whole, B_PAIR) && is_read(t, a) && is_read(t, a->next))
        return n->fn == B_FIRST ? a : a->next;
    own = ++t->names;
    name = named(t, own, whole);
    if (name == NULL)
        return NULL;
    n->first = name;
    return bound(t, own, whole, n, n->type);
}

/* The rules of step 3 for the functions, the pairs and each `let` in the tree.
   A tree that is settled stays as it is. */
static Tree *settled(Trees *t, Tree *n)
{
    Tree **part;
    for (part = &n->first; *part != NULL; part = &(*part)->next) {
        Tree *next = (*part)->next, *value = settled(t, *part);
        if (value == NULL)
            return NULL;
        value->next = next;
        *part = value;
    }
    if (n->kind == TREE_LET && !is_calculated(t, n->first))
        return bound(t, n->name, n->first, n->first->next, n->type);
    if (n->kind == TREE_APPLY)
        return called(t, n);
    if ((is_form(n, B_FIRST) || is_form(n, B_SECOND)) && (n->first->kind == TREE_LET || is_form(n->first, B_PAIR)))
        return half(t, n);
    return n;
}

/* The body of g goes to each place of its use. The use of a type or of a proof
   stays an argument, until the definition that gets it is in its place. */
static Tree *taken(Trees *t, Tree *n, const Global *g)
{
    Tree **part;
    if (uses(n, g))
        return gives_type(t->k, n->type) ? n : item_tree(t, n->item, n->sizes);
    for (part = &n->first; *part != NULL; part = &(*part)->next) {
        Tree *next = (*part)->next, *value = taken(t, *part, g);
        if (value == NULL)
            return NULL;
        value->next = next;
        *part = value;
    }
    return n;
}

static int fits(Trees *t, const Tree *n, unsigned depth)
{
    static const char name[] = "nesting of the tree";
    const Tree *part = n->first;
    if (depth > TREE_NEST) {
        tree_refuse(t, &ir_limit, (Text){name, sizeof name - 1}, depth, TREE_NEST);
        return 0;
    }
    while (part != NULL && fits(t, part, depth + 1))
        part = part->next;
    return part == NULL;
}

unsigned kept_at(const Funs *funs, const Global *item)
{
    unsigned i;
    for (i = 0; funs != NULL && i < funs->count; i++)
        if (same_item(funs->fun[i].item, item))
            return i + 1;
    return 0;
}

/* The places of g, but no more than 2 are counted. `one` gets one of them. */
static unsigned places(const Tree *n, const Global *g, const Tree **one)
{
    unsigned count = (unsigned)uses(n, g);
    const Tree *part;
    *one = count != 0 ? n : *one;
    for (part = n->first; part != NULL && count < 2; part = part->next)
        count += places(part, g, one);
    return count;
}

/* A function whose arguments and result have cells. */
static int has_cells(Trees *t, Value *type)
{
    int arguments = 0;
    for (; schema_of(type) == NULL; type = apply(t->k, type, fresh(t->k, type->a)), arguments = 1)
        if (type->op != K_PI || schema_of(type->a) == NULL)
            return 0;
    return arguments;
}

/* A definition with two places in all entries together stays. A family is never a
   `fun`. */
static int stays(Trees *t, Tree *const *entry, unsigned entries, const Funs *funs, const Global *g)
{
    const Tree *one = NULL;
    unsigned i, count = 0;
    for (i = 0; count < 2 && i < entries; i++)
        count += places(entry[i], g, &one);
    for (i = 0; count < 2 && i < funs->count; i++)
        count += places(funs->fun[i].tree, g, &one);
    return count >= 2 && one->sizes == NULL && has_cells(t, one->type);
}

/* The head with all its arguments, below one TREE_FUN for each of them. */
static Tree *written_out(Trees *t, Tree *head, Value *type)
{
    Tree *fun, *use, *name;
    if (schema_of(type) != NULL)
        return settled(t, head);
    if (type->op != K_PI)
        return tree_refuse(t, &ir_order, head->item != NULL ? head->item->name : head->text, 0, 0);
    fun = tree_node(t, TREE_FUN, head->at);
    use = tree_node(t, TREE_APPLY, head->at);
    name = tree_node(t, TREE_NAME, head->at);
    if (fun == NULL || use == NULL || name == NULL)
        return NULL;
    fun->name = name->name = ++t->names;
    fun->item = use->item = name->item = head->item;
    fun->type = type;
    name->type = type->a;
    use->type = apply(t->k, type, fresh(t->k, type->a));
    use->first = head;
    head->next = name;
    fun->first = written_out(t, use, use->type);
    return fun->first != NULL ? fun : NULL;
}

static int keep(Trees *t, const Global *g, Funs *funs)
{
    static const char name[] = "functions of the program";
    Kept *kept = &funs->fun[funs->count];
    Tree *n;
    if (funs->count == TREE_FUNS) {
        tree_refuse(t, &ir_limit, (Text){name, sizeof name - 1}, (uint64_t)TREE_FUNS + 1, TREE_FUNS);
        return 0;
    }
    n = item_tree(t, g, NULL);
    kept->item = g;
    kept->tree = n != NULL ? written_out(t, n, n->type) : NULL;
    funs->count++;
    return kept->tree != NULL && fits(t, kept->tree, 1);
}

/* The names around a part of a tree, each one with the type of its value. */
typedef struct Around Around;
struct Around {
    unsigned name;
    Value *type;
    const Around *up;
};

/* The type of a use by its parts, or NULL. No other form has an open type: the
   checker refuses a pair, a sum, a table and an arm with a type variable. */
static Value *type_by_parts(Trees *t, const Tree *n)
{
    const Tree *part = n->first;
    Value *type;
    if (n->kind != TREE_APPLY)
        return NULL;
    type = part->type;
    for (part = part->next; part != NULL && type->op == K_PI; part = part->next)
        type = apply(t->k, type, fresh(t->k, type->a));
    return part == NULL && schema_of(type) != NULL ? type : NULL;
}

/* A definition with a type as an argument has nodes with an open type. Each one
   gets the type of what stands there now. */
static void typed(Trees *t, Tree *n, const Around *up)
{
    Around own = {n->name, NULL, up};
    Tree *part = n->first;
    if (n->kind == TREE_NAME) {
        while (up != NULL && up->name != n->name)
            up = up->up;
        n->type = known_type(n->type, up != NULL ? up->type : NULL);
    } else if (n->kind == TREE_LET) {
        typed(t, part, up);
        own.type = part->type;
        typed(t, part->next, &own);
        n->type = known_type(n->type, part->next->type);
    } else if (n->kind == TREE_FUN) {
        own.type = n->type->op == K_PI ? n->type->a : NULL;
        typed(t, part, &own);
    } else {
        for (; part != NULL; part = part->next)
            typed(t, part, up);
        n->type = is_open(n->type) ? known_type(n->type, type_by_parts(t, n)) : n->type;
    }
}

static int settled_in(Trees *t, Tree **tree, Tree *n)
{
    *tree = n != NULL ? settled(t, n) : NULL;
    if (*tree == NULL || !fits(t, *tree, 1))
        return 0;
    typed(t, *tree, NULL);
    return 1;
}

static int placed_in(Trees *t, Tree **tree, const Global *g)
{
    return settled_in(t, tree, taken(t, *tree, g));
}

static int placed(Trees *t, Tree **entry, unsigned entries, const Global *g, Funs *funs)
{
    unsigned i;
    int good = 1;
    if (funs != NULL && stays(t, entry, entries, funs, g))
        return keep(t, g, funs);
    for (i = 0; good && i < entries; i++)
        good = placed_in(t, &entry[i], g);
    for (i = 0; good && funs != NULL && i < funs->count; i++)
        good = placed_in(t, &funs->fun[i].tree, g);
    return good;
}

/* `table g` is `table (fun i => g i)`. */
static Tree *opened_table(Trees *t, Tree *n)
{
    Tree *f = n->first, *name = named(t, ++t->names, f);
    unsigned own;
    if (name == NULL)
        return NULL;
    own = name->name;
    n->first = written_out(t, name, f->type);
    return n->first != NULL ? bound(t, own, f, n, n->type) : NULL;
}

/* Each argument of a use that stays is a name, a constant or a `pair` of them,
   after a `let` for each calculated one. So a call has its arguments in order. */
static Tree *opened(Trees *t, Tree *n)
{
    Call c = {n, NULL, NULL, 0, n->type};
    Tree **part;
    for (part = &n->first; *part != NULL; part = &(*part)->next) {
        Tree *next = (*part)->next, *value = opened(t, *part);
        if (value == NULL)
            return NULL;
        value->next = next;
        *part = value;
    }
    if (is_form(n, B_TABLE) && n->first != NULL && n->first->kind != TREE_FUN)
        return opened_table(t, n);
    if (n->kind != TREE_APPLY || n->first->kind != TREE_USE)
        return n;
    c.name = ++t->names;
    c.body = named(t, c.name, n);
    return c.body != NULL ? arguments(t, &c, &n->first->next, n->first->next) : NULL;
}

/* The function of a `table` is in its place, and so is that of a call. */
static int is_ordered(Trees *t, const Tree *n, const Funs *funs)
{
    const Tree *part = n->first;
    if (n->kind == TREE_FUN || schema_of(n->type) == NULL) {
        tree_refuse(t, &ir_order, n->item != NULL ? n->item->name : n->text, 0, 0);
        return 0;
    }
    if (is_form(n, B_TABLE) && part != NULL && part->kind == TREE_FUN)
        return is_ordered(t, part->first, funs);
    if (n->kind == TREE_APPLY && part->kind == TREE_USE && kept_at(funs, part->item) != 0)
        part = part->next;
    while (part != NULL && is_ordered(t, part, funs))
        part = part->next;
    return part == NULL;
}

/* The last work on a tree. The functions at its start stay. */
static int finish(Trees *t, Tree **tree, const Funs *funs)
{
    const Tree *body;
    if (funs != NULL && !settled_in(t, tree, opened(t, *tree)))
        return 0;
    for (body = *tree; body->kind == TREE_FUN; body = body->first)
        ;
    return is_ordered(t, body, funs);
}

/* The last item of the list first, so all places of an item are there when its
   turn comes. */
int unfold(Trees *t, Tree **entry, unsigned entries, const Reached *list, Funs *funs)
{
    unsigned i;
    int good = 1;
    if (funs != NULL)
        funs->count = 0;
    for (i = 0; good && i < entries; i++) {
        entry[i] = settled(t, entry[i]);
        good = entry[i] != NULL;
    }
    for (i = list->count; good && i > 0; i--)
        good = placed(t, entry, entries, list->item[i - 1], funs);
    for (i = 0; good && i < entries; i++)
        good = finish(t, &entry[i], funs);
    for (i = 0; good && funs != NULL && i < funs->count; i++)
        good = finish(t, &funs->fun[i].tree, funs);
    return good;
}
