/* A type as parts and cells, by section 6 of docs/IR.md, and the number of its
   values. The checker never calls it. */
#ifndef RUMOR_BUILD_CELLS_H
#define RUMOR_BUILD_CELLS_H

#include "../finite.h"
#include "ir.h"

enum { CELL_PARTS = 64, CELL_DEPTH = 4, CELL_KEYS = 64 };

/* One object. A single cell has the depth 0. The keys of a store have the depth
   1. The outer length is first. */
typedef struct {
    unsigned depth;
    uint64_t len[CELL_DEPTH], max;
} CellPart;

typedef struct {
    unsigned count;
    CellPart part[CELL_PARTS];
} Cells;

extern const Fault ir_form;

/* The number, or UINT64_MAX for each larger one. */
uint64_t digits_of(Text digits);

/* A result of 0 is a refusal. The first refusal stays. The checker can also stop
   with its own fault, by k->stop. */
int cells_of(Kernel *k, Value *type, Cells *out, Refusal *no);
int values_of(Kernel *k, Value *type, uint64_t *count, Refusal *no);

#endif
