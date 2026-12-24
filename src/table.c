/* The signatures of cells and of cocells. Two histories are equal when
   their images in the monoid are equal, so the normal form of a history is
   its image. Two states are equal when no query up to the depth of the
   monoid tells them apart. */
#include "finite.h"
#include <string.h>

enum { FIELD_BOUND = 16, STATES = TABLE_BOUND * TABLE_BOUND, OPEN_RANK = STATES, ABSENT };

static const Fault field_type = {"FIELD_TYPE", "unsupported finite alphabet", "use a finite type with at most 64 elements"};
static const Fault field_missing = {"FIELD_MAP", "missing field table", "give the images after :="};
static const Fault field_count = {"FIELD_MAP", "wrong number of images", "give one image for each index"};
static const Fault field_image = {"FIELD_MAP", "image outside the carrier", "use an element of this monoid"};
static const Fault field_limit = {"FIELD_LIMIT", "signature exceeds 16 fields", "split the signature"};
static const Fault field_duplicate = {"FIELD_DUPLICATE", "duplicate field", "use each field name once"};
static const Fault cell_field = {"CELL_FIELD", "unknown cell", "use a field of this cell signature"};
static const Fault cell_expect = {"CELL_EXPECT", "expected a cell history", "use a checked cell quotient"};
static const Fault field_arrow = {"FIELD_TYPE", "observation without a fixed arrow", "use a fixed arrow A -> B"};
static const Fault field_rows = {"FIELD_MAP", "wrong number of answers", "give an answer and a next state for each state and argument"};
static const Fault field_answer = {"FIELD_MAP", "answer or next state out of range", "use the answer type and the monoid carrier"};
static const Fault cocell_expect = {"COCELL_EXPECT", "expected a behaviour", "use a checked cocell quotient"};
static const Fault query_field = {"OBS_FIELD", "unknown observation", "use a field of this cocell signature"};
const Fault select_index = {"SELECT_INDEX", "invalid index type", "use a finite type with 1 to 64 elements"};
static const Fault select_size = {"SELECT_SIZE", "wrong number of branches", "give one branch for each element of the index type"};
static const Fault select_scope = {"SELECT_SCOPE", "a name after the index of this select uses the index",
    "move a let into each branch; an argument that uses the index has no case split"};
static const Fault query_limit = {"OBS_LIMIT", "observation length is out of range", "use 1 observation or more, up to the depth of the monoid"};

static Column *find_field(Kernel *k, Column *p, Text name)
{
    for (; p != NULL; p = p->rest) {
        spend(k);
        if (same_text(p->name, name))
            return p;
    }
    return NULL;
}

static int same_next(Column *p, Column *q)
{
    if (p->next == NULL || q->next == NULL)
        return p->next == q->next;
    return memcmp(p->next, q->next, p->length) == 0;
}

/* The next states are compared as written, not by their classes. */
int same_column(Kernel *k, Column *p, Column *q)
{
    spend(k);
    return p == q || (same_text(p->name, q->name) && p->width == q->width && p->length == q->length &&
                      same_schema(k, p->domain, q->domain) && same_schema(k, p->range, q->range) &&
                      same_monoid(k, p->monoid, q->monoid) &&
                      memcmp(p->output, q->output, p->length) == 0 && same_next(p, q));
}

int same_fields(Kernel *k, Column *p, Column *q)
{
    while (p != NULL && q != NULL) {
        if (!same_column(k, p, q))
            return 0;
        p = p->rest;
        q = q->rest;
    }
    return p == q;
}

static Schema *alphabet(Kernel *k, Scope *s, Term *t)
{
    Judgement type = formation(k, s, t);
    Schema *p = schema_of(eval(k, type.code, environment(s)));
    if (p == NULL || width(k, without_box(k, t->at, p)) > ALPHABET_BOUND)
        fault(k, t->at, &field_type);
    return p;
}

/* The rows are in the order of the states, and then of the arguments. */
static Column *read_cocell(Kernel *k, Scope *s, Monoid *m, Field *f)
{
    Column *col = finite_space(k, sizeof *col);
    TableEntry *e = f->rows;
    unsigned i, size;
    if (f->type->form != FUNCTION)
        fault(k, f->type->at, &field_arrow);
    col->name = f->name.text;
    col->monoid = m;
    col->domain = alphabet(k, s, f->type->as.pair.left);
    col->range = alphabet(k, s, f->type->as.pair.right);
    col->width = width(k, col->domain);
    col->length = col->width * m->size;
    col->output = finite_space(k, col->length);
    col->next = finite_space(k, col->length);
    size = width(k, col->range);
    for (i = 0; i < col->length && e != NULL; i++) {
        unsigned answer = bounded(k, e->first.text, size);
        unsigned next = bounded(k, e->second.text, m->size);
        spend(k);
        if (answer >= size)
            fault(k, e->first.at, &field_answer);
        if (next >= m->size)
            fault(k, e->second.at, &field_answer);
        col->output[i] = (unsigned char)answer;
        col->next[i] = (unsigned char)next;
        e = e->next;
    }
    if (e != NULL || i != col->length)
        fault(k, f->name.at, &field_rows);
    return col;
}

static Column *read_field(Kernel *k, Scope *s, Monoid *m, Field *f)
{
    Column *col = finite_space(k, sizeof *col);
    TableEntry *e = f->rows;
    unsigned i;
    col->name = f->name.text;
    col->monoid = m;
    col->domain = alphabet(k, s, f->type);
    col->width = width(k, col->domain);
    col->length = col->width;
    col->output = finite_space(k, col->width);
    for (i = 0; i < col->width && e != NULL; i++) {
        unsigned image = bounded(k, e->first.text, m->size - 1);
        spend(k);
        if (image >= m->size)
            fault(k, e->first.at, &field_image);
        col->output[i] = (unsigned char)image;
        e = e->next;
    }
    if (e != NULL || i != col->width)
        fault(k, f->name.at, &field_count);
    return col;
}

/* Start at the unit and multiply by each generator on the right. That is
   sufficient, because the product is associative. The labels are the
   reached elements in the order of the carrier. */
static unsigned reachable(Kernel *k, Schema *p)
{
    unsigned char seen[STATES] = {0}, queue[STATES];
    unsigned input, i, rank = 0, n = 1;
    Monoid *m = p->monoid;
    seen[m->unit] = 1;
    queue[0] = (unsigned char)m->unit;
    for (input = 0; input < n; input++) {
        Column *f;
        for (f = p->fields; f != NULL; f = f->rest) {
            spend(k);
            for (i = 0; i < f->width; i++) {
                unsigned x = multiply_rank(k, m, queue[input], f->output[i]);
                if (!seen[x]) {
                    seen[x] = 1;
                    queue[n++] = (unsigned char)x;
                }
            }
        }
    }
    p->labels = finite_space(k, n);
    for (i = 0; i < m->size; i++) {
        spend(k);
        if (seen[i])
            p->labels[rank++] = (unsigned char)i;
    }
    return n;
}

/* The old classes stand for the queries that are one step shorter. */
static int agrees(Kernel *k, Column *f, unsigned x, unsigned y, const unsigned char *old)
{
    for (; f != NULL; f = f->rest) {
        unsigned i;
        spend(k);
        for (i = 0; i < f->width; i++) {
            unsigned a = x * f->width + i, b = y * f->width + i;
            spend(k);
            if (f->output[a] != f->output[b] || old[f->next[a]] != old[f->next[b]])
                return 0;
        }
    }
    return 1;
}

/* Each round makes the queries one step longer. The first state of a
   class is its representative. */
static unsigned partition(Kernel *k, Schema *p)
{
    unsigned char old[STATES] = {0};
    unsigned n = p->monoid->size, round, i, j, count = 0, rank = 0;
    unsigned char *rep = finite_space(k, n);
    int stable = 0;
    for (round = 0; round < p->monoid->depth && !stable; round++) {
        count = 0;
        for (i = 0; i < n; i++) {
            spend(k);
            for (j = 0; j < i; j++) {
                spend(k);
                if (rep[j] == j && old[j] == old[i] && agrees(k, p->fields, i, j, old))
                    break;
            }
            rep[i] = (unsigned char)j;
            if (i == j)
                count++;
        }
        stable = memcmp(old, rep, n) == 0;
        memcpy(old, rep, n);
    }
    p->representative = rep;
    p->labels = finite_space(k, count);
    for (i = 0; i < n; i++) {
        spend(k);
        if (rep[i] == i)
            p->labels[rank++] = (unsigned char)i;
    }
    return count;
}

static Schema *signature(Kernel *k, Scope *s, Term *t)
{
    Field *f;
    int dual = t->as.quotient.kind == COCELL;
    Schema *p = make_schema(k, dual ? COCELLS : CELLS, NULL, NULL, 0);
    Column **next = &p->fields;
    unsigned n = 0;
    for (f = t->as.quotient.fields; f != NULL; f = f->next) {
        spend(k);
        n++;
        if (n > FIELD_BOUND)
            fault(k, t->at, &field_limit);
        if (!f->mapped)
            fault(k, f->name.at, &field_missing);
    }
    p->monoid = concrete_monoid(k, s, t->as.quotient.monoid);
    for (f = t->as.quotient.fields; f != NULL; f = f->next) {
        if (find_field(k, p->fields, f->name.text) != NULL)
            fault(k, f->name.at, &field_duplicate);
        *next = dual ? read_cocell(k, s, p->monoid, f) : read_field(k, s, p->monoid, f);
        next = &(*next)->rest;
    }
    p->bound = dual ? partition(k, p) : reachable(k, p);
    p->count = natural(k, p->bound);
    return p;
}

Judgement quotient_term(Kernel *k, Scope *s, Term *t)
{
    Judgement j;
    if (t->as.quotient.presentation != NULL) {
        Code *p = check(k, s, t->as.quotient.presentation, presentation_type(k));
        j.code = operation(k, F_QUOT, p, NULL, NULL);
        j.type = universe_value(k, 0);
        return j;
    }
    if (t->form == PRESENT_TERM)
        return known(k, presentation(k, signature(k, s, t)), presentation_type(k));
    return known(k, quotient(k, signature(k, s, t)), universe_value(k, 0));
}

static Code *image_of(Kernel *k, Code *h)
{
    return operation(k, F_FOLD, h, NULL, NULL);
}

static Code *wrap(Kernel *k, Code *image)
{
    return operation(k, F_WRAP, image, NULL, NULL);
}

static Schema *need_cells(Kernel *k, Position at, Value *type)
{
    Schema *p = type != NULL ? schema_of(type) : NULL;
    if (p == NULL || p->shape != CELLS)
        fault(k, at, &cell_expect);
    return p;
}

/* An expected type goes to the term, because empty needs one. */
static Judgement history(Kernel *k, Scope *s, Position at, Term *t, Value *expected)
{
    Judgement j;
    if (expected == NULL) {
        j = infer(k, s, t);
        need_cells(k, at, j.type);
    } else {
        need_cells(k, at, expected);
        j.code = check(k, s, t, expected);
        j.type = expected;
    }
    return j;
}

Judgement push_term(Kernel *k, Scope *s, Term *t, Value *expected)
{
    Token name = t->as.operation.name;
    Judgement h = history(k, s, t->at, t->as.operation.target, expected);
    Schema *p = schema_of(h.type);
    Column *col = find_field(k, p->fields, name.text);
    Value *v = literal(k, L_COLUMN);
    Code *image;
    if (col == NULL)
        fault(k, name.at, &cell_field);
    v->literal.column = col;
    image = check(k, s, t->as.operation.arg, quotient(k, col->domain));
    image = operation(k, F_IMAGE, constant(k, v), image, NULL);
    h.code = wrap(k, product_code(k, p->monoid, image_of(k, h.code), image));
    return h;
}

Judgement empty_term(Kernel *k, Position at, Value *expected)
{
    Schema *p = need_cells(k, at, expected);
    Judgement j;
    j.code = wrap(k, constant(k, monoid_unit(k, p->monoid)));
    j.type = expected;
    return j;
}

Judgement append_term(Kernel *k, Scope *s, Position at, Term **args, Value *expected)
{
    Judgement h = history(k, s, at, args[0], expected);
    Code *next = check(k, s, args[1], h.type);
    h.code = wrap(k, product_code(k, schema_of(h.type)->monoid, image_of(k, h.code), image_of(k, next)));
    return h;
}

Judgement fold_term(Kernel *k, Scope *s, Position at, Term *t)
{
    Judgement h = history(k, s, at, t, NULL);
    h.code = image_of(k, h.code);
    h.type = carrier(k, schema_of(h.type)->monoid);
    return h;
}

Judgement unfold_term(Kernel *k, Scope *s, Position at, Term **args)
{
    Judgement j;
    Code *state, *desc = check(k, s, args[0], presentation_type(k));
    Value *v = eval(k, desc, environment(s));
    Schema *p = is_literal(v, L_PRESENTATION) ? v->literal.schema : NULL;
    if (p == NULL || p->shape != COCELLS)
        fault(k, at, &cocell_expect);
    state = check(k, s, args[1], carrier(k, p->monoid));
    j.code = operation(k, F_STATE, constant(k, v), state, NULL);
    j.type = quotient(k, p);
    return j;
}

/* Each observation but the last one gives a state, and the last one gives
   the answer. */
Judgement observe_term(Kernel *k, Scope *s, Term *t)
{
    Judgement j = infer(k, s, t->as.operation.target);
    Schema *p = schema_of(j.type);
    TableEntry *e;
    unsigned steps = 0;
    if (p == NULL || p->shape != COCELLS)
        fault(k, t->at, &cocell_expect);
    for (e = t->as.operation.entries; e != NULL; e = e->next) {
        spend(k);
        steps++;
        if (steps > p->monoid->depth)
            fault(k, t->at, &query_limit);
    }
    if (steps == 0)
        fault(k, t->at, &query_limit);
    for (e = t->as.operation.entries; e != NULL; e = e->next) {
        Column *col = find_field(k, p->fields, e->first.text);
        Value *v = literal(k, L_COLUMN);
        Code *arg;
        if (col == NULL)
            fault(k, e->first.at, &query_field);
        v->literal.column = col;
        arg = check(k, s, e->arg, quotient(k, col->domain));
        j.code = operation(k, e->next != NULL ? F_NEXT : F_ANSWER, constant(k, v), j.code, arg);
        j.type = quotient(k, col->range);
    }
    return j;
}

/* A bound variable has its own key, so it is never the variable of the key. */
static int mentions(Kernel *k, Code *e, unsigned key)
{
    int found;
    if (e == NULL)
        return 0;
    enter(k);
    if (e->op == K_VAR)
        found = e->key == key;
    else
        found = mentions(k, e->a, key) || mentions(k, e->b, key) || mentions(k, e->c, key);
    leave(k);
    return found;
}

/* The scope of a variable that has no definition, or NULL. */
static Scope *open_variable(Kernel *k, Scope *s, Code *e)
{
    if (e->op != K_VAR)
        return NULL;
    for (; s != NULL && s->env->key != e->key; s = s->outer)
        spend(k);
    return s != NULL && s->definition == NULL ? s : NULL;
}

/* A path between elements of a finite type, by the cases of a variable i of a
   type Fin n. Branch j has the type at i = j, and there i is a let with the
   value j. The number of branches is compared with n: without a branch, its case
   has no proof. A name after i keeps its value at the open i, so its type and
   its definition must not use i. All these tests are before the first branch. */
static Judgement split_term(Kernel *k, Scope *s, Term *t, Judgement j, Value *expected)
{
    Schema *p = schema_of(j.type);
    Scope *own = open_variable(k, s, j.code), *inner;
    TableEntry *e;
    Value *member;
    Code *type, *branches = NULL, **tail = &branches;
    unsigned n, count = 0;
    if (own == NULL || p == NULL || p->shape != INDEXED || p->count->form != DECIMAL)
        fault(k, t->at, &type_mismatch);
    n = width(k, p);
    if (n == 0 || n > ALPHABET_BOUND)
        fault(k, t->as.operation.target->at, &select_index);
    for (e = t->as.operation.entries; e != NULL; e = e->next) {
        spend(k);
        count++;
    }
    if (count != n)
        fault(k, t->at, &select_size);
    member = apply(k, expected->a, fresh(k, &k->interval));
    if (schema_of(member) == NULL || !equal(k, member, apply(k, expected->a, &k->zero)))
        fault(k, t->at, &type_mismatch);
    for (inner = s; inner != own; inner = inner->outer) {
        spend(k);
        if (mentions(k, inner->domain, j.code->key) || mentions(k, inner->definition, j.code->key))
            fault(k, t->at, &select_scope);
    }
    type = quote(k, expected);
    count = 0;
    for (e = t->as.operation.entries; e != NULL; e = e->next) {
        Value *rank = number_value(k, natural(k, count));
        Value *goal = eval(k, type, extend(k, environment(s), j.code->key, rank));
        Scope *local = bind_local(k, s, own->name, own->domain, own->type, constant(k, rank));
        Code *x = check(k, local, e->arg, goal);
        x = binder_code(k, K_LET, local->env->key, constant(k, rank), x);
        *tail = operation(k, F_BRANCH, x, NULL, NULL);
        tail = &(*tail)->b;
        count++;
    }
    j.code = operation(k, F_SPLIT, j.code, type, branches);
    j.type = expected;
    return j;
}

/* Without an expected type, the first branch gives it. The interval is not
   permitted: its normal form has no rule for a neutral choice. In a universe
   each branch is a finite type, and the choice is one of presentations. For an
   expected path type, see split_term. */
Judgement select_term(Kernel *k, Scope *s, Term *t, Value *expected)
{
    Term *target = t->as.operation.target;
    Judgement j = infer(k, s, target);
    Schema *p = schema_of(j.type);
    TableEntry *e = t->as.operation.entries;
    Code *branches = NULL, **tail = &branches;
    unsigned n;
    if (expected != NULL && expected->op == K_PATH)
        return split_term(k, s, t, j, expected);
    n = p != NULL ? width(k, without_box(k, target->at, p)) : 0;
    if (n == 0 || n > ALPHABET_BOUND)
        fault(k, target->at, &select_index);
    for (; e != NULL && n > 0; e = e->next, n--) {
        Code *x;
        spend(k);
        if (expected == NULL) {
            Judgement first = infer(k, s, e->arg);
            expected = first.type;
            x = first.code;
        } else {
            x = check(k, s, e->arg, expected);
        }
        if (expected->op == K_TYPE) {
            Schema *q = schema_of(eval(k, x, environment(s)));
            if (q == NULL)
                fault(k, e->arg->at, &type_mismatch);
            x = constant(k, presentation(k, without_box(k, e->arg->at, q)));
        } else if (!is_operation(expected, F_QUOT)) {
            fault(k, e->arg->at, &type_mismatch);
        }
        *tail = operation(k, F_BRANCH, x, NULL, NULL);
        tail = &(*tail)->b;
    }
    if (e != NULL || n > 0)
        fault(k, t->at, &select_size);
    j.code = operation(k, F_CHOICE, constant(k, presentation(k, p)), j.code, branches);
    if (expected->op == K_TYPE)
        j.code = operation(k, F_QUOT, j.code, NULL, NULL);
    else {
        Schema *result = schema_of(expected);
        if (result != NULL && result->count->form == OPAQUE)
            j.code->result_type = expected;
    }
    j.type = expected;
    return j;
}

static unsigned rank_value(Kernel *k, Schema *p, Value *v);

/* The rank of a key in a map, or of an element in a set, that is present. A
   set has one item for each element. ABSENT is not a rank. */
static unsigned rank_item(Kernel *k, Schema *p, Value *found)
{
    if (!is_operation(found, F_SOME))
        return OPEN_RANK;
    if (p->shape == SUBSET)
        return bounded(k, found->a->literal.number->digits, 1) == 1 ? 0 : ABSENT;
    if (is_operation(found->a, F_NONE))
        return ABSENT;
    return is_operation(found->a, F_SOME) ? rank_value(k, p->b, found->a->a) : OPEN_RANK;
}

/* The first key changes fastest. A map with key i comes after each map with
   lower keys only, and then its item is the next digit. The overflow element
   is last. A type without keys, items or room has only two elements. */
static unsigned rank_store(Kernel *k, Schema *p, Value *v)
{
    int set = p->shape == SUBSET;
    unsigned i = width(k, p->a), items = set ? 1 : width(k, p->b), room = p->bound, rank = 0;
    Value *capacity;
    if (is_operation(v, F_OVER))
        return width(k, p) - 1;
    if (i == 0 || items == 0 || room == 0)
        return is_operation(v, set ? F_VOID : F_BLANK) ? 0 : OPEN_RANK;
    capacity = capacity_value(k, p);
    while (i > 0) {
        unsigned x;
        i--;
        spend(k);
        x = rank_item(k, p, reduce_finite(k, set ? F_MEMBER : F_GET, element(k, p->a, i), v, capacity));
        if (x == OPEN_RANK)
            return OPEN_RANK;
        if (x != ABSENT) {
            rank += map_count(k, i, items, room) + x * map_count(k, i, items, room - 1);
            room--;
        }
    }
    return rank;
}

/* The type has at most ALPHABET_BOUND elements. An open element has the
   rank OPEN_RANK. */
static unsigned rank_value(Kernel *k, Schema *p, Value *v)
{
    unsigned x, y, rank = OPEN_RANK;
    enter(k);
    switch (p->shape) {
    case INDEXED:
    case CARRIER:
        if (is_literal(v, L_NUMBER))
            rank = bounded(k, v->literal.number->digits, ALPHABET_BOUND);
        break;
    case PRODUCT:
        if (is_operation(v, F_PAIR)) {
            x = rank_value(k, p->a, v->a);
            y = rank_value(k, p->b, v->b);
            if (x != OPEN_RANK && y != OPEN_RANK)
                rank = x * width(k, p->b) + y;
        }
        break;
    case CELLS:
        if (is_operation(v, F_WRAP)) {
            x = element_rank(k, p->monoid, v->a);
            for (y = 0; x < p->monoid->size && y < p->bound; y++) {
                spend(k);
                if (p->labels[y] == x)
                    rank = y;
            }
        }
        break;
    case COCELLS:
        if (is_literal(v, L_NUMBER)) {
            x = bounded(k, v->literal.number->digits, STATES);
            for (y = 0; y < p->bound; y++) {
                spend(k);
                if (p->labels[y] == x)
                    rank = y;
            }
        }
        break;
    case SINGLE:
    case LOGICAL:
        if (is_literal(v, L_NUMBER))
            rank = bounded(k, v->literal.number->digits, 1);
        break;
    case OPTIONAL:
        if (is_operation(v, F_NONE))
            rank = 0;
        else if (is_operation(v, F_SOME) && (x = rank_value(k, p->a, v->a)) != OPEN_RANK)
            rank = 1 + x;
        break;
    case TAGGED:
        if (is_operation(v, F_LEFT))
            rank = rank_value(k, p->a, v->a);
        else if (is_operation(v, F_RIGHT) && (y = rank_value(k, p->b, v->a)) != OPEN_RANK)
            rank = width(k, p->a) + y;
        break;
    case WORDS:
        if (is_operation(v, F_NIL)) {
            rank = 0;
        } else if (is_operation(v, F_CONS)) {
            x = rank_value(k, p->a, v->a);
            y = rank_value(k, tail_schema(k, p), v->b);
            if (x != OPEN_RANK && y != OPEN_RANK)
                rank = 1 + x + width(k, p->a) * y;
        }
        break;
    case MAPPING:
    case SUBSET:
        rank = rank_store(k, p, v);
        break;
    case SIGMA:
        if (is_operation(v, F_PAIR) && (x = rank_value(k, p->a, v->a)) != OPEN_RANK) {
            Value *b = p->as.family;
            unsigned before = 0;
            for (; x > 0; x--) {
                spend(k);
                before += width(k, b->a->literal.schema);
                b = b->b;
            }
            y = rank_value(k, b->a->literal.schema, v->b);
            if (y != OPEN_RANK)
                rank = before + y;
        }
        break;
    case SQUASH:
    case BOX:
        break;
    }
    /* A type with one element has eta. */
    if (rank == OPEN_RANK && width(k, p) == 1)
        rank = 0;
    leave(k);
    return rank;
}

/* At an open index, equal branches give that branch, and a choice of present
   values is present. NULL is a neutral choice. */
Value *choose(Kernel *k, Schema *p, Value *index, Value *branches, Value *type)
{
    unsigned rank = rank_value(k, p, index);
    Value *b, *items = NULL, **tail = &items;
    int same = 1;
    if (rank != OPEN_RANK) {
        for (; rank > 0; rank--) {
            spend(k);
            branches = branches->b;
        }
        return branches->a;
    }
    for (b = branches->b; b != NULL && same; b = b->b) {
        spend(k);
        same = equal(k, b->a, branches->a);
    }
    if (same)
        return branches->a;
    for (b = branches; b != NULL && is_operation(b->a, F_SOME); b = b->b) {
        spend(k);
        *tail = reduce_finite(k, F_BRANCH, b->a->a, NULL, NULL);
        tail = &(*tail)->b;
    }
    if (b != NULL)
        return NULL;
    /* Moving the choice inside some also moves it to the item type. */
    if (type != NULL) {
        Schema *result = schema_of(type);
        if (result == NULL || result->shape != OPTIONAL)
            exhausted(k);
        type = quotient(k, result->a);
    }
    return reduce_finite(k, F_SOME, reduce_typed(k, F_CHOICE, presentation(k, p), index, items, type), NULL, NULL);
}

/* The element with a rank. It is the inverse of rank_value. */
Value *element(Kernel *k, Schema *p, unsigned rank)
{
    Value *v = NULL;
    unsigned n;
    enter(k);
    switch (p->shape) {
    case SIGMA: {
        Value *b = p->as.family;
        unsigned i = 0;
        while (rank >= (n = width(k, b->a->literal.schema))) {
            spend(k);
            rank -= n;
            b = b->b;
            i++;
        }
        v = reduce_finite(k, F_PAIR, element(k, p->a, i), element(k, b->a->literal.schema, rank), NULL);
        break;
    }
    case SQUASH:
        v = reduce_finite(k, F_SQUASH, NULL, NULL, NULL);
        break;
    case BOX:
        exhausted(k);
        break;
    case INDEXED:
    case CARRIER:
        v = number_value(k, natural(k, rank));
        break;
    case PRODUCT:
        n = width(k, p->b);
        v = reduce_finite(k, F_PAIR, element(k, p->a, rank / n), element(k, p->b, rank % n), NULL);
        break;
    case CELLS:
        v = reduce_finite(k, F_WRAP, monoid_element(k, p->monoid, p->labels[rank]), NULL, NULL);
        break;
    case COCELLS:
        v = number_value(k, natural(k, p->labels[rank]));
        break;
    case SINGLE:
    case LOGICAL:
        v = number_value(k, natural(k, rank));
        break;
    case OPTIONAL:
        v = rank == 0 ? reduce_finite(k, F_NONE, NULL, NULL, NULL)
                      : reduce_finite(k, F_SOME, element(k, p->a, rank - 1), NULL, NULL);
        break;
    case TAGGED:
        n = width(k, p->a);
        v = rank < n ? reduce_finite(k, F_LEFT, element(k, p->a, rank), NULL, NULL)
                     : reduce_finite(k, F_RIGHT, element(k, p->b, rank - n), NULL, NULL);
        break;
    case WORDS:
        n = width(k, p->a);
        v = rank == 0 ? reduce_finite(k, F_NIL, NULL, NULL, NULL)
                      : reduce_finite(k, F_CONS, element(k, p->a, (rank - 1) % n), element(k, tail_schema(k, p), (rank - 1) / n), NULL);
        break;
    case SUBSET:
    case MAPPING: {
        int set = p->shape == SUBSET;
        unsigned i = width(k, p->a), items = set ? 1 : width(k, p->b), room = p->bound;
        Value *capacity = capacity_value(k, p);
        if (rank + 1 == width(k, p)) {
            v = reduce_finite(k, F_OVER, NULL, NULL, NULL);
            break;
        }
        v = reduce_finite(k, set ? F_VOID : F_BLANK, NULL, NULL, NULL);
        while (rank > 0) {
            spend(k);
            i--;
            n = map_count(k, i, items, room);
            if (rank >= n) {
                Value *key = element(k, p->a, i);
                rank -= n;
                room--;
                n = map_count(k, i, items, room);
                v = set ? reduce_finite(k, F_UNION, reduce_finite(k, F_ONLY, key, NULL, NULL), v, capacity)
                        : reduce_finite(k, F_PUT, reduce_finite(k, F_ITEM, key, element(k, p->b, rank / n), NULL), v, capacity);
                rank %= n;
            }
        }
        break;
    }
    }
    leave(k);
    return v;
}

/* With one class, the state of an open element is known. NULL is a neutral
   state. */
Value *state_value(Kernel *k, Schema *p, Value *v)
{
    unsigned rank = p->bound == 1 ? 0 : element_rank(k, p->monoid, v);
    return rank < p->monoid->size ? number_value(k, natural(k, p->representative[rank])) : NULL;
}

/* An open state or argument leaves a rectangle of rows. The result is known
   when all these rows agree. NULL is a neutral result. */
Value *column_step(Kernel *k, Operation op, Column *col, Value *state, Value *arg)
{
    unsigned char *rows = op == F_NEXT ? col->next : col->output;
    unsigned start = 0, end = col->length, stride = 1, i;
    unsigned rank = rank_value(k, col->domain, arg);
    if (is_literal(state, L_NUMBER)) {
        start = bounded(k, state->literal.number->digits, STATES) * col->width;
        end = start + col->width;
    }
    if (rank != OPEN_RANK) {
        start += rank;
        stride = col->width;
    }
    if (start >= end || end > col->length)
        return NULL;
    for (i = start + stride; i < end; i += stride) {
        spend(k);
        if (rows[i] != rows[start])
            return NULL;
    }
    return op == F_NEXT ? number_value(k, natural(k, rows[start])) : element(k, col->range, rows[start]);
}

/* If all images are equal, the image of an open element is known. NULL is
   a neutral image. */
Value *column_image(Kernel *k, Column *col, Value *v)
{
    unsigned i, rank = rank_value(k, col->domain, v);
    if (rank == OPEN_RANK && col->width > 0) {
        rank = 0;
        for (i = 1; i < col->width; i++) {
            spend(k);
            if (col->output[i] != col->output[0])
                rank = OPEN_RANK;
        }
    }
    return rank < col->width ? monoid_element(k, col->monoid, col->output[rank]) : NULL;
}
