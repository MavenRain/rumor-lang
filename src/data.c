/* The schemas of finite types, and the number of ranks a table needs. */
#include "finite.h"

Schema *index_schema(Kernel *k, Count *count)
{
    Schema *p = finite_space(k, sizeof *p);
    p->shape = INDEXED;
    p->count = count;
    return p;
}

enum { BYTE_VALUES = 256, WORD_BYTES = 32, STRING_BOUND = 256 };

static const Fault box_part = {"BOX_PART", "a type with a box, a cut or numbers modulo p is not permitted here", "use Fin n, or use Product, Option, Sum or List in place of Set, Map or Sigma"};
static const Fault finite_bound = {"FINITE_BOUND", "invalid capacity", "use a decimal capacity from 0 to 65535"};
static const Fault list_full = {"LIST_FULL", "list capacity exhausted", "increase the capacity or use nil"};
static const Fault string_full = {"LIST_FULL", "a string is longer than its type", "use a type with room for each byte"};
static const Fault string_size = {"LIMIT_SIZE", "a string exceeds 256 bytes", "use at most 256 bytes after the escapes"};

Schema *make_schema(Kernel *k, Shape shape, Schema *a, Schema *b, unsigned n)
{
    Schema *p = finite_space(k, sizeof *p);
    p->shape = shape;
    p->a = a;
    p->b = b;
    p->bound = n;
    switch (shape) {
    case INDEXED:
    case CARRIER:
    case CELLS:
    case COCELLS:
        p->count = natural(k, n);
        break;
    case PRODUCT:
        p->count = product_count(k, a->count, b->count);
        break;
    case SINGLE:
        p->count = natural(k, 1);
        break;
    case LOGICAL:
        p->count = natural(k, 2);
        break;
    case OPTIONAL:
        p->count = sum_count(k, natural(k, 1), a->count);
        break;
    case TAGGED:
        p->count = sum_count(k, a->count, b->count);
        break;
    case WORDS:
        p->count = series_count(k, a->count, natural(k, n));
        break;
    case MAPPING:
        p->count = sum_count(k, natural(k, 1), choices_count(k, a->count, b->count, n));
        break;
    case SUBSET:
        p->count = sum_count(k, natural(k, 1), choices_count(k, a->count, natural(k, 1), n));
        break;
    case SIGMA:
        p->count = natural(k, 0);
        break;
    case SQUASH:
        p->count = natural(k, !count_equal(k, a->count, natural(k, 0)));
        break;
    case BOX:
    case CUT:
        p->count = opaque_count(k);
        break;
    }
    return p;
}

/* Each term is C(keys, i) * items^i. A width that is above ALPHABET_BOUND
   gives a sum above it if one key has room. */
unsigned map_count(Kernel *k, unsigned keys, unsigned items, unsigned room)
{
    unsigned i, term = 1, sum = 1;
    for (i = 1; i <= room && i <= keys && term > 0 && sum <= ALPHABET_BOUND; i++) {
        spend(k);
        term = term * (keys - i + 1) * items / i;
        sum += term;
    }
    return sum <= ALPHABET_BOUND ? sum : ALPHABET_BOUND + 1;
}

/* A type that is too large for a table has a width above ALPHABET_BOUND. A
   BOX and a CUT always have that width, because their elements have no ranks. */
unsigned width(Kernel *k, Schema *p)
{
    unsigned w = ALPHABET_BOUND + 1;
    enter(k);
    switch (p->shape) {
    case INDEXED:
        if (p->count->form == DECIMAL)
            w = bounded(k, p->count->digits, ALPHABET_BOUND);
        break;
    case CARRIER:
    case CELLS:
    case COCELLS:
        w = p->bound;
        break;
    case PRODUCT: {
        unsigned x = width(k, p->a), y = width(k, p->b);
        if (x == 0 || y == 0)
            w = 0;
        else if (x <= ALPHABET_BOUND && y <= ALPHABET_BOUND / x)
            w = x * y;
        break;
    }
    case SINGLE:
        w = 1;
        break;
    case LOGICAL:
        w = 2;
        break;
    case OPTIONAL:
        w = 1 + width(k, p->a);
        break;
    case TAGGED:
        w = width(k, p->a) + width(k, p->b);
        break;
    case WORDS: {
        unsigned i, x = width(k, p->a);
        w = 1;
        for (i = 0; x > 0 && i < p->bound && w <= ALPHABET_BOUND; i++) {
            spend(k);
            w = 1 + x * w;
        }
        break;
    }
    case SUBSET:
        w = 1 + map_count(k, width(k, p->a), 1, p->bound);
        break;
    case MAPPING:
        w = 1 + map_count(k, width(k, p->a), width(k, p->b), p->bound);
        break;
    case SIGMA: {
        Value *b;
        w = 0;
        for (b = p->as.family; b != NULL && w <= ALPHABET_BOUND; b = b->b) {
            spend(k);
            w += width(k, b->a->literal.schema);
        }
        break;
    }
    case SQUASH:
        w = width(k, p->a) > 0;
        break;
    case BOX:
    case CUT:
        break;
    }
    if (w > ALPHABET_BOUND)
        w = ALPHABET_BOUND + 1;
    leave(k);
    return w;
}

/* Without an expected type, the parts give the type of the pair. */
Judgement pair_term(Kernel *k, Scope *s, Position at, Term **args, Value *expected)
{
    Judgement x, y, j;
    Schema *p, *q;
    if (expected == NULL) {
        x = infer(k, s, args[0]);
        y = infer(k, s, args[1]);
        p = schema_of(x.type);
        q = schema_of(y.type);
        if (p == NULL || q == NULL)
            fault(k, at, &type_mismatch);
        j.type = quotient(k, make_schema(k, PRODUCT, p, q, 0));
    } else {
        p = schema_of(expected);
        if (p == NULL || (p->shape != PRODUCT && p->shape != SIGMA))
            fault(k, at, &type_mismatch);
        x.code = check(k, s, args[0], quotient(k, p->a));
        y.type = p->shape == SIGMA ? fibre(k, p, eval(k, x.code, environment(s))) : quotient(k, p->b);
        y.code = check(k, s, args[1], y.type);
        j.type = expected;
    }
    j.code = operation(k, F_PAIR, x.code, y.code, NULL);
    return j;
}

/* op is F_FIRST or F_SECOND. */
Judgement coordinate_term(Kernel *k, Scope *s, Position at, Operation op, Term *t)
{
    Judgement j = infer(k, s, t);
    Schema *p = schema_of(j.type);
    if (p == NULL || (p->shape != PRODUCT && p->shape != SIGMA))
        fault(k, at, &type_mismatch);
    if (op == F_FIRST)
        j.type = quotient(k, p->a);
    else if (p->shape == PRODUCT)
        j.type = quotient(k, p->b);
    else
        j.type = fibre(k, p, eval(k, operation(k, F_FIRST, j.code, NULL, NULL), environment(s)));
    j.code = operation(k, op, j.code, NULL, NULL);
    return j;
}

/* A part of a type can have any finite size. NULL has no part. */
static Schema *part(Kernel *k, Scope *s, Term *t)
{
    Schema *p = NULL;
    if (t != NULL) {
        Judgement type = formation(k, s, t);
        p = schema_of(eval(k, type.code, environment(s)));
        if (p == NULL)
            fault(k, t->at, &type_mismatch);
    }
    return p;
}

/* Products, sums, options and lists keep an opaque count even when a
   factor or a length is zero. Reading it once avoids walking shared parts. */
Schema *without_box(Kernel *k, Position at, Schema *p)
{
    if (p->count->form == OPAQUE)
        fault(k, at, &box_part);
    return p;
}

/* As part, a NULL term gives NULL. */
static Schema *ranked_part(Kernel *k, Scope *s, Term *t)
{
    Schema *p = part(k, s, t);
    return p == NULL ? NULL : without_box(k, t->at, p);
}

Judgement data_type(Kernel *k, Scope *s, Shape shape, Term **args)
{
    Schema *a = part(k, s, args[0]);
    Schema *b = part(k, s, args[1]);
    return known(k, quotient(k, make_schema(k, shape, a, b, 0)), universe_value(k, 0));
}

const Fault count_expect = {"COUNT_EXPECT", "expected a size with digits", "use digits (classes A)"};

Judgement classes_type(Kernel *k, Scope *s, Term *t)
{
    Schema *p = ranked_part(k, s, t);
    return known(k, quotient(k, index_schema(k, p->count)), universe_value(k, 0));
}

Judgement digits_type(Kernel *k, Scope *s, Position at, Term *t)
{
    Schema *p = part(k, s, t);
    if (p->shape != INDEXED)
        fault(k, t->at, &count_expect);
    return known(k, quotient(k, index_schema(k, to_digits(k, at, p->count))), universe_value(k, 0));
}

Value *fibre(Kernel *k, Schema *p, Value *first)
{
    Value *choice = reduce_finite(k, F_CHOICE, presentation(k, p->a), first, p->as.family);
    return reduce_finite(k, F_QUOT, choice, NULL, NULL);
}

/* The family is applied to each element of the first type. A family that
   does not change gives a PRODUCT. */
Judgement sigma_type(Kernel *k, Scope *s, Term **args)
{
    Schema *a = ranked_part(k, s, args[0]), *p, *q;
    unsigned i, n = width(k, a);
    Judgement f;
    Value *fn, **tail;
    int same = 1;
    if (n == 0 || n > ALPHABET_BOUND)
        fault(k, args[0]->at, &select_index);
    f = infer(k, s, args[1]);
    if (f.type->op != K_PI || !equal(k, f.type->a, quotient(k, a)))
        fault(k, args[1]->at, &type_mismatch);
    fn = eval(k, f.code, environment(s));
    p = make_schema(k, SIGMA, a, NULL, 0);
    tail = &p->as.family;
    for (i = 0; i < n; i++) {
        spend(k);
        q = schema_of(apply(k, fn, element(k, a, i)));
        if (q == NULL)
            fault(k, args[1]->at, &type_mismatch);
        without_box(k, args[1]->at, q);
        *tail = finite_node(k, F_BRANCH, presentation(k, q), NULL, NULL);
        same = same && same_schema(k, p->as.family->a->literal.schema, q);
        p->count = sum_count(k, p->count, q->count);
        tail = &(*tail)->b;
    }
    if (same)
        p = make_schema(k, PRODUCT, a, p->as.family->a->literal.schema, 0);
    return known(k, quotient(k, p), universe_value(k, 0));
}

Judgement squash_type(Kernel *k, Scope *s, Term *t)
{
    return known(k, quotient(k, make_schema(k, SQUASH, ranked_part(k, s, t), NULL, 0)), universe_value(k, 0));
}

/* The element is checked, and then it is not kept. */
Judgement squash_term(Kernel *k, Scope *s, Position at, Term *t, Value *expected)
{
    Judgement j;
    Schema *p;
    if (expected == NULL) {
        p = schema_of(infer(k, s, t).type);
        if (p == NULL)
            fault(k, t->at, &type_mismatch);
        without_box(k, t->at, p);
        expected = quotient(k, make_schema(k, SQUASH, p, NULL, 0));
    } else {
        p = schema_of(expected);
        if (p == NULL || p->shape != SQUASH)
            fault(k, at, &type_mismatch);
        check(k, s, t, quotient(k, p->a));
    }
    j.code = operation(k, F_SQUASH, NULL, NULL, NULL);
    j.type = expected;
    return j;
}

Code *irrelevant(Kernel *k, Judgement j)
{
    Schema *p = schema_of(j.type);
    int marked = p != NULL && p->shape == SQUASH;
    if (is_operation(j.type, F_QUOT) && is_operation(j.type->a, F_CHOICE)) {
        Value *b;
        marked = 1;
        for (b = j.type->a->c; b != NULL && marked; b = b->b) {
            spend(k);
            marked = is_literal(b->a, L_PRESENTATION) && b->a->literal.schema->shape == SQUASH;
        }
    }
    return marked ? operation(k, F_SQUASH, j.code, NULL, NULL) : j.code;
}

int same_squash(Kernel *k, Value *a, Value *b)
{
    if (is_operation(a, F_SQUASH) && is_operation(b, F_SQUASH))
        return 1;
    if (is_operation(a, F_SQUASH))
        return a->a != NULL && equal(k, a->a, b);
    return b->a != NULL && equal(k, a, b->a);
}

/* A term that is not a size is a wrong capacity too. */
static unsigned capacity(Kernel *k, Scope *s, Term *t)
{
    unsigned n = is_size(k, s, t) ? bounded(k, size_digits(k, s, t), CAPACITY_BOUND) : CAPACITY_BOUND + 1;
    if (n > CAPACITY_BOUND)
        fault(k, t->at, &finite_bound);
    return n;
}

Judgement list_type(Kernel *k, Scope *s, Term *size, Term *item)
{
    unsigned n = capacity(k, s, size);
    Schema *a = item != NULL ? part(k, s, item) : index_schema(k, natural(k, BYTE_VALUES));
    return known(k, quotient(k, make_schema(k, WORDS, a, NULL, n)), universe_value(k, 0));
}

Judgement store_type(Kernel *k, Scope *s, Shape shape, Term **args)
{
    unsigned n = capacity(k, s, args[0]);
    Schema *a = ranked_part(k, s, args[1]);
    Schema *b = ranked_part(k, s, args[2]);
    return known(k, quotient(k, make_schema(k, shape, a, b, n)), universe_value(k, 0));
}

Value *capacity_value(Kernel *k, Schema *p)
{
    return number_value(k, natural(k, p->bound));
}

Judgement over_term(Kernel *k, Position at, Value *expected)
{
    Schema *p = expected != NULL ? schema_of(expected) : NULL;
    Judgement j;
    if (p == NULL || (p->shape != MAPPING && p->shape != SUBSET))
        fault(k, at, &type_mismatch);
    j.code = operation(k, F_OVER, NULL, NULL, NULL);
    j.type = expected;
    return j;
}

/* A word is WORD_BYTES bytes in nested pairs. */
Judgement word_type(Kernel *k)
{
    Schema *a = index_schema(k, natural(k, BYTE_VALUES));
    Schema *p = a;
    unsigned n;
    for (n = 1; n < WORD_BYTES; n++)
        p = make_schema(k, PRODUCT, a, p, 0);
    return known(k, quotient(k, p), universe_value(k, 0));
}

Schema *tail_schema(Kernel *k, Schema *p)
{
    return make_schema(k, WORDS, p->a, NULL, p->bound - 1);
}

Judgement list_term(Kernel *k, Scope *s, Position at, Operation op, Term **args, Value *expected)
{
    Schema *p = expected != NULL ? schema_of(expected) : NULL;
    Judgement j;
    Code *x = NULL, *y = NULL;
    if (p == NULL || p->shape != WORDS)
        fault(k, at, &type_mismatch);
    if (op == F_CONS) {
        if (p->bound == 0)
            fault(k, at, &list_full);
        x = check(k, s, args[0], quotient(k, p->a));
        y = check(k, s, args[1], quotient(k, tail_schema(k, p)));
    }
    j.code = operation(k, op, x, y, NULL);
    j.type = expected;
    return j;
}

/* The lexer permits \n, \r, \t, \" and \\ and no other escape. */
static unsigned escaped(char c)
{
    switch (c) {
    case 'n':
        return 10;
    case 'r':
        return 13;
    case 't':
        return 9;
    default:
        return (unsigned char)c;
    }
}

/* The token has its quotes. The result is the number of bytes. */
static unsigned string_bytes(Kernel *k, Token token, unsigned bytes[STRING_BOUND])
{
    const char *data = token.text.data;
    unsigned n = 0;
    size_t i;
    for (i = 1; i + 1 < token.text.len; i++) {
        spend(k);
        if (n == STRING_BOUND)
            fault(k, token.at, &string_size);
        if (data[i] == '\\')
            bytes[n++] = escaped(data[++i]);
        else
            bytes[n++] = (unsigned char)data[i];
    }
    return n;
}

Judgement string_term(Kernel *k, Token token, Value *expected)
{
    unsigned bytes[STRING_BOUND];
    unsigned n = string_bytes(k, token, bytes);
    Schema *byte = index_schema(k, natural(k, BYTE_VALUES));
    Schema *p = expected != NULL ? schema_of(expected) : make_schema(k, WORDS, byte, NULL, n);
    Value *v;
    if (p == NULL || p->shape != WORDS || !same_schema(k, p->a, byte))
        fault(k, token.at, &type_mismatch);
    if (n > p->bound)
        fault(k, token.at, &string_full);
    v = finite_node(k, F_NIL, NULL, NULL, NULL);
    while (n > 0)
        v = finite_node(k, F_CONS, number_value(k, natural(k, bytes[--n])), v, NULL);
    return known(k, v, expected != NULL ? expected : quotient(k, p));
}

static Schema *need_map(Kernel *k, Position at, Value *type)
{
    Schema *p = type != NULL ? schema_of(type) : NULL;
    if (p == NULL || p->shape != MAPPING)
        fault(k, at, &type_mismatch);
    return p;
}

/* A map with room for no key has no F_PUT. */
Judgement map_term(Kernel *k, Scope *s, Position at, Operation op, Term **args, Value *expected)
{
    Judgement j;
    Schema *p;
    Code *key, *item, *map;
    if (op == F_BLANK) {
        need_map(k, at, expected);
        j.code = operation(k, F_BLANK, NULL, NULL, NULL);
        j.type = expected;
        return j;
    }
    if (op == F_GET) {
        j = infer(k, s, args[1]);
        p = need_map(k, args[1]->at, j.type);
        key = check(k, s, args[0], quotient(k, p->a));
        j.code = operation(k, F_GET, key, j.code, constant(k, capacity_value(k, p)));
        j.type = quotient(k, make_schema(k, OPTIONAL, make_schema(k, OPTIONAL, p->b, NULL, 0), NULL, 0));
        return j;
    }
    if (expected == NULL) {
        j = infer(k, s, args[2]);
        p = need_map(k, args[2]->at, j.type);
        map = j.code;
    } else {
        p = need_map(k, at, expected);
        map = check(k, s, args[2], expected);
        j.type = expected;
    }
    key = check(k, s, args[0], quotient(k, p->a));
    item = check(k, s, args[1], quotient(k, p->b));
    j.code = p->bound == 0 ? operation(k, F_OVER, NULL, NULL, NULL)
                           : operation(k, F_PUT, operation(k, F_ITEM, key, item, NULL), map, constant(k, capacity_value(k, p)));
    return j;
}

Judgement constructor_term(Kernel *k, Scope *s, Position at, Operation op, Term *t, Value *expected)
{
    Schema *p = expected != NULL ? schema_of(expected) : NULL;
    Shape shape = op == F_NONE || op == F_SOME ? OPTIONAL : TAGGED;
    Judgement j;
    Code *x = NULL;
    if (p == NULL || p->shape != shape)
        fault(k, at, &type_mismatch);
    if (t != NULL)
        x = check(k, s, t, quotient(k, op == F_RIGHT ? p->b : p->a));
    j.code = operation(k, op, x, NULL, NULL);
    j.type = expected;
    return j;
}
