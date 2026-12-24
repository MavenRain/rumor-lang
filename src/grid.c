/* The monoids by rule. grid e has the numbers n / 2^e, and power n M has the
   vectors with n elements of M. A type box M m has the numbers with abs(n)
   at most m, or the vectors of such numbers. */
#include "finite.h"

static const Fault size_limit = {"SIZE_LIMIT", "this size is above 2^62 - 1", "use smaller sizes"};
static const Fault size_expect = {"SIZE_EXPECT", "expected a size", "use a decimal numeral"};
static const Fault grid_limit = {"GRID_LIMIT", "the exponent of a grid is above 61", "use a smaller exponent"};
static const Fault grid_expect = {"GRID_EXPECT", "expected a grid or a power of a grid", "use grid e or power n M"};
static const Fault box_bound = {"BOX_BOUND", "this number is above the bound of its type", "use a larger bound"};
static const Fault length_limit = {"VECTOR_LIMIT", "the length of a power is above 4096", "use a shorter row"};
static const Fault leaf_limit = {"VECTOR_LIMIT", "a vector has more than 16384 positions", "reduce the product of the lengths, counting 0 as 1"};
static const Fault nest_limit = {"VECTOR_LIMIT", "too many nested powers", "nest at most 4 powers"};
static const Fault poly_limit = {"POLY_LIMIT", "this number is too large to compare", "use fewer open terms or smaller numbers"};
static const Fault widen_small = {"WIDEN_SMALL", "the new type does not hold all these numbers", "use a grid at least as fine and a bound that fits the rescaled numbers"};
static const Fault later_power = {"NOT_YET", "the checker does not yet support minus or widen on powers", "see docs/PLAN.md for S5 arithmetic"};

/* Each digit is compared with the bound before the conversion, so no step
   is above the bound. The result is 0 for a number above it. */
static int read_size(Kernel *k, Text digits, uint64_t bound, uint64_t *size)
{
    size_t i;
    uint64_t n = 0;
    for (i = 0; i < digits.len; i++) {
        uint64_t d = (uint64_t)(digits.data[i] - '0');
        spend(k);
        if (n > bound / 10 || (n == bound / 10 && d > bound % 10))
            return 0;
        n = n * 10 + d;
    }
    *size = n;
    return 1;
}

uint64_t size_term(Kernel *k, Term *t)
{
    uint64_t size = 0;
    if (t->form != ATOM || t->as.atom.kind != NUMBER)
        fault(k, t->at, &size_expect);
    if (!read_size(k, t->as.atom.text, SIZE_BOUND, &size))
        fault(k, t->at, &size_limit);
    return size;
}

static Monoid *rule(Kernel *k, MonoidForm form)
{
    Monoid *m = finite_space(k, sizeof *m);
    m->form = form;
    return m;
}

/* An open monoid and the monoid of a table are refused here. */
static Monoid *rule_monoid(Kernel *k, Scope *s, Term *t)
{
    Value *v = eval(k, check(k, s, t, monoid_type(k)), environment(s));
    if (!is_literal(v, L_MONOID) || !by_rule(v->literal.monoid))
        fault(k, t->at, &grid_expect);
    return v->literal.monoid;
}

Judgement grid_term(Kernel *k, Term *t)
{
    uint64_t exponent = size_term(k, t);
    Monoid *m;
    if (exponent > SCALE_BOUND)
        fault(k, t->at, &grid_limit);
    m = rule(k, M_GRID);
    m->exponent = (unsigned)exponent;
    return known(k, monoid_value(k, m), monoid_type(k));
}

/* A length of 0 counts as 1. Else a power of a vector with no elements has no
   limit on the other lengths. */
static unsigned leaves(Monoid *m)
{
    unsigned n = 1;
    for (; m->form == M_POWER; m = m->base)
        n *= m->length == 0 ? 1 : m->length;
    return n;
}

static unsigned nesting(Monoid *m)
{
    unsigned n = 0;
    for (; m->form == M_POWER; m = m->base)
        n++;
    return n;
}

/* The base is in the limits, so the product of its leaves and a length up to
   LENGTH_BOUND is at most 2^26. */
Judgement power_term(Kernel *k, Scope *s, Term **args)
{
    uint64_t length = size_term(k, args[0]);
    Monoid *m;
    if (length > LENGTH_BOUND)
        fault(k, args[0]->at, &length_limit);
    m = rule(k, M_POWER);
    m->length = (unsigned)length;
    m->base = rule_monoid(k, s, args[1]);
    if (leaves(m) > LEAF_BOUND)
        fault(k, args[0]->at, &leaf_limit);
    if (nesting(m) > NEST_BOUND)
        fault(k, args[1]->at, &nest_limit);
    return known(k, monoid_value(k, m), monoid_type(k));
}

static Value *box_of(Kernel *k, Monoid *m, uint64_t most)
{
    Schema *p = make_schema(k, BOX, NULL, NULL, 0);
    p->monoid = m;
    p->as.most = most;
    return quotient(k, p);
}

Judgement box_type(Kernel *k, Scope *s, Term **args)
{
    Monoid *m = rule_monoid(k, s, args[0]);
    return known(k, box_of(k, m, size_term(k, args[1])), universe_value(k, 0));
}

Value *dyadic_value(Kernel *k, int64_t n, unsigned scale)
{
    Value *v = literal(k, L_GRID);
    if (n == 0)
        scale = 0;
    for (; scale > 0 && n % 2 == 0; scale--) {
        spend(k);
        n /= 2;
    }
    v->literal.dyadic = finite_space(k, sizeof *v->literal.dyadic);
    v->literal.dyadic->n = n;
    v->literal.dyadic->scale = scale;
    return v;
}

/* The expected type is a BOX, and its bound is at most SIZE_BOUND. The numeral
   n is the number n / 2^e, and the bound is on n. */
Judgement box_number(Kernel *k, Token token, Value *expected)
{
    Schema *p = schema_of(expected);
    uint64_t n = 0;
    if (p->monoid->form != M_GRID)
        fault(k, token.at, &type_mismatch);
    if (!read_size(k, token.text, p->as.most, &n))
        fault(k, token.at, &box_bound);
    return known(k, dyadic_value(k, (int64_t)n, p->monoid->exponent), expected);
}

/* A term of a sum on the grid m, and the bound of its type. */
typedef struct {
    Code *code;
    uint64_t most;
} Summand;

static int is_numeral(Term *t)
{
    return t->form == ATOM && t->as.atom.kind == NUMBER;
}

/* The numeral c of the term `minus c`, or NULL for another term. A program can
   declare its own minus, and that name comes first. */
static Term *minus_numeral(Kernel *k, Scope *s, Term *t)
{
    Text minus = {"minus", 5};
    Term *head;
    Arg *arg;
    if (t->form != APPLY)
        return NULL;
    head = t->as.app.head;
    arg = t->as.app.first;
    if (arg == NULL || arg->next != NULL || !is_numeral(arg->term))
        return NULL;
    if (head->form != ATOM || head->as.atom.kind != NAME || !same_text(head->as.atom.text, minus))
        return NULL;
    return is_declared(k, s, minus) ? NULL : arg->term;
}

/* A numeral c has no type of its own. Here it is c / 2^e, and c is its bound.
   The term `minus c` is -c / 2^e with the same bound. */
static Summand summand(Kernel *k, Scope *s, Monoid *m, Term *t)
{
    Summand x;
    Term *negative = minus_numeral(k, s, t);
    if (negative != NULL) {
        x.most = size_term(k, negative);
        x.code = constant(k, dyadic_value(k, -(int64_t)x.most, m->exponent));
    } else if (is_numeral(t)) {
        x.most = size_term(k, t);
        x.code = constant(k, dyadic_value(k, (int64_t)x.most, m->exponent));
    } else {
        Judgement j = infer(k, s, t);
        Schema *p = schema_of(j.type);
        if (p == NULL || p->shape != BOX || !same_monoid(k, p->monoid, m))
            fault(k, t->at, &type_mismatch);
        x.most = p->as.most;
        x.code = j.code;
    }
    return x;
}

/* Each bound is at most SIZE_BOUND, so the subtraction does not wrap. */
Judgement sum_term(Kernel *k, Scope *s, Position at, Monoid *m, Term **args)
{
    Summand x = summand(k, s, m, args[0]);
    Summand y = summand(k, s, m, args[1]);
    Judgement j;
    if (x.most > SIZE_BOUND - y.most)
        fault(k, at, &size_limit);
    j.code = operation(k, F_PLUS, x.code, y.code, NULL);
    j.type = box_of(k, m, x.most + y.most);
    return j;
}

/* The type must be a box on a grid. The fault for another type is at `part`,
   and the fault for a box on a power is at the built-in name. */
static Schema *grid_box(Kernel *k, Position at, Position part, Value *type)
{
    Schema *p = schema_of(type);
    if (p == NULL || p->shape != BOX)
        fault(k, part, &type_mismatch);
    if (p->monoid->form != M_GRID)
        fault(k, at, &later_power);
    return p;
}

/* abs(-n) is abs(n), so the type of the argument is also the type of the result. */
Judgement minus_term(Kernel *k, Scope *s, Position at, Term *t, Value *expected)
{
    Judgement j = {NULL, expected};
    if (expected != NULL) {
        grid_box(k, at, at, expected);
        j.code = check(k, s, t, expected);
    } else {
        j = infer(k, s, t);
        grid_box(k, at, t->at, j.type);
    }
    j.code = operation(k, F_SCALE, constant(k, dyadic_value(k, -1, 0)), j.code, NULL);
    return j;
}

/* On a grid with d more bits, n is n * 2^d, and the number n / 2^e does not
   change. The new bound is divided by 2^d, because the product with the old
   bound can wrap. d is at most SCALE_BOUND. */
Judgement widen_term(Kernel *k, Scope *s, Position at, Term *t, Value *expected)
{
    Judgement j;
    Schema *from, *to;
    if (expected == NULL)
        fault(k, at, &type_mismatch);
    to = grid_box(k, at, at, expected);
    j = infer(k, s, t);
    from = grid_box(k, at, t->at, j.type);
    if (to->monoid->exponent < from->monoid->exponent
        || from->as.most > to->as.most >> (to->monoid->exponent - from->monoid->exponent))
        fault(k, at, &widen_small);
    j.type = expected;
    return j;
}

/* The parts of a number: atoms, atoms with a factor, and the constant. The
   number 0 has no part. */
typedef struct {
    unsigned length;
    Value *part[PART_BOUND];
} Parts;

/* The neutral values that can have a BOX type. */
static int is_atom(Value *v)
{
    return v->op == K_VAR || v->op == K_APP || v->op == K_AT
        || is_operation(v, F_FIRST) || is_operation(v, F_SECOND) || is_operation(v, F_CHOICE);
}

int is_number(Value *v)
{
    return is_literal(v, L_GRID) || is_operation(v, F_PLUS) || is_operation(v, F_SCALE);
}

/* The atom of a part. The constant has none. */
static Value *atom_of(Value *part)
{
    if (is_literal(part, L_GRID))
        return NULL;
    return is_operation(part, F_SCALE) ? part->b : part;
}

static Dyadic factor_of(Value *part)
{
    Dyadic unit = {1, 0};
    if (is_literal(part, L_GRID))
        return *part->literal.dyadic;
    return is_operation(part, F_SCALE) ? *part->a->literal.dyadic : unit;
}

/* A value that is not in normal form is an internal error, because the
   comparison depends on that form. */
static void read_parts(Kernel *k, Value *v, Parts *p)
{
    p->length = 0;
    while (v != NULL) {
        Value *part = is_operation(v, F_PLUS) ? v->a : v;
        Value *atom = atom_of(part);
        spend(k);
        if (p->length == PART_BOUND || (atom != NULL && !is_atom(atom)))
            exhausted(k);
        if (factor_of(part).n != 0) {
            p->part[p->length] = part;
            p->length++;
        }
        v = is_operation(v, F_PLUS) ? v->b : NULL;
    }
}

static void add_part(Kernel *k, Parts *p, Value *part)
{
    if (p->length == PART_BOUND)
        fault(k, k->start, &poly_limit);
    p->part[p->length] = part;
    p->length++;
}

/* The first part of p that is not used and has this atom, or the length of p.
   NULL is the atom of the constant, and it is equal only to NULL. */
static unsigned find_part(Kernel *k, Parts *p, uint64_t used, Value *atom)
{
    unsigned i;
    for (i = 0; i < p->length; i++) {
        Value *other = atom_of(p->part[i]);
        spend(k);
        if ((used >> i & 1) == 0 && (atom == other || (atom != NULL && other != NULL && equal(k, atom, other))))
            break;
    }
    return i;
}

/* The constant is the last part. Without a part, the number is 0. */
static Value *join_parts(Kernel *k, Parts *p)
{
    Value *v = NULL;
    unsigned i = find_part(k, p, 0, NULL);
    if (i < p->length)
        v = p->part[i];
    for (i = p->length; i > 0; i--) {
        Value *part = p->part[i - 1];
        spend(k);
        if (atom_of(part) != NULL)
            v = v == NULL ? part : finite_node(k, F_PLUS, part, v, NULL);
    }
    return v == NULL ? dyadic_value(k, 0, 0) : v;
}

static uint64_t magnitude(int64_t n)
{
    return n < 0 ? (uint64_t)-n : (uint64_t)n;
}

/* Each number that is kept has a magnitude up to SIZE_BOUND and a scale up to
   SCALE_BOUND. */
static Value *bounded_factor(Kernel *k, int64_t n, unsigned scale)
{
    Value *v = dyadic_value(k, n, scale);
    if (magnitude(v->literal.dyadic->n) > SIZE_BOUND || v->literal.dyadic->scale > SCALE_BOUND)
        fault(k, k->start, &poly_limit);
    return v;
}

/* The numerator of d at a larger scale. The test comes before the product, so
   the magnitude of the result is at most SIZE_BOUND. */
static int64_t numerator(Kernel *k, Dyadic d, unsigned scale)
{
    unsigned shift = scale - d.scale;
    if (magnitude(d.n) > SIZE_BOUND >> shift)
        fault(k, k->start, &poly_limit);
    return d.n * ((int64_t)1 << shift);
}

/* The magnitude of the sum is at most 2^63 - 2, which is in int64_t. */
static Value *add_factors(Kernel *k, Dyadic a, Dyadic b)
{
    unsigned scale = a.scale > b.scale ? a.scale : b.scale;
    return bounded_factor(k, numerator(k, a, scale) + numerator(k, b, scale), scale);
}

static Value *multiply_factors(Kernel *k, Dyadic a, Dyadic b)
{
    if (a.n != 0 && magnitude(b.n) > SIZE_BOUND / magnitude(a.n))
        fault(k, k->start, &poly_limit);
    return bounded_factor(k, a.n * b.n, a.scale + b.scale);
}

/* A part with the factor 1 is its atom. A factor of 0 gives NULL, because then
   there is no part. */
static Value *make_part(Kernel *k, Value *factor, Value *atom)
{
    Dyadic *d = factor->literal.dyadic;
    if (d->n == 0)
        return NULL;
    if (atom == NULL)
        return factor;
    return d->n == 1 && d->scale == 0 ? atom : finite_node(k, F_SCALE, factor, atom, NULL);
}

/* Add the factors of equal atoms, and keep each other part. */
Value *add_numbers(Kernel *k, Value *x, Value *y)
{
    Parts a, b, sum;
    uint64_t used = 0;
    unsigned i, j;
    read_parts(k, x, &a);
    read_parts(k, y, &b);
    sum.length = 0;
    for (i = 0; i < a.length; i++) {
        Value *part = a.part[i], *atom = atom_of(part);
        spend(k);
        j = find_part(k, &b, used, atom);
        if (j < b.length) {
            used |= (uint64_t)1 << j;
            part = make_part(k, add_factors(k, factor_of(part), factor_of(b.part[j])), atom);
        }
        if (part != NULL)
            add_part(k, &sum, part);
    }
    for (j = 0; j < b.length; j++) {
        spend(k);
        if ((used >> j & 1) == 0)
            add_part(k, &sum, b.part[j]);
    }
    return join_parts(k, &sum);
}

/* The factor is an L_GRID. */
Value *scale_number(Kernel *k, Value *factor, Value *x)
{
    Parts a, product;
    unsigned i;
    if (!is_literal(factor, L_GRID))
        exhausted(k);
    read_parts(k, x, &a);
    product.length = 0;
    for (i = 0; i < a.length; i++) {
        Value *part = make_part(k, multiply_factors(k, *factor->literal.dyadic, factor_of(a.part[i])), atom_of(a.part[i]));
        spend(k);
        if (part != NULL)
            add_part(k, &product, part);
    }
    return join_parts(k, &product);
}

/* One side is a number form. Two numbers are equal if each part of one has a
   different part of the other with an equal atom and an equal factor, and no
   part is left. The constant is one of the parts. */
int same_number(Kernel *k, Value *a, Value *b)
{
    Parts p, q;
    uint64_t used = 0;
    unsigned i;
    if ((!is_number(a) && !is_atom(a)) || (!is_number(b) && !is_atom(b)))
        return 0;
    read_parts(k, a, &p);
    read_parts(k, b, &q);
    if (p.length != q.length)
        return 0;
    for (i = 0; i < p.length; i++) {
        unsigned j = find_part(k, &q, used, atom_of(p.part[i]));
        Dyadic x = factor_of(p.part[i]), y;
        spend(k);
        if (j == q.length)
            return 0;
        y = factor_of(q.part[j]);
        if (x.n != y.n || x.scale != y.scale)
            return 0;
        used |= (uint64_t)1 << j;
    }
    return 1;
}
