/* The sizes of finite types. A size stays a formula until its digits are
   needed, so a large type costs only its description. */
#include "finite.h"
#include <stdio.h>
#include <string.h>

static const Fault finite_digits = {"FINITE_DIGITS", "finite numeral exceeds 128 digits", "use a shorter numeral or a symbolic size"};
static const Fault count_limit = {"COUNT_LIMIT", "class count exceeds the conversion limit", "keep the count symbolic or reduce the capacity"};

Count *decimal_count(Kernel *k, Position at, Text digits)
{
    Count *count;
    while (digits.len > 1 && digits.data[0] == '0') {
        spend(k);
        digits.data++;
        digits.len--;
    }
    if (digits.len > DIGIT_BOUND)
        fault(k, at, &finite_digits);
    count = finite_space(k, sizeof *count);
    count->form = DECIMAL;
    count->digits = digits;
    return count;
}

Count *natural(Kernel *k, unsigned n)
{
    Text digits;
    char *data = finite_space(k, 16);
    digits.len = (size_t)snprintf(data, 16, "%u", n);
    digits.data = data;
    return decimal_count(k, k->start, digits);
}

int decimal_less(Text a, Text b)
{
    return a.len < b.len || (a.len == b.len && memcmp(a.data, b.data, a.len) < 0);
}

static int is(Count *a, char digit)
{
    return a->form == DECIMAL && a->digits.len == 1 && a->digits.data[0] == digit;
}

static Count *compound(Kernel *k, CountForm form, Count *a, Count *b)
{
    Count *count = finite_space(k, sizeof *count);
    count->form = form;
    count->a = a;
    count->b = b;
    return count;
}

Count *opaque_count(Kernel *k)
{
    return compound(k, OPAQUE, NULL, NULL);
}

/* This test comes before the rules for 0 and 1. A box always has an
   element, but no rule here can say how many. */
static int opaque(Count *a, Count *b)
{
    return a->form == OPAQUE || b->form == OPAQUE;
}

Count *sum_count(Kernel *k, Count *a, Count *b)
{
    if (opaque(a, b))
        return opaque_count(k);
    if (is(a, '0'))
        return b;
    if (is(b, '0'))
        return a;
    return compound(k, PLUS, a, b);
}

Count *product_count(Kernel *k, Count *a, Count *b)
{
    if (opaque(a, b))
        return opaque_count(k);
    if (is(a, '0') || is(b, '0'))
        return natural(k, 0);
    if (is(a, '1'))
        return b;
    if (is(b, '1'))
        return a;
    return compound(k, TIMES, a, b);
}

Count *choices_count(Kernel *k, Count *keys, Count *items, unsigned last)
{
    Count *count;
    if (opaque(keys, items))
        exhausted(k);
    if (is(keys, '0') || is(items, '0') || last == 0)
        return natural(k, 1);
    count = compound(k, CHOICES, keys, items);
    count->last = last;
    return count;
}

Count *series_count(Kernel *k, Count *base, Count *last)
{
    if (opaque(base, last))
        return opaque_count(k);
    if (is(base, '0') || is(last, '0'))
        return natural(k, 1);
    return compound(k, SERIES, base, last);
}

int count_equal(Kernel *k, Count *a, Count *b)
{
    int same = 0;
    if (opaque(a, b))
        exhausted(k);
    if (a == b)
        return 1;
    if (a->form != b->form)
        return 0;
    enter(k);
    switch (a->form) {
    case OPAQUE:
        exhausted(k);
        break;
    case DECIMAL:
        same = same_text(a->digits, b->digits);
        break;
    case PLUS:
    case TIMES:
    case SERIES:
        same = count_equal(k, a->a, b->a) && count_equal(k, a->b, b->b);
        break;
    case CHOICES:
        same = a->last == b->last && count_equal(k, a->a, b->a) && count_equal(k, a->b, b->b);
        break;
    }
    leave(k);
    return same;
}

/* Four digits for each limb keep each step below 2^32. A number with no
   limb is above the limit. Zero has one limb. */
enum { BASE = 10000, LIMBS = DIGIT_BOUND / 4 };

typedef struct {
    unsigned used, limb[LIMBS];
} Integer;

static const Integer above = {0};

static Integer small(unsigned n)
{
    Integer r = {0};
    do {
        r.limb[r.used++] = n % BASE;
        n /= BASE;
    } while (n);
    return r;
}

static Integer read_digits(Kernel *k, Text digits)
{
    Integer r = {0};
    size_t i;
    for (i = 0; i < digits.len; i++) {
        size_t j = (digits.len - i - 1) / 4;
        spend(k);
        r.limb[j] = 10 * r.limb[j] + (unsigned)(digits.data[i] - '0');
    }
    r.used = (unsigned)(digits.len + 3) / 4;
    return r;
}

static Integer plus(Kernel *k, Integer a, Integer b)
{
    Integer r = {0};
    unsigned carry = 0, i;
    if (!a.used || !b.used)
        return above;
    r.used = a.used > b.used ? a.used : b.used;
    for (i = 0; i < r.used; i++) {
        spend(k);
        carry += a.limb[i] + b.limb[i];
        r.limb[i] = carry % BASE;
        carry /= BASE;
    }
    if (carry && r.used == LIMBS)
        return above;
    if (carry)
        r.limb[r.used++] = carry;
    return r;
}

static Integer times(Kernel *k, Integer a, Integer b)
{
    Integer r = {0};
    unsigned i, j;
    if (!a.used || !b.used || a.used + b.used > LIMBS + 1)
        return above;
    for (i = 0; i < a.used; i++) {
        unsigned carry = 0;
        for (j = 0; j < b.used; j++) {
            spend(k);
            carry += r.limb[i + j] + a.limb[i] * b.limb[j];
            r.limb[i + j] = carry % BASE;
            carry /= BASE;
        }
        if (carry && i + j == LIMBS)
            return above;
        if (carry)
            r.limb[i + j] = carry;
    }
    r.used = a.used + b.used < LIMBS ? a.used + b.used : LIMBS;
    while (r.used > 1 && !r.limb[r.used - 1])
        r.used--;
    return r;
}

/* 2^426 and each larger power of 2 or more have above 128 digits. */
enum { EXPONENT_BOUND = 425 };

static int single(Integer a, unsigned max)
{
    return a.used == 1 && a.limb[0] <= max;
}

/* a is not 0. */
static Integer previous(Kernel *k, Integer a)
{
    unsigned i = 0;
    while (a.limb[i] == 0) {
        spend(k);
        a.limb[i++] = BASE - 1;
    }
    a.limb[i]--;
    if (a.used > 1 && !a.limb[a.used - 1])
        a.used--;
    return a;
}

/* Divide a and *d by their greatest common divisor. *d is from 1 to
   CAPACITY_BOUND, so each step stays below 2^32. */
static Integer cancel(Kernel *k, Integer a, unsigned *d)
{
    unsigned i, rest = 0, x = *d, y;
    if (*d == 1)
        return a;
    for (i = a.used; i > 0; i--) {
        spend(k);
        rest = (rest * BASE + a.limb[i - 1]) % *d;
    }
    for (y = rest; y > 0;) {
        unsigned z = x % y;
        x = y;
        y = z;
    }
    for (rest = 0, i = a.used; x > 1 && i > 0; i--) {
        spend(k);
        rest = rest * BASE + a.limb[i - 1];
        a.limb[i - 1] = rest / x;
        rest %= x;
    }
    *d /= x;
    while (a.used > 1 && !a.limb[a.used - 1])
        a.used--;
    return a;
}

/* 1 + a * b + ... + C(a, last) * b^last: the maps with at most last keys.
   Each term is the one before times (a - i + 1) * b / i. The division comes
   first, so a result that fits never passes the limit on the way. A term
   above the limit makes the sum stop above the limit. */
static Integer choices(Kernel *k, Integer a, Integer b, unsigned last)
{
    Integer sum = small(1), term = small(1);
    unsigned i;
    if (!a.used || !b.used)
        return above;
    for (i = 1; i <= last && sum.used && !single(a, 0); i++) {
        unsigned d = i;
        Integer x = cancel(k, a, &d), y = cancel(k, b, &d);
        term = times(k, times(k, cancel(k, term, &d), x), y);
        sum = plus(k, sum, term);
        a = previous(k, a);
    }
    return sum;
}

/* 1 + a + a^2 + ... + a^b: the lists of at most b elements of a. */
static Integer series(Kernel *k, Integer a, Integer b)
{
    Integer r = small(1);
    unsigned n;
    if (!a.used || !b.used)
        return above;
    if (single(a, 0))
        return r;
    if (single(a, 1))
        return plus(k, b, r);
    if (!single(b, EXPONENT_BOUND))
        return above;
    for (n = b.limb[0]; n; n--) {
        spend(k);
        r = plus(k, times(k, r, a), small(1));
    }
    return r;
}

static Integer compute(Kernel *k, Count *count)
{
    Integer r = {0};
    enter(k);
    switch (count->form) {
    case OPAQUE:
        exhausted(k);
        break;
    case DECIMAL:
        r = read_digits(k, count->digits);
        break;
    case PLUS:
        r = plus(k, compute(k, count->a), compute(k, count->b));
        break;
    case TIMES:
        r = times(k, compute(k, count->a), compute(k, count->b));
        break;
    case CHOICES:
        r = choices(k, compute(k, count->a), compute(k, count->b), count->last);
        break;
    case SERIES:
        r = series(k, compute(k, count->a), compute(k, count->b));
        break;
    }
    leave(k);
    return r;
}

Count *to_digits(Kernel *k, Position at, Count *count)
{
    Integer n = compute(k, count);
    Text digits;
    char *data;
    if (!n.used)
        fault(k, at, &count_limit);
    data = finite_space(k, DIGIT_BOUND + 1);
    digits.len = (size_t)snprintf(data, DIGIT_BOUND + 1, "%u", n.limb[--n.used]);
    while (n.used) {
        spend(k);
        digits.len += (size_t)snprintf(data + digits.len, 5, "%04u", n.limb[--n.used]);
    }
    digits.data = data;
    return decimal_count(k, at, digits);
}
