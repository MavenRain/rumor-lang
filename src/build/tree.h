/* The text of an item at fixed sizes as a tree with numbered names, and steps 1
   to 3 of section 7 of docs/IR.md on this tree. The checker never calls it. */
#ifndef RUMOR_BUILD_TREE_H
#define RUMOR_BUILD_TREE_H

#include "../store.h"
#include "cells.h"

/* `closed` in Trees has TREE_TERMS places, and at most one half of them is full. */
enum { TREE_NODES = 262144, TREE_NEST = 384, TREE_ITEMS = 1024, TREE_CONSTANTS = IR_OBJECTS, TREE_TERMS = 32768 };

/* The parts of a node, in their order:
   TREE_FUN      the body
   TREE_APPLY    the head, then the arguments that are not sizes
   TREE_LET      the value, then the body
   TREE_BUILTIN  the arguments that are not types, monoids or sizes
   TREE_SELECT   the operand, then one arm for each value of its type
   The other kinds have no parts. A TREE_TYPE is the value of a `let` that is a
   type and is written out. Step 3 leaves none of them. */
typedef enum {
    TREE_NAME, TREE_USE, TREE_FUN, TREE_APPLY, TREE_LET, TREE_BUILTIN, TREE_SELECT, TREE_NUMBER, TREE_CLOSED, TREE_TYPE
} TreeKind;

/* `name` is the number of a TREE_NAME, and the number that a TREE_FUN or a
   TREE_LET binds. `item` is the item that a TREE_USE names, and in each other
   node the item of its text. A TREE_USE has `sizes` if the item is a family.
   `text` is the word of a TREE_BUILTIN or the digits of a TREE_NUMBER. In a
   TREE_CLOSED, `name` is the place of its constant in `constant`. `open` is 1 if
   the text of the node names a size of its item, also in a written type, or if a
   part is open. */
typedef struct Tree Tree;
struct Tree {
    TreeKind kind;
    Builtin fn;
    int open;
    unsigned name;
    const Global *item;
    const Scope *sizes;
    Text text;
    /* B_PICK: the first index, the length, and `down` is 1 for the step -1. */
    uint64_t start, length;
    int down;
    Value *type;
    Position at;
    Tree *first, *next;
};

/* The value of a closed vector, step 2. A use of an item without arguments other
   than sizes has `item` and `sizes`, so all users of the name have one constant.
   Each other closed vector has `term`, its place in the text. */
typedef struct {
    const Term *term;
    const Global *item;
    const Scope *sizes;
    CellPart shape;
    Value *value;
} Constant;

/* A text from the store that was read again. `item` is NULL after a refusal. */
typedef struct StoredItem StoredItem;
struct StoredItem {
    StoredItem *older;
    const char *hash;
    StoredText row;
    File file;
    Slot *slots;
    const Item *item;
};

/* The nodes, the last number of a name, the checker and the refusal. `made` has
   one TREE_USE for each item and list of sizes, with the tree after step 2 as its
   part. `closed` has the terms that are constants, each at term_place. `texts` has
   the texts from the store, `text_bytes` is their size with their slots, and
   `stored` is their scope: it has each item that they name under its hash. The
   first parse of a text is in `arena`, which is zero between two texts. */
typedef struct {
    Kernel *k;
    Refusal *no;
    unsigned count, names, constants, terms;
    Tree *made;
    StoredItem *texts;
    uint64_t text_bytes;
    Unit stored;
    Identities known;
    Slot arena[MAX_SLOTS];
    Constant constant[TREE_CONSTANTS];
    const Term *closed[TREE_TERMS];
    Tree node[TREE_NODES];
} Trees;
Trees *trees_new(Kernel *k, Refusal *no);
void trees_free(Trees *t);

/* Both give NULL at a refusal. The first refusal stays. A new node has only its
   kind and its position. */
Tree *tree_refuse(Trees *t, const Fault *why, Text name, uint64_t got, uint64_t cap);
Tree *tree_node(Trees *t, TreeKind kind, Position at);

/* The declaration of an item, or NULL after a refusal. The text of an item from
   the store is read again and its hash is compared again. */
const Item *tree_text(Trees *t, const Global *item);

/* Calls `use` for each name of the term that the term does not bind itself, in
   the order of the text. */
typedef void (*NameUse)(void *to, const Token *name);
void tree_names(const Term *term, NameUse use, void *to);
/* The same without the names in the terms that are constants. */
void tree_names_left(const Trees *t, const Term *term, NameUse use, void *to);

/* A result of NULL or 0 is a refusal, and `no` of trees_new has it. The checker
   can also stop with its own fault, by k->stop. */
Tree *tree_of(Trees *t, const Global *item, const Scope *sizes);
/* unfold.c. A copy of this tree, which is made one time. */
Tree *item_tree(Trees *t, const Global *item, const Scope *sizes);
/* By numerals: a family from a file and the same one from the store are one
   definition, but the checker has a list of sizes for each of them. */
int equal_sizes(const Scope *a, const Scope *b);
/* The number in a value of one cell, or 0 after a refusal. */
int tree_cell(Trees *t, const Value *v, uint64_t max, uint64_t *out);

/* Each name that the tree binds gets a new number, so no name is caught. */
Tree *tree_copy(Trees *t, const Tree *from);

/* unfold.c. The first item that is placed is the first one of the list. */
typedef struct {
    unsigned count;
    const Global *item[TREE_ITEMS];
} Reached;
int reached_items(Trees *t, const Global *item, Reached *list);
/* The items that the body of an entry reaches. Its type and the entry itself are
   not in the list. */
int reached_by(Trees *t, const Global *entry, Reached *list);

/* The definitions that stay as a `fun`, step 7. A tree has one TREE_FUN for each
   argument. An IR program has at most IR_BODIES bodies, with the entries. */
enum { TREE_FUNS = 252 };
typedef struct {
    const Global *item;
    Tree *tree;
} Kept;
typedef struct {
    unsigned count;
    Kept fun[TREE_FUNS];
} Funs;
/* The place of the item in the list, from 1 on, or 0. */
unsigned kept_at(const Funs *funs, const Global *item);
/* The trees of all entries, none of them NULL: a place in each one counts. With
   NULL for `funs`, each definition goes to all its places. */
int unfold(Trees *t, Tree **entry, unsigned entries, const Reached *list, Funs *funs);

#endif
