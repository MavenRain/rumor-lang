/* The table of section 6 of docs/IR.md. */
#include <string.h>
#include "cells.h"

/* The most values of a type: a cell has 32 bits. */
#define CELL_VALUES 4294967296u

const Fault ir_form = {"IR_FORM", "the build has no form for this type or term", "use a form of docs/IR.md"};

static int refuse(Refusal *no, const Fault *why, const char *name, uint64_t got, uint64_t cap)
{
    if (no->why == NULL)
        *no = (Refusal){why, {name, strlen(name)}, got, cap};
    return 0;
}

uint64_t digits_of(Text digits)
{
    uint64_t n = 0;
    size_t i;
    for (i = 0; i < digits.len; i++) {
        uint64_t digit = (uint64_t)(digits.data[i] - '0');
        if (n > (UINT64_MAX - digit) / 10)
            return UINT64_MAX;
        n = 10 * n + digit;
    }
    return n;
}

static int within(uint64_t n, uint64_t *count, Refusal *no)
{
    *count = n;
    return n <= CELL_VALUES || refuse(no, &ir_width, "values of a type", n, CELL_VALUES);
}

static int product(uint64_t a, uint64_t b, uint64_t *count, Refusal *no)
{
    return within(b != 0 && a > UINT64_MAX / b ? UINT64_MAX : a * b, count, no);
}

/* The numbers of a vector. A length is at most LENGTH_BOUND and there are at
   most NEST_BOUND of them. */
static uint64_t numbers(const Monoid *m)
{
    uint64_t n = 1;
    for (; m->form == M_POWER; m = m->base)
        n *= m->length;
    return n;
}

static int modular(const Monoid *m, Refusal *no)
{
    return m->form == M_MOD || refuse(no, &ir_width, "a number with a sign", 0, 0);
}

static int vector_values(const Monoid *m, uint64_t *count, Refusal *no)
{
    uint64_t left = numbers(m);
    *count = 1;
    if (left == 0)
        return 1;
    while (m->form == M_POWER)
        m = m->base;
    if (!modular(m, no))
        return 0;
    while (left > 0 && product(*count, m->size, count, no))
        left--;
    return left == 0;
}

static int values(Kernel *k, const Schema *p, uint64_t *count, Refusal *no)
{
    uint64_t a = 0, b = 0;
    switch (p->shape) {
    case INDEXED:
        return within(digits_of(to_digits(k, k->start, p->count)->digits), count, no);
    case LOGICAL:
        return within(2, count, no);
    case SINGLE:
        return within(1, count, no);
    case PRODUCT:
        return values(k, p->a, &a, no) && values(k, p->b, &b, no) && product(a, b, count, no);
    case OPTIONAL:
        return values(k, p->a, &a, no) && within(a + 1, count, no);
    case TAGGED:
        return values(k, p->a, &a, no) && values(k, p->b, &b, no) && within(a + b, count, no);
    case BOX:
        return vector_values(p->monoid, count, no);
    case CARRIER:
    case CELLS:
    case COCELLS:
    case WORDS:
    case MAPPING:
    case SUBSET:
    case SIGMA:
    case SQUASH:
    case CUT:
        break;
    }
    return refuse(no, &ir_form, "the values of a type", 0, 0);
}

static int add(Cells *out, const CellPart *part, Refusal *no)
{
    if (part->max > UINT32_MAX)
        return refuse(no, &ir_width, "the max of a cell", part->max, UINT32_MAX);
    if (out->count == CELL_PARTS)
        return refuse(no, &ir_limit, "parts of a type", CELL_PARTS + 1, CELL_PARTS);
    out->part[out->count++] = *part;
    return 1;
}

static int cell_add(Cells *out, uint64_t max, Refusal *no)
{
    CellPart one = {0, {0}, 0};
    one.max = max;
    return add(out, &one, no);
}

static int vector_cells(const Monoid *m, Cells *out, Refusal *no)
{
    CellPart all = {0, {0}, 0};
    if (numbers(m) == 0)
        return 1;
    for (; m->form == M_POWER; m = m->base) {
        if (all.depth == CELL_DEPTH)
            return refuse(no, &ir_limit, "indexes of a part", CELL_DEPTH + 1, CELL_DEPTH);
        all.len[all.depth++] = m->length;
    }
    if (!modular(m, no))
        return 0;
    all.max = (uint64_t)m->size - 1;
    return add(out, &all, no);
}

static int parts(Kernel *k, const Schema *p, Cells *out, Refusal *no);

/* The keys, then `over`. A map has the value + 1 in the cell of a key. */
static int store_cells(Kernel *k, const Schema *p, Cells *out, Refusal *no)
{
    Refusal key = {0};
    Cells item = {0};
    CellPart all = {1, {0}, 1};
    if (!values(k, p->a, &all.len[0], &key) || all.len[0] > CELL_KEYS)
        return refuse(no, &ir_form, "elements of a key type", key.why != NULL ? key.got : all.len[0], CELL_KEYS);
    if (p->shape == MAPPING) {
        if (!parts(k, p->b, &item, no))
            return 0;
        if (item.count != 1 || item.part[0].depth != 0)
            return refuse(no, &ir_form, "cells of a value of a map", item.count, 1);
        all.max = item.part[0].max + 1;
    }
    return (all.len[0] == 0 || add(out, &all, no)) && cell_add(out, 1, no);
}

static int parts(Kernel *k, const Schema *p, Cells *out, Refusal *no)
{
    uint64_t count = 0;
    switch (p->shape) {
    case INDEXED:
    case LOGICAL:
        if (!values(k, p, &count, no))
            return 0;
        return count > 0 ? cell_add(out, count - 1, no) : refuse(no, &ir_form, "a type without a value", 0, 0);
    case SINGLE:
        return 1;
    case PRODUCT:
        return parts(k, p->a, out, no) && parts(k, p->b, out, no);
    case OPTIONAL:
        return cell_add(out, 1, no) && parts(k, p->a, out, no);
    case TAGGED:
        return cell_add(out, 1, no) && parts(k, p->a, out, no) && parts(k, p->b, out, no);
    case MAPPING:
    case SUBSET:
        return store_cells(k, p, out, no);
    case BOX:
        return vector_cells(p->monoid, out, no);
    case CARRIER:
    case CELLS:
    case COCELLS:
    case WORDS:
    case SIGMA:
    case SQUASH:
    case CUT:
        break;
    }
    return refuse(no, &ir_form, "the cells of a type", 0, 0);
}

int cells_of(Kernel *k, Value *type, Cells *out, Refusal *no)
{
    const Schema *p = schema_of(type);
    out->count = 0;
    return p != NULL ? parts(k, p, out, no) : refuse(no, &ir_form, "a type that is not finite", 0, 0);
}

int values_of(Kernel *k, Value *type, uint64_t *count, Refusal *no)
{
    const Schema *p = schema_of(type);
    return p != NULL ? values(k, p, count, no) : refuse(no, &ir_form, "a type that is not finite", 0, 0);
}
