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
const Fault later_reference ={"NOT_YET", "a qualified name or a hash has no checker", "import the item and use its name"};

/* The text of a family can be correct for other sizes, so a fault in an
   expansion belongs to the outermost use. The report reads the error from the
   file of k->unit. */
void fault(Kernel *k, Position at, const Fault *why)
{
    ItemPlace here;
    const ItemPlace *place = k->outermost.unit != NULL ? &k->outermost : &here;
    Diagnostic *error;
    here.unit = k->unit;
    here.item = k->item;
    here.at = at;
    error = &place->unit->file->error;
    error->fault = why;
    error->def = place->item;
    error->at = place->at;
    error->family = k->innermost;
    error->sizes = k->innermost_sizes;
    error->inner = at;
    k->unit = place->unit;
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

/* Each family sees only the items before it. Thus it does not see itself, and
   a later item does not change the meaning of a name in it. */
static int in_scope(const Kernel *k, const Global *g)
{
    return k->limit == 0 || g->serial < k->limit;
}

const Global *visible_global(Kernel *k, Text name)
{
    const Global *g = *global_slot(k, k->unit, name);
    return g != NULL && in_scope(k, g) ? g : NULL;
}

/* A built-in name has no slot. */
int names_item(const Kernel *k, Token name, const char *hash)
{
    const Global *g;
    if (name.kind == HASH)
        return names_hash(name.text, hash);
    g = k->unit->names[name_bucket(name.text)];
    while (g != NULL && !same_text(g->name, name.text))
        g = g->next;
    return g != NULL && in_scope(k, g) && strcmp(g->identity->hash, hash) == 0;
}

/* Each variable has an env, because bind_local extends one. */
int is_size_entry(const Scope *s)
{
    return s->env == NULL;
}

Scope *local_binding(Kernel *k, Scope *s, Text name)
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
    return local_binding(k, s, name) != NULL || visible_global(k, name) != NULL;
}

/* Each use of an item is here. A family takes its sizes from the arguments. */
static Judgement use_of(Kernel *k, Scope *s, const Global *g, Token name, Arg **args)
{
    const Expansion *made;
    if (g->family == 0)
        return known(k, g->value, g->type);
    made = family_use(k, s, name, g, args);
    return known(k, made->value, made->type);
}

static Judgement numeral(Kernel *k, Token token, Value *expected);

/* The code is NULL for a name that is neither local nor declared. A dotted
   name is never local or built in, so its absence is a fault here. A size name
   is its numeral, and only a numeral uses the expected type. After the use of a
   family, args has the arguments after the sizes. */
static Judgement resolve(Kernel *k, Scope *s, Token name, Arg **args, Value *expected)
{
    const Global *g;
    Scope *local;
    Judgement j = {NULL, NULL};
    if (name.kind == HASH && (g = stored_global(k, name.text)) != NULL) {
        spend(k);
        return use_of(k, s, g, name, args);
    }
    if (name.kind != NAME && name.kind != QUALIFIED)
        fault(k, name.at, &later_reference);
    local = name.kind == NAME ? local_binding(k, s, name.text) : NULL;
    if (local != NULL && is_size_entry(local))
        return numeral(k, size_numeral(k, name.at, local->size), expected);
    if (local != NULL) {
        j.code = reference(k, local->env->key);
        j.type = local->type;
        return j;
    }
    g = visible_global(k, name.text);
    if (g == NULL && name.kind == QUALIFIED)
        fault(k, name.at, &later_reference);
    return g != NULL ? use_of(k, s, g, name, args) : j;
}

Judgement lookup(Kernel *k, Scope *s, Token name)
{
    Judgement j = resolve(k, s, name, NULL, NULL);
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

/* A head with no other meaning is a built-in name. A computed size is a
   term where its numeral is one. A family takes its sizes in resolve, and the
   loop gets the other arguments. A stored text has a hash where a file has the
   name of an item. */
static Judgement application(Kernel *k, Scope *s, Term *t, Value *expected)
{
    Token size;
    Term *head = t->as.app.head;
    const Token *name = head->form == ATOM ? &head->as.atom : NULL;
    Arg *arg = t->as.app.first;
    Judgement fn;
    if (name != NULL && (name->kind == NAME || name->kind == QUALIFIED || name->kind == HASH)) {
        fn = resolve(k, s, *name, &arg, NULL);
        if (fn.code == NULL && size_call(k, s, t->at, name->text, arg, &size))
            return numeral(k, size, expected);
        if (fn.code == NULL)
            return builtin_call(k, s, t->at, *name, arg, expected);
    } else
        fn = infer(k, s, head);
    for (; arg != NULL; arg = arg->next) {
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
        j = resolve(k, s, token, NULL, expected);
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
    case SIZED_FINITE:
        j = finite_type(k, t->at, size_digits(k, s, t->as.size));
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

/* The caller has an item without sizes. A family is not a term, so its body is
   checked at each use and not here. */
Global *checked_item(Kernel *k, const Item *item)
{
    return checked_text(k, NULL, item);
}

/* A size is not a variable, so the code is closed and its env is NULL. The use
   of a family in the body opens another claim, so put the outer one back. */
Global *checked_text(Kernel *k, Scope *sizes, const Item *item)
{
    const Term *claim = k->claim;
    const Value *claimed = k->claimed;
    Value *type = eval(k, formation(k, sizes, item->as.decl.type).code, NULL);
    Code *body;
    Global *g;
    if (item->start.kind != DEF && type->op != K_PATH)
        fault(k, item->as.decl.type->at, item->start.kind == CONTRACT ? &contract_type : &law_type);
    k->claim = item->as.decl.type;
    k->claimed = type;
    body = check(k, sizes, item->as.decl.body, type);
    k->claim = claim;
    k->claimed = claimed;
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
    if (item->as.decl.sizes != NULL) {
        family_hashes(k, item, &row);
        *slot = family_global(k, item, identify(k->unit->known, item->name, &row));
        return;
    }
    g = accepted_item(k, FROM_FILE, k->unit->known, item, &row);
    g->name = item->name;
    g->identity = identify(k->unit->known, item->name, &row);
    g->home = k->unit;
    g->serial = ++k->serial;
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
    Work work = {kernel.typed, kernel.reused, 0, 0};
    const Family *family;
    for (family = kernel.families; family != NULL; family = family->next) {
        work.families++;
        work.unused += family->used == 0;
    }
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

/* A fault leaves an expansion open. The next item must not start in it, and it
   must not use an expansion of the refused item. */
static void close_expansions(Kernel *k, Expansion *before)
{
    Text none = {"", 0};
    k->expansions = before;
    k->limit = 0;
    k->outermost.unit = NULL;
    k->innermost = none;
    k->innermost_sizes = NULL;
    k->claim = NULL;
    k->claimed = NULL;
}

/* No step changes before, so it has its value after a fault. A family gets only
   a check of its names and hashes here. Its users give the sizes at which its
   body is checked. */
const Fault *check_more(const Identity *row, int *refused)
{
    Kernel *k = &kernel;
    Expansion *before = kernel.expansions;
    if (setjmp(k->stop) != 0) {
        close_expansions(k, before);
        return k->unit == &k->root ? k->root.file->error.fault : stored_fault(refused);
    }
    k->unit = &k->root;
    load_fresh(k, row->hash);
    return NULL;
}

/* An expansion keeps the numbers of its sizes and not these terms. The domain
   of the function must be the type of the item, as in a checked use. */
static Value *read_item(Kernel *k, const Global *item, const Reading *reading)
{
    const Global *g = load_fresh(k, reading->hash);
    Term terms[READING_SIZES];
    Arg list[READING_SIZES], *args = reading->count > 0 ? list : NULL;
    Token name = {0};
    const Expansion *function;
    unsigned i;
    if (g->family == 0)
        fault(k, k->start, reading->other);
    memset(terms, 0, sizeof terms);
    for (i = 0; i < reading->count; i++) {
        terms[i].form = ATOM;
        terms[i].as.atom = size_numeral(k, k->start, reading->sizes[i]);
        list[i].term = &terms[i];
        list[i].next = i + 1 < reading->count ? &list[i + 1] : NULL;
    }
    refuel(k);
    function = family_use(k, NULL, name, g, &args);
    if (function->type->op != K_PI || !equal(k, function->type->a, item->type))
        fault(k, k->start, reading->other);
    return apply(k, function->value, item->value);
}

/* The root is a file without items. */
const Fault *with_stored(const char *store, const char *hash, const Reading *reading, void (*use)(Kernel *k, Value *v, void *out), void *out)
{
    static File root;
    Kernel *k = &kernel;
    const Fault *why = NULL;
    const Global *item;
    memset(&root, 0, sizeof root);
    root.store = store;
    if (!check_begin(&root))
        return root.error.fault;
    if (setjmp(k->stop) != 0) {
        int refused = 0;
        why = k->unit == &k->root ? root.error.fault : stored_fault(&refused);
        close_expansions(k, NULL);
    } else {
        k->unit = &k->root;
        item = load_fresh(k, hash);
        if (item->family != 0)
            fault(k, k->start, reading->other);
        refuel(k);
        use(k, reading->hash != NULL ? read_item(k, item, reading) : item->value, out);
    }
    check_end();
    store_done();
    return why;
}
