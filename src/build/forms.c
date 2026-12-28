/* The statements for each form of a tree, section 7 of docs/IR.md, steps 4 to 7. */
#include <stdio.h>
#include <string.h>
#include "lower.h"

static Text words(const char *s)
{
    Text t = {s, strlen(s)};
    return t;
}

int refuse_form(Lowering *l, const char *what)
{
    tree_refuse(l->t, &ir_form, words(what), 0, 0);
    return 0;
}

/* The number of the cells, or UINT64_MAX for each larger one. */
static uint64_t length(const CellPart *part)
{
    uint64_t n = 1;
    unsigned i;
    for (i = 0; i < part->depth; i++)
        n = part->len[i] != 0 && n > UINT64_MAX / part->len[i] ? UINT64_MAX : n * part->len[i];
    return n;
}

/* The cells of a row that the checker calculated, the outer length first. */
static int const_cells(Lowering *l, Ref object, const CellPart *shape, Value *v, unsigned depth)
{
    uint64_t i, cell;
    int good = 1;
    if (depth == shape->depth) {
        good = tree_cell(l->t, v, shape->max, &cell);
        if (good)
            ir_cell(l->ir, object, cell);
        return good;
    }
    for (i = 0; good && i < shape->len[depth]; i++)
        good = const_cells(l, object, shape, row_item(l->k, v, (unsigned)i), depth + 1);
    return good;
}

/* The object is made when the text names it for the first time. So the objects
   have the order of the text, and a constant without a user makes no object. A
   refusal of const_cells is in `no`, which `lower` reads at its end. */
static Ref named(Lowering *l, Stored *o)
{
    char own[IR_NAME + 1];
    int constant = o->kind == IR_CONST;
    if (o->ref != 0)
        return o->ref;
    if (o->name == NULL)
        snprintf(own, sizeof own, constant ? "k%u" : "w%u", constant ? ++l->consts : ++l->works);
    o->ref = ir_object(l->ir, o->kind, o->name != NULL ? o->name : own, length(&o->shape), o->shape.max);
    if (constant)
        const_cells(l, o->ref, &o->shape, l->t->constant[o - l->constants].value, 0);
    return o->ref;
}

int new_objects(Lowering *l, IrKind kind, const Cells *cells, const char *const *names, Slice *out)
{
    unsigned i;
    if (cells->count > IR_OBJECTS - l->used) {
        tree_refuse(l->t, &ir_limit, words("objects"), (uint64_t)l->used + cells->count, IR_OBJECTS);
        return 0;
    }
    out->count = cells->count;
    out->first = l->stored + l->used;
    for (i = 0; i < cells->count; i++) {
        Stored *o = &l->stored[l->used++];
        o->kind = kind;
        o->name = names != NULL ? names[i] : NULL;
        o->shape = cells->part[i];
        o->ref = 0;
        if (names != NULL)
            named(l, o);
    }
    return 1;
}

int work_objects(Lowering *l, Value *type, Slice *out)
{
    Cells cells;
    return cells_of(l->k, type, &cells, l->no) && new_objects(l, IR_WORK, &cells, NULL, out);
}

int const_objects(Lowering *l)
{
    const Trees *t = l->t;
    int good = 1;
    unsigned i;
    l->constants = l->stored + l->used;
    for (i = 0; good && i < t->constants; i++) {
        Cells one = {1};
        Slice made;
        one.part[0] = t->constant[i].shape;
        good = new_objects(l, IR_CONST, &one, NULL, &made);
    }
    return good;
}

static Ref number(Lowering *l, uint64_t n)
{
    return ir_expression(l->ir, IR_NUMBER, n, 0, 0, 0);
}

static Ref local(Lowering *l, Ref name)
{
    return ir_expression(l->ir, IR_LOCAL, 0, name, 0, 0);
}

static Ref load(Lowering *l, Stored *o, Ref index)
{
    return ir_expression(l->ir, IR_LOAD, 0, named(l, o), index, 0);
}

static void append(Lowering *l, IrStatement s)
{
    Ref r = ir_statement(l->ir, s);
    if (l->into->last != 0)
        ir_after(l->ir, l->into->last, r);
    else
        l->into->first = r;
    l->into->last = r;
}

static Ref let(Lowering *l, Ref value)
{
    IrStatement s = {0};
    s.step = IR_LET;
    s.name = ir_local(l->ir);
    s.value = value;
    append(l, s);
    return s.name;
}

static void put_at(Lowering *l, Stored *o, Ref index, Ref value)
{
    IrStatement s = {0};
    s.step = IR_STORE;
    s.name = named(l, o);
    s.index = index;
    s.value = value;
    append(l, s);
}

static void put(Lowering *l, Stored *o, Ref value)
{
    put_at(l, o, number(l, 0), value);
}

static void branch(Lowering *l, Ref test, const Block *yes, const Block *other)
{
    IrStatement s = {0};
    s.step = IR_IF;
    s.value = test;
    s.first = yes->first;
    s.second = other->first;
    append(l, s);
}

static int is_builtin_node(const Tree *n, Builtin fn)
{
    return n->kind == TREE_BUILTIN && n->fn == fn;
}

/* A part of a value that is stored: it is read where it is. */
static int is_part(const Tree *n)
{
    return is_builtin_node(n, B_FIRST) || is_builtin_node(n, B_SECOND);
}

/* `index` gives no code. */
static const Tree *bare(const Tree *n)
{
    while (is_builtin_node(n, B_INDEX))
        n = n->first;
    return n;
}

/* `held` gives the `let`s of a statement to `reads`. It is NULL if no statement
   reads the value yet: then no cell of an index gets its `let`. */
typedef struct Reads Reads;
static int held(Lowering *l, const Tree *n, Reads *reads, Held *out);
static int fill(Lowering *l, const Tree *n, const Held *to);
static int writes(const Tree *n);
static int is_late(const Tree *n);

static Ref written(Lowering *l, const Index *x);
static int same_cell(const IndexCell *a, const IndexCell *b);

/* A term with the factor 0 is not in the index. */
static unsigned live_terms(const Index *x)
{
    unsigned i, count = 0;
    for (i = 0; i < x->count; i++)
        count += x->term[i].factor != 0;
    return count;
}

static int has_term(const Index *x, const IndexTerm *t)
{
    unsigned i = 0;
    while (i < x->count && !(x->term[i].factor == t->factor && x->term[i].local == t->local && same_cell(x->term[i].cell, t->cell)))
        i++;
    return t->factor == 0 || i < x->count;
}

/* No index has one name in two terms, so the terms of one side are enough. */
static int same_index(const Index *a, const Index *b)
{
    unsigned i = 0;
    if (a->constant != b->constant || live_terms(a) != live_terms(b))
        return 0;
    while (i < a->count && has_term(b, &a->term[i]))
        i++;
    return i == a->count;
}

/* Two cells are the same if they have the same object and the same index. */
static int same_cell(const IndexCell *a, const IndexCell *b)
{
    return a == b || (a != NULL && b != NULL && a->object == b->object && same_index(&a->at, &b->at));
}

static int add_term(Lowering *l, Index *x, IndexTerm more)
{
    unsigned i = 0;
    while (i < x->count && (x->term[i].local != more.local || !same_cell(x->term[i].cell, more.cell)))
        i++;
    if (i == INDEX_TERMS)
        return refuse_form(l, "an index with too many names");
    if (i < x->count)
        x->term[i].factor += more.factor;
    else
        x->term[x->count++] = more;
    return 1;
}

static const uint64_t view_cells = (uint64_t)1 << 32;

/* All of an object. The last index goes by 1. */
static int all_of(Lowering *l, Stored *o, View *v)
{
    uint64_t cells = length(&o->shape);
    int64_t step = 1;
    unsigned i;
    if (cells > view_cells) {
        tree_refuse(l->t, &ir_limit, words("cells of an object"), cells, view_cells);
        return 0;
    }
    memset(v, 0, sizeof *v);
    v->object = o;
    v->depth = o->shape.depth;
    for (i = v->depth; i > 0; i--) {
        v->len[i - 1] = o->shape.len[i - 1];
        v->step[i - 1] = step;
        step *= (int64_t)o->shape.len[i - 1];
    }
    return 1;
}

static int no_cells(const Held *h)
{
    return h->kind == HELD_OBJECTS && h->objects.count == 0;
}

static int view_of(Lowering *l, const Held *h, View *v)
{
    if (h->kind == HELD_OBJECTS && h->objects.count == 1)
        return all_of(l, h->objects.first, v);
    *v = h->view;
    return h->kind == HELD_VIEW || refuse_form(l, "a value that is not one object");
}

/* The part at n or at x of the first index. */
static int narrow(Lowering *l, View *v, IndexTerm x, uint64_t n)
{
    int named_term = x.local != 0 || x.cell != NULL;
    unsigned i;
    x.factor = v->step[0];
    v->at.constant += (int64_t)n * v->step[0];
    v->depth--;
    for (i = 0; i < v->depth; i++) {
        v->len[i] = v->len[i + 1];
        v->step[i] = v->step[i + 1];
    }
    return !named_term || add_term(l, &v->at, x);
}

/* The cells in the indexes of one statement, each with its `let`. */
enum { READS = 64 };
struct Reads {
    unsigned count;
    const IndexCell *cell[READS];
    Ref local[READS];
};

static int settle_index(Lowering *l, Index *x, Reads *reads);

/* The `let` is a statement too: the cells in its own index belong to it. */
static Ref read_once(Lowering *l, Reads *reads, const IndexCell *cell)
{
    Reads own = {0};
    Index at = cell->at;
    unsigned i = 0;
    while (i < reads->count && !same_cell(reads->cell[i], cell))
        i++;
    if (i == READS) {
        tree_refuse(l->t, &ir_limit, words("cells in the indexes of a statement"), READS + 1, READS);
        return 0;
    }
    if (i == reads->count) {
        if (!settle_index(l, &at, &own))
            return 0;
        reads->cell[i] = cell;
        reads->local[i] = let(l, load(l, cell->object, written(l, &at)));
        reads->count++;
    }
    return reads->local[i];
}

static int settle(Lowering *l, View *v, Reads *reads)
{
    return settle_index(l, &v->at, reads);
}

/* The cell of this term was read before, so a different term has its name. */
static void gather_name(Index *x, unsigned at)
{
    unsigned i;
    for (i = 0; i < x->count; i++)
        if (i != at && x->term[i].local == x->term[at].local) {
            x->term[i].factor += x->term[at].factor;
            x->term[at].factor = 0;
        }
}

static int settle_index(Lowering *l, Index *x, Reads *reads)
{
    int good = 1;
    unsigned i;
    for (i = 0; good && i < x->count; i++) {
        IndexTerm *t = &x->term[i];
        if (t->cell != NULL && t->factor != 0) {
            t->local = read_once(l, reads, t->cell);
            good = good && t->local != 0;
            if (good)
                gather_name(x, i);
        }
        t->cell = NULL;
    }
    return good;
}

/* The term with the smallest local above `after`, with a factor of this sign. */
static const IndexTerm *next_term(const Index *x, Ref after, int down)
{
    const IndexTerm *best = NULL;
    unsigned i;
    for (i = 0; i < x->count; i++) {
        const IndexTerm *t = &x->term[i];
        if (t->factor != 0 && (t->factor < 0) == down && t->local > after && (best == NULL || t->local < best->local))
            best = t;
    }
    return best;
}

static Ref two(Lowering *l, IrOp op, Ref left, Ref right)
{
    return ir_expression(l->ir, op, 0, 0, left, right);
}

static Ref add_terms(Lowering *l, const Index *x, int down, Ref sum)
{
    const IndexTerm *t;
    for (t = next_term(x, 0, down); t != NULL; t = next_term(x, t->local, down)) {
        int64_t factor = down ? -t->factor : t->factor;
        Ref one = local(l, t->local);
        one = factor != 1 ? two(l, IR_MUL, one, number(l, (uint64_t)factor)) : one;
        sum = sum != 0 ? two(l, IR_ADD, sum, one) : one;
    }
    return sum;
}

/* c - the names that go down + each name that goes up. */
static Ref written(Lowering *l, const Index *x)
{
    Ref less = add_terms(l, x, 1, 0), sum = 0;
    if (less != 0)
        sum = ir_expression(l->ir, IR_FROM, (uint64_t)x->constant, 0, less, 0);
    else if (x->constant != 0)
        sum = number(l, (uint64_t)x->constant);
    sum = add_terms(l, x, 0, sum);
    return sum != 0 ? sum : number(l, 0);
}

static int is_arithmetic(const Tree *n)
{
    return is_builtin_node(n, B_TIMES) || is_builtin_node(n, B_REPEAT) || is_builtin_node(n, B_MINUS) || is_builtin_node(n, B_ONE);
}

/* The p of cells mod p, or 0. `single` is 1 for one cell. */
static uint64_t modulus(const Tree *n, int *single)
{
    const Schema *p = schema_of(n->type);
    const Monoid *m = p != NULL && p->shape == BOX ? p->monoid : NULL;
    *single = m != NULL && m->form == M_MOD;
    while (m != NULL && m->form == M_POWER)
        m = m->base;
    return m != NULL && m->form == M_MOD ? m->size : 0;
}

static Ref combined(Lowering *l, Builtin fn, uint64_t p, Ref a, Ref b)
{
    if (fn == B_ONE)
        return number(l, 0);
    a = fn == B_TIMES ? two(l, IR_ADD, a, b) : fn == B_REPEAT ? two(l, IR_MUL, a, b) : ir_expression(l->ir, IR_FROM, p, 0, a, 0);
    return ir_expression(l->ir, IR_REM, p, 0, a, 0);
}

/* An operand of a statement for each element: a view, or one number. */
typedef struct {
    View view;
    Ref value;
} Operand;

static int operand(Lowering *l, const Held *h, Reads *reads, Operand *out)
{
    memset(out, 0, sizeof *out);
    if (h->kind == HELD_LOCAL)
        out->value = local(l, h->local);
    else if (h->kind == HELD_NUMBER)
        out->value = number(l, h->number);
    else
        return view_of(l, h, &out->view) && settle(l, &out->view, reads);
    return out->value != 0;
}

static Ref operand_value(Lowering *l, const Operand *o)
{
    if (o->value != 0)
        return o->value;
    if (o->view.depth == 0)
        return load(l, o->view.object, written(l, &o->view.at));
    refuse_form(l, "a number that is a vector");
    return 0;
}

/* One number as an expression. A calculation in it stays in it, also after a `let`. */
static Ref value(Lowering *l, const Tree *n, Reads *reads)
{
    int single;
    uint64_t p = modulus(n = bare(n), &single);
    Held h;
    Operand o;
    Ref a, b;
    if (n->kind == TREE_LET)
        return l->bound[n->name].let == n || held(l, n->first, NULL, &l->bound[n->name]) ? value(l, n->first->next, reads) : 0;
    if (!is_arithmetic(n))
        return held(l, n, reads, &h) && operand(l, &h, reads, &o) ? operand_value(l, &o) : 0;
    if (p == 0 || !single) {
        refuse_form(l, "arithmetic that is not mod p");
        return 0;
    }
    if (n->fn == B_ONE)
        return combined(l, n->fn, p, 0, 0);
    a = value(l, n->first, reads);
    b = a != 0 && n->fn != B_MINUS ? value(l, n->first->next, reads) : a;
    return b != 0 ? combined(l, n->fn, p, a, b) : 0;
}

/* A loop around the statement of an element. */
typedef struct {
    Ref name;
    uint64_t turns;
} Turn;

/* fn is B_NTH for a copy. `scale` is the number of a `repeat` on a vector: it
   stays in the expression of each element. `late` is an operand with a
   calculated index: it is held in the loops, and `loop` has the `depth` loops
   that are open. */
typedef struct {
    Builtin fn;
    uint64_t p;
    unsigned count;
    Operand part[2];
    const Tree *scale;
    View to;
    const Tree *late[2];
    unsigned depth;
    Turn loop[CELL_DEPTH];
} Elements;

/* The element of a late operand, with all that its indexes need. */
static int late_part(Lowering *l, Elements *e, unsigned at, Reads *reads)
{
    View *v = &e->part[at].view;
    Held h;
    unsigned i;
    int good = held(l, e->late[at], reads, &h) && view_of(l, &h, v) && (v->depth == e->depth || refuse_form(l, "vectors of two sizes"));
    for (i = 0; good && i < e->depth; i++) {
        IndexTerm x = {e->loop[i].name, NULL, 0};
        good = (v->len[0] == e->loop[i].turns || refuse_form(l, "vectors of two sizes")) && narrow(l, v, x, 0);
    }
    return good;
}

/* The cells in the indexes get their `let` here. For a copy they have it before
   its loops. */
static int store_element(Lowering *l, Elements *e)
{
    Reads reads = {0};
    Ref part[2] = {0, 0};
    unsigned i;
    for (i = 0; i < e->count; i++) {
        if (i == 0 && e->scale != NULL)
            part[i] = value(l, e->scale, &reads);
        else if ((e->late[i] == NULL || late_part(l, e, i, &reads)) && settle(l, &e->part[i].view, &reads))
            part[i] = operand_value(l, &e->part[i]);
        if (part[i] == 0)
            return 0;
    }
    put_at(l, e->to.object, written(l, &e->to.at), e->fn == B_NTH ? part[0] : combined(l, e->fn, e->p, part[0], part[1]));
    return 1;
}

static int elements(Lowering *l, Elements e)
{
    Block *out = l->into, inner = {0, 0};
    IrStatement s = {0};
    IndexTerm x = {0, NULL, 0};
    int good = 1;
    unsigned i;
    if (e.to.depth == 0)
        return store_element(l, &e);
    s.step = IR_FOR;
    s.name = x.local = ir_local(l->ir);
    s.turns = e.to.len[0];
    for (i = 0; i < e.count; i++) {
        Operand *o = &e.part[i];
        int later = o->value != 0 || e.late[i] != NULL || (e.scale != NULL && i == 0);
        if (!later)
            good = good && ((o->view.depth == e.to.depth && o->view.len[0] == s.turns) || refuse_form(l, "vectors of two sizes")) &&
                   narrow(l, &o->view, x, 0);
    }
    good = good && narrow(l, &e.to, x, 0);
    e.loop[e.depth].name = x.local;
    e.loop[e.depth].turns = s.turns;
    e.depth++;
    l->into = &inner;
    good = good && elements(l, e);
    l->into = out;
    s.first = inner.first;
    append(l, s);
    return good;
}

/* The `let`s for the cells in the index of `from` are written now. */
static int copy_of(Lowering *l, const Held *from, const Held *to, Reads *reads, Elements *out)
{
    Elements e = {B_NTH, 0, 1};
    *out = e;
    return operand(l, from, reads, &out->part[0]) && view_of(l, to, &out->to);
}

static int copy(Lowering *l, const Held *from, const Held *to, Reads *reads)
{
    Elements e;
    return copy_of(l, from, to, reads, &e) && elements(l, e);
}

/* What a late operand needs one time, before its statement: its `let`s, and the
   vector that its indexes read, if that is calculated. The indexes stay. */
static int prepare(Lowering *l, const Tree *n, Ready *base)
{
    n = bare(n);
    if (n->kind == TREE_LET) {
        if (!held(l, n->first, NULL, &l->bound[n->name]))
            return 0;
        l->bound[n->name].let = n;
        return prepare(l, n->first->next, base);
    }
    if (is_part(n) || is_builtin_node(n, B_NTH) || is_builtin_node(n, B_PICK))
        return prepare(l, n->first, base);
    if (!writes(n))
        return 1;
    if (!held(l, n, NULL, &base->held))
        return 0;
    base->tree = n;
    base->up = l->ready;
    l->ready = base;
    return 1;
}

/* An operand before the statement that reads it. */
static int before(Lowering *l, const Tree *n, Ready *base, Held *out)
{
    return is_late(n) ? prepare(l, n, base) : held(l, n, NULL, out);
}

/* On a power this is a table: the vector operands have their places before the
   loops, and all that an element needs stands in the loops. */
static int arithmetic(Lowering *l, const Tree *n, const Held *to)
{
    const Ready *up = l->ready;
    Ready ready[2] = {{NULL}};
    Reads reads = {0};
    Elements e = {n->fn, 0, n->fn == B_ONE ? 0 : n->fn == B_MINUS ? 1 : 2};
    Held part;
    int single, good;
    const Tree *arg = n->first;
    unsigned i;
    Ref v;
    e.p = modulus(n, &single);
    if (e.p == 0)
        return refuse_form(l, "arithmetic that is not mod p");
    /* The vectors are calculated before the loops. With no elements the
       number of a repeat has no place of use. */
    if (no_cells(to)) {
        for (i = 0; i < e.count; i++, arg = arg->next)
            if (!(e.fn == B_REPEAT && i == 0) && !held(l, arg, NULL, &part))
                return 0;
        return 1;
    }
    good = view_of(l, to, &e.to);
    if (good && single) {
        v = value(l, n, &reads);
        if (v != 0)
            put_at(l, e.to.object, written(l, &e.to.at), v);
        return v != 0;
    }
    for (i = 0; i < e.count; i++, arg = arg->next) {
        if (e.fn == B_REPEAT && i == 0)
            e.scale = arg;
        else {
            e.late[i] = is_late(arg) ? arg : NULL;
            good = good && before(l, arg, &ready[i], &part) && (e.late[i] != NULL || view_of(l, &part, &e.part[i].view));
        }
    }
    good = good && elements(l, e);
    l->ready = up;
    return good;
}

static Ref next_cell(Lowering *l, Slice *rest)
{
    Slice one = *rest;
    if (one.count == 0 || one.first->shape.depth != 0) {
        refuse_form(l, "the number of this value");
        return 0;
    }
    rest->first++;
    rest->count--;
    return load(l, one.first, number(l, 0));
}

/* A part without cells has no number, and is left out. */
static Ref sum_of(Lowering *l, Ref a, Ref b)
{
    return a != 0 && b != 0 ? two(l, IR_ADD, a, b) : a != 0 ? a : b;
}

/* The number of a value, from the cells at the start of `rest`, which goes past
   them. The result is 0 for a value without cells. */
static Ref number_from(Lowering *l, const Schema *p, Slice *rest)
{
    int cell = p != NULL && (p->shape == INDEXED || p->shape == LOGICAL || (p->shape == BOX && p->monoid->form == M_MOD));
    uint64_t values;
    Ref tag, a, b;
    if (cell)
        return next_cell(l, rest);
    if (p == NULL || (p->shape != SINGLE && p->shape != OPTIONAL && p->shape != TAGGED && p->shape != PRODUCT)) {
        refuse_form(l, "the number of this type");
        return 0;
    }
    if (p->shape == SINGLE)
        return 0;
    if (p->shape == PRODUCT) {
        a = number_from(l, p->a, rest);
        b = number_from(l, p->b, rest);
        if (!values_of(l->k, quotient(l->k, p->b), &values, l->no))
            return 0;
        return sum_of(l, a != 0 ? two(l, IR_MUL, a, number(l, values)) : 0, b);
    }
    tag = next_cell(l, rest);
    if (p->shape == OPTIONAL)
        return sum_of(l, tag, number_from(l, p->a, rest));
    if (tag == 0 || !values_of(l->k, quotient(l->k, p->a), &values, l->no))
        return 0;
    a = number_from(l, p->a, rest);
    b = number_from(l, p->b, rest);
    return sum_of(l, sum_of(l, two(l, IR_MUL, tag, number(l, values)), a), b);
}

/* The number of the value of `n`, or 0 for a value without cells. Each part of a
   `pair` is read where it is. */
static int number_of(Lowering *l, const Tree *n, Reads *reads, Ref *v)
{
    Operand one;
    Held h = {HELD_NONE};
    *v = 0;
    n = bare(n);
    if (n->kind == TREE_LET)
        return held(l, n->first, NULL, &l->bound[n->name]) && number_of(l, n->first->next, reads, v);
    if (is_builtin_node(n, B_PAIR)) {
        uint64_t values;
        Ref a, b;
        if (!number_of(l, n->first, reads, &a) || !number_of(l, n->first->next, reads, &b) ||
            !values_of(l->k, n->first->next->type, &values, l->no))
            return 0;
        *v = sum_of(l, a != 0 ? two(l, IR_MUL, a, number(l, values)) : 0, b);
        return 1;
    }
    if (is_arithmetic(n))
        *v = value(l, n, reads);
    else if (held(l, n, reads, &h) && h.kind == HELD_OBJECTS)
        *v = number_from(l, schema_of(n->type), &h.objects);
    else if (h.kind != HELD_NONE && operand(l, &h, reads, &one))
        *v = operand_value(l, &one);
    if (l->no->why != NULL)
        return 0;
    return (h.kind == HELD_OBJECTS ? h.objects.count == 0 : *v != 0) || refuse_form(l, "the number of this value");
}

/* A new local with the number of the value of `n`. It is the constant 0 for a
   value without cells. */
static int number_local(Lowering *l, const Tree *n, Ref *name)
{
    Reads reads = {0};
    Ref v;
    if (!number_of(l, n, &reads, &v))
        return 0;
    *name = let(l, v != 0 ? v : number(l, 0));
    return 1;
}

/* The value at x: 0 is no key, and v + 1 is the value v. */
static void found(Lowering *l, Stored *keys, Ref x, const Slice *to)
{
    Block *out = l->into, some = {0, 0}, none = {0, 0};
    uint64_t values = keys->shape.max;
    Ref test = load(l, keys, local(l, x)), back;
    l->into = &some;
    put(l, &to->first[1], number(l, 1));
    back = ir_expression(l->ir, IR_ADD, 0, 0, load(l, keys, local(l, x)), number(l, values - 1));
    put(l, &to->first[2], ir_expression(l->ir, IR_REM, values, 0, back, 0));
    l->into = &none;
    put(l, &to->first[1], number(l, 0));
    put(l, &to->first[2], number(l, 0));
    l->into = out;
    branch(l, test, &some, &none);
}

/* `get x m`: the cells of m are its keys and `over`, and those of the result are
   its two tags and the value. */
static int get(Lowering *l, const Tree *n, const Slice *to)
{
    const Tree *key = n->first, *map = key->next;
    Block *out = l->into, over = {0, 0}, kept = {0, 0};
    Held h;
    Slice m;
    Ref x, test;
    unsigned i;
    if (!held(l, map, NULL, &h))
        return 0;
    if (h.kind != HELD_OBJECTS)
        return refuse_form(l, "a map that is a part of a vector");
    m = h.objects;
    if (m.count != 2 || m.first[0].shape.depth != 1 || m.first[0].shape.max == 0 || m.first[1].shape.depth != 0)
        return refuse_form(l, "the cells of a map");
    if (to->count != 3 || to->first[0].shape.depth != 0 || to->first[1].shape.depth != 0 || to->first[2].shape.depth != 0)
        return refuse_form(l, "a value of a map that is not one cell");
    if (!number_local(l, key, &x))
        return 0;
    test = load(l, &m.first[1], number(l, 0));
    l->into = &over;
    for (i = 0; i < to->count; i++)
        put(l, &to->first[i], number(l, 0));
    l->into = &kept;
    put(l, &to->first[0], number(l, 1));
    found(l, &m.first[0], x, to);
    l->into = out;
    branch(l, test, &over, &kept);
    return 1;
}

/* The arm for the number i of x, and all the arms after it. The last one has no
   test. */
static int arms(Lowering *l, Ref x, unsigned i, const Tree *arm, const Held *to)
{
    Block *out = l->into, this = {0, 0}, rest = {0, 0};
    Ref test;
    int good;
    if (arm->next == NULL)
        return fill(l, arm, to);
    if (i >= IR_NEST) {
        tree_refuse(l->t, &ir_limit, words("nested statements"), (uint64_t)i + 1, IR_NEST);
        return 0;
    }
    test = ir_expression(l->ir, IR_SAME, 0, 0, local(l, x), number(l, i));
    l->into = &this;
    good = fill(l, arm, to);
    l->into = &rest;
    good = good && arms(l, x, i + 1, arm->next, to);
    l->into = out;
    branch(l, test, &this, &rest);
    return good;
}

static int table(Lowering *l, const Tree *n, const Held *to)
{
    const Tree *f = n->first;
    Block *out = l->into, inner = {0, 0};
    Held row = {HELD_VIEW};
    IrStatement s = {0};
    IndexTerm x = {0, NULL, 0};
    int good;
    if (f->kind != TREE_FUN)
        return refuse_form(l, "a table without its function");
    if (no_cells(to))
        return 1;
    if (!view_of(l, to, &row.view))
        return 0;
    if (row.view.depth == 0)
        return refuse_form(l, "a table that is not a vector");
    s.step = IR_FOR;
    s.name = x.local = ir_local(l->ir);
    s.turns = row.view.len[0];
    memset(&l->bound[f->name], 0, sizeof l->bound[f->name]);
    l->bound[f->name].kind = HELD_LOCAL;
    l->bound[f->name].local = x.local;
    l->into = &inner;
    good = narrow(l, &row.view, x, 0) && fill(l, f->first, &row);
    l->into = out;
    s.first = inner.first;
    append(l, s);
    return good;
}

/* Both operands are stored before the first copy. A late one is only read: its
   index belongs to its own copy. */
static int joined(Lowering *l, const Tree *n, const Held *to)
{
    Ready ready[2] = {{NULL}};
    const Tree *u = n->first, *v = u->next;
    int late_u = is_late(u), late_v = is_late(v);
    Reads first = {0}, second = {0};
    Held left, right, part = {HELD_VIEW};
    View source, target;
    uint64_t a;
    if (!before(l, u, &ready[0], &left) || !before(l, v, &ready[1], &right) ||
        (late_u && !held(l, u, &first, &left)))
        return 0;
    if (no_cells(&left)) {
        if (late_v && !held(l, v, &second, &right))
            return 0;
        if (no_cells(&right))
            return no_cells(to) || refuse_form(l, "a concat of these sizes");
        return copy(l, &right, to, &second);
    }
    if (!view_of(l, to, &target) || !view_of(l, &left, &source))
        return 0;
    if (target.depth == 0 || source.depth == 0 || source.len[0] > target.len[0])
        return refuse_form(l, "a concat of these sizes");
    a = source.len[0];
    part.view = target;
    part.view.len[0] = a;
    if (!copy(l, &left, &part, &first) || (late_v && !held(l, v, &second, &right)))
        return 0;
    if (no_cells(&right))
        return a == target.len[0] || refuse_form(l, "a concat of these sizes");
    part.view.at.constant += (int64_t)a * target.step[0];
    part.view.len[0] = target.len[0] - a;
    return copy(l, &right, &part, &second);
}

static int concat(Lowering *l, const Tree *n, const Held *to)
{
    const Ready *up = l->ready;
    int good = joined(l, n, to);
    l->ready = up;
    return good;
}

/* An index that is stored: the term keeps the cell. With `own`, the `let`s that
   this cell needs are written now, after those of its calculated index. */
static int cell_term(Lowering *l, const Held *h, Reads *own, IndexTerm *x)
{
    View v;
    IndexCell *cell = &l->cell[l->cells];
    if (!view_of(l, h, &v) || (own != NULL && !settle(l, &v, own)))
        return 0;
    if (v.depth != 0)
        return refuse_form(l, "an index that is not one number");
    if (l->cells == INDEX_CELLS) {
        tree_refuse(l->t, &ir_limit, words("cells in the indexes"), (uint64_t)INDEX_CELLS + 1, INDEX_CELLS);
        return 0;
    }
    l->cells++;
    cell->object = v.object;
    cell->at = v.at;
    x->cell = cell;
    return 1;
}

/* The term names the row first: its cells get their `let` before the code of a
   calculated index. */
static int nth(Lowering *l, const Tree *n, Reads *reads, Held *out)
{
    const Tree *index = n->first->next;
    Reads inside = {0}, *own = reads != NULL && writes(index) ? &inside : NULL;
    Held row, i;
    IndexTerm x = {0, NULL, 0};
    uint64_t at = 0;
    if (!held(l, n->first, reads, &row))
        return 0;
    if (no_cells(&row)) {
        *out = row;
        return held(l, index, own, &i);
    }
    if (!view_of(l, &row, &out->view) || (own != NULL && !settle(l, &out->view, reads)) ||
        !held(l, index, own, &i))
        return 0;
    out->kind = HELD_VIEW;
    if (i.kind == HELD_NUMBER)
        at = i.number;
    else if (i.kind == HELD_LOCAL)
        x.local = i.local;
    else if ((i.kind != HELD_OBJECTS || i.objects.count != 0) && !cell_term(l, &i, own, &x))
        return 0;
    if (out->view.depth == 0 || at >= out->view.len[0])
        return refuse_form(l, "an index outside the vector");
    return narrow(l, &out->view, x, at);
}

/* The checker has compared the numbers with the length. This does it again. */
static int pick(Lowering *l, const Tree *n, Reads *reads, Held *out)
{
    Held row;
    View *v = &out->view;
    if (!held(l, n->first, reads, &row))
        return 0;
    if (no_cells(&row)) {
        *out = row;
        return 1;
    }
    if (!view_of(l, &row, v))
        return 0;
    if (n->length == 0 && v->depth != 0 && n->start <= v->len[0]) {
        *out = held_objects((Slice){0, l->stored + l->used});
        return 1;
    }
    out->kind = HELD_VIEW;
    if (v->depth == 0 || n->start >= v->len[0] || n->length > (n->down ? n->start + 1 : v->len[0] - n->start))
        return refuse_form(l, "a pick outside the vector");
    v->at.constant += (int64_t)n->start * v->step[0];
    v->step[0] = n->down ? -v->step[0] : v->step[0];
    v->len[0] = n->length;
    return 1;
}

static int constant_of(const Tree *n, uint64_t *out)
{
    int single;
    *out = n->kind == TREE_NUMBER ? digits_of(n->text) : (uint64_t)is_builtin_node(n, B_TRUE);
    return n->kind == TREE_NUMBER || is_builtin_node(n, B_TRUE) || is_builtin_node(n, B_FALSE) ||
           (is_builtin_node(n, B_ONE) && modulus(n, &single) != 0 && single);
}

/* As `cut` before, on Held: the parts of a value of more than one object. */
static int part_of(Lowering *l, const Tree *n, Reads *reads, Held *out)
{
    Cells cells;
    if (!held(l, n->first, reads, out)|| !cells_of(l->k, n->type, &cells, l->no))
        return 0;
    if (out->kind != HELD_OBJECTS || cells.count > out->objects.count)
        return refuse_form(l, "a part of a pair");
    out->objects.first += n->fn == B_SECOND ? out->objects.count - cells.count : 0;
    out->objects.count = cells.count;
    return 1;
}

static int calculated(Lowering *l, const Tree *n, Held *out)
{
    Reads reads = {0};
    Ref v = value(l, n, &reads);
    out->kind = HELD_LOCAL;
    out->local = v != 0 ? let(l, v) : 0;
    return v != 0;
}

/* A form that is only read makes no object. */
static int held(Lowering *l, const Tree *n, Reads *reads, Held *out)
{
    int single;
    const Ready *r = l->ready;
    memset(out, 0, sizeof *out);
    n = bare(n);
    while (r != NULL && r->tree != n)
        r = r->up;
    if (r != NULL) {
        *out = r->held;
        return 1;
    }
    if (n->kind == TREE_LET)
        return (l->bound[n->name].let == n || held(l, n->first, NULL, &l->bound[n->name])) && held(l, n->first->next, reads, out);
    if (n->kind == TREE_NAME) {
        *out = l->bound[n->name];
        return out->kind != HELD_NONE || refuse_form(l, "a name without a place");
    }
    if (constant_of(n, &out->number)) {
        out->kind = HELD_NUMBER;
        return 1;
    }
    if (n->kind == TREE_CLOSED) {
        Slice one = {1};
        one.first = l->constants + n->name;
        *out = held_objects(one);
        return 1;
    }
    if (is_part(n))
        return part_of(l, n, reads, out);
    if (is_builtin_node(n, B_NTH))
        return nth(l, n, reads, out);
    if (is_builtin_node(n, B_PICK))
        return pick(l, n, reads, out);
    if (is_arithmetic(n) && modulus(n, &single) != 0 && single)
        return calculated(l, n, out);
    out->kind = HELD_OBJECTS;
    return work_objects(l, n->type, &out->objects) && fill(l, n, out);
}

static int is_read(const Tree *n)
{
    uint64_t ignored;
    return n->kind == TREE_NAME || n->kind == TREE_CLOSED || is_part(n) || is_builtin_node(n, B_NTH) || is_builtin_node(n, B_PICK) || constant_of(n, &ignored);
}

/* 1 if `held` writes a statement for n, for example for a calculated index. */
static int writes(const Tree *n)
{
    uint64_t ignored;
    n = bare(n);
    if (n->kind == TREE_LET || is_builtin_node(n, B_NTH))
        return writes(n->first) || writes(n->first->next);
    if (is_part(n) || is_builtin_node(n, B_PICK))
        return writes(n->first);
    return n->kind != TREE_NAME && n->kind != TREE_CLOSED && !constant_of(n, &ignored);
}

/* A form that is only read, with a calculated part, after its `let`s. `prepare`
   does what comes one time, and its statement holds the calculated indexes. */
static int is_late(const Tree *n)
{
    for (n = bare(n); n->kind == TREE_LET; n = bare(n->first->next))
        ;
    return is_read(n) && writes(n);
}

/* 0 in each cell, with the loops of a copy. */
static int zeros(Lowering *l, Slice to)
{
    Elements e = {B_ONE, 1, 0};
    int good = 1;
    unsigned i;
    for (i = 0; good && i < to.count; i++)
        good = all_of(l, &to.first[i], &e.to) && elements(l, e);
    return good;
}

/* The parts of a value, in their order. */
static int copy_parts(Lowering *l, const Held *from, const Held *to, Reads *reads)
{
    int good = 1;
    unsigned i;
    if (from->kind != HELD_OBJECTS || to->kind != HELD_OBJECTS || from->objects.count == 1)
        return copy(l, from, to, reads);
    if (from->objects.count != to->objects.count)
        return refuse_form(l, "a value with other parts");
    for (i = 0; good && i < from->objects.count; i++) {
        Slice a = {1}, b = {1};
        Held source, target;
        a.first = from->objects.first + i;
        b.first = to->objects.first + i;
        source = held_objects(a);
        target = held_objects(b);
        good = copy(l, &source, &target, reads);
    }
    return good;
}

typedef int Give(Lowering *l, const Tree *n, const Held *to);

/* The objects of the value go to `a`, and those after them to `rest`. */
static int split(Lowering *l, const Tree *n, const Slice *to, Held *a, Held *rest)
{
    Slice left = *to, right = *to;
    Cells cells;
    if (!cells_of(l->k, n->type, &cells, l->no))
        return 0;
    if (cells.count > to->count)
        return refuse_form(l, "the cells of a pair");
    left.count = cells.count;
    right.first += cells.count;
    right.count = to->count - cells.count;
    *a = held_objects(left);
    *rest = held_objects(right);
    return 1;
}

/* A `pair` gives no code of its own: each part goes to the objects of its place. */
static int paired(Lowering *l, const Tree *n, const Slice *to, Give *give)
{
    Held a, b;
    return split(l, n->first, to, &a, &b) && give(l, n->first, &a) && give(l, n->first->next, &b);
}

/* What `some`, `inl` or `inr` holds. One number stays in its statement, and a
   form that stores gets objects of its own first. */
static int content(Lowering *l, const Tree *n, const Held *to)
{
    Reads reads = {0};
    Held from;
    int single;
    n = bare(n);
    if (n->kind == TREE_LET)
        return held(l, n->first, NULL, &l->bound[n->name]) && content(l, n->first->next, to);
    if (is_builtin_node(n, B_PAIR) && to->kind == HELD_OBJECTS)
        return paired(l, n, &to->objects, content);
    if (is_arithmetic(n) && modulus(n, &single) != 0 && single)
        return fill(l, n, to);
    return held(l, n, &reads, &from) && copy_parts(l, &from, to, &reads);
}

static int tagged(Lowering *l, const Tree *n, const Slice *to)
{
    int right = n->fn == B_RIGHT;
    Slice taken = *to, other = *to;
    Cells cells;
    Held arm;
    if (!cells_of(l->k, n->first->type, &cells, l->no))
        return 0;
    if (to->count == 0 || cells.count > to->count - 1)
        return refuse_form(l, "the cells of a sum");
    taken.count = cells.count;
    other.count = to->count - 1 - cells.count;
    taken.first += 1 + (right ? other.count : 0);
    other.first += 1 + (right ? 0 : taken.count);
    arm = held_objects(taken);
    put(l, to->first, number(l, right || n->fn == B_SOME));
    return content(l, n->first, &arm) && zeros(l, other);
}

/* `member x (only y)`. A set that is stored is not lowered. */
static int member(Lowering *l, const Tree *n, const Slice *to)
{
    const Tree *set = n->first->next;
    Ref x, y;
    for (; set->kind == TREE_LET; set = set->first->next)
        if (!held(l, set->first, NULL, &l->bound[set->name]))
            return 0;
    if (!is_builtin_node(set, B_ONLY) || to->count != 2)
        return refuse_form(l, "member");
    if (!number_local(l, n->first, &x) || !number_local(l, set->first, &y))
        return 0;
    put(l, &to->first[0], number(l, 1));
    put(l, &to->first[1], two(l, IR_SAME, local(l, x), local(l, y)));
    return 1;
}

static int sum_or_store(Lowering *l, const Tree *n, const Slice *to)
{
    if (is_builtin_node(n, B_UNIT) && to->count == 0)
        return 1;
    if (is_builtin_node(n, B_NONE) || is_builtin_node(n, B_BLANK))
        return zeros(l, *to);
    if (is_builtin_node(n, B_PAIR))
        return paired(l, n, to, fill);
    if (is_builtin_node(n, B_SOME) || is_builtin_node(n, B_LEFT) || is_builtin_node(n, B_RIGHT))
        return tagged(l, n, to);
    if (is_builtin_node(n, B_MEMBER))
        return member(l, n, to);
    if (is_builtin_node(n, B_GET))
        return get(l, n, to);
    return refuse_form(l, is_builtin_node(n, B_ONLY) ? "only" : "this form");
}

/* The stores of the arguments of one call, one for each object. */
enum { CALL_PARTS = 64 };
typedef struct {
    unsigned count;
    Elements part[CALL_PARTS];
} Group;

/* The `let`s for the cells in the indexes stand before all stores of the call. */
static int gathered(Lowering *l, const Tree *n, const Held *to, Group *g)
{
    Reads reads = {0};
    Held from, a, b;
    unsigned i;
    int good;
    n = bare(n);
    if (is_builtin_node(n, B_PAIR))
        return split(l, n->first, &to->objects, &a, &b) && gathered(l, n->first, &a, g) && gathered(l, n->first->next, &b, g);
    if (!held(l, n, &reads, &from))
        return 0;
    if ((from.kind == HELD_OBJECTS ? from.objects.count : 1) != to->objects.count)
        return refuse_form(l, "an argument with other parts");
    if (to->objects.count > CALL_PARTS - g->count) {
        tree_refuse(l->t, &ir_limit, words("objects of the arguments"), (uint64_t)g->count + to->objects.count, CALL_PARTS);
        return 0;
    }
    a = from;
    b = *to;
    a.objects.count = b.objects.count = 1;
    for (i = 0, good = 1; good && i < to->objects.count; i++) {
        if (from.kind == HELD_OBJECTS)
            a.objects.first = from.objects.first + i;
        b.objects.first = to->objects.first + i;
        good = copy_of(l, &a, &b, &reads, &g->part[g->count++]);
    }
    return good;
}

/* The `call` that is written now. No other place knows the order of the calls. */
static void noted(Lowering *l, unsigned at)
{
    Calls *c = l->calls;
    unsigned i = 0;
    while (i < c->count && c->at[i] != at)
        i++;
    if (i == c->count)
        c->at[c->count++] = at;
}

/* unfold.c gives each argument a form that needs no code of its own. */
static int call(Lowering *l, const Tree *n, const Held *to)
{
    unsigned i, at = n->first->kind == TREE_USE ? kept_at(&l->funs, n->first->item) : 0;
    const Fun *f = at != 0 ? &l->fun[at - 1] : NULL;
    const Tree *arg;
    IrStatement s = {0};
    Held one, rest, result;
    Reads reads = {0};
    Group g;
    int good = 1;
    if (f == NULL)
        return refuse_form(l, "a use of a function");
    if (!fun_places(l, at - 1))
        return 0;
    rest = held_objects(f->arguments);
    result = held_objects(f->results);
    g.count = 0;
    for (arg = n->first->next; good && arg != NULL; arg = arg->next) {
        Slice left = rest.objects;
        good = split(l, arg, &left, &one, &rest) && gathered(l, arg, &one, &g);
    }
    if (good && rest.objects.count != 0)
        return refuse_form(l, "a use without all its arguments");
    for (i = 0; good && i < g.count; i++)
        good = elements(l, g.part[i]);
    s.step = IR_CALL;
    s.name = f->body;
    append(l, s);
    noted(l, at - 1);
    return good && copy_parts(l, &result, to, &reads);
}

static int fill(Lowering *l, const Tree *n, const Held *to)
{
    Reads reads = {0};
    Held from;
    Ref x;
    n = bare(n);
    if (n->kind == TREE_LET)
        return held(l, n->first, NULL, &l->bound[n->name]) && fill(l, n->first->next, to);
    if (n->kind == TREE_APPLY)
        return call(l, n, to);
    if (n->kind == TREE_SELECT)
        return number_local(l, n->first, &x) && arms(l, x, 0, n->first->next, to);
    if (is_read(n))
        return held(l, n, &reads, &from) && copy_parts(l, &from, to, &reads);
    if (is_arithmetic(n))
        return arithmetic(l, n, to);
    if (is_builtin_node(n, B_TABLE))
        return table(l, n, to);
    if (is_builtin_node(n, B_CONCAT))
        return concat(l, n, to);
    return to->kind == HELD_OBJECTS ? sum_or_store(l, n, &to->objects) : refuse_form(l, "this form");
}

Held held_objects(Slice objects)
{
    Held h = {HELD_OBJECTS};
    h.objects = objects;
    return h;
}

int copy_cells(Lowering *l, const Slice *from, const Slice *to)
{
    Held a = held_objects(*from), b = held_objects(*to);
    Reads reads = {0};
    return copy_parts(l, &a, &b, &reads);
}

int store(Lowering *l, const Tree *n, const Slice *to)
{
    Held h = held_objects(*to);
    return fill(l, n, &h);
}
