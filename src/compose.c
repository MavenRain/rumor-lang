/* Homogeneous composition: the checks of the faces and the fill. */
#include "kernel.h"

static const Fault face_dim = {"FACE_DIM", "invalid face dimension", "use a bound interval variable or an end"};
static const Fault face_base = {"FACE_BASE", "tube does not start at the base", "check the tube at 0 on this face"};
static const Fault face_overlap = {"FACE_OVERLAP", "tubes disagree on an intersection", "check both tubes on the shared face"};
static const Fault hcomp_fill = {"HCOMP_FILL", "cannot extend these faces", "use a supported type and compatible total tubes"};

static Value *dimension(Kernel *k, Scope *s, Token token)
{
    Judgement j;
    Value *v;
    if (token.kind == NUMBER)
        return end_value(k, token);
    j = lookup(k, s, token);
    v = eval(k, j.code, environment(s));
    if (j.type->op != K_I || (v->op != K_VAR && v->op != K_ZERO && v->op != K_ONE))
        fault(k, token.at, &face_dim);
    return v;
}

static int fixes(Tube *tube, unsigned key)
{
    return tube != NULL && tube->dimension->op == K_VAR && tube->dimension->key == key;
}

/* Substitution must also reach the types of neutrals. For example, a
   later p : Path I 0 i has the endpoint 1 on the face i = 1. */
static Env *restrict_env(Kernel *k, Scope *s, Tube *a, Tube *b)
{
    Env *env;
    Value *v;
    unsigned key;
    /* Outside a size there are only sizes, and no face changes a size. */
    if (s == NULL || is_size_entry(s))
        return NULL;
    enter(k);
    env = restrict_env(k, s->outer, a, b);
    key = s->env->key;
    if (fixes(a, key))
        v = a->end;
    else if (fixes(b, key))
        v = b->end;
    else if (s->definition != NULL)
        v = eval(k, s->definition, env);
    else
        v = neutral(k, key, eval(k, s->domain, env));
    env = extend(k, env, key, v);
    leave(k);
    return env;
}

static Value *on_tube(Kernel *k, Tube *tube, Env *env, Value *index)
{
    Value *fn = eval(k, tube->body, env);
    return apply(k, fn, index);
}

/* Check each intersection one time, on the whole common line. Only the
   opposite ends of one variable make an empty intersection. */
static void intersections(Kernel *k, Scope *s, Tube *earlier, Tube *tube)
{
    Tube *p;
    for (p = earlier; p != NULL; p = p->next) {
        Env *env;
        Value *t, *a, *b;
        spend(k);
        if (tube->dimension->op == K_VAR && fixes(p, tube->dimension->key) && p->end != tube->end)
            continue;
        env = restrict_env(k, s, p, tube);
        t = fresh(k, &k->interval);
        a = on_tube(k, p, env, t);
        b = on_tube(k, tube, env, t);
        if (!equal(k, a, b))
            fault(k, tube->at, &face_overlap);
    }
}

/* A restricted value can move back to the full context only when each
   free variable keeps its type. Check the variables in that type first.
   Fresh readback binders do not occur in the outer scope. */
static void check_lift(Kernel *k, Scope *s, Env *face, Code *e, Position at)
{
    enter(k);
    if (e->op == K_VAR) {
        for (; s != NULL && !is_size_entry(s); s = s->outer, face = face->outer) {
            Value *type;
            spend(k);
            if (s->env->key != e->key)
                continue;
            type = face->value->type;
            if (type == NULL)
                fault(k, at, &hcomp_fill);
            if (type != s->type) {
                check_lift(k, s->outer, face->outer, quote(k, type), at);
                if (!equal(k, type, s->type))
                    fault(k, at, &hcomp_fill);
            }
            break;
        }
    } else {
        if (e->a != NULL)
            check_lift(k, s, face, e->a, at);
        if (e->b != NULL)
            check_lift(k, s, face, e->b, at);
        if (e->c != NULL)
            check_lift(k, s, face, e->c, at);
    }
    leave(k);
}

/* Read a tube only on its face. */
static Code *face_body(Kernel *k, Scope *s, Position at, Tube *p, Value *t)
{
    Env *face = restrict_env(k, s, p, NULL);
    Code *body = quote(k, on_tube(k, p, face, t));
    check_lift(k, s, face, body, at);
    return body;
}

/* A lower face gives its restricted value without an inverse dimension.
   Check the base and all faces before the top is the result. */
static Code *extension(Kernel *k, Scope *s, Position at, Code *base, Tube *tubes)
{
    Env *env = environment(s);
    Value *t = fresh(k, &k->interval);
    Code *positive = base, *body, *fill;
    Value *start, *bottom;
    Tube *p;
    for (p = tubes; p != NULL; p = p->next) {
        Code *side;
        spend(k);
        if (p->end != &k->one)
            continue;
        side = face_body(k, s, at, p, t);
        side = code(k, K_MEET, quote(k, p->dimension), side);
        positive = code(k, K_JOIN, positive, side);
    }
    body = positive;
    for (p = tubes; p != NULL; p = p->next) {
        Tube opposite;
        Env *off;
        Code *side;
        Value *without, *with;
        spend(k);
        if (p->end != &k->zero)
            continue;
        /* A lower face has no inverse guard. When it is absent, the
           base and the upper faces alone must absorb its value. Other
           lower faces can be absent at the same time. */
        opposite = *p;
        opposite.end = &k->one;
        off = restrict_env(k, s, &opposite, NULL);
        off = extend(k, off, t->key, t);
        side = face_body(k, s, at, p, t);
        without = eval(k, positive, off);
        with = eval(k, code(k, K_JOIN, positive, side), off);
        if (!equal(k, without, with))
            fault(k, at, &hcomp_fill);
        body = code(k, K_JOIN, body, side);
    }
    fill = binder_code(k, K_FUN, t->key, quote(k, &k->interval), body);
    start = apply(k, eval(k, fill, env), &k->zero);
    bottom = eval(k, base, env);
    if (!equal(k, start, bottom))
        fault(k, at, &hcomp_fill);
    for (p = tubes; p != NULL; p = p->next) {
        Env *face = restrict_env(k, s, p, NULL);
        Value *actual = apply(k, eval(k, fill, face), t);
        Value *side = on_tube(k, p, face, t);
        spend(k);
        if (!equal(k, actual, side))
            fault(k, at, &hcomp_fill);
    }
    return code(k, K_APP, fill, quote(k, &k->one));
}

/* A full face gives its tube at 1. Tubes that do not move give the base.
   A box that moves has a fill only in I. */
Judgement composition(Kernel *k, Scope *s, Term *t)
{
    Env *env = environment(s);
    Judgement annotation = formation(k, s, t->as.box.type);
    Value *type = eval(k, annotation.code, env);
    Code *base = check(k, s, t->as.box.base, type);
    Code *domain = quote(k, &k->interval);
    Code *pi = binder_code(k, K_PI, ++k->fresh, domain, annotation.code);
    Value *tube_type = eval(k, pi, env);
    Tube *tubes = NULL, **tail = &tubes, *full = NULL;
    Face *f;
    int stationary = 1;
    Judgement j;
    j.code = base;
    j.type = type;
    for (f = t->as.box.faces; f != NULL; f = f->next) {
        Tube *p = &cell(k)->tube;
        Env *face;
        Value *bottom, *start, *generic;
        spend(k);
        p->at = f->dimension.at;
        p->dimension = dimension(k, s, f->dimension);
        p->end = end_value(k, f->end);
        p->body = check(k, s, f->tube, tube_type);
        if (p->dimension->op != K_VAR) {
            if (p->dimension != p->end)
                continue;
            full = p;
        }
        face = restrict_env(k, s, p, NULL);
        bottom = eval(k, base, face);
        start = on_tube(k, p, face, &k->zero);
        if (!equal(k, start, bottom))
            fault(k, p->at, &face_base);
        intersections(k, s, tubes, p);
        generic = on_tube(k, p, face, fresh(k, &k->interval));
        if (!equal(k, generic, bottom))
            stationary = 0;
        *tail = p;
        tail = &p->next;
    }
    if (full != NULL) {
        j.code = code(k, K_APP, full->body, quote(k, &k->one));
    } else if (!stationary) {
        if (type->op != K_I)
            fault(k, t->at, &hcomp_fill);
        j.code = extension(k, s, t->at, base, tubes);
    }
    return j;
}
