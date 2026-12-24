/* The checker for items, functions and universes. A refusal goes back to
   check_file with longjmp. No name and no count is published before its
   item is checked and evaluated. */
#include "finite.h"
#include <string.h>
#include "store.h"

const Fault unknown_name = {"NAME_UNKNOWN", "unknown name", "use a local name or an earlier declaration"};
static const Fault duplicate_name = {"NAME_DUPLICATE", "duplicate declaration", "choose a new top level name"};
static const Fault kernel_limit = {"CHECK_FUEL", "kernel limit reached", "simplify the item or split the work"};
static const Fault total_limit = {"CHECK_FUEL", "fuel for the whole check used", "check fewer or smaller declarations; imported files count too"};
static const Fault level_range = {"LEVEL_RANGE", "universe level exceeds 65535", "use a level from 0 to 65535"};
static const Fault interval_end = {"INTERVAL_END", "invalid interval end", "use 0 or 1"};
const Fault type_mismatch = {"TYPE_MISMATCH", "type mismatch", "check the annotation and the argument types"};
static const Fault type_expect = {"TYPE_EXPECT", "expected a type", "use a term whose type is a universe"};
static const Fault not_function = {"NOT_FUNCTION", "expected a function", "apply a term with a Pi type"};
static const Fault law_type = {"LAW_TYPE", "expected a path for a law", "give a Path or PathP type"};
static const Fault contract_type = {"LAW_TYPE", "expected a path for a contract", "give a Path or PathP type"};
static const Fault number_expect = {"NUMBER_EXPECT", "a number needs an expected type", "use it where Fin n is expected; 0 and 1 are also the ends of I"};
static const Fault later_trunc = {"NOT_YET", "this level has no checker", "use trunc -1 A; other levels arrive in S19; see docs/PLAN.md"};
static const Fault later_reference = {"NOT_YET", "a qualified name or a hash has no checker", "import the item and use its name"};

void fault(Kernel *k, Position at, const Fault *why)
{
    k->unit->file->error.fault = why;
    k->unit->file->error.def = k->item;
    k->unit->file->error.at = at;
    longjmp(k->stop, 1);
}

void exhausted(Kernel *k)
{
    fault(k, k->start, &kernel_limit);
}

/* Only this function gives fuel. What the last item left goes back first,
   so fuel and rest are together the part of the total that is not spent. */
void refuel(Kernel *k)
{
    k->rest += k->fuel;
    k->empty = k->rest < ITEM_FUEL ? &total_limit : &kernel_limit;
    k->fuel = k->rest < ITEM_FUEL ? k->rest : ITEM_FUEL;
    k->rest -= k->fuel;
}

void charge(Kernel *k, unsigned units)
{
    if (units > k->fuel)
        fault(k, k->start, k->empty);
    k->fuel -= units;
}

void spend(Kernel *k)
{
    charge(k, 1);
}

void enter(Kernel *k)
{
    spend(k);
    if (k->depth == CHECK_DEPTH)
        exhausted(k);
    k->depth++;
}

void leave(Kernel *k)
{
    k->depth--;
}

Cell *cell(Kernel *k)
{
    Cell *c;
    spend(k);
    if (k->used == FILE_CELLS)
        exhausted(k);
    c = &k->cells[k->used++];
    memset(c, 0, sizeof *c);
    return c;
}

/* The token has only digits. A value above max is a fault. */
static unsigned number(Kernel *k, Position at, Text digits, unsigned max, const Fault *above)
{
    unsigned n = bounded(k, digits, max);
    if (n > max)
        fault(k, at, above);
    return n;
}

Value *end_value(Kernel *k, Token token)
{
    return number(k, token.at, token.text, 1, &interval_end) == 1 ? &k->one : &k->zero;
}

int same_text(Text a, Text b)
{
    return a.len == b.len && memcmp(a.data, b.data, a.len) == 0;
}

size_t name_bucket(Text name)
{
    size_t i;
    unsigned hash = 0;
    for (i = 0; i < name.len; i++)
        hash = hash * 33u + (unsigned char)name.data[i];
    return hash % NAME_BUCKETS;
}

Global **global_slot(Kernel *k, Unit *unit, Text name)
{
    Global **slot;
    /* Charge one unit per byte before choosing the bucket. */
    charge(k, (unsigned)name.len);
    slot = &unit->names[name_bucket(name)];
    while (*slot != NULL && !same_text((*slot)->name, name)) {
        spend(k);
        slot = &(*slot)->next;
    }
    return slot;
}

static Scope *local_binding(Kernel *k, Scope *s, Text name)
{
    for (; s != NULL; s = s->outer) {
        spend(k);
        if (same_text(s->name, name))
            return s;
    }
    return NULL;
}

/* Test for a shadowed built-in without allocating a reference. */
int is_declared(Kernel *k, Scope *s, Text name)
{
    return local_binding(k, s, name) != NULL || *global_slot(k, k->unit, name) != NULL;
}

/* The code is NULL for a name that is neither local nor declared. */
static Judgement resolve(Kernel *k, Scope *s, Token name)
{
    const Global *g;
    Judgement j = {NULL, NULL};
    if (name.kind == HASH && (g = stored_global(k, name.text)) != NULL) {
        spend(k);
        return known(k, g->value, g->type);
    }
    if (name.kind != NAME)
        fault(k, name.at, &later_reference);
    s = local_binding(k, s, name.text);
    if (s != NULL) {
        j.code = reference(k, s->env->key);
        j.type = s->type;
        return j;
    }
    g = *global_slot(k, k->unit, name.text);
    return g != NULL ? known(k, g->value, g->type) : j;
}

Judgement lookup(Kernel *k, Scope *s, Token name)
{
    Judgement j = resolve(k, s, name);
    if (j.code == NULL)
        fault(k, name.at, &unknown_name);
    return j;
}

Scope *bind_local(Kernel *k, Scope *s, Text name, Code *domain, Value *type, Code *definition)
{
    Scope *local = &cell(k)->scope;
    Env *env = environment(s);
    unsigned key = ++k->fresh;
    Value *arg = definition != NULL ? eval(k, definition, env) : neutral(k, key, type);
    local->name = name;
    local->domain = domain;
    local->type = type;
    local->definition = definition;
    local->outer = s;
    local->env = extend(k, env, key, arg);
    return local;
}

void require_type(Kernel *k, Position at, Value *actual, Value *expected)
{
    if (!equal(k, actual, expected))
        fault(k, at, &type_mismatch);
}

Judgement formation(Kernel *k, Scope *s, Term *t)
{
    Judgement j = infer(k, s, t);
    if (j.type->op != K_TYPE)
        fault(k, t->at, &type_expect);
    return j;
}

static Judgement elaborate(Kernel *k, Scope *s, Term *t, Value *expected);

/* A plain arrow has no binder. Its empty name is not equal to a token. */
static Judgement pi_type(Kernel *k, Scope *s, Term *t)
{
    int named = t->form == PI;
    Term *from = named ? t->as.binder.domain : t->as.pair.left;
    Term *to = named ? t->as.binder.body : t->as.pair.right;
    Text name = {"", 0};
    Judgement domain, range, j;
    Value *type;
    Scope *local;
    if (named)
        name = t->as.binder.name;
    domain = formation(k, s, from);
    type = eval(k, domain.code, environment(s));
    local = bind_local(k, s, name, domain.code, type, NULL);
    range = formation(k, local, to);
    j.code = binder_code(k, K_PI, local->env->key, domain.code, range.code);
    j.type = domain.type->key > range.type->key ? domain.type : range.type;
    return j;
}

static Judgement function(Kernel *k, Scope *s, Term *t, Value *expected)
{
    int known = expected != NULL && expected->op == K_PI;
    Judgement domain = formation(k, s, t->as.binder.domain);
    Value *type = eval(k, domain.code, environment(s));
    Scope *local;
    Judgement j;
    if (known)
        require_type(k, t->as.binder.domain->at, type, expected->a);
    local = bind_local(k, s, t->as.binder.name, domain.code, type, NULL);
    if (known) {
        Value *range = apply(k, expected, local->env->value);
        j.code = check(k, local, t->as.binder.body, range);
        j.type = expected;
    } else {
        Code *range;
        j = infer(k, local, t->as.binder.body);
        range = quote(k, j.type);
        j.type = eval(k, binder_code(k, K_PI, local->env->key, domain.code, range), environment(s));
    }
    j.code = binder_code(k, K_FUN, local->env->key, domain.code, j.code);
    return j;
}

static Judgement local_definition(Kernel *k, Scope *s, Term *t, Value *expected)
{
    Judgement domain = formation(k, s, t->as.local.type);
    Value *type = eval(k, domain.code, environment(s));
    Code *rhs = check(k, s, t->as.local.value, type);
    Scope *local = bind_local(k, s, t->as.local.name, domain.code, type, rhs);
    Judgement body = elaborate(k, local, t->as.local.body, expected);
    body.code = binder_code(k, K_LET, local->env->key, rhs, body.code);
    return body;
}

/* A head with no other meaning is a built-in name. */
static Judgement application(Kernel *k, Scope *s, Term *t, Value *expected)
{
    Term *head = t->as.app.head;
    int is_name = head->form == ATOM && head->as.atom.kind == NAME;
    Judgement fn = is_name ? resolve(k, s, head->as.atom) : infer(k, s, head);
    Arg *arg;
    if (fn.code == NULL)
        return builtin_call(k, s, t->at, head->as.atom, t->as.app.first, expected);
    for (arg = t->as.app.first; arg != NULL; arg = arg->next) {
        Code *x;
        spend(k);
        if (fn.type->op != K_PI)
            fault(k, t->at, &not_function);
        x = check(k, s, arg->term, fn.type->a);
        fn.type = apply(k, fn.type, eval(k, x, environment(s)));
        fn.code = code(k, K_APP, fn.code, x);
    }
    return fn;
}

/* Where a finite type is expected, a number is one of its elements. The
   elements of a product are pairs and those of a cell quotient are
   histories, so a number is not one of them. Where a box on `grid e` is
   expected, the number n is the element n / 2^e. Elsewhere 0 and 1 are the
   ends of I, and another number has no type. Where I is expected, the
   fault for another number is a bad end. The lexer removes leading
   zeros, so 00 is the end 0 here too. */
static Judgement numeral(Kernel *k, Token token, Value *expected)
{
    int is_end = token.text.len == 1 && (token.text.data[0] == '0' || token.text.data[0] == '1');
    Schema *p = expected != NULL ? schema_of(expected) : NULL;
    Judgement j;
    if (p != NULL && (p->shape == INDEXED || p->shape == CARRIER || p->shape == BOX))
        return finite_number(k, token, expected);
    if (!is_end && expected == NULL)
        fault(k, token.at, &number_expect);
    if (!is_end && expected->op != K_I)
        fault(k, token.at, &type_mismatch);
    j.code = quote(k, end_value(k, token));
    j.type = &k->interval;
    return j;
}

static Judgement atom(Kernel *k, Scope *s, Term *t, Value *expected)
{
    Token token = t->as.atom;
    Judgement j = {NULL, NULL};
    switch (token.kind) {
    case NAME:
    case QUALIFIED:
    case HASH:
        j = resolve(k, s, token);
        if (j.code == NULL)
            j = builtin_call(k, s, t->at, token, NULL, expected);
        break;
    case NUMBER:
        j = numeral(k, token, expected);
        break;
    case STRING:
        j = string_term(k, token, expected);
        break;
    case INTERVAL:
        j.code = quote(k, &k->interval);
        j.type = universe_value(k, 0);
        break;
    case REFL:
        j = reflection(k, t, expected);
        break;
    case BAD: /* The parser makes no atom from the other tokens. */
    case MONOID:
    case PRESENT:
    case PUSH:
    case OBSERVE:
    case SELECT:
    case TRUNC:
    case MINUS:
    case END:
    case COMMENT:
    case LPAREN:
    case RPAREN:
    case LBRACE:
    case RBRACE:
    case COMMA:
    case COLON:
    case ASSIGN:
    case ARROW:
    case FAT_ARROW:
    case IMPORT:
    case AS:
    case DEF:
    case LAW:
    case CONTRACT:
    case TOPOLOGY:
    case PEER:
    case PROVE:
    case FUN:
    case TYPE:
    case FIN:
    case PATH:
    case PATHP:
    case MEET:
    case JOIN:
    case QUOT:
    case CELL:
    case COCELL:
    case BY:
    case LET:
    case IN:
    case LINE:
    case AT:
    case TRANSPORT:
    case HCOMP:
    case EQUAL:
        fault(k, t->at, &type_expect);
        break;
    }
    return j;
}

static Judgement term(Kernel *k, Scope *s, Term *t, Value *expected)
{
    Judgement j = {NULL, NULL};
    Code *a, *b;
    switch (t->form) {
    case ATOM:
        j = atom(k, s, t, expected);
        break;
    case UNIVERSE:
        j.code = code(k, K_TYPE, NULL, NULL);
        j.code->key = number(k, t->at, t->as.number, 65535, &level_range);
        j.type = universe_value(k, j.code->key + 1);
        break;
    case FINITE:
        j = finite_type(k, t->at, t->as.number);
        break;
    case QUOTIENT:
        j = quotient_term(k, s, t);
        break;
    case PI:
    case FUNCTION:
        j = pi_type(k, s, t);
        break;
    case LAMBDA:
        j = function(k, s, t, expected);
        break;
    case APPLY:
        j = application(k, s, t, expected);
        break;
    case LET_TERM:
        j = local_definition(k, s, t, expected);
        break;
    case MEET_TERM:
    case JOIN_TERM:
        a = check(k, s, t->as.pair.left, &k->interval);
        b = check(k, s, t->as.pair.right, &k->interval);
        j.code = code(k, t->form == MEET_TERM ? K_MEET : K_JOIN, a, b);
        j.type = &k->interval;
        break;
    case SIMPLE_PATH:
    case DEPENDENT_PATH:
        j = path_type(k, s, t);
        break;
    case LINE_TERM:
        j = line_term(k, s, t, expected);
        break;
    case AT_TERM:
        j = projection(k, s, t);
        break;
    case TRANSPORT_TERM:
        j = transport(k, s, t);
        break;
    case HCOMP_TERM:
        j = composition(k, s, t);
        break;
    case MONOID_TERM:
        j = read_monoid(k, t);
        break;
    case PRESENT_TERM:
        j = quotient_term(k, s, t);
        break;
    case PUSH_TERM:
        j = push_term(k, s, t, expected);
        break;
    case OBSERVE_TERM:
        j = observe_term(k, s, t);
        break;
    case SELECT_TERM:
        j = select_term(k, s, t, expected);
        break;
    case TRUNC_TERM:
        if (!t->as.trunc.negative || t->as.trunc.level.len != 1 || t->as.trunc.level.data[0] != '1')
            fault(k, t->at, &later_trunc);
        j = squash_type(k, s, t->as.trunc.type);
        break;
    }
    return j;
}

static Judgement elaborate(Kernel *k, Scope *s, Term *t, Value *expected)
{
    Judgement j;
    enter(k);
    j = term(k, s, t, expected);
    if (expected != NULL)
        require_type(k, t->at, j.type, expected);
    j.code = irrelevant(k, j);
    leave(k);
    return j;
}

Judgement infer(Kernel *k, Scope *s, Term *t)
{
    return elaborate(k, s, t, NULL);
}

Code *check(Kernel *k, Scope *s, Term *t, Value *expected)
{
    Judgement j = elaborate(k, s, t, expected);
    return j.code;
}

Global *checked_item(Kernel *k, const Item *item)
{
    Value *type = eval(k, formation(k, NULL, item->as.decl.type).code, NULL);
    Code *body;
    Global *g;
    if (item->start.kind != DEF && type->op != K_PATH)
        fault(k, item->as.decl.type->at, item->start.kind == CONTRACT ? &contract_type : &law_type);
    body = check(k, NULL, item->as.decl.body, type);
    g = &cell(k)->global;
    g->type = type;
    g->value = eval(k, body, NULL);
    return g;
}

/* An import, a def, a law or a contract. A declared name is not in scope in its own type and body. */
static void declaration(Kernel *k, Item *item)
{
    Kind kind = item->start.kind;
    Text none = {"", 0};
    Identity row = {0};
    Global **slot, *g;
    k->start = item->start.at;
    k->item = none;
    refuel(k);
    if (kind == IMPORT) {
        import_item(k, item);
        return;
    }
    k->item = item->name;
    slot = global_slot(k, k->unit, item->name);
    if (*slot != NULL)
        fault(k, k->start, &duplicate_name);
    g = accepted_item(k, FROM_FILE, k->unit->known, item, &row);
    g->name = item->name;
    g->identity = identify(k->unit->known, item->name, &row);
    g->home = k->unit;
    *slot = g;
    k->unit->file->typed++;
    k->unit->file->laws += kind != DEF;
}

void check_items(Kernel *k, Unit *unit)
{
    Unit *outer = k->unit;
    Item *item;
    unit->index = k->unit_count++;
    k->unit = unit;
    unit->open = 1;
    for (item = unit->file->items; item != NULL; item = item->next)
        declaration(k, item);
    unit->open = 0;
    k->unit = outer;
}

const char *reported_path(const Unit *root, const Unit *unit)
{
    return unit == root ? NULL : unit->path + folder_length(root->path);
}

static void report_import(const Unit *root, const Unit *unit)
{
    if (unit == root)
        return;
    root->file->error = unit->file->error;
    root->file->error.path = reported_path(root, unit);
}

static Kernel kernel;

/* A fault leaves the root open. Its units stay for the diagnostic. */
const Unit *checked_units(void)
{
    return kernel.root.open ? NULL : kernel.units;
}

Work checked_work(void)
{
    Work work = {kernel.typed, kernel.reused};
    return work;
}

int check_begin(File *file)
{
    static Identities known;
    Kernel *k = &kernel;
    release_imports(k);
    release_stored();
    release_accepted();
    memset(k, 0, offsetof(Kernel, cells));
    memset(&known, 0, offsetof(Identities, rows));
    file->typed = 0;
    file->laws = 0;
    file->known = &known;
    file->error = (Diagnostic){0};
    k->rest = TOTAL_FUEL;
    k->units = &k->root;
    k->root.file = file;
    k->root.path = file->path != NULL ? file->path : "";
    k->root.known = &known;
    k->interval.op = K_I;
    k->zero.op = K_ZERO;
    k->one.op = K_ONE;
    if (setjmp(k->stop) != 0) {
        release_finite(k);
        store_done();
        report_stored(k);
        report_import(&k->root, k->unit);
        return 0;
    }
    check_items(k, &k->root);
    store_done();
    return 1;
}

void check_end(void)
{
    release_finite(&kernel);
}

int check_file(File *file)
{
    int accepted = check_begin(file);
    if (accepted)
        check_end();
    return accepted;
}

const Fault *check_more(const Identity *row, int *refused)
{
    Kernel *k = &kernel;
    if (setjmp(k->stop) != 0)
        return k->unit == &k->root ? k->root.file->error.fault : stored_fault(refused);
    k->unit = &k->root;
    load_fresh(k, row->hash);
    return NULL;
}
