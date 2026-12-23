/* Finite sets: the free join semilattice on the elements of a finite type,
   in which all sets above the capacity are one element. */
#include "finite.h"

/* A set that is not F_VOID and not F_OVER is a list of parts. An open set is
   one part, so the laws of a union hold also for variables. */
static Value *part(Value *set)
{
    return is_operation(set, F_UNION) ? set->a : set;
}

static Value *others(Value *set)
{
    return is_operation(set, F_UNION) ? set->b : NULL;
}

static int has_part(Kernel *k, Value *set, Value *x)
{
    int found = 0;
    for (; set != NULL && !found; set = others(set)) {
        spend(k);
        found = part(set) == x || equal(k, part(set), x);
    }
    return found;
}

static int included(Kernel *k, Value *x, Value *y)
{
    int ok = 1;
    for (; x != NULL && ok; x = others(x))
        ok = has_part(k, y, part(x));
    return ok;
}

/* a and b are F_UNION. Two open unions with the same parts and different
   capacities become different when a value replaces a variable, so they are
   not equal. All nodes of one set have the capacity of its type, thus one
   comparison is sufficient. */
int same_set(Kernel *k, Value *a, Value *b)
{
    return equal(k, a->c, b->c) && included(k, a, b) && included(k, b, a);
}

static unsigned part_count(Kernel *k, Value *set)
{
    unsigned n = 0;
    for (; set != NULL; set = others(set)) {
        spend(k);
        n++;
    }
    return n;
}

/* No two parts are equal, so the known elements are all different. */
static unsigned known_count(Kernel *k, Value *set)
{
    unsigned n = 0;
    for (; set != NULL; set = others(set)) {
        spend(k);
        n += is_operation(part(set), F_ONLY) && is_closed(k, part(set)->a);
    }
    return n;
}

/* x has no equal parts, so each part of it is compared only with y. */
static Value *add_parts(Kernel *k, Value *x, Value *y, Value *capacity)
{
    Value *v = y;
    for (; x != NULL; x = others(x)) {
        if (!has_part(k, y, part(x)))
            v = finite_node(k, F_UNION, part(x), v, capacity);
    }
    return v;
}

static unsigned room(Kernel *k, Value *capacity)
{
    return bounded(k, capacity->literal.number->digits, CAPACITY_BOUND);
}

/* The parts of the result do not depend on the order in the source. A union
   that stays has two parts or more, thus it is never equal to a set of
   another form. */
Value *join_sets(Kernel *k, Value *a, Value *b, Value *capacity)
{
    Value *v;
    if (is_operation(a, F_OVER) || is_operation(b, F_VOID))
        return a;
    if (is_operation(b, F_OVER) || is_operation(a, F_VOID))
        return b;
    v = part_count(k, a) < part_count(k, b) ? add_parts(k, a, b, capacity) : add_parts(k, b, a, capacity);
    return known_count(k, v) > room(k, capacity) ? finite_node(k, F_OVER, NULL, NULL, NULL) : v;
}

static Value *truth(Kernel *k, unsigned n)
{
    return finite_node(k, F_SOME, number_value(k, natural(k, n)), NULL, NULL);
}

/* Each part is an element, and there is room for all of them. */
static int is_small(Kernel *k, Value *set, Value *capacity)
{
    int ok = 1;
    Value *x;
    for (x = set; x != NULL && ok; x = others(x)) {
        spend(k);
        ok = is_operation(part(x), F_ONLY);
    }
    return ok && part_count(k, set) <= room(k, capacity);
}

/* The result is F_NONE, F_SOME of a truth value, or a neutral F_MEMBER. The
   whole set stays while it can be F_OVER. After that, a part that does not
   have the key goes away. */
Value *set_member(Kernel *k, Value *key, Value *set, Value *capacity)
{
    Value *x, *rest = NULL;
    int found = 0, closed = is_closed(k, key);
    if (is_operation(set, F_OVER))
        return finite_node(k, F_NONE, NULL, NULL, NULL);
    if (is_operation(set, F_VOID))
        return truth(k, 0);
    if (!is_small(k, set, capacity))
        return finite_node(k, F_MEMBER, key, set, capacity);
    for (x = set; x != NULL && !found; x = others(x)) {
        spend(k);
        found = equal(k, key, part(x)->a);
        if (!closed || !is_closed(k, part(x)->a))
            rest = rest == NULL ? part(x) : finite_node(k, F_UNION, part(x), rest, capacity);
    }
    if (found)
        return truth(k, 1);
    return rest == NULL ? truth(k, 0) : finite_node(k, F_MEMBER, key, rest, capacity);
}

static Schema *need_set(Kernel *k, Position at, Value *type)
{
    Schema *p = type != NULL ? schema_of(type) : NULL;
    if (p == NULL || p->shape != SUBSET)
        fault(k, at, &type_mismatch);
    return p;
}

/* In a set with room for no element, F_ONLY is F_OVER. */
Judgement set_term(Kernel *k, Scope *s, Position at, Operation op, Term **args, Value *expected)
{
    Judgement j;
    Schema *p;
    Code *x = NULL, *y = NULL, *capacity = NULL;
    if (op == F_MEMBER) {
        j = infer(k, s, args[1]);
        p = need_set(k, args[1]->at, j.type);
        x = check(k, s, args[0], quotient(k, p->a));
        j.code = operation(k, F_MEMBER, x, j.code, constant(k, capacity_value(k, p)));
        j.type = quotient(k, make_schema(k, OPTIONAL, make_schema(k, LOGICAL, NULL, NULL, 0), NULL, 0));
        return j;
    }
    if (expected == NULL && op == F_UNION) {
        j = infer(k, s, args[0]);
        p = need_set(k, args[0]->at, j.type);
        x = j.code;
        y = check(k, s, args[1], j.type);
    } else {
        p = need_set(k, at, expected);
        j.type = expected;
        if (op == F_ONLY)
            x = check(k, s, args[0], quotient(k, p->a));
        if (op == F_UNION) {
            x = check(k, s, args[0], expected);
            y = check(k, s, args[1], expected);
        }
    }
    if (op == F_ONLY && p->bound == 0) {
        op = F_OVER;
        x = NULL;
    }
    if (op == F_UNION)
        capacity = constant(k, capacity_value(k, p));
    j.code = operation(k, op, x, y, capacity);
    return j;
}
