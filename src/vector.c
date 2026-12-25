/* The rows. A value of a type box (power n M) m is a row with its n items, or an
   atom. An item is a number, or again a row or an atom. */
#include "finite.h"

static const Fault pick_range = {"PICK_RANGE", "pick reads outside the vector", "use a start and a length inside it"};
static const Fault pick_step = {"PICK_STEP", "the step of pick is 1 or minus 1", "use one of the two"};

/* A length, a start or a rank. Typing keeps each one in its limit. */
static unsigned read_length(Kernel *k, Value *v, unsigned most)
{
    unsigned n;
    if (v == NULL || !is_literal(v, L_NUMBER) || v->literal.number->form != DECIMAL)
        exhausted(k);
    n = bounded(k, v->literal.number->digits, most);
    if (n > most)
        exhausted(k);
    return n;
}

static Value *length_value(Kernel *k, unsigned n)
{
    return number_value(k, natural(k, n));
}

/* The caller writes the items. */
static Value *new_row(Kernel *k, unsigned n)
{
    Value *v;
    Row *row;
    if (n > LENGTH_BOUND)
        exhausted(k);
    charge(k, n);
    v = finite_node(k, F_TABLE, NULL, NULL, NULL);
    row = finite_space(k, sizeof *row);
    row->length = n;
    row->items = n == 0 ? NULL : finite_space(k, n * sizeof *row->items);
    v->literal.row = row;
    return v;
}

/* A vector of n items is an atom, or a row with that length. */
static void test_vector(Kernel *k, Value *x, unsigned n)
{
    if (is_operation(x, F_TABLE) ? x->literal.row->length != n : !is_atom(x))
        exhausted(k);
}

Value *row_item(Kernel *k, Value *x, unsigned j)
{
    if (is_operation(x, F_TABLE)) {
        if (j >= x->literal.row->length)
            exhausted(k);
        return x->literal.row->items[j];
    }
    if (!is_atom(x))
        exhausted(k);
    return finite_node(k, F_NTH, x, length_value(k, j), NULL);
}

Value *zero_value(Kernel *k, Monoid *m)
{
    Value *v, *item;
    unsigned i;
    if (m->form != M_POWER)
        return dyadic_value(k, 0, 0);
    item = zero_value(k, m->base);
    v = new_row(k, m->length);
    for (i = 0; i < m->length; i++)
        v->literal.row->items[i] = item;
    return v;
}

/* A function on an empty type has no value, so a length of 0 does not use f. */
Value *table_value(Kernel *k, Value *length, Value *f)
{
    unsigned i, n = read_length(k, length, LENGTH_BOUND);
    Value *v = new_row(k, n);
    if (n > 0 && f == NULL)
        exhausted(k);
    for (i = 0; i < n; i++)
        v->literal.row->items[i] = apply(k, f, length_value(k, i));
    return v;
}

Value *nth_value(Kernel *k, Value *x, Value *i, Value *type)
{
    Value *v;
    if (is_literal(i, L_NUMBER))
        return row_item(k, x, read_length(k, i, LENGTH_BOUND));
    if (!is_operation(x, F_TABLE) && !is_atom(x))
        exhausted(k);
    v = finite_node(k, F_NTH, x, i, NULL);
    v->type = type;
    return v;
}

/* The residue of a row is the row of the residues. */
Value *residue_value(Kernel *k, Value *ring, Value *x)
{
    Value *v;
    unsigned i;
    enter(k);
    if (is_operation(x, F_TABLE)) {
        v = new_row(k, x->literal.row->length);
        for (i = 0; i < x->literal.row->length; i++)
            v->literal.row->items[i] = residue_value(k, ring, row_item(k, x, i));
    } else {
        v = is_atom(x) ? residue_atom(k, ring, x) : residue_number(k, ring, x);
    }
    leave(k);
    return v;
}

Value *concat_value(Kernel *k, Value *x, Value *y, Value *lengths)
{
    unsigned i, a, b;
    Value *v;
    if (lengths == NULL || !is_operation(lengths, F_ITEM))
        exhausted(k);
    a = read_length(k, lengths->a, LENGTH_BOUND);
    b = read_length(k, lengths->b, LENGTH_BOUND);
    test_vector(k, x, a);
    test_vector(k, y, b);
    v = new_row(k, a + b);
    for (i = 0; i < a + b; i++)
        v->literal.row->items[i] = i < a ? row_item(k, x, i) : row_item(k, y, i - a);
    return v;
}

Value *pick_value(Kernel *k, Value *x, Value *steps)
{
    unsigned i, start, up, n;
    Value *v;
    if (steps == NULL || !is_operation(steps, F_ITEM))
        exhausted(k);
    start = read_length(k, steps->a, LENGTH_BOUND);
    up = read_length(k, steps->b, 1);
    n = read_length(k, steps->c, LENGTH_BOUND);
    v = new_row(k, n);
    for (i = 0; i < n; i++) {
        if (!up && i > start)
            exhausted(k);
        v->literal.row->items[i] = row_item(k, x, up ? start + i : start - i);
    }
    return v;
}

/* A row is never one number, so a row here is a fault of the checker. */
static Value *number_operation(Kernel *k, Operation op, Value *x, Value *y, Value *ring)
{
    Value *v = NULL;
    if (is_operation(x, F_TABLE) || is_operation(y, F_TABLE))
        exhausted(k);
    if (op == F_PLUS)
        v = add_numbers(k, x, y, ring);
    else if (op == F_SCALE)
        v = scale_number(k, x, y, ring);
    else if (op == F_MUL)
        v = multiply_numbers(k, x, y, ring);
    if (v == NULL)
        exhausted(k);
    return v;
}

/* The lengths come from the type, because an atom does not show its length. The
   first part of F_SCALE and of F_MUL is one number, and it goes to each item. */
Value *vector_operation(Kernel *k, Operation op, Value *x, Value *y, Value *lengths)
{
    unsigned i, n;
    Value *v;
    if (lengths == NULL || is_literal(lengths, L_MONOID))
        return number_operation(k, op, x, y, lengths);
    if (!is_operation(lengths, F_ITEM))
        exhausted(k);
    enter(k);
    n = read_length(k, lengths->a, LENGTH_BOUND);
    test_vector(k, y, n);
    if (op == F_PLUS)
        test_vector(k, x, n);
    v = new_row(k, n);
    for (i = 0; i < n; i++) {
        Value *part = op == F_PLUS ? row_item(k, x, i) : x;
        v->literal.row->items[i] = vector_operation(k, op, part, row_item(k, y, i), lengths->b);
    }
    leave(k);
    return v;
}

static Value *lengths_value(Kernel *k, Monoid *m)
{
    if (m->form != M_POWER)
        return m->form == M_MOD ? monoid_value(k, m) : NULL;
    return finite_node(k, F_ITEM, length_value(k, m->length), lengths_value(k, m->base), NULL);
}

Code *power_lengths(Kernel *k, Monoid *m)
{
    return m->form == M_POWER || m->form == M_MOD ? constant(k, lengths_value(k, m)) : NULL;
}

int closed_row(Kernel *k, Value *v)
{
    const Row *row = v->literal.row;
    unsigned i;
    charge(k, row->length);
    for (i = 0; i < row->length; i++) {
        if (!is_closed(k, row->items[i]))
            return 0;
    }
    return 1;
}

/* The count tells where the tree ends. An item can have the same form as a
   node of the tree. */
static void read_items(Kernel *k, Code *e, Env *env, Value **items, unsigned n)
{
    unsigned half = n / 2;
    enter(k);
    if (n == 1)
        items[0] = eval(k, e, env);
    else {
        if (e->op != K_FINITE || e->key != F_PART)
            exhausted(k);
        read_items(k, e->a, env, items, half);
        read_items(k, e->b, env, items + half, n - half);
    }
    leave(k);
}

Value *read_row(Kernel *k, Value *length, Code *items, Env *env)
{
    unsigned n = read_length(k, length, LENGTH_BOUND);
    Value *v = new_row(k, n);
    if (n == 0)
        exhausted(k);
    read_items(k, items, env, v->literal.row->items, n);
    return v;
}

static Code *quote_items(Kernel *k, Value **items, unsigned n)
{
    unsigned half = n / 2;
    Code *left, *right, *e;
    enter(k);
    if (n == 1)
        e = quote(k, items[0]);
    else {
        left = quote_items(k, items, half);
        right = quote_items(k, items + half, n - half);
        e = operation(k, F_PART, left, right, NULL);
    }
    leave(k);
    return e;
}

Code *quote_row(Kernel *k, Value *v)
{
    const Row *row = v->literal.row;
    Code *length = constant(k, length_value(k, row->length));
    return operation(k, F_TABLE, length, NULL, row->length == 0 ? NULL : quote_items(k, row->items, row->length));
}

/* The schema of the type of an atom, read from the head of the atom. It is
   NULL when the atom does not show its type. The second type of a SIGMA
   depends on the first part, so this function does not read it. */
static Schema *atom_schema(Kernel *k, Value *v)
{
    Schema *p = NULL;
    enter(k);
    if (v->type != NULL) {
        p = schema_of(v->type);
    } else if (is_operation(v, F_FIRST)) {
        p = atom_schema(k, v->a);
        p = p != NULL && (p->shape == PRODUCT || p->shape == SIGMA) ? p->a : NULL;
    } else if (is_operation(v, F_SECOND)) {
        p = atom_schema(k, v->a);
        p = p != NULL && p->shape == PRODUCT ? p->b : NULL;
    }
    leave(k);
    return p;
}

static Monoid *box_monoid(Schema *p)
{
    return p != NULL && p->shape == BOX ? p->monoid : NULL;
}

static Monoid *cut_monoid(Schema *p)
{
    return p != NULL && p->shape == CUT ? p->monoid : NULL;
}

/* The monoid of an atom in a box, or NULL when that is not known. An item of a
   vector has the base of the monoid of the vector, also for an open index. */
static Monoid *atom_monoid(Kernel *k, Value *v)
{
    Monoid *m;
    enter(k);
    if (is_operation(v, F_NTH) && v->type == NULL) {
        m = atom_monoid(k, v->a);
        m = m != NULL && m->form == M_POWER ? m->base : NULL;
    } else if (is_operation(v, F_OPEN)) {
        m = cut_monoid(atom_schema(k, v->a));
    } else if (is_operation(v, F_RESIDUE)) {
        m = atom_monoid(k, v->b);
        m = m != NULL ? with_leaf(k, m, v->a->literal.monoid) : NULL;
    } else {
        m = box_monoid(atom_schema(k, v));
    }
    leave(k);
    return m;
}

/* A length of the power is 0. Then a box over it has exactly one element. */
static int is_hollow(Monoid *m)
{
    while (m->form == M_POWER && m->length > 0)
        m = m->base;
    return m->form == M_POWER;
}

/* Two grids with the same lengths, or mod p with the same lengths and the same
   p. Each other pair of leaves is refused. */
static int same_space(Kernel *k, Monoid *m, Monoid *n)
{
    return same_lengths(m, n) || (on_modulus(m) && same_monoid(k, m, n));
}

/* The two types have the same form, and each has exactly one element. That is a
   box with a length 0, a cut quotient over such a length, or a product of two
   such types. A box is never compared with a quotient, and an unknown type is
   never enough. On a grid the bounds and the exponents can differ, because
   widen does not change the value. */
static int same_hollow(Kernel *k, Schema *p, Schema *q)
{
    int ok = 0;
    if (p == NULL || q == NULL || p->shape != q->shape)
        return 0;
    enter(k);
    if (p->shape == PRODUCT)
        ok = same_hollow(k, p->a, q->a) && same_hollow(k, p->b, q->b);
    else if (p->shape == BOX || p->shape == CUT)
        ok = is_hollow(p->monoid) && same_space(k, p->monoid, q->monoid);
    leave(k);
    return ok;
}

/* A row of n items can be equal to this value only if the value has a type that
   is a power of length n. The items cannot show the length: the two values can
   have different types. Thus an atom without a known type is refused. */
static int is_vector(Kernel *k, Value *v, unsigned n)
{
    Monoid *m;
    if (is_operation(v, F_TABLE))
        return v->literal.row->length == n;
    if (!is_atom(v))
        return 0;
    m = atom_monoid(k, v);
    return m != NULL && m->form == M_POWER && m->length == n;
}

/* A split is a neutral path. It cannot be an atom of a grid sum. */
static int empty_candidate(Value *v)
{
    return is_atom(v) || is_operation(v, F_SPLIT);
}

/* Two neutrals whose spines differ are equal when each has a type with exactly
   one element. That is a type of same_hollow, a function to such a type, or a
   path in it. An item of a vector and the image of a history can show only a
   monoid, so two boxes are compared by their monoids. */
int same_empty(Kernel *k, Value *a, Value *b)
{
    Value *s = a->type, *t = b->type, *x;
    Monoid *m, *n;
    if (!empty_candidate(a) || !empty_candidate(b))
        return 0;
    while (s != NULL && t != NULL && s->op == t->op && (s->op == K_PI || s->op == K_PATH)) {
        spend(k);
        if (s->op == K_PI && !equal(k, s->a, t->a))
            return 0;
        x = fresh(k, s->op == K_PI ? s->a : &k->interval);
        s = apply(k, s->op == K_PI ? s : s->a, x);
        t = apply(k, t->op == K_PI ? t : t->a, x);
    }
    m = s == NULL ? atom_monoid(k, a) : box_monoid(schema_of(s));
    n = t == NULL ? atom_monoid(k, b) : box_monoid(schema_of(t));
    if (m != NULL && n != NULL)
        return is_hollow(m) && same_space(k, m, n);
    return same_hollow(k, s == NULL ? atom_schema(k, a) : schema_of(s), t == NULL ? atom_schema(k, b) : schema_of(t));
}

/* A part of the pair is a row, an F_SEAL, or an atom of a type with exactly one
   element. */
static int has_row(Kernel *k, Value *v)
{
    int found;
    Monoid *m;
    Schema *p;
    enter(k);
    if (is_operation(v, F_PAIR)) {
        found = has_row(k, v->a) || has_row(k, v->b);
    } else if (is_atom(v)) {
        m = atom_monoid(k, v);
        p = atom_schema(k, v);
        found = m != NULL ? is_hollow(m) : same_hollow(k, p, p);
    } else {
        found = is_operation(v, F_TABLE) || is_operation(v, F_SEAL);
    }
    leave(k);
    return found;
}

/* Exactly one value is a pair. An atom p is the pair of its two parts, but
   join_pair does not find p when a part is a row. Both parts are compared. */
int same_pair(Kernel *k, Value *a, Value *b)
{
    Value *pair = is_operation(a, F_PAIR) ? a : b;
    Value *p = pair == a ? b : a;
    if (!is_atom(p) || !has_row(k, pair))
        return 0;
    return equal(k, pair->a, finite_node(k, F_FIRST, p, NULL, NULL)) &&
           equal(k, pair->b, finite_node(k, F_SECOND, p, NULL, NULL));
}

int same_row(Kernel *k, Value *a, Value *b)
{
    unsigned i, n = is_operation(a, F_TABLE) ? a->literal.row->length : b->literal.row->length;
    if (!is_vector(k, a, n) || !is_vector(k, b, n))
        return 0;
    charge(k, n);
    for (i = 0; i < n; i++) {
        if (!equal(k, row_item(k, a, i), row_item(k, b, i)))
            return 0;
    }
    return 1;
}

Schema *row_schema(Kernel *k, Position at, Value *type)
{
    Schema *p = schema_of(type);
    if (p == NULL || p->shape != BOX || p->monoid->form != M_POWER)
        fault(k, at, &type_mismatch);
    return p;
}

Value *vector_type(Kernel *k, Position at, uint64_t length, Schema *p)
{
    return box_of(k, power_of(k, at, at, length, p->monoid->base), p->as.most);
}

/* The callers compare n with its limit first. */
static Code *length_code(Kernel *k, uint64_t n)
{
    return constant(k, length_value(k, (unsigned)n));
}

static Value *rank_type(Kernel *k, Position at, unsigned n)
{
    return eval(k, finite_type(k, at, natural(k, n)->digits).code, NULL);
}

/* The type Fin n -> box M m. No part of it uses the rank. */
static Value *items_type(Kernel *k, Position at, unsigned n, Monoid *m, uint64_t most)
{
    Value *ranks = rank_type(k, at, n);
    unsigned key = fresh(k, ranks)->key;
    return eval(k, binder_code(k, K_PI, key, constant(k, ranks), constant(k, box_of(k, m, most))), NULL);
}

/* The n of a type Fin n. All its digits are compared with the limit. The fault
   for a long vector is at the built-in name, and for another type at `part`. */
static unsigned domain_length(Kernel *k, Position at, Position part, Value *type)
{
    Schema *p = schema_of(type);
    if (p == NULL || p->shape != INDEXED || p->count->form != DECIMAL)
        fault(k, part, &type_mismatch);
    return row_length(k, at, bounded(k, p->count->digits, LENGTH_BOUND));
}

static unsigned binder_length(Kernel *k, Scope *s, Position at, Term *f)
{
    Term *domain = f->as.binder.domain;
    return domain_length(k, at, domain->at, eval(k, formation(k, s, domain).code, environment(s)));
}

/* The length of a closed row is in its text, so its items need no type. Each
   other term must have a type. A term with a fault also goes to infer, which
   reports it. A sum of lengths is not limited here, and it does not wrap,
   because a source has at most MAX_BYTES bytes. */
uint64_t vector_length(Kernel *k, Scope *s, Term *t)
{
    Term *args[BUILTIN_ARGUMENTS] = {NULL, NULL, NULL, NULL};
    Builtin fn = B_ONE;
    uint64_t n = 0;
    int shown = 0;
    enter(k);
    if (builtin_parts(k, s, t, &fn, args)) {
        switch (fn) {
        case B_TABLE:
            shown = args[0]->form == LAMBDA;
            if (shown)
                n = binder_length(k, s, t->as.app.head->at, args[0]);
            break;
        case B_CONCAT:
            shown = 1;
            n = vector_length(k, s, args[0]);
            n += vector_length(k, s, args[1]);
            break;
        case B_PICK: {
            Term *size = numeral_term(k, s, args[3]);
            shown = size != NULL;
            if (shown)
                n = bounded(k, size->as.atom.text, LENGTH_BOUND);
            shown = shown && n <= LENGTH_BOUND;
            break;
        }
        case B_WIDEN:
        case B_MINUS:
            shown = 1;
            n = vector_length(k, s, args[0]);
            break;
        case B_REPEAT:
            shown = 1;
            n = vector_length(k, s, args[1]);
            break;
        default:
            break;
        }
    }
    if (!shown)
        n = row_schema(k, t->at, infer(k, s, t).type)->monoid->length;
    leave(k);
    return n;
}

static Judgement infer_table(Kernel *k, Scope *s, Position at, Term *f)
{
    Judgement j = infer(k, s, f);
    Schema *p;
    Value *type;
    unsigned n;
    if (j.type->op != K_PI)
        fault(k, f->at, &type_mismatch);
    n = domain_length(k, at, f->at, j.type->a);
    p = schema_of(apply(k, j.type, fresh(k, j.type->a)));
    if (p == NULL || p->shape != BOX)
        fault(k, f->at, &type_mismatch);
    require_type(k, f->at, j.type, items_type(k, at, n, p->monoid, p->as.most));
    type = box_of(k, power_of(k, at, at, n, p->monoid), p->as.most);
    j.code = operation(k, F_TABLE, length_code(k, n), j.code, NULL);
    j.type = type;
    return j;
}

/* A wrong length is a fault of the table, not of the function. So the length
   of the function is read before the function is compared with its type. */
static Judgement check_table(Kernel *k, Scope *s, Position at, Term *f, Value *expected)
{
    Schema *p = row_schema(k, at, expected);
    unsigned n = p->monoid->length;
    Value *type = items_type(k, at, n, p->monoid->base, p->as.most);
    Judgement j = {NULL, NULL};
    if (f->form == ATOM || f->form == APPLY) {
        j = infer(k, s, f);
        if (j.type->op == K_PI && domain_length(k, at, f->at, j.type->a) != n)
            fault(k, at, &type_mismatch);
        require_type(k, f->at, j.type, type);
    } else {
        if (f->form == LAMBDA && binder_length(k, s, at, f) != n)
            fault(k, at, &type_mismatch);
        j.code = check(k, s, f, type);
    }
    j.code = operation(k, F_TABLE, length_code(k, n), j.code, NULL);
    j.type = expected;
    return j;
}

Judgement table_term(Kernel *k, Scope *s, Position at, Term *f, Value *expected)
{
    return expected == NULL ? infer_table(k, s, at, f) : check_table(k, s, at, f, expected);
}

Judgement nth_term(Kernel *k, Scope *s, Position at, Term **args)
{
    Judgement j = infer(k, s, args[0]);
    Schema *p = row_schema(k, args[0]->at, j.type);
    Code *rank = check(k, s, args[1], rank_type(k, at, p->monoid->length));
    j.code = operation(k, F_NTH, j.code, rank, NULL);
    j.type = box_of(k, p->monoid->base, p->as.most);
    /* A row value has items and a length, but no type to recover here. */
    if (is_hollow(p->monoid->base))
        j.code->result_type = j.type;
    return j;
}

static Code *concat_code(Kernel *k, Code *x, Code *y, uint64_t a, uint64_t b)
{
    return operation(k, F_CONCAT, x, y, operation(k, F_ITEM, length_code(k, a), length_code(k, b), NULL));
}

/* The two parts have the same item type and the same bound. */
static Judgement infer_concat(Kernel *k, Scope *s, Position at, Term **args)
{
    Judgement x = infer(k, s, args[0]);
    Schema *p = row_schema(k, args[0]->at, x.type);
    Judgement y = infer(k, s, args[1]);
    Schema *q = row_schema(k, args[1]->at, y.type);
    uint64_t a = p->monoid->length, b = q->monoid->length;
    Judgement j;
    if (p->as.most != q->as.most || !same_monoid(k, p->monoid->base, q->monoid->base))
        fault(k, args[1]->at, &type_mismatch);
    j.type = vector_type(k, at, a + b, p);
    j.code = concat_code(k, x.code, y.code, a, b);
    return j;
}

static Judgement check_concat(Kernel *k, Scope *s, Position at, Term **args, Value *expected)
{
    Schema *p = row_schema(k, at, expected);
    uint64_t n = p->monoid->length, a = vector_length(k, s, args[0]);
    Judgement j = {NULL, expected};
    Code *x, *y;
    if (a > n)
        fault(k, args[0]->at, &type_mismatch);
    x = check(k, s, args[0], vector_type(k, at, a, p));
    y = check(k, s, args[1], vector_type(k, at, n - a, p));
    j.code = concat_code(k, x, y, a, n - a);
    return j;
}

Judgement concat_term(Kernel *k, Scope *s, Position at, Term **args, Value *expected)
{
    return expected == NULL ? infer_concat(k, s, at, args) : check_concat(k, s, at, args, expected);
}

/* The step is the numeral 1, or `minus 1`. */
static int is_up(Kernel *k, Scope *s, Term *t)
{
    Term *down = minus_numeral(k, s, t);
    Term *step = down == NULL ? numeral_term(k, s, t) : down;
    if (step == NULL || bounded(k, step->as.atom.text, 1) != 1)
        fault(k, t->at, &pick_step);
    return down == NULL;
}

/* room is the number of items from the start to the end of the vector in the
   direction of the step. A pick of no items can start at the length. */
Judgement pick_term(Kernel *k, Scope *s, Position at, Term **args)
{
    Judgement j = infer(k, s, args[0]);
    Schema *p = row_schema(k, args[0]->at, j.type);
    int up = is_up(k, s, args[2]);
    uint64_t start = size_term(k, s, args[1]), n = size_term(k, s, args[3]);
    uint64_t length = p->monoid->length, room = 0;
    Code *steps;
    if (start < length)
        room = up ? length - start : start + 1;
    if (start > length || n > room)
        fault(k, at, &pick_range);
    steps = operation(k, F_ITEM, length_code(k, start), length_code(k, (uint64_t)up), length_code(k, n));
    j.code = operation(k, F_PICK, j.code, steps, NULL);
    j.type = vector_type(k, at, n, p);
    return j;
}
