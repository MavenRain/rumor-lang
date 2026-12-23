/* Imports from the store. A stored text is input, not proof: its hash is
   compared, and then the checker reads it as it reads a file. Each hash is
   checked one time in a check. */
#include <stdlib.h>
#include <string.h>
#include "kernel.h"
#include "store.h"

static const Fault no_module = {"IMPORT_MISSING", "the store has no module with this name", "add the file of the module or correct the name"};
static const Fault no_hash = {"IMPORT_MISSING", "the store has no definition with this hash", "add the file of the definition or correct the hash"};
static const Fault too_many = {"IMPORT_LIMIT", "a check reads more than 4096 stored definitions or 32 MiB of them", "import fewer modules"};

enum { MAX_STORED = 4096, STORED_BYTES = 33554432 };

/* A definition is open until its dependencies and then its text are
   checked. below is the definition that needs it. */
typedef struct Stored Stored;
struct Stored {
    Stored *older, *below;
    int open;
    Lexer rest;
    StoredText row;
    Identity identity;
    Global global;
};

/* A whole import of a module into one file. */
typedef struct Mark Mark;
struct Mark {
    Mark *older;
    const Unit *unit;
    Text module;
};

/* A name row that the check read. */
typedef struct Named Named;
struct Named {
    Named *older;
    StoredName row;
};

/* The unit of all stored items has no names, so a stored text cannot use a
   name of the importing file. It is not in the list of units, because it has
   no source file. Checked values keep no pointer into the arena, so each
   item can use it again. They point into the text. */
static struct {
    Stored *buckets[NAME_BUCKETS];
    Named *names;
    Mark *marks;
    unsigned count;
    size_t bytes;
    Unit *importer;
    Position at;
    Unit unit;
    File file;
} loader;
static Slot arena[MAX_SLOTS];

/* This table stays empty. A const table would make the program file large. */
static Identities none;

/* Each block is in one of the three lists before a fault can occur. Names
   and diagnostics point into the blocks until the next check. */
void release_stored(void)
{
    size_t i;
    for (i = 0; i < NAME_BUCKETS; i++)
        while (loader.buckets[i] != NULL) {
            Stored *s = loader.buckets[i];
            loader.buckets[i] = s->older;
            free((char *)s->row.text.data);
            free(s);
        }
    while (loader.names != NULL) {
        Named *named = loader.names;
        loader.names = named->older;
        free((char *)named->row.name.data);
        free(named);
    }
    while (loader.marks != NULL) {
        Mark *mark = loader.marks;
        loader.marks = mark->older;
        free(mark);
    }
    memset(arena, 0, loader.file.used * sizeof *arena);
    memset(&loader, 0, sizeof loader);
}

static void refuse_unless(Kernel *k, const Fault *why)
{
    if (why != NULL)
        fault(k, loader.at, why);
}

/* A limit of the checker is not damage. All other faults in a stored item
   are. The position is that of the import. */
void report_stored(Kernel *k)
{
    const Fault *why = loader.file.error.fault;
    Diagnostic *error;
    if (k->unit != &loader.unit)
        return;
    k->unit = loader.importer;
    error = &k->unit->file->error;
    memset(error, 0, sizeof *error);
    error->fault = strcmp(why->code, "CHECK_FUEL") == 0 ? why : &store_invalid;
    error->at = loader.at;
}

/* Hashes are in lower case in the store. A source file can use upper case. */
static void lower_hash(char out[HASH_LEN + 1], Text token)
{
    size_t i;
    for (i = 0; i < HASH_LEN; i++) {
        char c = token.data[i + 1];
        out[i] = c >= 'A' && c <= 'F' ? (char)(c - 'A' + 'a') : c;
    }
    out[HASH_LEN] = '\0';
}

static Stored *find(const char *hash)
{
    Text key = {hash, HASH_LEN};
    Stored *s = loader.buckets[name_bucket(key)];
    while (s != NULL && strcmp(s->identity.hash, hash) != 0)
        s = s->older;
    return s;
}

static int hash_is(Text text, const char *hash)
{
    static const char prefix[] = "rumor-v1\n";
    Sha3 digest = {{0}, 0};
    char actual[HASH_LEN + 1];
    sha3_feed(&digest, prefix, sizeof prefix - 1);
    sha3_feed(&digest, text.data, text.len);
    sha3_finish(&digest, actual);
    return strcmp(actual, hash) == 0;
}

static Stored *fetch(Kernel *k, const char *hash, const Fault *absent, Stored *below)
{
    Text key = {hash, HASH_LEN};
    Stored *s, **bucket = &loader.buckets[name_bucket(key)];
    if (loader.count == MAX_STORED)
        fault(k, loader.at, &too_many);
    s = calloc(1, sizeof *s);
    if (s == NULL)
        exhausted(k);
    memcpy(s->identity.hash, hash, HASH_LEN);
    s->open = 1;
    s->below = below;
    s->older = *bucket;
    *bucket = s;
    refuse_unless(k, store_text(hash, &s->row));
    if (s->row.text.data == NULL)
        fault(k, loader.at, absent);
    if (s->row.text.len > STORED_BYTES - loader.bytes)
        fault(k, loader.at, &too_many);
    if (!hash_is(s->row.text, hash))
        fault(k, loader.at, &store_invalid);
    loader.count++;
    loader.bytes += s->row.text.len;
    s->rest = lexer_of(s->row.text);
    return s;
}

/* The text must be the resolved text of one item, and its type must have
   the type hash of the row. */
static void check_stored(Kernel *k, Stored *s)
{
    Text blank = {"_", 1};
    File *file = &loader.file;
    Item *item;
    memset(arena, 0, file->used * sizeof *arena);
    memset(file, 0, sizeof *file);
    file->arena = arena;
    file->source = s->row.text;
    loader.unit.file = file;
    loader.unit.known = &none;
    k->unit = &loader.unit;
    if (!parse_file(file))
        longjmp(k->stop, 1);
    item = file->items;
    if (item == NULL || item->next != NULL || (item->start.kind != DEF && item->start.kind != LAW) || !same_text(item->name, blank))
        fault(k, loader.at, &store_invalid);
    k->start = item->start.at;
    refuel(k);
    s->global = *checked_item(k, item);
    hash_item(&s->identity, &none, item);
    if (!hash_is(s->row.text, s->identity.hash) || strcmp(s->identity.type_hash, s->row.type_hash) != 0)
        fault(k, loader.at, &store_invalid);
    k->unit = loader.importer;
    k->start = loader.at;
}

/* The stack is a list, so a long chain of dependencies is safe. */
static Stored *load(Kernel *k, const char *hash, const Fault *absent)
{
    Stored *top, *wanted = find(hash);
    if (wanted != NULL)
        return wanted;
    top = wanted = fetch(k, hash, absent, NULL);
    while (top != NULL) {
        Token t = lex(&top->rest);
        if (t.kind == BAD)
            fault(k, loader.at, &store_invalid);
        if (t.kind == HASH) {
            char name[HASH_LEN + 1];
            Stored *used;
            lower_hash(name, t.text);
            used = find(name);
            if (used == NULL)
                top = fetch(k, name, &store_invalid, top);
            else if (used->open)
                fault(k, loader.at, &store_invalid);
        } else if (t.kind == END) {
            check_stored(k, top);
            top->open = 0;
            top = top->below;
        }
    }
    return wanted;
}

const Global *stored_global(Kernel *k, Text token)
{
    char hash[HASH_LEN + 1];
    Stored *s;
    if (k->unit != &loader.unit)
        return NULL;
    lower_hash(hash, token);
    s = find(hash);
    return s != NULL && !s->open ? &s->global : NULL;
}

static void bring_stored(Kernel *k, Stored *s, Text name)
{
    Identity identity = s->identity;
    Global g = s->global;
    identity.name = name;
    g.name = name;
    g.identity = &identity;
    g.home = NULL;
    bring(k, loader.at, &g);
}

static const StoredName *next_name(Kernel *k, Text module, Text before)
{
    Named *named = calloc(1, sizeof *named);
    if (named == NULL)
        exhausted(k);
    named->older = loader.names;
    loader.names = named;
    refuse_unless(k, store_name(module, before, &named->row));
    return &named->row;
}

/* A name row refers to a definition, so a missing one is damage. */
static void import_module(Kernel *k, Text module)
{
    Mark *mark;
    const StoredName *row;
    Text first = {"", 0};
    int found;
    for (mark = loader.marks; mark != NULL; mark = mark->older)
        if (mark->unit == k->unit && same_text(mark->module, module))
            return;
    refuse_unless(k, store_module(module, &found));
    if (!found)
        fault(k, loader.at, &no_module);
    for (row = next_name(k, module, first); row->name.data != NULL; row = next_name(k, module, row->name))
        bring_stored(k, load(k, row->hash, &store_invalid), row->name);
    mark = malloc(sizeof *mark);
    if (mark == NULL)
        exhausted(k);
    *mark = (Mark){loader.marks, k->unit, module};
    loader.marks = mark;
}

void import_stored(Kernel *k, const Item *item)
{
    Token source = item->as.import.source;
    char hash[HASH_LEN + 1];
    loader.importer = k->unit;
    loader.at = source.at;
    k->start = source.at;
    charge(k, IMPORT_FUEL);
    refuse_unless(k, store_read(k->root.file->store));
    if (source.kind != HASH) {
        import_module(k, source.text);
        return;
    }
    lower_hash(hash, source.text);
    bring_stored(k, load(k, hash, &no_hash), item->name);
}
