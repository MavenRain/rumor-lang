/* Finite types and their numbers. A finite type is a quotient of a
   presentation, and two of them are equal when their schemas are. */
#include "finite.h"
#include <stdlib.h>
#include <string.h>

const Fault finite_index = {"FINITE_INDEX", "index outside the finite type", "use a number below the size of the type"};
static const Fault finite_args = {"FINITE_ARGS", "wrong number of arguments", "give all arguments of the finite operation"};

/* Schemas and counts do not fit in a cell. check_file releases them on
   each way out. The byte limit includes each header. */
struct FiniteBlock {
    FiniteBlock *next;
};

void *finite_space(Kernel *k, size_t size)
{
    FiniteBlock *block;
    size_t n;
    if (size > FINITE_BYTES - sizeof *block)
        exhausted(k);
    size += sizeof *block;
    if (size > FINITE_BYTES - k->finite_bytes)
        exhausted(k);
    for (n = 0; n < size; n += 64)
        spend(k);
    block = calloc(1, size);
    if (block == NULL)
        exhausted(k);
    k->finite_bytes += size;
    block->next = k->blocks;
    k->blocks = block;
    return block + 1;
}

void release_finite(Kernel *k)
{
    while (k->blocks != NULL) {
        FiniteBlock *block = k->blocks;
        k->blocks = block->next;
        free(block);
    }
}

unsigned bounded(Kernel *k, Text digits, unsigned max)
{
    size_t i;
    unsigned n = 0;
    for (i = 0; i < digits.len; i++) {
        unsigned d = (unsigned)(digits.data[i] - '0');
        spend(k);
        if (n > max / 10 || (n == max / 10 && d > max % 10))
            return max + 1;
        n = n * 10 + d;
    }
    return n;
}

Value *literal(Kernel *k, LiteralKind kind)
{
    Value *v = &cell(k)->value;
    v->op = K_LITERAL;
    v->key = kind;
    return v;
}

static Value *node(Kernel *k, Operation op, Value *a, Value *b, Value *c)
{
    Value *v = &cell(k)->value;
    v->op = K_FINITE;
    v->key = op;
    v->a = a;
    v->b = b;
    v->c = c;
    return v;
}

Code *operation(Kernel *k, Operation op, Code *a, Code *b, Code *c)
{
    Code *e = code(k, K_FINITE, a, b);
    e->key = op;
    e->c = c;
    return e;
}

Value *number_value(Kernel *k, Count *rank)
{
    Value *v = literal(k, L_NUMBER);
    v->literal.number = rank;
    return v;
}

Value *monoid_type(Kernel *k)
{
    return node(k, F_MONOID, NULL, NULL, NULL);
}

Value *presentation_type(Kernel *k)
{
    return node(k, F_PRESENTATION, NULL, NULL, NULL);
}

Value *presentation(Kernel *k, Schema *p)
{
    Value *v = literal(k, L_PRESENTATION);
    v->literal.schema = p;
    return v;
}

Value *quotient(Kernel *k, Schema *p)
{
    return node(k, F_QUOT, presentation(k, p), NULL, NULL);
}

int is_literal(Value *v, LiteralKind kind)
{
    return v->op == K_LITERAL && v->key == kind;
}

int is_operation(Value *v, Operation op)
{
    return v->op == K_FINITE && v->key == op;
}

Schema *schema_of(Value *type)
{
    if (!is_operation(type, F_QUOT) || !is_literal(type->a, L_PRESENTATION))
        return NULL;
    return type->a->literal.schema;
}

Judgement known(Kernel *k, Value *closed, Value *type)
{
    Judgement j;
    j.code = constant(k, closed);
    j.type = type;
    return j;
}

Judgement finite_type(Kernel *k, Position at, Text size)
{
    Schema *p = index_schema(k, decimal_count(k, at, size));
    return known(k, quotient(k, p), universe_value(k, 0));
}

/* The expected type has a schema. */
Judgement finite_number(Kernel *k, Token token, Value *expected)
{
    Count *rank, *size;
    if (schema_of(expected)->shape == BOX)
        return box_number(k, token, expected);
    rank = decimal_count(k, token.at, token.text);
    size = schema_of(expected)->count;
    if (size->form != DECIMAL)
        fault(k, token.at, &count_expect);
    if (!decimal_less(rank->digits, size->digits))
        fault(k, token.at, &finite_index);
    return known(k, number_value(k, rank), expected);
}

typedef struct {
    const char *name;
    Builtin fn;
    unsigned arguments;
} BuiltinInfo;

static const BuiltinInfo builtins[] = {
    {"Monoid", B_MONOID, 0}, {"carrier", B_CARRIER, 1}, {"one", B_ONE, 1}, {"times", B_TIMES, 3},
    {"Tw", B_TW, 1}, {"act", B_ACT, 3}, {"pair", B_PAIR, 2}, {"first", B_FIRST, 1}, {"second", B_SECOND, 1},
    {"Presentation", B_PRESENTATION, 0}, {"empty", B_EMPTY, 0}, {"append", B_APPEND, 2}, {"fold", B_FOLD, 1},
    {"unfold", B_UNFOLD, 2}, {"Unit", B_UNIT_TYPE, 0}, {"unit", B_UNIT, 0}, {"Bool", B_BOOL, 0},
    {"false", B_FALSE, 0}, {"true", B_TRUE, 0}, {"Option", B_OPTION, 1}, {"none", B_NONE, 0},
    {"some", B_SOME, 1}, {"Sum", B_SUM, 2}, {"inl", B_LEFT, 1}, {"inr", B_RIGHT, 1},
    {"List", B_LIST, 2}, {"Bytes", B_BYTES, 1}, {"Word", B_WORD, 0}, {"nil", B_NIL, 0}, {"cons", B_CONS, 2},
    {"Map", B_MAP, 3}, {"blank", B_BLANK, 0}, {"put", B_PUT, 3}, {"get", B_GET, 2},
    {"Set", B_SET, 2}, {"void", B_VOID, 0}, {"only", B_ONLY, 1}, {"union", B_UNION, 2}, {"member", B_MEMBER, 2},
    {"over", B_OVER, 0},
    {"Product", B_PRODUCT, 2}, {"Sigma", B_SIGMA, 2}, {"squash", B_SQUASH, 1},
    {"classes", B_CLASSES, 1}, {"digits", B_DIGITS, 1},
    {"grid", B_GRID, 1}, {"power", B_POWER, 2}, {"box", B_BOX, 2}, {"minus", B_MINUS, 1}, {"widen", B_WIDEN, 1},
    {"repeat", B_REPEAT, 2},
    {"table", B_TABLE, 1}, {"nth", B_NTH, 2}, {"concat", B_CONCAT, 2}, {"pick", B_PICK, 4},
    {"cut", B_CUT, 2}, {"mod", B_MOD, 1}, {"residue", B_RESIDUE, 2}, {"index", B_INDEX, 1}
};

static const BuiltinInfo *find_builtin(Kernel *k, Text name)
{
    size_t i;
    for (i = 0; i < sizeof builtins / sizeof builtins[0]; i++) {
        Text text;
        spend(k);
        text.data = builtins[i].name;
        text.len = strlen(builtins[i].name);
        if (same_text(text, name))
            return &builtins[i];
    }
    return NULL;
}

int is_builtin(Kernel *k, Text name)
{
    return is_size_word(name) || find_builtin(k, name) != NULL;
}

/* True when the number of arguments is correct. */
static int read_arguments(Kernel *k, const BuiltinInfo *info, Arg *arg, Term **args)
{
    unsigned n = 0;
    for (; arg != NULL && n < info->arguments; arg = arg->next) {
        spend(k);
        args[n] = arg->term;
        n++;
    }
    return arg == NULL && n == info->arguments;
}

int builtin_parts(Kernel *k, Scope *s, Term *t, Builtin *fn, Term **args)
{
    const BuiltinInfo *info;
    Term *head;
    if (t->form != APPLY)
        return 0;
    head = t->as.app.head;
    if (head->form != ATOM || head->as.atom.kind != NAME || is_declared(k, s, head->as.atom.text))
        return 0;
    info = find_builtin(k, head->as.atom.text);
    if (info == NULL || !read_arguments(k, info, t->as.app.first, args))
        return 0;
    *fn = info->fn;
    return 1;
}

Judgement builtin_call(Kernel *k, Scope *s, Position at, Token name, Arg *arg, Value *expected)
{
    const BuiltinInfo *info = find_builtin(k, name.text);
    Term *args[BUILTIN_ARGUMENTS] = {NULL, NULL, NULL, NULL};
    if (info == NULL)
        fault(k, name.at, &unknown_name);
    if (!read_arguments(k, info, arg, args))
        fault(k, at, &finite_args);
    /* `cut M m` is not a term. Only `by` reads it, with builtin_parts. */
    if (info->fn == B_CUT)
        fault(k, name.at, &unknown_name);
    return monoid_call(k, s, at, info->fn, args, expected);
}

int same_schema(Kernel *k, Schema *a, Schema *b)
{
    int same = 0;
    if (a == b)
        return 1;
    if (a == NULL || b == NULL || a->shape != b->shape || a->bound != b->bound)
        return 0;
    enter(k);
    switch (a->shape) {
    case BOX:
        same = a->as.most == b->as.most && same_monoid(k, a->monoid, b->monoid);
        break;
    case CUT:
        same = a->as.most == b->as.most && same_monoid(k, a->monoid, b->monoid) && same_fields(k, a->fields, b->fields);
        break;
    case INDEXED:
        same = count_equal(k, a->count, b->count);
        break;
    case CARRIER:
        same = same_monoid(k, a->monoid, b->monoid);
        break;
    case PRODUCT:
    case TAGGED:
    case MAPPING:
        same = same_schema(k, a->a, b->a) && same_schema(k, a->b, b->b);
        break;
    case OPTIONAL:
    case WORDS:
    case SUBSET:
    case SQUASH:
        same = same_schema(k, a->a, b->a);
        break;
    case SIGMA: {
        Value *x = a->as.family, *y = b->as.family;
        same = same_schema(k, a->a, b->a);
        for (; same && x != NULL && y != NULL; x = x->b, y = y->b) {
            spend(k);
            same = same_schema(k, x->a->literal.schema, y->a->literal.schema);
        }
        break;
    }
    case SINGLE:
    case LOGICAL:
        same = 1;
        break;
    case CELLS:
    case COCELLS:
        same = same_monoid(k, a->monoid, b->monoid) && same_fields(k, a->fields, b->fields);
        break;
    }
    leave(k);
    return same;
}

/* The element below a mark. A mark on squash x has no element. */
static Value *unmarked(Value *v)
{
    return is_operation(v, F_SQUASH) && v->a != NULL ? v->a : v;
}

/* A pair of the two parts of p is p. Thus pairs have eta. */
static Value *join_pair(Kernel *k, Value *a, Value *b)
{
    Value *x = unmarked(a), *y = unmarked(b);
    if (is_operation(x, F_FIRST) && is_operation(y, F_SECOND) && equal(k, x->a, y->a))
        return x->a;
    return node(k, F_PAIR, a, b, NULL);
}

/* A closed element has no variable. Two closed elements that are not equal
   are different. For open elements that is not known. */
int is_closed(Kernel *k, Value *v)
{
    int closed = 0;
    if (v == NULL || v->op == K_LITERAL)
        return 1;
    if (v->op != K_FINITE)
        return 0;
    enter(k);
    switch ((Operation)v->key) {
    case F_PAIR:
    case F_WRAP:
    case F_SEAL:
    case F_NONE:
    case F_SOME:
    case F_LEFT:
    case F_RIGHT:
    case F_NIL:
    case F_CONS:
    case F_BLANK:
    case F_PUT:
    case F_ITEM:
    case F_VOID:
    case F_ONLY:
    case F_UNION:
    case F_OVER:
        closed = is_closed(k, v->a) && is_closed(k, v->b) && is_closed(k, v->c);
        break;
    case F_SQUASH:
        closed = 1;
        break;
    case F_TABLE:
        closed = closed_row(k, v);
        break;
    case F_PART:
    case F_NTH:
    case F_CONCAT:
    case F_PICK:
    case F_SPLIT:
    case F_QUOT:
    case F_MONOID:
    case F_PRESENTATION:
    case F_TIMES:
    case F_FIRST:
    case F_SECOND:
    case F_IMAGE:
    case F_FOLD:
    case F_OPEN:
    case F_STATE:
    case F_ANSWER:
    case F_NEXT:
    case F_GET:
    case F_CHOICE:
    case F_BRANCH:
    case F_MEMBER:
    case F_PLUS:
    case F_SCALE:
    case F_MUL:
    case F_RESIDUE:
    case F_INDEX:
        break;
    }
    leave(k);
    return closed;
}

/* Take the item of a key out of a map, and give the other bindings. A binding
   goes past another one only when both keys are closed and different. Without
   such an item, *item does not change and the map is the result. */
static Value *take_binding(Kernel *k, Value *key, Value *map, Value **item)
{
    Value *rest = map;
    if (!is_operation(map, F_PUT))
        return map;
    enter(k);
    if (equal(k, key, map->a->a)) {
        *item = map->a->b;
        rest = map->b;
    } else if (is_closed(k, key) && is_closed(k, map->a->a)) {
        Value *tail = take_binding(k, key, map->b, item);
        if (*item != NULL)
            rest = node(k, F_PUT, map->a, tail, map->c);
    }
    leave(k);
    return rest;
}

/* The map has more keys than the capacity. Without open, only the closed keys
   count, and the result is a fact. With open, the result says that the map
   can have more keys. A key can occur two times when an open key is between
   the bindings, so the exact number is found only if the first one is too
   large. */
static int exceeds(Kernel *k, Value *map, Value *capacity, int open)
{
    unsigned n = 0, room = bounded(k, capacity->literal.number->digits, CAPACITY_BOUND);
    Value *x, *y;
    for (x = map; is_operation(x, F_PUT); x = x->b) {
        spend(k);
        n += open || is_closed(k, x->a->a);
    }
    if (n <= room)
        return 0;
    for (n = 0, x = map; is_operation(x, F_PUT); x = x->b) {
        spend(k);
        if (open || is_closed(k, x->a->a)) {
            for (y = x->b; is_operation(y, F_PUT) && !equal(k, x->a->a, y->a->a); y = y->b)
                spend(k);
            n += !is_operation(y, F_PUT);
        }
    }
    return n > room;
}

/* A new item replaces the old item of the same key. entry is an F_ITEM. */
static Value *put_binding(Kernel *k, Value *entry, Value *map, Value *capacity)
{
    Value *v, *old = NULL;
    if (is_operation(map, F_OVER))
        return map;
    v = node(k, F_PUT, entry, take_binding(k, entry->a, map, &old), capacity);
    return exceeds(k, v, capacity, 0) ? node(k, F_OVER, NULL, NULL, NULL) : v;
}

/* The whole map stays while it can be F_OVER. After that, a binding of a
   different key goes away. */
static Value *get_binding(Kernel *k, Value *key, Value *map, Value *capacity)
{
    Value *base = map;
    if (is_operation(map, F_OVER))
        return node(k, F_NONE, NULL, NULL, NULL);
    for (; is_operation(base, F_PUT); base = base->b)
        spend(k);
    if (!is_operation(base, F_BLANK) || exceeds(k, map, capacity, 1))
        return node(k, F_GET, key, map, capacity);
    for (; is_operation(map, F_PUT); map = map->b) {
        spend(k);
        if (equal(k, key, map->a->a))
            return node(k, F_SOME, node(k, F_SOME, map->a->b, NULL, NULL), NULL, NULL);
        if (!is_closed(k, key) || !is_closed(k, map->a->a))
            return node(k, F_GET, key, map, capacity);
    }
    return node(k, F_SOME, node(k, F_NONE, NULL, NULL, NULL), NULL, NULL);
}

/* a and b are F_PUT. The order of the bindings is not a part of a map, but
   the capacity is. Without it, two open maps that become different when a
   value replaces a variable are equal. */
static int same_map(Kernel *k, Value *a, Value *b)
{
    Value *item = NULL, *rest;
    if (!equal(k, a->c, b->c))
        return 0;
    rest = take_binding(k, a->a->a, b, &item);
    return item != NULL && equal(k, a->a->b, item) && equal(k, a->b, rest);
}

Value *finite_node(Kernel *k, Operation op, Value *a, Value *b, Value *c)
{
    return node(k, op, a, b, c);
}

/* At a closed index, the branch with that rank. At an open index the split is
   neutral, also when all branches are equal, and its type gives the ends. NULL
   is a rank without a branch. */
static Value *split_value(Kernel *k, Value *index, Value *type, Value *branches)
{
    Value *v;
    if (is_literal(index, L_NUMBER)) {
        Count *number = index->literal.number;
        unsigned rank = number->form == DECIMAL ? bounded(k, number->digits, ALPHABET_BOUND) : ALPHABET_BOUND;
        for (; rank > 0 && branches != NULL; rank--) {
            spend(k);
            branches = branches->b;
        }
        return branches != NULL ? branches->a : NULL;
    }
    v = node(k, F_SPLIT, index, type, branches);
    v->type = type;
    return v;
}

/* An operation stays neutral when no rule applies. Two NULL parts are equal,
   so an operation without a value is an internal error. */
Value *reduce_typed(Kernel *k, Operation op, Value *a, Value *b, Value *c, Value *type)
{
    Value *v = NULL;
    enter(k);
    switch (op) {
    case F_QUOT:
    case F_MONOID:
    case F_PRESENTATION:
    case F_NONE:
    case F_SOME:
    case F_LEFT:
    case F_RIGHT:
    case F_NIL:
    case F_CONS:
    case F_BLANK:
    case F_ITEM:
    case F_BRANCH:
    case F_VOID:
    case F_ONLY:
    case F_OVER:
        v = node(k, op, a, b, c);
        break;
    case F_SQUASH:
        v = a != NULL && is_operation(a, F_SQUASH) ? a : node(k, op, a, NULL, NULL);
        break;
    case F_UNION:
        v = join_sets(k, a, b, c);
        break;
    case F_MEMBER:
        v = set_member(k, a, b, c);
        break;
    case F_CHOICE:
        v = choose(k, a->literal.schema, b, c, type);
        if (v == NULL) {
            v = node(k, op, a, b, c);
            v->type = type;
        }
        break;
    case F_PUT:
        v = put_binding(k, a, b, c);
        break;
    case F_GET:
        v = get_binding(k, a, b, c);
        break;
    case F_TIMES:
        v = multiply(k, a, b, c);
        if (v == NULL)
            v = node(k, op, a, b, c);
        break;
    case F_PAIR:
        v = join_pair(k, a, b);
        break;
    case F_FIRST:
        v = is_operation(a, F_PAIR) ? a->a : node(k, op, a, NULL, NULL);
        break;
    case F_SECOND:
        v = is_operation(a, F_PAIR) ? a->b : node(k, op, a, NULL, NULL);
        break;
    case F_IMAGE:
        v = column_image(k, a->literal.column, b);
        if (v == NULL)
            v = node(k, op, a, b, NULL);
        break;
    case F_WRAP:
        v = is_operation(a, F_FOLD) ? a->a : node(k, op, a, NULL, NULL);
        break;
    case F_FOLD:
        v = is_operation(a, F_WRAP) ? a->a : node(k, op, a, NULL, NULL);
        break;
    case F_SEAL:
        v = is_operation(a, F_OPEN) ? a->a : node(k, op, a, NULL, NULL);
        break;
    case F_OPEN:
        v = is_operation(a, F_SEAL) ? a->a : node(k, op, a, NULL, NULL);
        break;
    case F_STATE:
        v = state_value(k, a->literal.schema, b);
        if (v == NULL)
            v = node(k, op, a, b, NULL);
        break;
    case F_ANSWER:
    case F_NEXT:
        v = column_step(k, op, a->literal.column, b, c);
        if (v == NULL)
            v = node(k, op, a, b, c);
        break;
    case F_PLUS:
    case F_SCALE:
    case F_MUL:
        v = vector_operation(k, op, a, b, c);
        break;
    case F_TABLE:
        v = table_value(k, a, b);
        break;
    case F_NTH:
        v = nth_value(k, a, b, type);
        break;
    case F_CONCAT:
        v = concat_value(k, a, b, c);
        break;
    case F_PICK:
        v = pick_value(k, a, b);
        break;
    case F_SPLIT:
        v = split_value(k, a, b, c);
        break;
    case F_RESIDUE:
        v = residue_value(k, a, b);
        break;
    case F_INDEX:
        v = index_value(k, a, b);
        break;
    case F_PART: /* Only read_row reads this code. */
        break;
    }
    if (v == NULL)
        exhausted(k);
    leave(k);
    return v;
}

Value *reduce_finite(Kernel *k, Operation op, Value *a, Value *b, Value *c)
{
    return reduce_typed(k, op, a, b, c, NULL);
}

static int same_part(Kernel *k, Value *a, Value *b)
{
    return a == b || (a != NULL && b != NULL && equal(k, a, b));
}

static int same_literal(Kernel *k, Value *a, Value *b)
{
    switch ((LiteralKind)a->key) {
    case L_PRESENTATION:
        return same_schema(k, a->literal.schema, b->literal.schema);
    case L_NUMBER:
        return count_equal(k, a->literal.number, b->literal.number);
    case L_MONOID:
        return same_monoid(k, a->literal.monoid, b->literal.monoid);
    case L_COLUMN:
        return same_column(k, a->literal.column, b->literal.column);
    case L_GRID:
        return a->literal.dyadic->n == b->literal.dyadic->n && a->literal.dyadic->scale == b->literal.dyadic->scale;
    }
    return 0;
}

/* Both values are literals or both are operations. */
int finite_equal(Kernel *k, Value *a, Value *b)
{
    if (a->key != b->key)
        return 0;
    if (a->op == K_LITERAL)
        return same_literal(k, a, b);
    if (a->key == F_PUT)
        return same_map(k, a, b);
    if (a->key == F_UNION)
        return same_set(k, a, b);
    if (a->key == F_TABLE)
        return same_row(k, a, b);
    if (a->key == F_SEAL || a->key == F_OPEN)
        return a->a != NULL && b->a != NULL && equal(k, a->a, b->a);
    return same_part(k, a->a, b->a) && same_part(k, a->b, b->b) && same_part(k, a->c, b->c);
}

/* A history of a CUT is an F_SEAL or an atom with a CUT type. An atom of a BOX
   can come here: first of a neutral choice of pairs does not compare the types
   of the second parts. A first, a second or a choice does not store its type.
   It can pass, because same_row and same_empty read the type of its F_OPEN,
   and a BOX has none. This test uses no fuel. */
static int is_history(Value *v)
{
    if (is_atom(v) && v->type != NULL) {
        Schema *p = schema_of(v->type);
        return p != NULL && p->shape == CUT;
    }
    return is_operation(v, F_SEAL) || is_operation(v, F_FIRST) || is_operation(v, F_SECOND) || is_operation(v, F_CHOICE);
}

/* A history has no part but its image, so the two images are compared. The
   image of an atom h is F_OPEN h. */
int same_seal(Kernel *k, Value *a, Value *b)
{
    return is_history(a) && is_history(b) &&
           equal(k, reduce_finite(k, F_OPEN, a, NULL, NULL), reduce_finite(k, F_OPEN, b, NULL, NULL));
}
