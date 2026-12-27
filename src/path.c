/* Path types, lines, refl, at and transport. */
#include "finite.h"
#include "gossip.h"

static const Fault topology_split = {"TOPO_SPLIT", "the subscribers of the topic are not connected", "add an edge between the parts, or subscribe a peer that joins them"};
static const Fault topology_degree = {"TOPO_DEGREE", "a peer has more links than its cap", "remove an edge of this peer or raise its cap"};
static const Fault topology_link = {"TOPO_LINK", "the ends of an edge cannot use its link kind", "use a link kind that both places have"};
static const Fault frame_small = {"FRAME_SMALL", "a packet does not fit in the frame of an edge", "use fewer or shorter messages, or a larger frame cap"};

static const Fault path_family = {"PATH_FAMILY", "expected a family of types", "give a function from I to a universe"};
static const Fault wrong_left = {"PATH_BOUNDARY", "wrong path value at 0", "check the first endpoint"};
static const Fault wrong_right = {"PATH_BOUNDARY", "wrong path value at 1", "check the second endpoint"};
static const Fault path_expect = {"PATH_EXPECT", "expected a path", "use at with a Path or PathP value"};
static const Fault refl_path = {"REFL_EXPECT", "refl needs an expected path", "give a path type with a constant family"};
static const Fault refl_family = {"REFL_EXPECT", "refl needs a constant family", "give a line in the stated family"};
static const Fault transport_fill = {"TRANSPORT_FILL", "cannot fill this transport", "use equal indices or a supported family"};

/* Return the code of the family and the sort of each fibre. */
static Judgement family(Kernel *k, Scope *s, Term *t)
{
    Judgement f = infer(k, s, t);
    Value *range = NULL;
    if (f.type->op == K_PI && f.type->a->op == K_I)
        range = apply(k, f.type, fresh(k, &k->interval));
    if (range == NULL || range->op != K_TYPE)
        fault(k, t->at, &path_family);
    f.type = range;
    return f;
}

static Code *abstract_i(Kernel *k, Op op, unsigned key, Code *body)
{
    Code *interval = code(k, K_I, NULL, NULL);
    return binder_code(k, op, key, interval, body);
}

Judgement path_type(Kernel *k, Scope *s, Term *t)
{
    Judgement f;
    Value *fn, *type;
    Code *path;
    if (t->form == SIMPLE_PATH) {
        f = formation(k, s, t->as.path.family);
        f.code = abstract_i(k, K_FUN, ++k->fresh, f.code);
    } else {
        f = family(k, s, t->as.path.family);
    }
    fn = eval(k, f.code, environment(s));
    path = code(k, K_PATH, f.code, NULL);
    type = apply(k, fn, &k->zero);
    path->b = check(k, s, t->as.path.left, type);
    type = apply(k, fn, &k->one);
    path->c = check(k, s, t->as.path.right, type);
    f.code = path;
    return f;
}

static int has_side(Value *v)
{
    return is_operation(v, F_LEFT) || is_operation(v, F_RIGHT);
}

/* The fault for a refused proof. It is otherwise, but for the claim that a
   verdict of std/graph.rumor is accepted when its value is a fault. The checker
   has calculated that value, and this only reads its case. */
static const Fault *verdict_fault(const Kernel *k, Value *expected, const Fault *otherwise)
{
    static const Fault *const cases[2][2] = {
        {&topology_split, &topology_degree},
        {&topology_link, &frame_small}
    };
    const Term *family;
    Value *verdict = expected->b, *side;
    if (expected != k->claimed || k->claim->form != SIMPLE_PATH)
        return otherwise;
    if (!is_operation(expected->c, F_NONE) || !is_operation(verdict, F_SOME))
        return otherwise;
    family = k->claim->as.path.family;
    if (family->form != APPLY || family->as.app.head->form != ATOM)
        return otherwise;
    if (!names_item(k, family->as.app.head->as.atom, VERDICT_HASH))
        return otherwise;
    side = verdict->a;
    if (!has_side(side) || !has_side(side->a))
        return otherwise;
    return cases[is_operation(side, F_RIGHT)][is_operation(side->a, F_RIGHT)];
}

static void second_endpoint(Kernel *k, Position at, Value *right, Value *expected)
{
    if (!equal(k, right, expected->c))
        fault(k, at, verdict_fault(k, expected, &wrong_right));
}

Judgement reflection(Kernel *k, Term *t, Value *expected)
{
    Value *generic, *start;
    Judgement j;
    if (expected == NULL || expected->op != K_PATH)
        fault(k, t->at, &refl_path);
    generic = apply(k, expected->a, fresh(k, &k->interval));
    start = apply(k, expected->a, &k->zero);
    if (!equal(k, generic, start))
        fault(k, t->at, &refl_family);
    second_endpoint(k, t->at, expected->b, expected);
    j.code = abstract_i(k, K_LINE, ++k->fresh, quote(k, expected->b));
    j.type = expected;
    return j;
}

Judgement line_term(Kernel *k, Scope *s, Term *t, Value *expected)
{
    Env *env = environment(s);
    Judgement domain = formation(k, s, t->as.binder.domain);
    Value *type = eval(k, domain.code, env);
    Value *fn, *left, *right, *inferred = NULL;
    Scope *local;
    Judgement j;
    require_type(k, t->as.binder.domain->at, type, &k->interval);
    local = bind_local(k, s, t->as.binder.name, domain.code, type, NULL);
    if (expected != NULL && expected->op == K_PATH) {
        Value *fibre = apply(k, expected->a, local->env->value);
        j.code = check(k, local, t->as.binder.body, fibre);
    } else {
        Code *range;
        j = infer(k, local, t->as.binder.body);
        range = quote(k, j.type);
        inferred = eval(k, abstract_i(k, K_FUN, local->env->key, range), env);
    }
    j.code = abstract_i(k, K_LINE, local->env->key, j.code);
    fn = eval(k, j.code, env);
    left = project(k, fn, &k->zero);
    /* Do not use the remaining fuel for the second endpoint when the
       first one is already wrong. */
    if (inferred == NULL && !equal(k, left, expected->b))
        fault(k, t->at, verdict_fault(k, expected, &wrong_left));
    right = project(k, fn, &k->one);
    if (inferred != NULL)
        expected = path_value(k, inferred, left, right);
    else
        second_endpoint(k, t->at, right, expected);
    j.type = expected;
    return j;
}

Judgement projection(Kernel *k, Scope *s, Term *t)
{
    Judgement p = infer(k, s, t->as.use.path);
    Code *index;
    if (p.type->op != K_PATH)
        fault(k, t->as.use.path->at, &path_expect);
    index = check(k, s, t->as.use.index, &k->interval);
    p.type = apply(k, p.type->a, eval(k, index, environment(s)));
    p.code = code(k, K_AT, p.code, index);
    return p;
}

/* For F t = Path I (L t) (R t), try the square
   B t j = L t join (u j join (j meet R t)).
   The square is code in the core. Check its three given sides before
   the use of the fourth. No operation on an opaque family is assumed. */
static Code *square(Kernel *k, Env *env, Position at, Value *t, Value *fibre, Code *u)
{
    Value *j = fresh(k, &k->interval);
    Code *index, *left, *right, *body, *fill;
    Value *fn, *source, *given, *line;
    if (fibre->op != K_PATH || apply(k, fibre->a, j)->op != K_I)
        fault(k, at, &transport_fill);
    index = reference(k, j->key);
    left = quote(k, fibre->b);
    right = quote(k, fibre->c);
    body = code(k, K_JOIN, code(k, K_AT, u, index), code(k, K_MEET, index, right));
    body = code(k, K_JOIN, left, body);
    fill = abstract_i(k, K_FUN, t->key, abstract_i(k, K_LINE, j->key, body));
    fn = eval(k, fill, env);
    source = apply(k, fn, &k->zero);
    given = eval(k, u, env);
    line = apply(k, fn, t);
    if (!equal(k, source, given) ||
        !equal(k, project(k, line, &k->zero), fibre->b) ||
        !equal(k, project(k, line, &k->one), fibre->c))
        fault(k, at, &transport_fill);
    return fill;
}

/* With equal ends or a constant family, the value does not move. */
Judgement transport(Kernel *k, Scope *s, Term *t)
{
    Env *env = environment(s);
    Judgement f = family(k, s, t->as.move.family);
    Value *fn = eval(k, f.code, env);
    Code *from = check(k, s, t->as.move.from, &k->interval);
    Code *to = check(k, s, t->as.move.to, &k->interval);
    Value *start = eval(k, from, env);
    Value *end = eval(k, to, env);
    Value *source = apply(k, fn, start);
    Judgement j;
    j.code = check(k, s, t->as.move.value, source);
    j.type = apply(k, fn, end);
    if (!equal(k, start, end)) {
        Value *i = fresh(k, &k->interval);
        Value *fibre = apply(k, fn, i);
        if (!equal(k, fibre, source)) {
            if (start->op != K_ZERO)
                fault(k, t->at, &transport_fill);
            j.code = code(k, K_APP, square(k, env, t->at, i, fibre, j.code), to);
        }
    }
    return j;
}
