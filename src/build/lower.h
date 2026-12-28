/* From the entries of a build file to an IR program, sections 5 to 8 of
   docs/IR.md. The checker never calls it. A form that is not lowered yet is
   refused with IR_FORM. */
#ifndef RUMOR_BUILD_LOWER_H
#define RUMOR_BUILD_LOWER_H

#include "cells.h"
#include "tree.h"

/* The entries that a program gets. */
enum { WANT_BEGIN = 1, WANT_READY = 2, WANT_SEND = 4, WANT_RECEIVE = 8, WANT_ALL = 15 };

/* The entries with a Rumor term, in the order of the program. `in` is absent in
   `send`. `parts` is the number of objects in the result: the first one is for
   `out`, and the others are the new state. */
enum { ENTRY_SHAPES = 3 };
typedef struct {
    unsigned want;
    const char *name, *in, *out;
    unsigned in_depth, out_depth, parts;
} EntryShape;
extern const EntryShape entry_shape[ENTRY_SHAPES];

/* `entry` has the places of `entry_shape`. With no entry in `want` but `begin`, it
   still has `ready`, and only for the type of the state. */
typedef struct {
    const Global *entry[ENTRY_SHAPES];
    unsigned want;
} Entries;

/* An object. `ref` is 0 until a statement names the object. An object without a
   name gets the next one of w1, w2, and so on, at that moment. */
typedef struct {
    IrKind kind;
    const char *name;
    CellPart shape;
    Ref ref;
} Stored;

/* The objects of one value, side by side in the order of its cells. */
typedef struct {
    unsigned count;
    Stored *first;
} Slice;

/* A term of an index: a factor times an IR local or times a single cell. Each
   statement reads such a cell with a `let` of its own. One of the two is absent. */
enum { INDEX_TERMS = CELL_DEPTH, INDEX_CELLS = IR_LOCALS };
typedef struct IndexCell IndexCell;
typedef struct {
    Ref local;
    const IndexCell *cell;
    int64_t factor;
} IndexTerm;

typedef struct {
    int64_t constant;
    unsigned count;
    IndexTerm term[INDEX_TERMS];
} Index;

/* One cell of an object. Its own index can name cells too. */
struct IndexCell {
    Stored *object;
    Index at;
};

/* A part of one object. Its element [i, j, ..] is at + i * step[0] + j * step[1]. */
typedef struct {
    Stored *object;
    Index at;
    unsigned depth;
    uint64_t len[CELL_DEPTH];
    int64_t step[CELL_DEPTH];
} View;

/* The value of a numbered name or of an operand. */
typedef enum { HELD_NONE, HELD_OBJECTS, HELD_VIEW, HELD_LOCAL, HELD_NUMBER } HeldKind;
typedef struct {
    HeldKind kind;
    Slice objects;
    View view;
    Ref local;
    uint64_t number;
    const Tree *let;
} Held;

/* A vector that is calculated before the statement that reads it. The `let`s of
   such an operand have their node in `let` of their value. */
typedef struct Ready Ready;
struct Ready {
    const Tree *tree;
    Held held;
    const Ready *up;
};

/* A list of statements. */
typedef struct {
    Ref first, last;
} Block;

/* The objects and the body of a `fun`. A call writes the arguments, side by side,
   and reads the results. `made`: it has its objects. `listed`: it is in the order
   of the program, or its body is searched for calls now. */
typedef struct {
    int made, listed;
    Slice arguments, results;
    Ref body;
} Fun;

/* Places in `funs`, each one time. */
typedef struct {
    unsigned count, at[TREE_FUNS];
} Calls;

/* `into` gets the next statement. `bound` has the value of each numbered name of
   the tree: its place, an IR local or a number. `fun` has one place for each
   definition in `funs`, and `made` of them have a body. `calls` gets each `fun`
   at its first `call` in a body, and `order` has the order of the program.
   `draft` is the first writing, see lower.c. `constants` has the object of each
   constant of the trees, in their order. */
typedef struct {
    Stored *constants;
    Funs funs;
    Fun fun[TREE_FUNS];
    Calls *calls, order;
    unsigned made;
    Kernel *k;
    Trees *t;
    Ir *ir, *draft;
    Refusal *no;
    Block *into;
    Held *bound;
    const Ready *ready;
    unsigned used, works, consts, cells;
    IndexCell cell[INDEX_CELLS];
    Stored stored[IR_OBJECTS];
} Lowering;

/* The caller owns the Lowering, because the checker can stop by k->stop. */
Lowering *lowering_new(Kernel *k, Ir *out, Refusal *no);
void lowering_free(Lowering *l);
int lower(Lowering *l, const Entries *entries);
/* A `fun` gets its objects before its first `call` and before its body. */
int fun_places(Lowering *l, unsigned at);

/* forms.c. A result of 0 is a refusal, and `no` has it. */
int refuse_form(Lowering *l, const char *what);
/* With `names`, each object is named at once. */
int new_objects(Lowering *l, IrKind kind, const Cells *cells, const char *const *names, Slice *out);
int work_objects(Lowering *l, Value *type, Slice *out);
/* A place for each constant of the trees. The text gives it a name and its cells. */
int const_objects(Lowering *l);
Held held_objects(Slice objects);
/* The statements that write the value of a tree. */
int store(Lowering *l, const Tree *n, const Slice *to);
int copy_cells(Lowering *l, const Slice *from, const Slice *to);

/* ports.c. The hash of the type of an entry in std/entry.rumor. */
extern const Fault ir_entry;
const char *entry_hash(unsigned want);
int state_objects(Lowering *l, Value *peer, Slice *out);
int begin_objects(Lowering *l, Value *peer, Slice *out);
/* The object for the first of the `parts` of a type, with `depth` indexes. */
int port_object(Lowering *l, IrKind kind, const char *name, Value *type, unsigned parts, unsigned depth, Slice *out);

#endif
