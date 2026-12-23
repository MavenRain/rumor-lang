/* The checker for items, functions and universes. A refusal goes back to
   check_file with longjmp. No name and no count is published before its
   item is checked and evaluated. */
#include "kernel.h"
#include <string.h>

const Fault unknown_name = {"NAME_UNKNOWN", "unknown name", "use a local name or an earlier declaration"};
static const Fault duplicate_name = {"NAME_DUPLICATE", "duplicate declaration", "choose a new top level name"};
static const Fault kernel_limit = {"CHECK_FUEL", "kernel limit reached", "simplify the item or split the work"};
static const Fault level_range = {"LEVEL_RANGE", "universe level exceeds 65535", "use a level from 0 to 65535"};
static const Fault interval_end = {"INTERVAL_END", "invalid interval end", "use 0 or 1"};
static const Fault type_mismatch = {"TYPE_MISMATCH", "type mismatch", "check the annotation and the argument types"};
static const Fault type_expect = {"TYPE_EXPECT", "expected a type", "use a term whose type is a universe"};
static const Fault not_function = {"NOT_FUNCTION", "expected a function", "apply a term with a Pi type"};
static const Fault law_type = {"LAW_TYPE", "expected a path for a law", "give a Path or PathP type"};
static const Fault finite_size = {"FIN_SIZE", "Fin size exceeds 4294967295", "use a size from 0 to 4294967295"};
static const Fault later_element = {"NOT_YET", "a Fin element has no checker", "elements of finite types arrive in S3; see docs/PLAN.md"};
static const Fault later_quotient = {"NOT_YET", "quot has no checker", "quotients arrive in S3; see docs/PLAN.md"};
static const Fault later_number = {"NOT_YET", "this number has no type", "elements of finite types arrive in S3; an interval end is 0 or 1"};
static const Fault later_string = {"NOT_YET", "a string has no type", "the base types arrive in S5; see docs/PLAN.md"};
static const Fault later_import = {"NOT_YET", "an import has no checker", "imports arrive in S4; see docs/PLAN.md"};
static const Fault later_contract = {"NOT_YET", "a contract has no checker", "contracts arrive in S4; see docs/PLAN.md"};
static const Fault later_reference = {"NOT_YET", "a qualified name or a hash has no checker", "references to other files arrive in S4; see docs/PLAN.md"};

void fault(Kernel *k, Position at, const Fault *why)
{
    k->file->error.fault = why;
    k->file->error.def = k->item;
    k->file->error.at = at;
    longjmp(k->stop, 1);
}

void exhausted(Kernel *k)
{
    fault(k, k->start, &kernel_limit);
}

void spend(Kernel *k)
{
    if (k->fuel == 0)
        exhausted(k);
    k->fuel--;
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
    size_t i;
    unsigned n = 0;
    for (i = 0; i < digits.len; i++) {
        unsigned d = (unsigned)(digits.data[i] - '0');
        spend(k);
        if (n > max / 10 || (n == max / 10 && d > max % 10))
            fault(k, at, above);
        n = n * 10 + d;
    }
    return n;
}

Value *end_value(Kernel *k, Token token)
{
    return number(k, token.at, token.text, 1, &interval_end) == 1 ? &k->one : &k->zero;
}

static int same_name(Text a, Text b)
{
    return a.len == b.len && memcmp(a.data, b.data, a.len) == 0;
}

/* The slot of a declared name, or the empty slot for a new one. */
static Global **global_slot(Kernel *k, Text name)
{
    size_t i;
    unsigned hash = 0;
    Global **slot;
    for (i = 0; i < name.len; i++) {
        spend(k);
        hash = hash * 33u + (unsigned char)name.data[i];
    }
    slot = &k->names[hash % BUCKETS];
    while (*slot != NULL && !same_name((*slot)->name, name)) {
        spend(k);
        slot = &(*slot)->next;
    }
    return slot;
}

Judgement lookup(Kernel *k, Scope *s, Token name)
{
    Global *g;
    Judgement j;
    if (name.kind != NAME)
        fault(k, name.at, &later_reference);
    for (; s != NULL; s = s->outer) {
        spend(k);
        if (same_name(s->name, name.text)) {
            j.code = reference(k, s->env->key);
            j.type = s->type;
            return j;
        }
    }
    g = *global_slot(k, name.text);
    if (g == NULL)
        fault(k, name.at, &unknown_name);
    j.code = code(k, K_GLOBAL, NULL, NULL);
    j.code->global = g->value;
    j.type = g->type;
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

static Judgement application(Kernel *k, Scope *s, Term *t)
{
    Judgement fn = infer(k, s, t->as.app.head);
    Arg *arg;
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

/* The numbers 0 and 1 are the ends of I. The kernel has no type for
   another number, but where I is expected the fault is a bad end. No
   number is an element of a finite type yet. The lexer removes leading
   zeros, so 00 is the end 0 here too. */
static Judgement numeral(Kernel *k, Token token, Value *expected)
{
    int is_end = token.text.len == 1 && (token.text.data[0] == '0' || token.text.data[0] == '1');
    Judgement j;
    if (expected != NULL && expected->op == K_FIN)
        fault(k, token.at, &later_element);
    if (!is_end && (expected == NULL || expected->op != K_I))
        fault(k, token.at, &later_number);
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
        j = lookup(k, s, token);
        break;
    case NUMBER:
        j = numeral(k, token, expected);
        break;
    case STRING:
        fault(k, t->at, &later_string);
        break;
    case INTERVAL:
        j.code = quote(k, &k->interval);
        j.type = universe_value(k, 0);
        break;
    case REFL:
        j = reflection(k, t, expected);
        break;
    case BAD: /* The parser makes no atom from the other tokens. */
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
        j.code = code(k, K_FIN, NULL, NULL);
        j.code->key = number(k, t->at, t->as.number, 4294967295u, &finite_size);
        j.type = universe_value(k, 0);
        break;
    case QUOTIENT:
        fault(k, t->at, &later_quotient);
        break;
    case PI:
    case FUNCTION:
        j = pi_type(k, s, t);
        break;
    case LAMBDA:
        j = function(k, s, t, expected);
        break;
    case APPLY:
        j = application(k, s, t);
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

/* A def or a law. The name is not in scope in its own type and body. */
static void declaration(Kernel *k, Item *item)
{
    Kind kind = item->start.kind;
    Text none = {"", 0};
    Global **slot, *g;
    Value *type;
    Code *body;
    k->start = item->start.at;
    k->item = none;
    k->fuel = ITEM_FUEL;
    if (kind == IMPORT)
        fault(k, k->start, &later_import);
    k->item = item->name;
    if (kind != DEF && kind != LAW)
        fault(k, k->start, &later_contract);
    slot = global_slot(k, item->name);
    if (*slot != NULL)
        fault(k, k->start, &duplicate_name);
    type = eval(k, formation(k, NULL, item->as.decl.type).code, NULL);
    if (kind == LAW && type->op != K_PATH)
        fault(k, item->as.decl.type->at, &law_type);
    body = check(k, NULL, item->as.decl.body, type);
    g = &cell(k)->global;
    g->name = item->name;
    g->type = type;
    g->value = eval(k, body, NULL);
    *slot = g;
    k->file->typed++;
    k->file->laws += kind == LAW;
}

int check_file(File *file)
{
    static Kernel kernel;
    Kernel *k = &kernel;
    Item *item;
    memset(k, 0, offsetof(Kernel, cells));
    file->typed = 0;
    file->laws = 0;
    k->file = file;
    k->interval.op = K_I;
    k->zero.op = K_ZERO;
    k->one.op = K_ONE;
    if (setjmp(k->stop) != 0)
        return 0;
    for (item = file->items; item != NULL; item = item->next)
        declaration(k, item);
    return 1;
}
