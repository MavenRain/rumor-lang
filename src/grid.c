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

Judgement box_type(Kernel *k, Scope *s, Term **args)
{
    Monoid *m = rule_monoid(k, s, args[0]);
    uint64_t most = size_term(k, args[1]);
    Schema *p = make_schema(k, BOX, NULL, NULL, 0);
    p->monoid = m;
    p->as.most = most;
    return known(k, quotient(k, p), universe_value(k, 0));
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
