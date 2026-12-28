/* The bodies of the entries, section 7 of docs/IR.md. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lower.h"

/* An entry as a tree. `input` is the function of its port, and `send` has none.
   `peer` is the function of the state. */
typedef struct {
    const Tree *input, *peer;
    Slice in, out;
} EntryTree;

/* An entry that is not in `entries` has no tree. */
typedef struct {
    const Entries *entries;
    Slice state, begin;
    EntryTree tree[ENTRY_SHAPES];
} Program;

Lowering *lowering_new(Kernel *k, Ir *out, Refusal *no)
{
    static const char name[] = "memory of the lowering";
    Lowering *l = calloc(1, sizeof *l);
    if (l == NULL) {
        *no = (Refusal){&ir_limit, {name, sizeof name - 1}, sizeof *l, 0};
        return NULL;
    }
    l->k = k;
    l->ir = out;
    l->no = no;
    l->t = trees_new(k, no);
    if (l->t != NULL)
        return l;
    free(l);
    return NULL;
}

void lowering_free(Lowering *l)
{
    if (l == NULL)
        return;
    trees_free(l->t);
    ir_free(l->draft);
    free(l->bound);
    free(l);
}

static int no_memory(Lowering *l)
{
    static const char name[] = "memory of the lowering";
    Text t = {name, sizeof name - 1};
    tree_refuse(l->t, &ir_limit, t, 0, 0);
    return 0;
}

/* The functions of an entry, from its tree after steps 1 to 3. */
static int entry_tree(Lowering *l, const Tree *n, const EntryShape *shape, EntryTree *out)
{
    if (shape->in != NULL && n->kind == TREE_FUN) {
        out->input = n;
        n = n->first;
    }
    out->peer = n;
    return n->kind == TREE_FUN || refuse_form(l, "an entry that is not a function");
}

/* All trees with one list of definitions, which starts with the last entry, and
   then an empty place for each of their names. */
static int program_trees(Lowering *l, Program *p)
{
    Reached list = {0};
    Tree *tree[ENTRY_SHAPES];
    unsigned at[ENTRY_SHAPES], count = 0, i;
    int good = 1;
    for (i = ENTRY_SHAPES; good && i > 0; i--) {
        const Global *entry = p->entries->entry[i - 1];
        if (entry == NULL)
            continue;
        tree[count] = item_tree(l->t, entry, NULL);
        good = tree[count] != NULL && reached_by(l->t, entry, &list);
        at[count++] = i - 1;
    }
    good = good && unfold(l->t, tree, count, &list, &l->funs);
    for (i = 0; good && i < count; i++)
        good = entry_tree(l, tree[i], &entry_shape[at[i]], &p->tree[at[i]]);
    if (!good)
        return 0;
    l->bound = calloc((size_t)l->t->names + 1, sizeof *l->bound);
    return l->bound != NULL || no_memory(l);
}

/* The objects of a `fun` have their names before its body. */
static int fun_objects(Lowering *l, Value *type, Slice *out)
{
    static const char *const unnamed[IR_OBJECTS] = {NULL};
    Cells cells;
    return cells_of(l->k, type, &cells, l->no) && new_objects(l, IR_WORK, &cells, unnamed, out);
}

static IrList names_of(Lowering *l, const Slice *objects)
{
    Ref ref[IR_OBJECTS];
    unsigned i;
    for (i = 0; i < objects->count; i++)
        ref[i] = objects->first[i].ref;
    return ir_names(l->ir, ref, objects->count);
}

int fun_places(Lowering *l, unsigned at)
{
    Fun *f = &l->fun[at];
    const Tree *n = l->funs.fun[at].tree;
    if (f->made)
        return 1;
    f->made = 1;
    /* Only for the draft: the text needs a body, and lower_fun gives the right one. */
    f->body = at + 1;
    f->arguments.first = l->stored + l->used;
    f->arguments.count = 0;
    for (; n->kind == TREE_FUN; n = n->first) {
        Slice part;
        if (!fun_objects(l, n->type->a, &part))
            return 0;
        l->bound[n->name] = held_objects(part);
        f->arguments.count += part.count;
    }
    return fun_objects(l, n->type, &f->results);
}

/* The body calculates the results in their objects. */
static int lower_fun(Lowering *l, unsigned at)
{
    Fun *f = &l->fun[at];
    const Tree *n = l->funs.fun[at].tree;
    Block block = {0, 0};
    IrBody b = {{0}};
    while (n->kind == TREE_FUN)
        n = n->first;
    l->into = &block;
    if (!fun_places(l, at) || !store(l, n, &f->results))
        return 0;
    snprintf(b.name, sizeof b.name, "f%u", ++l->made);
    b.arguments = names_of(l, &f->arguments);
    b.results = names_of(l, &f->results);
    b.first = block.first;
    f->body = ir_body(l->ir, b);
    return 1;
}

/* The `fun`s that one body calls go to the end of `order`, each after those that
   it calls itself. */
static int order_funs(Lowering *l, const Calls *calls)
{
    unsigned i;
    for (i = 0; i < calls->count; i++) {
        unsigned at = calls->at[i];
        Calls own = {0};
        if (l->fun[at].listed)
            continue;
        l->fun[at].listed = 1;
        l->calls = &own;
        if (!lower_fun(l, at) || !order_funs(l, &own))
            return 0;
        l->order.at[l->order.count++] = at;
    }
    return 1;
}

/* The constants and the ports: first the state, then each `in`, then each `out`. */
static int write_ports(Lowering *l, Program *p)
{
    unsigned want = p->entries->want, i;
    Value *peer = NULL;
    int good;
    for (i = 0; i < ENTRY_SHAPES; i++)
        peer = p->tree[i].peer != NULL ? p->tree[i].peer->type->a : peer;
    good = const_objects(l) && state_objects(l, peer, &p->state) &&
           ((want & WANT_BEGIN) == 0 || begin_objects(l, peer, &p->begin));
    for (i = 0; good && i < ENTRY_SHAPES; i++) {
        const EntryShape *e = &entry_shape[i];
        if ((want & e->want) != 0 && e->in != NULL)
            good = port_object(l, IR_IN, e->in, p->tree[i].input->type->a, 1, e->in_depth, &p->tree[i].in);
    }
    for (i = 0; good && i < ENTRY_SHAPES; i++) {
        const EntryShape *e = &entry_shape[i];
        if ((want & e->want) != 0)
            good = port_object(l, IR_OUT, e->out, p->tree[i].peer->first->type, e->parts, e->out_depth,
                               &p->tree[i].out);
    }
    return good;
}

/* `begin` has no Rumor term. */
static int write_begin(Lowering *l, const Program *p)
{
    Block block = {0, 0};
    IrBody b = {"begin", 1};
    l->into = &block;
    if (!copy_cells(l, &p->begin, &p->state))
        return 0;
    b.tests = names_of(l, &p->begin);
    b.first = block.first;
    ir_body(l->ir, b);
    return 1;
}

/* The result is complete before the first cell of a port or of the state changes. */
static int write_entry(Lowering *l, const Program *p, unsigned at)
{
    const EntryTree *e = &p->tree[at];
    const Tree *body = e->peer->first;
    Block block = {0, 0};
    Slice result, answer, state;
    IrBody b = {{0}, 1};
    if (!work_objects(l, body->type, &result))
        return 0;
    if (e->input != NULL)
        l->bound[e->input->name] = held_objects(e->in);
    l->bound[e->peer->name] = held_objects(p->state);
    l->into = &block;
    answer = (Slice){1, result.first};
    state = (Slice){result.count - 1, result.first + 1};
    if (!store(l, body, &result) || !copy_cells(l, &answer, &e->out) ||
        (state.count > 0 && !copy_cells(l, &state, &p->state)))
        return 0;
    snprintf(b.name, sizeof b.name, "%s", entry_shape[at].name);
    if (e->input != NULL)
        b.tests = names_of(l, &e->in);
    b.first = block.first;
    ir_body(l->ir, b);
    return 1;
}

/* The ports, the `fun`s of `order`, and then the entries. */
static int write_program(Lowering *l, Program *p)
{
    unsigned want = p->entries->want, i;
    int good = write_ports(l, p);
    for (i = 0; good && i < l->order.count; i++)
        good = lower_fun(l, l->order.at[i]);
    good = good && ((want & WANT_BEGIN) == 0 || write_begin(l, p));
    for (i = 0; good && i < ENTRY_SHAPES; i++)
        good = (want & entry_shape[i].want) == 0 || write_entry(l, p, i);
    return good;
}

/* A constructor can stop a pass before ir_check sees the program. */
static int finished(Lowering *l, int good)
{
    const Refusal *no = ir_refusal(l->ir);
    if (no != NULL && l->no->why == NULL)
        *l->no = *no;
    return good && l->no->why == NULL;
}

/* The order of the `fun`s is that of their first `call`, and only forms.c knows
   where a `call` stands. The names of the objects depend on this order. So a
   program with a `fun` is written two times, and nobody reads the first one. */
static int drafted(Lowering *l, Program *p, Calls *calls)
{
    Ir *out = l->ir;
    int good;
    l->draft = ir_new();
    if (l->draft == NULL)
        return no_memory(l);
    l->ir = l->draft;
    good = finished(l, write_program(l, p) && order_funs(l, calls));
    l->ir = out;
    l->calls = calls;
    l->made = l->used = l->works = l->consts = l->cells = 0;
    memset(l->fun, 0, sizeof l->fun);
    memset(l->bound, 0, ((size_t)l->t->names + 1) * sizeof *l->bound);
    return good;
}

int lower(Lowering *l, const Entries *entries)
{
    Program p = {entries};
    Calls calls = {0};
    if (!program_trees(l, &p))
        return 0;
    l->calls = &calls;
    return (l->funs.count == 0 || drafted(l, &p, &calls)) && finished(l, write_program(l, &p));
}
