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

/* A mapped field has a list of rows after its type. It can be empty. A mapped
   cell can have a function there: then it has an image and no rows. */
struct Field {
    Token name;
    Term *type;
    int mapped;
    Term *image;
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
    ATOM, UNIVERSE, FINITE, SIZED_FINITE, APPLY, LAMBDA, PI, FUNCTION,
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
        /* Fin with a size in parentheses. */
        Term *size;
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

/* An import by hash has a name. An import by path can have a selection. A def
   or a law with sizes is a family. */
struct Item {
    Token start;
    Text name;
    unsigned end_line;
    union {
        struct { Token source; Selection *names; } import;
        struct { Selection *sizes; Term *type, *body; } decl;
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

/* The path is NULL for a fault in the file that the command names. For a fault
   in a size family, def and at are those of the outermost use. The other
   members are for the innermost expansion: its name at the use, its sizes, and
   the position in the text of the family. Without a family the name is empty. */
typedef struct {
    const Fault *fault;
    Text def;
    Position at;
    const char *path;
    Text family;
    const struct Scope *sizes;
    Position inner;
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

/* Why a resolved text is not sufficient to know an item: the item has a hash
   as a term, it has an undeclared name that can look like an index, or the
   search for a name stopped early. */
enum { HAS_HASH = 1, OPEN_NAME = 2, CUT_SHORT = 4 };

/* Gives names to a resolved text. A bound name is the prefix and its index.
   name_of gives the text for a hash, which starts with #. free_name gets
   each name that is not bound and is not a known item. It can be NULL. */
typedef struct {
    const char *prefix;
    void *view;
    Text (*name_of)(void *view, Text hash);
    void (*free_name)(void *view, Text name);
} Naming;

/* With a digest, the text goes into it and not into data, and only len
   counts it. With known items, the text is the resolved text. A naming
   needs known items. */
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
    /* The number of steps that remain to search for names. NULL is no limit. */
    unsigned *search;
    unsigned doubt;
    const Naming *naming;
    /* A resolved name required parentheses beyond the depth limit. */
    int too_deep;
} Output;

extern const Fault limit_size, limit_print, limit_parts, limit_depth;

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

/* check_begin is check_file, but an accepted check stays open for check_more.
   Then call check_end. check_more checks one new text of an update and the
   texts that it uses. A size family gets only a check of its names and hashes.
   check_more returns NULL or a fault, and sets refused when the checker refuses
   the new text. After a fault only check_end is permitted. */
int check_begin(File *file);
const Fault *check_more(const Identity *row, int *refused);
void check_end(void);

/* Prints the canonical text. Sets out->full above MAX_BYTES. */
void print_file(Output *out, const File *file);

/* Print a def, a law or a contract, or only its type, and one LF. The name of the item
   is _ and there are no comments. */
void print_resolved_item(Output *out, const Item *item);
void print_resolved_type(Output *out, const Item *item);

/* The parts of a file that has no source: a def or a law with the given
   name and one LF, and any other text. */
void print_named_item(Output *out, const Item *item, Text name);
void print_text(Output *out, Text value);

#endif
