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
static const Fault field_function = {"FIELD_MAP", "a cell of a cut has no image function", "give a function to a box after :="};
static const Fault cut_expect = {"CUT_EXPECT", "a grid needs a cut", "use by (cut M m)"};
static const Fault mod_cut = {"CUT_EXPECT", "a cell with a function needs a cut on a grid", "use by (cut M m) with a grid M"};
static const Fault image_open = {"IMAGE_OPEN", "the image of a cell uses a local name", "use a closed function"};
const Fault cut_values = {"NOT_YET", "this use of a cut quotient has no checker", "do not use a cut quotient in a presentation or as the type of a select"};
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

/* A cell of a CUT without an image is an internal error, so two absent images
   are never equal. */
Value *cell_image(Kernel *k, Column *col)
{
    Value *image;
    if (col->range == NULL || col->range->shape != BOX)
        return NULL;
    image = ((CutCell *)col)->image;
    if (image == NULL)
        exhausted(k);
    return image;
}

/* The next states are compared as written, not by their classes. The images of
   two cells of a CUT are compared as functions on the same domain. */
int same_column(Kernel *k, Column *p, Column *q)
{
    Value *x, *y;
    spend(k);
    if (p == q)
        return 1;
    if (!same_text(p->name, q->name) || p->width != q->width || p->length != q->length ||
        !same_schema(k, p->domain, q->domain) || !same_schema(k, p->range, q->range) ||
        !same_monoid(k, p->monoid, q->monoid))
        return 0;
    x = cell_image(k, p);
    y = cell_image(k, q);
    if (x != NULL || y != NULL)
        return x != NULL && y != NULL && equal(k, x, y);
    return memcmp(p->output, q->output, p->length) == 0 && same_next(p, q);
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

/* The domain can be each finite type, also one that holds a BOX or a CUT. The
   function gives its own type, and the bound of the cell is in that type. The
   image is closed when its normal form has no variable of the scope. */
static Column *read_image(Kernel *k, Scope *s, Monoid *m, Field *f)
{
    CutCell *cell = finite_space(k, sizeof *cell);
    Column *col = &cell->column;
    Judgement type = formation(k, s, f->type), j;
    Code *normal;
    col->name = f->name.text;
    col->monoid = m;
    col->domain = schema_of(eval(k, type.code, environment(s)));
    if (col->domain == NULL)
        fault(k, f->type->at, &type_mismatch);
    j = infer(k, s, f->image);
    if (j.type->op != K_PI || !equal(k, j.type->a, quotient(k, col->domain)))
        fault(k, f->image->at, &type_mismatch);
    col->range = schema_of(apply(k, j.type, fresh(k, j.type->a)));
    if (col->range == NULL || col->range->shape != BOX || !same_monoid(k, col->range->monoid, m))
        fault(k, f->image->at, &type_mismatch);
    cell->image = eval(k, j.code, environment(s));
    normal = quote(k, cell->image);
    /* A size is a numeral, so it is not an open variable. */
    for (; s != NULL; s = s->outer) {
        spend(k);
        if (!is_size_entry(s) && mentions(k, normal, s->env->key))
            fault(k, f->image->at, &image_open);
    }
    return col;
}

/* The type `quot (cell {..}) by (cut M m)`. The arguments are M and m. */
static Schema *cut_signature(Kernel *k, Scope *s, Term *t, Term **args)
{
    Schema *p = make_schema(k, CUT, NULL, NULL, 0);
    Column **next = &p->fields;
    Field *f;
    p->monoid = grid_monoid(k, s, args[0]);
    p->as.most = size_term(k, s, args[1]);
    for (f = t->as.quotient.fields; f != NULL; f = f->next) {
        if (find_field(k, p->fields, f->name.text) != NULL)
            fault(k, f->name.at, &field_duplicate);
        if (f->image == NULL)
            fault(k, f->name.at, &field_function);
        *next = read_image(k, s, p->monoid, f);
        next = &(*next)->rest;
    }
    return p;
}

/* A cell with a function needs `cut`. A checked table needs rows. */
static void refuse_image(Kernel *k, Scope *s, Term *monoid, Field *f)
{
    Value *v = eval(k, check(k, s, monoid, monoid_type(k)), environment(s));
    if (is_literal(v, L_MONOID) && by_rule(v->literal.monoid))
        fault(k, monoid->at, on_modulus(v->literal.monoid) ? &mod_cut : &cut_expect);
    concrete_monoid(k, s, monoid);
    fault(k, f->name.at, &field_missing);
}

static Schema *signature(Kernel *k, Scope *s, Term *t)
{
    Field *f;
    Builtin fn;
    Term *args[BUILTIN_ARGUMENTS] = {NULL, NULL, NULL, NULL};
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
    if (!dual && builtin_parts(k, s, t->as.quotient.monoid, &fn, args) && fn == B_CUT)
        return cut_signature(k, s, t, args);
    for (f = t->as.quotient.fields; f != NULL; f = f->next) {
        if (f->image != NULL)
            refuse_image(k, s, t->as.quotient.monoid, f);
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
    Schema *made;
    if (t->as.quotient.presentation != NULL) {
        Code *p = check(k, s, t->as.quotient.presentation, presentation_type(k));
        j.code = operation(k, F_QUOT, p, NULL, NULL);
        j.type = universe_value(k, 0);
        return j;
    }
    made = signature(k, s, t);
    if (t->form == PRESENT_TERM && made->shape == CUT)
        fault(k, t->at, &cut_values);
    if (t->form == PRESENT_TERM)
        return known(k, presentation(k, made), presentation_type(k));
    return known(k, quotient(k, made), universe_value(k, 0));
}

static Code *image_of(Kernel *k, Code *h)
{
    return operation(k, F_FOLD, h, NULL, NULL);
}

static Code *wrap(Kernel *k, Code *image)
{
    return operation(k, F_WRAP, image, NULL, NULL);
}

/* empty and fold read the histories of a CELLS and of a CUT. */
static Schema *need_history(Kernel *k, Position at, Value *type)
{
    Schema *p = type != NULL ? schema_of(type) : NULL;
    if (p == NULL || (p->shape != CELLS && p->shape != CUT))
        fault(k, at, &cell_expect);
    return p;
}

static Column *need_field(Kernel *k, Schema *p, Token name)
{
    Column *col = find_field(k, p->fields, name.text);
    if (col == NULL)
        fault(k, name.at, &cell_field);
    return col;
}

/* The same quotient with another bound. */
Value *cut_of(Kernel *k, Schema *p, uint64_t most)
{
    Schema *q = make_schema(k, CUT, NULL, NULL, 0);
    q->monoid = p->monoid;
    q->fields = p->fields;
    q->as.most = most;
    return quotient(k, q);
}

/* The bound of a history of the quotient p, or a fault at the position for a
   history with another monoid, other cells or the same cells in another order. */
uint64_t cut_most(Kernel *k, Position at, Schema *p, Value *type)
{
    Schema *q = schema_of(type);
    if (q == NULL || q->shape != CUT)
        fault(k, at, &type_mismatch);
    require_type(k, at, type, cut_of(k, p, q->as.most));
    return q->as.most;
}

/* The bound of the result is the bound of the old history and the bound of the
   cell. Without a code, h has the expected type of the result, and the old
   history is checked at the rest of the bound. Thus empty has a type there. The
   image is a closed function, so it is correct in each scope. */
static Judgement push_cut(Kernel *k, Scope *s, Term *t, Judgement h)
{
    Schema *p = schema_of(h.type);
    Column *col = need_field(k, p, t->as.operation.name);
    uint64_t most = col->range->as.most;
    Code *image;
    if (h.code != NULL) {
        h.type = cut_of(k, p, sum_bound(k, t->at, p->as.most, most));
    } else {
        if (p->as.most < most)
            fault(k, t->at, &type_mismatch);
        h.code = check(k, s, t->as.operation.target, cut_of(k, p, p->as.most - most));
    }
    image = check(k, s, t->as.operation.arg, quotient(k, col->domain));
    image = code(k, K_APP, quote(k, cell_image(k, col)), image);
    h.code = sum_code(k, p->monoid, image, operation(k, F_OPEN, h.code, NULL, NULL));
    h.code = operation(k, F_SEAL, h.code, NULL, NULL);
    return h;
}

Judgement push_term(Kernel *k, Scope *s, Term *t, Value *expected)
{
    Judgement h = {NULL, expected};
    Schema *p;
    Column *col;
    Value *v = literal(k, L_COLUMN);
    Code *image;
    if (expected == NULL)
        h = infer(k, s, t->as.operation.target);
    p = need_history(k, t->at, h.type);
    if (p->shape == CUT)
        return push_cut(k, s, t, h);
    if (expected != NULL)
        h.code = check(k, s, t->as.operation.target, expected);
    col = need_field(k, p, t->as.operation.name);
    v->literal.column = col;
    image = check(k, s, t->as.operation.arg, quotient(k, col->domain));
    image = operation(k, F_IMAGE, constant(k, v), image, NULL);
    h.code = wrap(k, product_code(k, p->monoid, image_of(k, h.code), image));
    return h;
}

Judgement empty_term(Kernel *k, Position at, Value *expected)
{
    Schema *p = need_history(k, at, expected);
    Judgement j;
    if (p->shape == CUT)
        j.code = operation(k, F_SEAL, constant(k, zero_value(k, p->monoid)), NULL, NULL);
    else
        j.code = wrap(k, constant(k, monoid_unit(k, p->monoid)));
    j.type = expected;
    return j;
}

/* A program can declare its own empty, and that name comes first. */
static int is_empty(Kernel *k, Scope *s, Term *t)
{
    Text empty = {"empty", 5};
    return t->form == ATOM && t->as.atom.kind == NAME && same_text(t->as.atom.text, empty)
        && !is_declared(k, s, empty);
}

/* True when infer gives this history a type. The bound of empty and of widen
   comes from the expected type. The test reads the text, because a fault ends
   the check. */
static int has_bound(Kernel *k, Scope *s, Term *t)
{
    Term *args[BUILTIN_ARGUMENTS] = {NULL, NULL, NULL, NULL};
    Builtin fn = B_ONE;
    int found = 1;
    enter(k);
    spend(k);
    if (t->form == LET_TERM) {
        /* Only names matter here. A local empty or widen hides the built-in. */
        Env env = {0};
        Scope local = {.outer = s, .name = t->as.local.name, .env = &env};
        found = has_bound(k, &local, t->as.local.body);
    } else if (t->form == PUSH_TERM)
        found = has_bound(k, s, t->as.operation.target);
    else if (is_empty(k, s, t))
        found = 0;
    else if (builtin_parts(k, s, t, &fn, args)) {
        switch (fn) {
        case B_WIDEN:
            found = 0;
            break;
        case B_REPEAT:
            found = has_bound(k, s, args[1]);
            break;
        case B_APPEND:
            found = has_bound(k, s, args[0]) && has_bound(k, s, args[1]);
            break;
        default:
            break;
        }
    }
    leave(k);
    return found;
}

/* The bound of the result is the sum of the bounds. Without a code, h has the
   expected type of the result: one part gives its own bound, and the other part
   is checked at the rest. Thus empty and widen have a type there. */
static Judgement append_cut(Kernel *k, Scope *s, Position at, Term **args, Judgement h)
{
    Schema *p = schema_of(h.type);
    Code *part[2] = {h.code, NULL};
    Judgement own;
    uint64_t most;
    unsigned i = 1;
    if (h.code == NULL) {
        i = has_bound(k, s, args[0]) ? 0 : 1;
        if (i == 1 && !has_bound(k, s, args[1]))
            fault(k, at, &type_mismatch);
    }
    own = infer(k, s, args[i]);
    most = cut_most(k, args[i]->at, p, own.type);
    part[i] = own.code;
    if (h.code != NULL) {
        h.type = cut_of(k, p, sum_bound(k, at, p->as.most, most));
    } else {
        if (p->as.most < most)
            fault(k, at, &type_mismatch);
        part[1 - i] = check(k, s, args[1 - i], cut_of(k, p, p->as.most - most));
    }
    part[0] = operation(k, F_OPEN, part[0], NULL, NULL);
    part[1] = operation(k, F_OPEN, part[1], NULL, NULL);
    h.code = operation(k, F_SEAL, sum_code(k, p->monoid, part[0], part[1]), NULL, NULL);
    return h;
}

Judgement append_term(Kernel *k, Scope *s, Position at, Term **args, Value *expected)
{
    Judgement h = {NULL, expected};
    Code *next;
    if (expected == NULL)
        h = infer(k, s, args[0]);
    if (need_history(k, at, h.type)->shape == CUT)
        return append_cut(k, s, at, args, h);
    if (expected != NULL)
        h.code = check(k, s, args[0], expected);
    next = check(k, s, args[1], h.type);
    h.code = wrap(k, product_code(k, schema_of(h.type)->monoid, image_of(k, h.code), image_of(k, next)));
    return h;
}

Judgement fold_term(Kernel *k, Scope *s, Position at, Term *t)
{
    Judgement h = infer(k, s, t);
    Schema *p = need_history(k, at, h.type);
    if (p->shape == CUT) {
        h.code = operation(k, F_OPEN, h.code, NULL, NULL);
        h.type = box_of(k, p->monoid, p->as.most);
    } else {
        h.code = image_of(k, h.code);
        h.type = carrier(k, p->monoid);
    }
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
int mentions(Kernel *k, Code *e, unsigned key)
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
    for (; s != NULL && !is_size_entry(s) && s->env->key != e->key; s = s->outer)
        spend(k);
    return s != NULL && !is_size_entry(s) && s->definition == NULL ? s : NULL;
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
    if (schema_of(member)->shape == CUT)
        fault(k, t->at, &cut_values);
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
        if (result != NULL && result->shape == CUT)
            fault(k, t->at, &cut_values);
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
    case CUT:
        break;
    }
    /* A type with one element has eta. */
    if (rank == OPEN_RANK && width(k, p) == 1)
        rank = 0;
    leave(k);
    return rank;
}

/* select_term checks every branch. Once the index is known, only the chosen
   branch needs a value. An open index still needs all the values for choose. */
Code *selected_branch(Kernel *k, Schema *p, Value *index, Code *branches)
{
    unsigned rank = rank_value(k, p, index);
    if (rank == OPEN_RANK)
        return NULL;
    for (; branches != NULL && branches->op == K_FINITE && branches->key == F_BRANCH; branches = branches->b) {
        spend(k);
        if (rank == 0)
            return branches->a;
        rank--;
    }
    return NULL;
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
    case CUT:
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
