/* Evaluation, readback and conversion of checked code. Values are
   closures, constructors and typed neutrals. Only a binder keeps code.
   No step in this file calls the checker. */
#include "finite.h"

Code *code(Kernel *k, Op op, Code *a, Code *b)
{
    Code *e = &cell(k)->code;
    e->op = op;
    e->a = a;
    e->b = b;
    return e;
}

Code *binder_code(Kernel *k, Op op, unsigned key, Code *domain, Code *body)
{
    Code *e = code(k, op, domain, body);
    e->key = key;
    return e;
}

Code *reference(Kernel *k, unsigned key)
{
    Code *e = code(k, K_VAR, NULL, NULL);
    e->key = key;
    return e;
}

Code *constant(Kernel *k, Value *closed)
{
    Code *e = code(k, K_GLOBAL, NULL, NULL);
    e->global = closed;
    return e;
}

static Value *value(Kernel *k, Op op, Value *a, Value *b)
{
    Value *v = &cell(k)->value;
    v->op = op;
    v->a = a;
    v->b = b;
    return v;
}

Value *universe_value(Kernel *k, unsigned level)
{
    Value *v = value(k, K_TYPE, NULL, NULL);
    v->key = level;
    return v;
}

Value *neutral(Kernel *k, unsigned key, Value *type)
{
    Value *v = value(k, K_VAR, NULL, NULL);
    v->key = key;
    v->type = type;
    return v;
}

Value *fresh(Kernel *k, Value *type)
{
    return neutral(k, ++k->fresh, type);
}

Value *path_value(Kernel *k, Value *family, Value *left, Value *right)
{
    Value *v = value(k, K_PATH, family, left);
    v->c = right;
    return v;
}

Env *extend(Kernel *k, Env *env, unsigned key, Value *arg)
{
    Env *binding = &cell(k)->env;
    binding->outer = env;
    binding->key = key;
    binding->value = arg;
    return binding;
}

Env *environment(Scope *scope)
{
    return scope != NULL ? scope->env : NULL;
}

static Value *read_local(Kernel *k, Env *env, unsigned key)
{
    for (; env != NULL; env = env->outer) {
        spend(k);
        if (env->key == key)
            return env->value;
    }
    fault(k, k->start, &unknown_name);
    return NULL;
}

/* The type of a neutral call is the codomain at this argument. */
Value *apply(Kernel *k, Value *fn, Value *arg)
{
    Value *out;
    enter(k);
    if (fn->op == K_FUN || fn->op == K_PI || fn->op == K_LINE) {
        Env *env = extend(k, fn->env, fn->key, arg);
        out = eval(k, fn->body, env);
    } else {
        out = value(k, K_APP, fn, arg);
        out->type = apply(k, fn->type, arg);
    }
    leave(k);
    return out;
}

/* A neutral path computes at an end, because its type has the ends. */
Value *project(Kernel *k, Value *path, Value *index)
{
    Value *out;
    enter(k);
    if (path->op == K_LINE)
        out = apply(k, path, index);
    else if (index->op == K_ZERO)
        out = path->type->b;
    else if (index->op == K_ONE)
        out = path->type->c;
    else {
        out = value(k, K_AT, path, index);
        out->type = apply(k, path->type->a, index);
    }
    leave(k);
    return out;
}

static Value *lattice(Kernel *k, Op op, Value *a, Value *b)
{
    Op unit = op == K_MEET ? K_ONE : K_ZERO;
    Op bound = op == K_MEET ? K_ZERO : K_ONE;
    if (a == b || a->op == bound || b->op == unit)
        return a;
    if (b->op == bound || a->op == unit)
        return b;
    return value(k, op, a, b);
}

Value *eval(Kernel *k, Code *e, Env *env)
{
    Value *a, *b, *v = NULL;
    enter(k);
    switch (e->op) {
    case K_TYPE:
        v = universe_value(k, e->key);
        break;
    case K_I:
        v = &k->interval;
        break;
    case K_ZERO:
        v = &k->zero;
        break;
    case K_ONE:
        v = &k->one;
        break;
    case K_VAR:
        v = read_local(k, env, e->key);
        break;
    case K_GLOBAL:
        v = e->global;
        break;
    case K_LET:
        a = eval(k, e->a, env);
        v = eval(k, e->b, extend(k, env, e->key, a));
        break;
    case K_PI:
    case K_FUN:
    case K_LINE:
        a = eval(k, e->a, env);
        v = value(k, e->op, a, NULL);
        v->key = e->key;
        v->body = e->b;
        v->env = env;
        break;
    case K_PATH:
        a = eval(k, e->a, env);
        b = eval(k, e->b, env);
        v = path_value(k, a, b, eval(k, e->c, env));
        break;
    case K_APP:
        a = eval(k, e->a, env);
        v = apply(k, a, eval(k, e->b, env));
        break;
    case K_AT:
        a = eval(k, e->a, env);
        v = project(k, a, eval(k, e->b, env));
        break;
    case K_MEET:
    case K_JOIN:
        a = eval(k, e->a, env);
        v = lattice(k, e->op, a, eval(k, e->b, env));
        break;
    case K_FINITE:
        a = e->a != NULL ? eval(k, e->a, env) : NULL;
        if (e->key == F_TABLE && e->c != NULL) {
            v = read_row(k, a, e->c, env);
            break;
        }
        b = e->b != NULL ? eval(k, e->b, env) : NULL;
        if (e->key == F_CHOICE) {
            Code *branch = selected_branch(k, a->literal.schema, b, e->c);
            if (branch != NULL) {
                v = eval(k, branch, env);
                break;
            }
        }
        v = reduce_typed(k, (Operation)e->key, a, b, e->c != NULL ? eval(k, e->c, env) : NULL, e->result_type);
        break;
    case K_LITERAL: /* No code has this op. */
        exhausted(k);
        break;
    }
    leave(k);
    return v;
}

/* Read back below a fresh variable. This also closes a type that was
   inferred below a binder. It keeps no source name and no let. */
Code *quote(Kernel *k, Value *v)
{
    Code *a, *b, *e = NULL;
    Value *x;
    enter(k);
    switch (v->op) {
    case K_PI:
    case K_FUN:
    case K_LINE:
        x = fresh(k, v->a);
        a = quote(k, v->a);
        b = quote(k, apply(k, v, x));
        e = binder_code(k, v->op, x->key, a, b);
        break;
    case K_PATH:
        a = quote(k, v->a);
        b = quote(k, v->b);
        e = code(k, K_PATH, a, b);
        e->c = quote(k, v->c);
        break;
    case K_APP:
    case K_AT:
    case K_MEET:
    case K_JOIN:
        a = quote(k, v->a);
        b = quote(k, v->b);
        e = code(k, v->op, a, b);
        break;
    case K_FINITE:
        if (v->key == F_TABLE) {
            e = quote_row(k, v);
            break;
        }
        a = v->a != NULL ? quote(k, v->a) : NULL;
        b = v->b != NULL ? quote(k, v->b) : NULL;
        e = operation(k, (Operation)v->key, a, b, v->c != NULL ? quote(k, v->c) : NULL);
        if (v->key == F_NTH || v->key == F_CHOICE)
            e->result_type = v->type;
        break;
    case K_LITERAL:
        e = constant(k, v);
        break;
    case K_TYPE:
    case K_I:
    case K_ZERO:
    case K_ONE:
    case K_VAR:
        e = code(k, v->op, NULL, NULL);
        e->key = v->key;
        break;
    case K_GLOBAL: /* No value has one of these two ops. */
    case K_LET:
        exhausted(k);
        break;
    }
    leave(k);
    return e;
}

/* A sequent means meet(left) <= join(right). Divide a left join or a
   right meet into two sequents. Keep the other factors in lists on the
   bounded stack. At a leaf, an atom must occur on both sides. */
typedef struct Part Part;
struct Part {
    Value *term;
    Part *next;
};

static int sequent(Kernel *k, Part *left, Part *right, Part *atoms)
{
    int ok;
    Part a, b, *p;
    Value *v;
    enter(k);
    if (left != NULL) {
        v = left->term;
        a.term = v->a;
        b.term = v->b;
        a.next = b.next = left->next;
        if (v->op == K_JOIN) {
            ok = sequent(k, &a, right, atoms) && sequent(k, &b, right, atoms);
        } else if (v->op == K_MEET) {
            a.next = &b;
            ok = sequent(k, &a, right, atoms);
        } else {
            a.term = v;
            a.next = atoms;
            ok = v->op == K_ZERO || sequent(k, left->next, right, &a);
        }
    } else if (right != NULL) {
        v = right->term;
        a.term = v->a;
        b.term = v->b;
        a.next = b.next = right->next;
        if (v->op == K_MEET) {
            ok = sequent(k, NULL, &a, atoms) && sequent(k, NULL, &b, atoms);
        } else if (v->op == K_JOIN) {
            a.next = &b;
            ok = sequent(k, NULL, &a, atoms);
        } else {
            ok = v->op == K_ONE;
            for (p = atoms; !ok && p != NULL; p = p->next)
                ok = equal(k, p->term, v);
            if (!ok)
                ok = sequent(k, NULL, right->next, atoms);
        }
    } else {
        ok = 0;
    }
    leave(k);
    return ok;
}

static int interval_equal(Kernel *k, Value *a, Value *b)
{
    Part x, y;
    x.term = a;
    y.term = b;
    x.next = y.next = NULL;
    return sequent(k, &x, &y, NULL) && sequent(k, &y, &x, NULL);
}

static Value *domain(Value *fn)
{
    if (fn->op == K_FUN)
        return fn->a;
    if (fn->type != NULL && fn->type->op == K_PI)
        return fn->type->a;
    return NULL;
}

static int is_path(Value *v)
{
    return v->op == K_LINE || (v->type != NULL && v->type->op == K_PATH);
}

static int same_body(Kernel *k, Value *a, Value *b, Value *type)
{
    Value *x = fresh(k, type);
    Value *left = apply(k, a, x);
    Value *right = apply(k, b, x);
    return equal(k, left, right);
}

static int convert(Kernel *k, Value *a, Value *b);

/* The heads of two spines. If their types have one element, then the types of
   the spines have one element too, and equal finds that without this cost. */
static int same_head(Kernel *k, Value *a, Value *b)
{
    int ok;
    enter(k);
    ok = convert(k, a, b);
    leave(k);
    return ok;
}

/* Compare normal forms. Eta opens a function or a line only when one
   side is an introduction. Two neutral spines stay finite. */
static int convert(Kernel *k, Value *a, Value *b)
{
    if (a == b)
        return 1;
    if (a->op == K_MEET || a->op == K_JOIN || b->op == K_MEET || b->op == K_JOIN)
        return interval_equal(k, a, b);
    if (a->op == K_FUN || b->op == K_FUN) {
        Value *x = domain(a);
        Value *y = domain(b);
        return x != NULL && y != NULL && equal(k, x, y) && same_body(k, a, b, x);
    }
    if (a->op == K_LINE || b->op == K_LINE) {
        Value *i, *left, *right;
        if (!is_path(a) || !is_path(b))
            return 0;
        i = fresh(k, &k->interval);
        left = project(k, a, i);
        right = project(k, b, i);
        return equal(k, left, right);
    }
    if (is_operation(a, F_SQUASH) || is_operation(b, F_SQUASH))
        return same_squash(k, a, b);
    if (is_operation(a, F_TABLE) || is_operation(b, F_TABLE))
        return same_row(k, a, b);
    if (is_operation(a, F_SEAL) || is_operation(b, F_SEAL))
        return same_seal(k, a, b);
    if (is_operation(a, F_PAIR) != is_operation(b, F_PAIR))
        return same_pair(k, a, b);
    if (is_number(a) || is_number(b))
        return same_number(k, a, b);
    if (a->op != b->op)
        return 0;
    switch (a->op) {
    case K_TYPE:
    case K_VAR:
        return a->key == b->key;
    case K_I:
    case K_ZERO:
    case K_ONE:
        return 1;
    case K_PI:
        return equal(k, a->a, b->a) && same_body(k, a, b, a->a);
    case K_PATH:
        return same_body(k, a->a, b->a, &k->interval) && equal(k, a->b, b->b) && equal(k, a->c, b->c);
    case K_AT:
    case K_APP:
        return same_head(k, a->a, b->a) && equal(k, a->b, b->b);
    case K_FINITE:
    case K_LITERAL:
        return finite_equal(k, a, b);
    case K_FUN: /* The tests above handle these four ops. */
    case K_LINE:
    case K_MEET:
    case K_JOIN:
    case K_GLOBAL: /* No value has one of these two ops. */
    case K_LET:
        break;
    }
    return 0;
}

int equal(Kernel *k, Value *a, Value *b)
{
    int ok;
    enter(k);
    ok = convert(k, a, b) || same_empty(k, a, b);
    leave(k);
    return ok;
}
