/* The monoids by rule. grid e has the numbers n / 2^e, and power n M has the
   vectors with n elements of M. A type box M m has the numbers with abs(n)
   at most m, or the vectors of such numbers. */
#include "finite.h"

static const Fault size_limit = {"SIZE_LIMIT", "this size is above 2^62 - 1", "use smaller sizes"};
static const Fault size_expect = {"SIZE_EXPECT", "expected a size", "use a number, a Size name, plus, mul or pow2"};
static const Fault grid_limit = {"GRID_LIMIT", "the exponent of a grid is above 61", "use a smaller exponent"};
static const Fault grid_expect = {"GRID_EXPECT", "expected a grid or a power of a grid", "use grid e or power n M"};
static const Fault repeat_expect = {"GRID_EXPECT", "repeat expects a number on a grid", "use a numeral or a value of type box (grid e) m"};
static const Fault cut_repeat = {"CUT_REPEAT", "a history repeats only by an integer", "use a number of grid 0"};
static const Fault box_bound ={"BOX_BOUND", "this number is above the bound of its type", "use a larger bound"};
static const Fault length_limit = {"VECTOR_LIMIT", "the length of a power is above 4096", "use a shorter row"};
static const Fault leaf_limit = {"VECTOR_LIMIT", "a vector has more than 16384 positions", "reduce the product of the lengths, counting 0 as 1"};
static const Fault nest_limit = {"VECTOR_LIMIT", "too many nested powers", "nest at most 4 powers"};
static const Fault poly_limit = {"POLY_LIMIT", "this number is too large to compare", "use fewer open terms or smaller numbers"};
static const Fault widen_small = {"WIDEN_SMALL", "the new type does not hold all these numbers", "use a grid at least as fine and a bound that fits the rescaled numbers"};

/* Each digit is compared with the bound before the conversion, so no step
   is above the bound. The result is 0 for a number above it. */
static int read_size(Kernel *k, Text digits, uint64_t bound, uint64_t *size)
{
    size_t i;
    uint64_t n = 0;
    for (i = 0; i < digits.len; i++) {
        uint64_t d = (uint64_t)(digits.data[i] - '0');
        spend(k);
        if (n > bound / 10 || (n == bound / 10 && d > bound % 10))
            return 0;
        n = n * 10 + d;
    }
    *size = n;
    return 1;
}

/* SIZE_BOUND has 19 digits, and 2^61 is the last power of 2 below it. */
enum { SIZE_DIGITS = 19, SIZE_EXPONENT = 61 };

/* A computed size is a numeral again, so each place that takes a number
   compares its digits with the bound of that place. */
Token size_numeral(Kernel *k, Position at, uint64_t n)
{
    char *digits = finite_space(k, SIZE_DIGITS);
    size_t i = SIZE_DIGITS;
    Token token = {NUMBER, {0, 0}, {NULL, 0}, NULL};
    do {
        digits[--i] = (char)('0' + (int)(n % 10));
        n /= 10;
    } while (n != 0);
    token.at = at;
    token.text.data = digits + i;
    token.text.len = SIZE_DIGITS - i;
    return token;
}

typedef enum { NO_SIZE, SIZE_PLUS, SIZE_MUL, SIZE_POWER } SizeForm;

static SizeForm size_name(Text name)
{
    Text plus = {"plus", 4}, mul = {"mul", 3}, power = {"pow2", 4};
    if (same_text(name, plus))
        return SIZE_PLUS;
    if (same_text(name, mul))
        return SIZE_MUL;
    return same_text(name, power) ? SIZE_POWER : NO_SIZE;
}

int is_size_word(Text name)
{
    return size_name(name) != NO_SIZE;
}

static SizeForm size_form(Text name, const Arg *first)
{
    int one = first != NULL && first->next == NULL;
    int two = first != NULL && first->next != NULL && first->next->next == NULL;
    SizeForm form = size_name(name);
    return (form == SIZE_POWER ? one : two) ? form : NO_SIZE;
}

/* The built-in plus a b, mul a b or pow2 a, as a numeral at the position of
   the call. The bound is compared before each step, so no step is above it.
   The caller knows that the program does not declare the name. */
int size_call(Kernel *k, Scope *s, Position at, Text name, Arg *first, Token *token)
{
    SizeForm form = size_form(name, first);
    uint64_t a, b, size = 0;
    int fits = 0;
    if (form == NO_SIZE)
        return 0;
    a = size_term(k, s, first->term);
    b = first->next != NULL ? size_term(k, s, first->next->term) : 0;
    switch (form) {
    case NO_SIZE:
        break;
    case SIZE_PLUS:
        fits = b <= SIZE_BOUND - a;
        size = fits ? a + b : 0;
        break;
    case SIZE_MUL:
        fits = a == 0 || b <= SIZE_BOUND / a;
        size = fits ? a * b : 0;
        break;
    case SIZE_POWER:
        fits = a <= SIZE_EXPONENT;
        size = fits ? (uint64_t)1 << a : 0;
        break;
    }
    if (!fits)
        fault(k, at, &size_limit);
    *token = size_numeral(k, at, size);
    return 1;
}

/* The entry of a size name, or NULL. An inner variable with the same name hides
   the size. Only an expansion has sizes, so other items use no fuel here. */
static const Scope *size_entry(Kernel *k, Scope *s, const Term *t)
{
    const Scope *entry;
    if (k->limit == 0 || t->form != ATOM || t->as.atom.kind != NAME)
        return NULL;
    entry = local_binding(k, s, t->as.atom.text);
    return entry != NULL && is_size_entry(entry) ? entry : NULL;
}

/* A number, a size name, or the built-in plus, mul or pow2 with its arguments.
   The arguments are not read, so this question has no fault about a size. */
int is_size(Kernel *k, Scope *s, Term *t)
{
    Term *head = t->form == APPLY ? t->as.app.head : NULL;
    if (head == NULL)
        return is_numeral(t) || size_entry(k, s, t) != NULL;
    return head->form == ATOM && head->as.atom.kind == NAME
        && size_form(head->as.atom.text, t->as.app.first) != NO_SIZE
        && !is_declared(k, s, head->as.atom.text);
}

/* Each place that takes a size as a term reads it here. The result is 0 for
   a term that is not a size. A numeral keeps its digits, and its place
   compares them with a bound. */
static int size_token(Kernel *k, Scope *s, Term *t, Token *token)
{
    const Scope *entry = size_entry(k, s, t);
    if (entry != NULL)
        *token = size_numeral(k, t->at, entry->size);
    else if (is_numeral(t))
        *token = t->as.atom;
    if (entry != NULL || is_numeral(t))
        return 1;
    return is_size(k, s, t) && size_call(k, s, t->at, t->as.app.head->as.atom.text, t->as.app.first, token);
}

/* The digits of a size. Another term is a fault. */
Text size_digits(Kernel *k, Scope *s, Term *t)
{
    Token token;
    if (!size_token(k, s, t, &token))
        fault(k, t->at, &size_expect);
    return token.text;
}

uint64_t size_term(Kernel *k, Scope *s, Term *t)
{
    uint64_t size = 0;
    if (!read_size(k, size_digits(k, s, t), SIZE_BOUND, &size))
        fault(k, t->at, &size_limit);
    return size;
}

static Monoid *rule(Kernel *k, MonoidForm form)
{
    Monoid *m = finite_space(k, sizeof *m);
    m->form = form;
    return m;
}

/* An open monoid and the monoid of a table are refused here. */
Monoid *rule_monoid(Kernel *k, Scope *s, Term *t)
{
    Value *v = eval(k, check(k, s, t, monoid_type(k)), environment(s));
    if (!is_literal(v, L_MONOID) || !by_rule(v->literal.monoid))
        fault(k, t->at, &grid_expect);
    return v->literal.monoid;
}

Judgement grid_term(Kernel *k, Scope *s, Term *t)
{
    uint64_t exponent = size_term(k, s, t);
    Monoid *m;
    if (exponent > SCALE_BOUND)
        fault(k, t->at, &grid_limit);
    m = rule(k, M_GRID);
    m->exponent = (unsigned)exponent;
    return known(k, monoid_value(k, m), monoid_type(k));
}

/* A length of 0 counts as 1. Else a power of a vector with no elements has no
   limit on the other lengths. */
static unsigned leaves(Monoid *m)
{
    unsigned n = 1;
    for (; m->form == M_POWER; m = m->base)
        n *= m->length == 0 ? 1 : m->length;
    return n;
}

static unsigned nesting(Monoid *m)
{
    unsigned n = 0;
    for (; m->form == M_POWER; m = m->base)
        n++;
    return n;
}

unsigned row_length(Kernel *k, Position at, uint64_t length)
{
    if (length > LENGTH_BOUND)
        fault(k, at, &length_limit);
    return (unsigned)length;
}

/* The base is in the limits, so the product of its leaves and a length up to
   LENGTH_BOUND is at most 2^26. */
Monoid *power_of(Kernel *k, Position at, Position part, uint64_t length, Monoid *base)
{
    Monoid *m = rule(k, M_POWER);
    m->length = row_length(k, at, length);
    m->base = base;
    if (leaves(m) > LEAF_BOUND)
        fault(k, at, &leaf_limit);
    if (nesting(m) > NEST_BOUND)
        fault(k, part, &nest_limit);
    return m;
}

/* The fault of the length comes before a fault of the base. */
Judgement power_term(Kernel *k, Scope *s, Term **args)
{
    unsigned length = row_length(k, args[0]->at, size_term(k, s, args[0]));
    Monoid *base = rule_monoid(k, s, args[1]);
    return known(k, monoid_value(k, power_of(k, args[0]->at, args[1]->at, length, base)), monoid_type(k));
}

Value *box_of(Kernel *k, Monoid *m, uint64_t most)
{
    Schema *p = make_schema(k, BOX, NULL, NULL, 0);
    p->monoid = m;
    p->as.most = most;
    return quotient(k, p);
}

Judgement box_type(Kernel *k, Scope *s, Term **args)
{
    Monoid *m = rule_monoid(k, s, args[0]);
    return known(k, box_of(k, m, size_term(k, s, args[1])), universe_value(k, 0));
}

/* Cancel powers of two shared by the numerator and the denominator. */
static int64_t cancel_twos(Kernel *k, int64_t n, unsigned *scale)
{
    if (n == 0)
        *scale = 0;
    while (*scale > 0 && n % 2 == 0) {
        spend(k);
        n /= 2;
        (*scale)--;
    }
    return n;
}

Value *dyadic_value(Kernel *k, int64_t n, unsigned scale)
{
    Value *v = literal(k, L_GRID);
    v->literal.dyadic = finite_space(k, sizeof *v->literal.dyadic);
    v->literal.dyadic->n = cancel_twos(k, n, &scale);
    v->literal.dyadic->scale = scale;
    return v;
}

/* The expected type is a BOX, and its bound is at most SIZE_BOUND. The numeral
   n is the number n / 2^e, and the bound is on n. */
Judgement box_number(Kernel *k, Token token, Value *expected)
{
    Schema *p = schema_of(expected);
    uint64_t n = 0;
    if (p->monoid->form != M_GRID)
        fault(k, token.at, &type_mismatch);
    if (!read_size(k, token.text, p->as.most, &n))
        fault(k, token.at, &box_bound);
    return known(k, dyadic_value(k, (int64_t)n, p->monoid->exponent), expected);
}

/* A term of a sum on the grid m, and the bound of its type. */
typedef struct {
    Code *code;
    uint64_t most;
} Summand;

int is_numeral(Term *t)
{
    return t->form == ATOM && t->as.atom.kind == NUMBER;
}

/* A size as a term with one numeral, or NULL for another term. */
Term *numeral_term(Kernel *k, Scope *s, Term *t)
{
    Term *made;
    Token token;
    if (is_numeral(t))
        return t;
    if (!size_token(k, s, t, &token))
        return NULL;
    made = finite_space(k, sizeof *made);
    made->form = ATOM;
    made->at = t->at;
    made->as.atom = token;
    return made;
}

/* A program can declare its own minus, and that name comes first. */
Term *minus_numeral(Kernel *k, Scope *s, Term *t)
{
    Text minus = {"minus", 5};
    Term *head;
    Arg *arg;
    if (t->form != APPLY)
        return NULL;
    head = t->as.app.head;
    arg = t->as.app.first;
    if (arg == NULL || arg->next != NULL)
        return NULL;
    if (head->form != ATOM || head->as.atom.kind != NAME || !same_text(head->as.atom.text, minus))
        return NULL;
    return is_declared(k, s, minus) ? NULL : numeral_term(k, s, arg->term);
}

/* A numeral c has no type of its own. Here it is c / 2^e, and c is its bound.
   The term `minus c` is -c / 2^e with the same bound. Neither is a vector. */
static Summand summand(Kernel *k, Scope *s, Monoid *m, Term *t)
{
    Summand x;
    Term *negative = minus_numeral(k, s, t);
    Term *plain = negative == NULL ? numeral_term(k, s, t) : NULL;
    if (m->form != M_GRID && (negative != NULL || plain != NULL))
        fault(k, t->at, &type_mismatch);
    if (negative != NULL) {
        x.most = size_term(k, s, negative);
        x.code = constant(k, dyadic_value(k, -(int64_t)x.most, m->exponent));
    } else if (plain != NULL) {
        x.most = size_term(k, s, plain);
        x.code = constant(k, dyadic_value(k, (int64_t)x.most, m->exponent));
    } else {
        Judgement j = infer(k, s, t);
        Schema *p = schema_of(j.type);
        if (p == NULL || p->shape != BOX || !same_monoid(k, p->monoid, m))
            fault(k, t->at, &type_mismatch);
        x.most = p->as.most;
        x.code = j.code;
    }
    return x;
}

Code *sum_code(Kernel *k, Monoid *m, Code *x, Code *y)
{
    return operation(k, F_PLUS, x, y, power_lengths(k, m));
}

/* Each bound is at most SIZE_BOUND, so the subtraction does not wrap. */
uint64_t sum_bound(Kernel *k, Position at, uint64_t a, uint64_t b)
{
    if (a > SIZE_BOUND - b)
        fault(k, at, &size_limit);
    return a + b;
}

Judgement sum_term(Kernel *k, Scope *s, Position at, Monoid *m, Term **args)
{
    Summand x = summand(k, s, m, args[0]);
    Summand y = summand(k, s, m, args[1]);
    Judgement j;
    j.type = box_of(k, m, sum_bound(k, at, x.most, y.most));
    j.code = sum_code(k, m, x.code, y.code);
    return j;
}

/* The type must be a box. The fault for another type is at `part`. */
static Schema *rule_box(Kernel *k, Position part, Value *type)
{
    Schema *p = schema_of(type);
    if (p == NULL || p->shape != BOX)
        fault(k, part, &type_mismatch);
    return p;
}

/* abs(-n) is abs(n), so the type of the argument is also the type of the result. */
Judgement minus_term(Kernel *k, Scope *s, Position at, Term *t, Value *expected)
{
    Judgement j = {NULL, expected};
    Monoid *m;
    if (expected != NULL) {
        m = rule_box(k, at, expected)->monoid;
        j.code = check(k, s, t, expected);
    } else {
        j = infer(k, s, t);
        m = rule_box(k, t->at, j.type)->monoid;
    }
    j.code = operation(k, F_SCALE, constant(k, dyadic_value(k, -1, 0)), j.code, power_lengths(k, m));
    return j;
}

/* The grid of the numbers in a vector. Only this node has the exponent. */
static Monoid *leaf_grid(Monoid *m)
{
    while (m->form == M_POWER)
        m = m->base;
    return m;
}

int same_lengths(Monoid *m, Monoid *n)
{
    while (m->form == M_POWER && n->form == M_POWER && m->length == n->length) {
        m = m->base;
        n = n->base;
    }
    return m->form == M_GRID && n->form == M_GRID;
}

/* On a grid with d more bits, n is n * 2^d, and the number n / 2^e does not
   change. The new bound is divided by 2^d, because the product with the old
   bound can wrap. d is at most SCALE_BOUND. The value does not change, so the
   two types must have the same lengths. A history of a CUT keeps its monoid and
   its cells, and only its bound can be larger. */
Judgement widen_term(Kernel *k, Scope *s, Position at, Term *t, Value *expected)
{
    Judgement j;
    Schema *from, *to;
    unsigned old, new;
    if (expected == NULL)
        fault(k, at, &type_mismatch);
    to = schema_of(expected);
    if (to != NULL && to->shape == CUT) {
        j = infer(k, s, t);
        if (cut_most(k, t->at, to, j.type) > to->as.most)
            fault(k, at, &widen_small);
        j.type = expected;
        return j;
    }
    to = rule_box(k, at, expected);
    j = infer(k, s, t);
    from = rule_box(k, t->at, j.type);
    if (!same_lengths(from->monoid, to->monoid))
        fault(k, t->at, &type_mismatch);
    old = leaf_grid(from->monoid)->exponent;
    new = leaf_grid(to->monoid)->exponent;
    if (new < old || from->as.most > to->as.most >> (new - old))
        fault(k, at, &widen_small);
    j.type = expected;
    return j;
}

/* An operand of `repeat`. A numeral c and the term `minus c` are numbers of the
   grid 0 with the bound c. Another term must have a box type, and `other` is
   the fault for each other type. With repeat_expect, which is the fault of the
   second operand, the term can also be a history of a CUT. */
static Judgement operand(Kernel *k, Scope *s, Term *t, const Fault *other)
{
    Judgement j;
    Schema *p;
    if (numeral_term(k, s, t) != NULL || minus_numeral(k, s, t) != NULL) {
        Monoid *m = rule(k, M_GRID);
        Summand c;
        m->exponent = 0;
        c = summand(k, s, m, t);
        j.code = c.code;
        j.type = box_of(k, m, c.most);
        return j;
    }
    j = infer(k, s, t);
    p = schema_of(j.type);
    if (p != NULL && p->shape == CUT && other == &repeat_expect)
        return j;
    if (p == NULL || p->shape != BOX)
        fault(k, t->at, other);
    return j;
}

/* The same lengths, on a grid with another exponent. */
static Monoid *with_exponent(Kernel *k, Monoid *m, unsigned exponent)
{
    Monoid *copy = rule(k, m->form);
    if (m->form == M_POWER) {
        copy->length = m->length;
        copy->base = with_exponent(k, m->base, exponent);
    } else
        copy->exponent = exponent;
    return copy;
}

/* The product of a / 2^e and b / 2^f is a * b / 2^(e + f). Each exponent is at
   most SCALE_BOUND, so their sum does not wrap. The test of the bounds comes
   before their product, so that product is at most SIZE_BOUND. The first
   operand is one number, and the second one can be a vector or a history. A
   history keeps its monoid, so there the first operand is on the grid 0. */
Judgement repeat_term(Kernel *k, Scope *s, Position at, Term **args)
{
    Judgement g, x, j;
    Schema *p, *q;
    uint64_t most;
    unsigned exponent;
    g = operand(k, s, args[0], &type_mismatch);
    p = schema_of(g.type);
    if (p->monoid->form != M_GRID)
        fault(k, args[0]->at, &type_mismatch);
    x = operand(k, s, args[1], &repeat_expect);
    q = schema_of(x.type);
    if (q->shape == CUT && p->monoid->exponent != 0)
        fault(k, args[0]->at, &cut_repeat);
    exponent = (unsigned)p->monoid->exponent + leaf_grid(q->monoid)->exponent;
    if (exponent > SCALE_BOUND)
        fault(k, at, &grid_limit);
    if (p->as.most != 0 && q->as.most > SIZE_BOUND / p->as.most)
        fault(k, at, &size_limit);
    most = p->as.most * q->as.most;
    if (q->shape == CUT)
        x.code = operation(k, F_OPEN, x.code, NULL, NULL);
    j.code = operation(k, F_MUL, g.code, x.code, power_lengths(k, q->monoid));
    if (q->shape == CUT) {
        j.code = operation(k, F_SEAL, j.code, NULL, NULL);
        j.type = cut_of(k, q, most);
    } else
        j.type = box_of(k, with_exponent(k, q->monoid, exponent), most);
    return j;
}

/* The parts of a number: products, products with a factor, and the constant.
   The number 0 has no part. */
typedef struct {
    unsigned length;
    Value *part[PART_BOUND];
} Parts;

int is_atom(Value *v)
{
    return v->op == K_VAR || v->op == K_APP || v->op == K_AT || is_operation(v, F_NTH)
        || is_operation(v, F_FIRST) || is_operation(v, F_SECOND) || is_operation(v, F_CHOICE)
        || is_operation(v, F_OPEN);
}

int is_number(Value *v)
{
    return is_literal(v, L_GRID) || is_operation(v, F_PLUS) || is_operation(v, F_SCALE) || is_operation(v, F_MUL);
}

/* The atoms of a product, each as many times as it occurs. */
typedef struct {
    unsigned degree;
    Value *atom[DEGREE_BOUND];
} Factors;

/* NULL is the product of the constant, and it has no atom. A product that is
   not in normal form is an internal error, as in read_parts. */
static void read_factors(Kernel *k, Value *product, Factors *f)
{
    f->degree = 0;
    while (product != NULL) {
        int more = is_operation(product, F_MUL);
        Value *atom = more ? product->a : product;
        if (f->degree == DEGREE_BOUND || !is_atom(atom))
            exhausted(k);
        f->atom[f->degree] = atom;
        f->degree++;
        if (more)
            spend(k);
        product = more ? product->b : NULL;
    }
}

/* Two products are equal if each atom of one takes a different equal atom of
   the other, and no atom is left. The order of the atoms has no meaning. */
static int same_product(Kernel *k, Value *a, Value *b)
{
    Factors p, q;
    unsigned i, used = 0;
    if (!is_operation(a, F_MUL) && !is_operation(b, F_MUL))
        return equal(k, a, b);
    read_factors(k, a, &p);
    read_factors(k, b, &q);
    if (p.degree != q.degree)
        return 0;
    for (i = 0; i < p.degree; i++) {
        unsigned j;
        for (j = 0; j < q.degree; j++) {
            spend(k);
            if ((used >> j & 1) == 0 && equal(k, p.atom[i], q.atom[j]))
                break;
        }
        if (j == q.degree)
            return 0;
        used |= 1u << j;
    }
    return 1;
}

/* The product of a part. The constant has none. */
static Value *product_of(Value *part)
{
    if (is_literal(part, L_GRID))
        return NULL;
    return is_operation(part, F_SCALE) ? part->b : part;
}

static Dyadic factor_of(Value *part)
{
    Dyadic unit = {1, 0};
    if (is_literal(part, L_GRID))
        return *part->literal.dyadic;
    return is_operation(part, F_SCALE) ? *part->a->literal.dyadic : unit;
}

/* A value that is not in normal form is an internal error, because the
   comparison depends on that form. */
static void read_parts(Kernel *k, Value *v, Parts *p)
{
    Factors f;
    p->length = 0;
    while (v != NULL) {
        Value *part = is_operation(v, F_PLUS) ? v->a : v;
        spend(k);
        if (p->length == PART_BOUND)
            exhausted(k);
        read_factors(k, product_of(part), &f);
        if (factor_of(part).n != 0) {
            p->part[p->length] = part;
            p->length++;
        }
        v = is_operation(v, F_PLUS) ? v->b : NULL;
    }
}

static void add_part(Kernel *k, Parts *p, Value *part)
{
    if (p->length == PART_BOUND)
        fault(k, k->start, &poly_limit);
    p->part[p->length] = part;
    p->length++;
}

/* The first part of p that is not used and has this product, or the length of
   p. NULL is the product of the constant, and it is equal only to NULL. */
static unsigned find_part(Kernel *k, Parts *p, uint64_t used, Value *product)
{
    unsigned i;
    for (i = 0; i < p->length; i++) {
        Value *other = product_of(p->part[i]);
        spend(k);
        if ((used >> i & 1) == 0
            && (product == other || (product != NULL && other != NULL && same_product(k, product, other))))
            break;
    }
    return i;
}

/* The constant is the last part. Without a part, the number is 0. */
static Value *join_parts(Kernel *k, Parts *p)
{
    Value *v = NULL;
    unsigned i = find_part(k, p, 0, NULL);
    if (i < p->length)
        v = p->part[i];
    for (i = p->length; i > 0; i--) {
        Value *part = p->part[i - 1];
        spend(k);
        if (product_of(part) != NULL)
            v = v == NULL ? part : finite_node(k, F_PLUS, part, v, NULL);
    }
    return v == NULL ? dyadic_value(k, 0, 0) : v;
}

static uint64_t magnitude(int64_t n)
{
    return n < 0 ? (uint64_t)-n : (uint64_t)n;
}

/* Each number that is kept has a magnitude up to SIZE_BOUND and a scale up to
   SCALE_BOUND. */
static Value *bounded_factor(Kernel *k, int64_t n, unsigned scale)
{
    Value *v = dyadic_value(k, n, scale);
    if (magnitude(v->literal.dyadic->n) > SIZE_BOUND || v->literal.dyadic->scale > SCALE_BOUND)
        fault(k, k->start, &poly_limit);
    return v;
}

/* The numerator of d at a larger scale. The test comes before the product, so
   the magnitude of the result is at most SIZE_BOUND. */
static int64_t numerator(Kernel *k, Dyadic d, unsigned scale)
{
    unsigned shift = scale - d.scale;
    if (magnitude(d.n) > SIZE_BOUND >> shift)
        fault(k, k->start, &poly_limit);
    return d.n * ((int64_t)1 << shift);
}

/* The magnitude of the sum is at most 2^63 - 2, which is in int64_t. */
static Value *add_factors(Kernel *k, Dyadic a, Dyadic b)
{
    unsigned scale = a.scale > b.scale ? a.scale : b.scale;
    return bounded_factor(k, numerator(k, a, scale) + numerator(k, b, scale), scale);
}

/* Either numerator can cancel bits of the common denominator. Test the
   remaining factors before multiplying, even when the box bound is zero. */
static Value *multiply_factors(Kernel *k, Dyadic a, Dyadic b)
{
    unsigned scale = a.scale + b.scale;
    a.n = cancel_twos(k, a.n, &scale);
    b.n = cancel_twos(k, b.n, &scale);
    if (a.n != 0 && magnitude(b.n) > SIZE_BOUND / magnitude(a.n))
        fault(k, k->start, &poly_limit);
    return bounded_factor(k, a.n * b.n, scale);
}

/* A part with the factor 1 is its product. A factor of 0 gives NULL, because
   then there is no part. */
static Value *make_part(Kernel *k, Value *factor, Value *product)
{
    Dyadic *d = factor->literal.dyadic;
    if (d->n == 0)
        return NULL;
    if (product == NULL)
        return factor;
    return d->n == 1 && d->scale == 0 ? product : finite_node(k, F_SCALE, factor, product, NULL);
}

/* Add the factors of equal products, and keep each other part. */
Value *add_numbers(Kernel *k, Value *x, Value *y)
{
    Parts a, b, sum;
    uint64_t used = 0;
    unsigned i, j;
    read_parts(k, x, &a);
    read_parts(k, y, &b);
    sum.length = 0;
    for (i = 0; i < a.length; i++) {
        Value *part = a.part[i], *product = product_of(part);
        spend(k);
        j = find_part(k, &b, used, product);
        if (j < b.length) {
            used |= (uint64_t)1 << j;
            part = make_part(k, add_factors(k, factor_of(part), factor_of(b.part[j])), product);
        }
        if (part != NULL)
            add_part(k, &sum, part);
    }
    for (j = 0; j < b.length; j++) {
        spend(k);
        if ((used >> j & 1) == 0)
            add_part(k, &sum, b.part[j]);
    }
    return join_parts(k, &sum);
}

/* The factor is an L_GRID. */
Value *scale_number(Kernel *k, Value *factor, Value *x)
{
    Parts a, product;
    unsigned i;
    if (!is_literal(factor, L_GRID))
        exhausted(k);
    read_parts(k, x, &a);
    product.length = 0;
    for (i = 0; i < a.length; i++) {
        Value *part = make_part(k, multiply_factors(k, *factor->literal.dyadic, factor_of(a.part[i])), product_of(a.part[i]));
        spend(k);
        if (part != NULL)
            add_part(k, &product, part);
    }
    return join_parts(k, &product);
}

/* All atoms of the two products. The test of the degree comes first, so the
   result has at most DEGREE_BOUND atoms. */
static Value *join_products(Kernel *k, Value *a, Value *b)
{
    Factors p, q;
    unsigned i;
    read_factors(k, a, &p);
    read_factors(k, b, &q);
    if (p.degree + q.degree > DEGREE_BOUND)
        fault(k, k->start, &poly_limit);
    for (i = p.degree; i > 0; i--) {
        spend(k);
        b = b == NULL ? p.atom[i - 1] : finite_node(k, F_MUL, p.atom[i - 1], b, NULL);
    }
    return b;
}

/* A single multiplier preserves distinct products. For two sums of atoms
   with no atom in common, each pair is also unique. Only swapping the
   atoms could give the same product in another row. */
static int distinct_products(Kernel *k, Parts *a, Parts *b)
{
    unsigned i;
    if (a->length <= 1 || b->length <= 1)
        return 1;
    for (i = 0; i < b->length; i++) {
        spend(k);
        if (!is_atom(b->part[i]))
            return 0;
    }
    for (i = 0; i < a->length; i++) {
        spend(k);
        if (!is_atom(a->part[i]) || find_part(k, b, 0, a->part[i]) < b->length)
            return 0;
    }
    return 1;
}

/* Collect distinct products in one pass. Otherwise merge each row before
   adding the next, so equal products combine and may cancel. */
Value *multiply_numbers(Kernel *k, Value *x, Value *y)
{
    Parts a, b, row;
    Value *sum;
    int distinct;
    unsigned i, j;
    if (is_literal(x, L_GRID))
        return scale_number(k, x, y);
    if (is_literal(y, L_GRID))
        return scale_number(k, y, x);
    read_parts(k, x, &a);
    read_parts(k, y, &b);
    distinct = distinct_products(k, &a, &b);
    sum = NULL;
    row.length = 0;
    for (i = 0; i < a.length; i++) {
        spend(k);
        for (j = 0; j < b.length; j++) {
            Value *factor = multiply_factors(k, factor_of(a.part[i]), factor_of(b.part[j]));
            Value *part = make_part(k, factor, join_products(k, product_of(a.part[i]), product_of(b.part[j])));
            spend(k);
            if (part != NULL)
                add_part(k, &row, part);
        }
        if (!distinct) {
            Value *v = join_parts(k, &row);
            sum = sum == NULL ? v : add_numbers(k, sum, v);
            row.length = 0;
        }
    }
    return distinct ? join_parts(k, &row) : sum;
}

/* One side is a number form. Two numbers are equal if each part of one has a
   different part of the other with an equal product and an equal factor, and
   no part is left. The constant is one of the parts. */
int same_number(Kernel *k, Value *a, Value *b)
{
    Parts p, q;
    uint64_t used = 0;
    unsigned i;
    if ((!is_number(a) && !is_atom(a)) || (!is_number(b) && !is_atom(b)))
        return 0;
    read_parts(k, a, &p);
    read_parts(k, b, &q);
    if (p.length != q.length)
        return 0;
    for (i = 0; i < p.length; i++) {
        unsigned j = find_part(k, &q, used, product_of(p.part[i]));
        Dyadic x = factor_of(p.part[i]), y;
        spend(k);
        if (j == q.length)
            return 0;
        y = factor_of(q.part[j]);
        if (x.n != y.n || x.scale != y.scale)
            return 0;
        used |= (uint64_t)1 << j;
    }
    return 1;
}
