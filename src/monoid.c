/* The monoids of tables. A checked table has a unit on both sides and an
   associative product, so an open product is a word. The twist of M has
   the pairs (l, r) of M, and (l, r) acts on x as l x r. */
#include "finite.h"
#include <string.h>

static const Fault bad_size = {"MONOID_SIZE", "monoid size is outside 1 to 16", "use a table with 1 to 16 elements"};
static const Fault bad_unit = {"MONOID_UNIT", "invalid two-sided identity", "check both the row and the column of the unit"};
static const Fault bad_depth = {"OBS_DEPTH", "depth is outside 1 to 16", "give a finite positive depth up to 16"};
static const Fault bad_entry = {"MONOID_CLOSED", "product outside the carrier", "use an element of this monoid"};
static const Fault bad_total = {"MONOID_TOTAL", "incomplete or excess product table", "give exactly one entry per ordered pair"};
static const Fault bad_order = {"MONOID_ASSOC", "product is not associative", "check both products of each triple"};
static const Fault monoid_expect = {"MONOID_EXPECT", "expected a concrete monoid", "use a checked table or twist"};
static const Fault twist_limit = {"TW_LIMIT", "twist exceeds the carrier limit", "use a base of at most 16 elements"};
static const Fault grid_carrier = {"GRID_CARRIER", "a grid has no finite carrier", "use box M m"};
static const Fault mod_table = {"GRID_CARRIER", "mod p has no product table", "use a checked table or twist"};

/* Tables with different depths are different: a query can tell more
   states apart when the depth is larger. Count each descent through a
   twist. Twisting a singleton never increases its size, so the size
   limit alone cannot bound the recursion. */
int same_monoid(Kernel *k, Monoid *m, Monoid *n)
{
    int same = 0;
    if (m == n)
        return 1;
    if (m->form != n->form)
        return 0;
    enter(k);
    switch (m->form) {
    case M_TABLE:
        same = m->size == n->size && m->unit == n->unit && m->depth == n->depth
            && memcmp(m->table, n->table, m->size * m->size) == 0;
        break;
    case M_TWIST:
        same = m->size == n->size && m->unit == n->unit && m->depth == n->depth
            && same_monoid(k, m->base, n->base);
        break;
    case M_GRID:
        same = m->exponent == n->exponent;
        break;
    case M_POWER:
        same = m->length == n->length && same_monoid(k, m->base, n->base);
        break;
    case M_MOD:
        same = m->size == n->size;
        break;
    }
    leave(k);
    return same;
}

/* A monoid by rule has no ranks, so it must never come to a function that
   reads a table or a twist. */
static int twisted(Kernel *k, Monoid *m)
{
    if (by_rule(m))
        exhausted(k);
    return m->form == M_TWIST;
}

static unsigned product(Monoid *m, unsigned x, unsigned y)
{
    return m->table[x * m->size + y];
}

static void read_rows(Kernel *k, Term *t, Monoid *m)
{
    TableEntry *e = t->as.table.rows;
    unsigned i, count = m->size * m->size;
    for (i = 0; i < count && e != NULL; i++) {
        unsigned result = bounded(k, e->first.text, m->size - 1);
        spend(k);
        if (result >= m->size)
            fault(k, e->first.at, &bad_entry);
        m->table[i] = (unsigned char)result;
        e = e->next;
    }
    if (e != NULL || i != count)
        fault(k, t->at, &bad_total);
}

static void check_unit(Kernel *k, Position at, Monoid *m)
{
    unsigned x;
    for (x = 0; x < m->size; x++) {
        spend(k);
        if (product(m, m->unit, x) != x || product(m, x, m->unit) != x)
            fault(k, at, &bad_unit);
    }
}

static void check_order(Kernel *k, Position at, Monoid *m)
{
    unsigned x, y, z;
    for (x = 0; x < m->size; x++) {
        for (y = 0; y < m->size; y++) {
            for (z = 0; z < m->size; z++) {
                spend(k);
                if (product(m, product(m, x, y), z) != product(m, x, product(m, y, z)))
                    fault(k, at, &bad_order);
            }
        }
    }
}

/* Without a depth, the depth is the limit. That is enough to tell apart
   the states of each table that has at most TABLE_BOUND elements. */
Judgement read_monoid(Kernel *k, Term *t)
{
    Token size = t->as.table.size, unit = t->as.table.unit, depth = t->as.table.depth;
    Monoid *m = finite_space(k, sizeof *m);
    Value *v = literal(k, L_MONOID);
    m->size = bounded(k, size.text, TABLE_BOUND);
    if (m->size == 0 || m->size > TABLE_BOUND)
        fault(k, size.at, &bad_size);
    m->unit = bounded(k, unit.text, m->size - 1);
    if (m->unit >= m->size)
        fault(k, unit.at, &bad_unit);
    m->depth = depth.kind == BAD ? QUERY_BOUND : bounded(k, depth.text, QUERY_BOUND);
    if (m->depth == 0 || m->depth > QUERY_BOUND)
        fault(k, depth.at, &bad_depth);
    m->table = finite_space(k, m->size * m->size);
    read_rows(k, t, m);
    check_unit(k, unit.at, m);
    check_order(k, t->at, m);
    v->literal.monoid = m;
    return known(k, v, monoid_type(k));
}

int by_rule(Monoid *m)
{
    return m->form == M_GRID || m->form == M_POWER || m->form == M_MOD;
}

/* An open monoid is refused here. A monoid by rule is not. */
static Monoid *evaluated_monoid(Kernel *k, Scope *s, Term *t)
{
    Value *v = eval(k, check(k, s, t, monoid_type(k)), environment(s));
    if (!is_literal(v, L_MONOID))
        fault(k, t->at, &monoid_expect);
    return v->literal.monoid;
}

static Monoid *need_table(Kernel *k, Position at, Monoid *m)
{
    if (by_rule(m))
        fault(k, at, on_modulus(m) ? &mod_table : &grid_carrier);
    return m;
}

/* A carrier and its operations need the table. */
Monoid *concrete_monoid(Kernel *k, Scope *s, Term *t)
{
    return need_table(k, t->at, evaluated_monoid(k, s, t));
}

/* The rank of an open element is the size. */
static unsigned rank_of(Kernel *k, Monoid *m, Value *v)
{
    return is_literal(v, L_NUMBER) ? bounded(k, v->literal.number->digits, m->size - 1) : m->size;
}

/* The rank of the pair (l, r) is l * n + r, with n the size of the base. */
unsigned multiply_rank(Kernel *k, Monoid *m, unsigned x, unsigned y)
{
    unsigned rank;
    enter(k);
    if (!twisted(k, m)) {
        rank = product(m, x, y);
    } else {
        unsigned n = m->base->size;
        unsigned l = multiply_rank(k, m->base, x / n, y / n);
        unsigned r = multiply_rank(k, m->base, y % n, x % n);
        rank = l * n + r;
    }
    leave(k);
    return rank;
}

unsigned element_rank(Kernel *k, Monoid *m, Value *v)
{
    unsigned n, l, r;
    if (!twisted(k, m))
        return rank_of(k, m, v);
    if (!is_operation(v, F_PAIR))
        return m->size;
    n = m->base->size;
    enter(k);
    l = element_rank(k, m->base, v->a);
    r = element_rank(k, m->base, v->b);
    leave(k);
    return l < n && r < n ? l * n + r : m->size;
}

Value *monoid_element(Kernel *k, Monoid *m, unsigned rank)
{
    unsigned n;
    Value *l, *r;
    if (!twisted(k, m))
        return number_value(k, natural(k, rank));
    n = m->base->size;
    enter(k);
    l = monoid_element(k, m->base, rank / n);
    r = monoid_element(k, m->base, rank % n);
    leave(k);
    return reduce_finite(k, F_PAIR, l, r, NULL);
}

Value *monoid_unit(Kernel *k, Monoid *m)
{
    return monoid_element(k, m, m->unit);
}

Value *monoid_value(Kernel *k, Monoid *m)
{
    Value *v = literal(k, L_MONOID);
    v->literal.monoid = m;
    return v;
}

/* x comes after y. The left parts keep that order. The right parts
   change it, because the action of y is nearer to the element. */
static Value *multiply_pairs(Kernel *k, Monoid *base, Value *x, Value *y)
{
    Value *m = monoid_value(k, base);
    Value *left = reduce_finite(k, F_TIMES, m, reduce_finite(k, F_FIRST, x, NULL, NULL),
                                reduce_finite(k, F_FIRST, y, NULL, NULL));
    Value *right = reduce_finite(k, F_TIMES, m, reduce_finite(k, F_SECOND, y, NULL, NULL),
                                 reduce_finite(k, F_SECOND, x, NULL, NULL));
    return reduce_finite(k, F_PAIR, left, right, NULL);
}

/* The normal form of a product is a word that nests to the right, has no
   unit and has no two adjacent known elements. NULL is a neutral product. */
Value *multiply(Kernel *k, Value *monoid, Value *x, Value *y)
{
    Monoid *m = monoid->literal.monoid;
    unsigned l, r;
    if (twisted(k, m))
        return multiply_pairs(k, m->base, x, y);
    l = rank_of(k, m, x);
    r = rank_of(k, m, y);
    if (l == m->unit)
        return y;
    if (r == m->unit)
        return x;
    if (l < m->size && r < m->size)
        return number_value(k, natural(k, multiply_rank(k, m, l, r)));
    if (is_operation(x, F_TIMES))
        return reduce_finite(k, F_TIMES, monoid, x->b, reduce_finite(k, F_TIMES, monoid, x->c, y));
    if (l < m->size && is_operation(y, F_TIMES) && is_literal(y->b, L_NUMBER))
        return reduce_finite(k, F_TIMES, monoid, reduce_finite(k, F_TIMES, monoid, x, y->b), y->c);
    return NULL;
}

/* TABLE_BOUND limits the base, so at most three twists are nested on a
   table with more than one element. */
static Monoid *twist(Kernel *k, Position at, Monoid *m)
{
    Monoid *tw;
    if (m->size > TABLE_BOUND)
        fault(k, at, &twist_limit);
    tw = finite_space(k, sizeof *tw);
    tw->form = M_TWIST;
    tw->base = m;
    tw->size = m->size * m->size;
    tw->unit = m->unit * m->size + m->unit;
    tw->depth = m->depth;
    return tw;
}

static Schema *carrier_schema(Kernel *k, Monoid *m)
{
    Schema *p;
    enter(k);
    if (twisted(k, m)) {
        Schema *a = carrier_schema(k, m->base);
        p = make_schema(k, PRODUCT, a, a, 0);
    } else {
        p = make_schema(k, CARRIER, NULL, NULL, m->size);
        p->monoid = m;
    }
    leave(k);
    return p;
}

Value *carrier(Kernel *k, Monoid *m)
{
    return quotient(k, carrier_schema(k, m));
}

Code *product_code(Kernel *k, Monoid *m, Code *x, Code *y)
{
    return operation(k, F_TIMES, constant(k, monoid_value(k, m)), x, y);
}

/* The product of a monoid by rule is a sum. */
static Judgement times_call(Kernel *k, Scope *s, Position at, Term **args)
{
    Monoid *m = evaluated_monoid(k, s, args[0]);
    Judgement j = {NULL, NULL};
    Code *x, *y;
    if (by_rule(m))
        return sum_term(k, s, at, on_modulus(m) ? m : need_grid(k, args[0]->at, m), args + 1);
    j.type = carrier(k, m);
    x = check(k, s, args[1], j.type);
    y = check(k, s, args[2], j.type);
    j.code = product_code(k, m, x, y);
    return j;
}

/* act M c x is (first c) x (second c). */
static Judgement act_call(Kernel *k, Scope *s, Term **args)
{
    Monoid *m = concrete_monoid(k, s, args[0]);
    Schema *p = carrier_schema(k, m);
    Judgement j = {NULL, NULL};
    Code *context, *x;
    j.type = quotient(k, p);
    context = check(k, s, args[1], quotient(k, make_schema(k, PRODUCT, p, p, 0)));
    x = check(k, s, args[2], j.type);
    x = product_code(k, m, operation(k, F_FIRST, context, NULL, NULL), x);
    j.code = product_code(k, m, x, operation(k, F_SECOND, context, NULL, NULL));
    return j;
}

Judgement monoid_call(Kernel *k, Scope *s, Position at, Builtin fn, Term **args, Value *expected)
{
    Judgement j = {NULL, NULL};
    Monoid *m;
    switch (fn) {
    case B_MONOID:
        j = known(k, monoid_type(k), universe_value(k, 1));
        break;
    case B_CARRIER:
        m = evaluated_monoid(k, s, args[0]);
        j = known(k, on_modulus(m) ? modular_carrier(k, m) : carrier(k, need_table(k, args[0]->at, m)), universe_value(k, 0));
        break;
    case B_ONE:
        m = evaluated_monoid(k, s, args[0]);
        if (on_modulus(m)) {
            j = known(k, zero_value(k, m), modular_carrier(k, m));
            break;
        }
        if (by_rule(m)) {
            m = need_grid(k, args[0]->at, m);
            j = known(k, zero_value(k, m), box_of(k, m, 0));
            break;
        }
        j = known(k, monoid_unit(k, m), carrier(k, m));
        break;
    case B_TIMES:
        j = times_call(k, s, at, args);
        break;
    case B_MINUS:
        j = minus_term(k, s, at, args[0], expected);
        break;
    case B_WIDEN:
        j = widen_term(k, s, at, args[0], expected);
        break;
    case B_REPEAT:
        j = repeat_term(k, s, at, args);
        break;
    case B_TABLE:
        j = table_term(k, s, at, args[0], expected);
        break;
    case B_NTH:
        j = nth_term(k, s, at, args);
        break;
    case B_CONCAT:
        j = concat_term(k, s, at, args, expected);
        break;
    case B_PICK:
        j = pick_term(k, s, at, args);
        break;
    case B_TW:
        m = twist(k, at, concrete_monoid(k, s, args[0]));
        j = known(k, monoid_value(k, m), monoid_type(k));
        break;
    case B_ACT:
        j = act_call(k, s, args);
        break;
    case B_PAIR:
        j = pair_term(k, s, at, args, expected);
        break;
    case B_FIRST:
        j = coordinate_term(k, s, at, F_FIRST, args[0]);
        break;
    case B_SECOND:
        j = coordinate_term(k, s, at, F_SECOND, args[0]);
        break;
    case B_PRESENTATION:
        j = known(k, presentation_type(k), universe_value(k, 1));
        break;
    case B_EMPTY:
        j = empty_term(k, at, expected);
        break;
    case B_APPEND:
        j = append_term(k, s, at, args, expected);
        break;
    case B_FOLD:
        j = fold_term(k, s, at, args[0]);
        break;
    case B_UNFOLD:
        j = unfold_term(k, s, at, args);
        break;
    case B_UNIT_TYPE:
        j = data_type(k, s, SINGLE, args);
        break;
    case B_BOOL:
        j = data_type(k, s, LOGICAL, args);
        break;
    case B_OPTION:
        j = data_type(k, s, OPTIONAL, args);
        break;
    case B_SUM:
        j = data_type(k, s, TAGGED, args);
        break;
    case B_PRODUCT:
        j = data_type(k, s, PRODUCT, args);
        break;
    case B_SIGMA:
        j = sigma_type(k, s, args);
        break;
    case B_SQUASH:
        j = squash_term(k, s, at, args[0], expected);
        break;
    case B_CLASSES:
        j = classes_type(k, s, args[0]);
        break;
    case B_DIGITS:
        j = digits_type(k, s, at, args[0]);
        break;
    case B_GRID:
        j = grid_term(k, s, args[0]);
        break;
    case B_MOD:
        j = mod_term(k, s, args[0]);
        break;
    case B_RESIDUE:
        j = residue_term(k, s, args);
        break;
    case B_INDEX:
        j = index_term(k, s, args[0]);
        break;
    case B_POWER:
        j = power_term(k, s, args);
        break;
    case B_BOX:
        j = box_type(k, s, args);
        break;
    case B_CUT: /* builtin_call refuses it. */
        exhausted(k);
        j.code = NULL;
        j.type = NULL;
        break;
    case B_UNIT:
        j = known(k, number_value(k, natural(k, 0)), quotient(k, make_schema(k, SINGLE, NULL, NULL, 0)));
        break;
    case B_FALSE:
    case B_TRUE:
        j = known(k, number_value(k, natural(k, fn == B_TRUE)), quotient(k, make_schema(k, LOGICAL, NULL, NULL, 0)));
        break;
    case B_NONE:
        j = constructor_term(k, s, at, F_NONE, NULL, expected);
        break;
    case B_SOME:
        j = constructor_term(k, s, at, F_SOME, args[0], expected);
        break;
    case B_LEFT:
        j = constructor_term(k, s, at, F_LEFT, args[0], expected);
        break;
    case B_RIGHT:
        j = constructor_term(k, s, at, F_RIGHT, args[0], expected);
        break;
    case B_LIST:
    case B_BYTES:
        j = list_type(k, s, args[0], args[1]);
        break;
    case B_WORD:
        j = word_type(k);
        break;
    case B_NIL:
        j = list_term(k, s, at, F_NIL, args, expected);
        break;
    case B_CONS:
        j = list_term(k, s, at, F_CONS, args, expected);
        break;
    case B_MAP:
        j = store_type(k, s, MAPPING, args);
        break;
    case B_BLANK:
        j = map_term(k, s, at, F_BLANK, args, expected);
        break;
    case B_PUT:
        j = map_term(k, s, at, F_PUT, args, expected);
        break;
    case B_GET:
        j = map_term(k, s, at, F_GET, args, expected);
        break;
    case B_SET:
        j = store_type(k, s, SUBSET, args);
        break;
    case B_OVER:
        j = over_term(k, at, expected);
        break;
    case B_VOID:
        j = set_term(k, s, at, F_VOID, args, expected);
        break;
    case B_ONLY:
        j = set_term(k, s, at, F_ONLY, args, expected);
        break;
    case B_UNION:
        j = set_term(k, s, at, F_UNION, args, expected);
        break;
    case B_MEMBER:
        j = set_term(k, s, at, F_MEMBER, args, expected);
        break;
    }
    return j;
}
