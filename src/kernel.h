#ifndef RUMOR_KERNEL_H
#define RUMOR_KERNEL_H

#include <setjmp.h>
#include "identity.h"

/* The evaluator sees checked code only. Binder keys are fresh in the
   file. A global is closed, so each use shares its value. */
typedef enum {
    K_TYPE, K_I, K_ZERO, K_ONE, K_VAR, K_PI, K_FUN, K_PATH, K_LINE,
    K_APP, K_AT, K_MEET, K_JOIN, K_GLOBAL, K_LET, K_FINITE, K_LITERAL
} Op;

typedef struct Code Code;
typedef struct Value Value;
typedef struct Env Env;
typedef struct Scope Scope;
typedef struct Global Global;
typedef struct Unit Unit;
typedef struct Tube Tube;
typedef struct Schema Schema;
typedef struct Count Count;
typedef struct Monoid Monoid;
typedef struct Column Column;
typedef struct FiniteBlock FiniteBlock;
typedef struct Dyadic Dyadic;
typedef struct Row Row;

/* The key of a literal tells which one it has. An operation F_TABLE has a row.
   See finite.h. */
typedef union {
    Schema *schema;
    Count *number;
    Monoid *monoid;
    Column *column;
    Dyadic *dyadic;
    Row *row;
} Literal;

/* For a binder, a is the domain and b is the body. For a path type, a
   is the family, b and c are the ends. For a let, a is the value. For
   a finite operation, the key is the operation. F_NTH and F_CHOICE can
   carry a closed result type for the length-zero rule. A literal is
   closed, so its code is that of a global. */
struct Code {
    Op op;
    unsigned key;
    Code *a, *b, *c;
    Value *global;
    Value *result_type;
};

/* For a binder, a is the domain, and body and env are the closure. The
   key of a universe is its level. A neutral has a type, so that a path
   variable computes at each end. */
struct Value {
    Op op;
    unsigned key;
    Value *a, *b, *c;
    Value *type;
    Code *body;
    Env *env;
    Literal literal;
};

struct Env {
    Env *outer;
    unsigned key;
    Value *value;
};

/* Keep the code of local types and definitions. When a face fixes an
   earlier variable, later bindings must use their restricted types. */
struct Scope {
    Scope *outer;
    Text name;
    Code *domain, *definition;
    Value *type;
    Env *env;
};

/* The home is the file that declares the item. */
struct Global {
    Global *next;
    Text name;
    Value *type, *value;
    const Identity *identity;
    const Unit *home;
};

enum { MAX_FILES = 32 };

/* One file and its scope. It is open while its items are checked.
   all_from records whole imports by the source file's index. */
struct Unit {
    Unit *next;
    unsigned index;
    unsigned char all_from[MAX_FILES];
    int open;
    const char *path;
    File *file;
    Identities *known;
    Global *names[NAME_BUCKETS];
};

struct Tube {
    Tube *next;
    Position at;
    Value *dimension, *end;
    Code *body;
};

typedef union {
    Code code;
    Value value;
    Env env;
    Scope scope;
    Global global;
    Tube tube;
} Cell;

/* The fuel that all items of one check can use. A test sets a small total. */
#ifndef TOTAL_FUEL
#define TOTAL_FUEL 640000000u
#endif

/* Item fuel is for one item. Cells and files are for one check. An import
   uses fuel for the system calls that open its file. */
enum {
    IMPORT_FUEL = 8192,
    ITEM_FUEL = 65536,
    CHECK_DEPTH = 384,
    FILE_CELLS = 524288
};

/* The cells are last: check_file clears only the part before them. The rest
   is the part of the total that no item has. Empty is the fault for an item
   without fuel. */
typedef struct {
    Unit root;
    Unit *unit, *units;
    unsigned unit_count;
    Position start;
    Text item;
    unsigned fuel, rest, depth, used, fresh;
    const Fault *empty;
    FiniteBlock *blocks;
    size_t finite_bytes;
    Value interval, zero, one;
    unsigned typed, reused;
    jmp_buf stop;
    Cell cells[FILE_CELLS];
} Kernel;

typedef struct {
    Code *code;
    Value *type;
} Judgement;

extern const Fault unknown_name, type_mismatch;

/* A successful check_file leaves the root last. The next call invalidates
   the list. After a failed check the result is NULL. */
const Unit *checked_units(void);

/* The path of an imported file from the folder of the root. NULL for the root. */
const char *reported_path(const Unit *root, const Unit *unit);

/* fault and exhausted do not return. */
void fault(Kernel *k, Position at, const Fault *why);
void exhausted(Kernel *k);
void refuel(Kernel *k);
void charge(Kernel *k, unsigned units);
void spend(Kernel *k);
void enter(Kernel *k);
void leave(Kernel *k);
Cell *cell(Kernel *k);

Code *code(Kernel *k, Op op, Code *a, Code *b);
Code *binder_code(Kernel *k, Op op, unsigned key, Code *domain, Code *body);
Code *reference(Kernel *k, unsigned key);
Code *constant(Kernel *k, Value *closed);
Value *universe_value(Kernel *k, unsigned level);
Value *neutral(Kernel *k, unsigned key, Value *type);
Value *fresh(Kernel *k, Value *type);
Value *path_value(Kernel *k, Value *family, Value *left, Value *right);
Env *extend(Kernel *k, Env *env, unsigned key, Value *value);
Env *environment(Scope *scope);
Value *eval(Kernel *k, Code *e, Env *env);
Value *apply(Kernel *k, Value *fn, Value *arg);
Value *project(Kernel *k, Value *path, Value *index);
Code *quote(Kernel *k, Value *v);
int equal(Kernel *k, Value *a, Value *b);

/* The slot of a declared name, or the empty slot for a new one. */
Global **global_slot(Kernel *k, Unit *unit, Text name);
void check_items(Kernel *k, Unit *unit);
void import_item(Kernel *k, const Item *item);
void bring(Kernel *k, Position at, const Global *member);
void release_imports(Kernel *k);

/* The type and body of a def, law or contract. The result has no name yet. */
Global *checked_item(Kernel *k, const Item *item);

/* The work of the last check_file, with its imports: the items that the
   checker started to type, also a refused one, and the items that got the
   result of an equal item. */
typedef struct {
    unsigned typed, reused;
} Work;
Work checked_work(void);

/* As checked_item, but an item with the resolved text of an item that this
   check accepted gets the result of that item. The row gets both hashes.
   release_accepted forgets the items of the previous check. */
typedef enum { FROM_FILE, FROM_STORE } Origin;
Global *accepted_item(Kernel *k, Origin origin, const Identities *known, const Item *item, Identity *row);
void release_accepted(void);

/* Imports from the store. A hash in a term has a value only in a stored
   item. report_stored moves a fault in one to its import. release_stored
   frees the texts and names of the previous check. */
void release_stored(void);
void import_stored(Kernel *k, const Item *item);
const Global *stored_global(Kernel *k, Text token);
void report_stored(Kernel *k);

/* The parts of check_more in src/stored.c. */
void load_fresh(Kernel *k, const char *hash);
const Fault *stored_fault(int *refused);

size_t folder_length(const char *path);

Judgement infer(Kernel *k, Scope *s, Term *t);
Code *check(Kernel *k, Scope *s, Term *t, Value *expected);
Judgement formation(Kernel *k, Scope *s, Term *t);
int is_declared(Kernel *k, Scope *s, Text name);
Judgement lookup(Kernel *k, Scope *s, Token name);
Scope *bind_local(Kernel *k, Scope *s, Text name, Code *domain, Value *type, Code *definition);
void require_type(Kernel *k, Position at, Value *actual, Value *expected);
Value *end_value(Kernel *k, Token token);

Judgement path_type(Kernel *k, Scope *s, Term *t);
Judgement line_term(Kernel *k, Scope *s, Term *t, Value *expected);
Judgement reflection(Kernel *k, Term *t, Value *expected);
Judgement projection(Kernel *k, Scope *s, Term *t);
Judgement transport(Kernel *k, Scope *s, Term *t);
Judgement composition(Kernel *k, Scope *s, Term *t);

#endif
