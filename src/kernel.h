#ifndef RUMOR_KERNEL_H
#define RUMOR_KERNEL_H

#include <setjmp.h>
#include "syntax.h"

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
typedef struct Tube Tube;
typedef struct Schema Schema;
typedef struct Count Count;
typedef struct Monoid Monoid;
typedef struct Column Column;
typedef struct FiniteBlock FiniteBlock;

/* The key of a literal tells which one it has. See finite.h. */
typedef union {
    Schema *schema;
    Count *number;
    Monoid *monoid;
    Column *column;
} Literal;

/* For a binder, a is the domain and b is the body. For a path type, a
   is the family, b and c are the ends. For a let, a is the value. For
   a finite operation, the key is the operation. A literal is closed, so
   its code is that of a global. */
struct Code {
    Op op;
    unsigned key;
    Code *a, *b, *c;
    Value *global;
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

struct Global {
    Global *next;
    Text name;
    Value *type, *value;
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

/* Fuel is for one item. Cells are for one file. */
enum {
    ITEM_FUEL = 65536,
    CHECK_DEPTH = 384,
    FILE_CELLS = 524288,
    BUCKETS = 4096
};

/* The cells are last: check_file clears only the part before them. */
typedef struct {
    File *file;
    Position start;
    Text item;
    unsigned fuel, depth, used, fresh;
    FiniteBlock *blocks;
    size_t finite_bytes;
    Value interval, zero, one;
    Global *names[BUCKETS];
    jmp_buf stop;
    Cell cells[FILE_CELLS];
} Kernel;

typedef struct {
    Code *code;
    Value *type;
} Judgement;

extern const Fault unknown_name, type_mismatch;

/* fault and exhausted do not return. */
void fault(Kernel *k, Position at, const Fault *why);
void exhausted(Kernel *k);
void spend(Kernel *k);
void enter(Kernel *k);
void leave(Kernel *k);
Cell *cell(Kernel *k);
int same_text(Text a, Text b);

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

Judgement infer(Kernel *k, Scope *s, Term *t);
Code *check(Kernel *k, Scope *s, Term *t, Value *expected);
Judgement formation(Kernel *k, Scope *s, Term *t);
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
