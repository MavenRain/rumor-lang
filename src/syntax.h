#ifndef RUMOR_SYNTAX_H
#define RUMOR_SYNTAX_H

#include <stddef.h>
#include <sys/types.h>
#include "sha3.h"

enum {
    MAX_BYTES = 1048576,
    MAX_NAME = 255,
    MAX_SLOTS = 65536,
    MAX_DEPTH = 128
};

typedef struct {
    unsigned line, col;
} Position;

/* Text points into the source and lives as long as the source. */
typedef struct {
    const char *data;
    size_t len;
} Text;

typedef struct {
    const char *code, *message, *hint;
} Fault;

typedef enum {
    BAD, END, COMMENT, NAME, QUALIFIED, NUMBER, STRING, HASH,
    LPAREN, RPAREN, LBRACE, RBRACE, COMMA, COLON, ASSIGN, ARROW, FAT_ARROW,
    IMPORT, AS, DEF, LAW, CONTRACT, TOPOLOGY, PEER, PROVE,
    FUN, TYPE, FIN, PATH, PATHP, INTERVAL, MEET, JOIN, REFL,
    QUOT, CELL, COCELL, BY, LET, IN, LINE, AT, TRANSPORT, HCOMP, EQUAL,
    MONOID, PRESENT, PUSH, OBSERVE, SELECT, TRUNC, MINUS
} Kind;

/* A BAD token has a fault, and its position is that of the bad byte. */
typedef struct {
    Kind kind;
    Position at;
    Text text;
    const Fault *fault;
} Token;

/* A copy of a Lexer reads ahead without an effect on the original. */
typedef struct {
    Text source;
    size_t pos;
    Position at;
} Lexer;

typedef struct Term Term;
typedef struct Arg Arg;
typedef struct Field Field;
typedef struct TableEntry TableEntry;
typedef struct Face Face;
typedef struct Selection Selection;
typedef struct Item Item;
typedef struct Comment Comment;

struct Arg {
    Term *term;
    Arg *next;
};

/* A table index or an image has first. An answer row has first and second,
   the answer and the next state. A query has first, its name, and arg. A
   choice has only arg. */
struct TableEntry {
    Token first, second;
    Term *arg;
    TableEntry *next;
};

/* A mapped field has a list of rows after its type. It can be empty. */
struct Field {
    Token name;
    Term *type;
    int mapped;
    TableEntry *rows;
    Field *next;
};

/* The dimension is a NAME, QUALIFIED, NUMBER or HASH. The end is a NUMBER. */
struct Face {
    Token dimension, end;
    Term *tube;
    Face *next;
};

typedef enum {
    ATOM, UNIVERSE, FINITE, APPLY, LAMBDA, PI, FUNCTION,
    SIMPLE_PATH, DEPENDENT_PATH, MEET_TERM, JOIN_TERM, QUOTIENT,
    LET_TERM, LINE_TERM, AT_TERM, TRANSPORT_TERM, HCOMP_TERM,
    MONOID_TERM, PRESENT_TERM, PUSH_TERM, OBSERVE_TERM, SELECT_TERM, TRUNC_TERM
} Form;

struct Term {
    Form form;
    Position at;
    union {
        Token atom;
        Text number;
        struct { Term *head; Arg *first, *last; } app;
        struct { Text name; Term *domain, *body; } binder;
        struct { Term *family, *left, *right; } path;
        struct { Term *left, *right; } pair;
        /* quot P has only presentation. The other forms have the rest. */
        struct { Kind kind; Field *fields; Term *monoid, *presentation; } quotient;
        struct { Text name; Term *type, *value, *body; } local;
        struct { Term *path, *index; } use;
        struct { Term *family, *from, *to, *value; } move;
        struct { Term *type, *base; Face *faces; } box;
        /* The depth is a NUMBER, or BAD when the table has none. */
        struct { Token size, unit, depth; TableEntry *rows; } table;
        /* A push has name, arg and target. Observe and select have target
           and entries. */
        struct { Token name; Term *arg, *target; TableEntry *entries; } operation;
        struct { int negative; Text level; Term *type; } trunc;
    } as;
};

struct Selection {
    Text name;
    Position at;
    Selection *next;
};

/* An import by hash has a name. An import by path can have a selection. */
struct Item {
    Token start;
    Text name;
    unsigned end_line;
    union {
        struct { Token source; Selection *names; } import;
        struct { Term *type, *body; } decl;
    } as;
    Item *next;
};

struct Comment {
    Token token;
    Comment *next;
};

typedef union {
    Term term;
    Arg arg;
    Field field;
    TableEntry entry;
    Face face;
    Selection selection;
    Item item;
    Comment comment;
} Slot;

/* The path is NULL for a fault in the file that the command names. */
typedef struct {
    const Fault *fault;
    Text def;
    Position at;
    const char *path;
} Diagnostic;

/* Identity of an open file or of a folder. */
typedef struct {
    dev_t device;
    ino_t inode;
} FileId;

/* The open file that supplied the source bytes, and the folder in its path
   as it was written. The imports of the file are relative to that folder. */
typedef struct {
    FileId file, folder;
} SourceId;

typedef struct Bound Bound;
typedef struct Identities Identities;
typedef struct Identity Identity;

/* The caller gives a zeroed arena of MAX_SLOTS slots. Imports are relative
   to the folder of the path, and a NULL path means the current folder. The
   store is the path of the database for imports from the store, and NULL
   means that there is none. Only the store of the root file is read. A
   check gives the known items and any diagnostic. Both stay valid until
   the next call to check_file. */
typedef struct {
    SourceId id;
    const char *path, *store;
    const Identities *known;
    Text source;
    Slot *arena;
    size_t used;
    Item *items;
    Comment *comments;
    unsigned parsed, typed, laws;
    Diagnostic error;
} File;

/* A bound name in scope. The index is the number of binders around it. */
struct Bound {
    Text name;
    unsigned index;
    const Bound *outer;
};

/* With a digest, the text goes into it and not into data. With known
   items, the text is the resolved text. */
typedef struct {
    char *data;
    size_t len;
    int full;
    unsigned depth;
    Sha3 *digest;
    const Identities *known;
    const Bound *bound;
    /* Only earlier rows are in scope when printing a checked item. */
    const Identity *before;
} Output;

extern const Fault limit_size, limit_print, limit_parts;

/* The checker and the hash command use the same name table layout. */
enum { NAME_BUCKETS = 4096 };
size_t name_bucket(Text name);
int same_text(Text a, Text b);

Lexer lexer_of(Text source);
Token lex(Lexer *lexer);

/* Returns 1, or 0 with file->error set. */
int parse_file(File *file);

/* Checks a parsed file and its imports. Each call replaces the typed and laws
   counts, which count only this file, and the known items. Returns 1, or 0
   with file->error set. */
int check_file(File *file);

/* Prints the canonical text. Sets out->full above MAX_BYTES. */
void print_file(Output *out, const File *file);

/* Print a def or a law, or only its type, and one LF. The name of the item
   is _ and there are no comments. */
void print_resolved_item(Output *out, const Item *item);
void print_resolved_type(Output *out, const Item *item);

#endif
