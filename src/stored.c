/* Imports from the store. A stored text is input, not proof: its hash is
   compared, and then the checker reads it as it reads a file. Each hash is
   checked one time in a check. */
#include <stdlib.h>
#include <string.h>
#include "kernel.h"
#include "store.h"
#include "update.h"

static const Fault no_module = {"IMPORT_MISSING", "the store has no module with this name", "add the file of the module or correct the name"};
static const Fault no_hash = {"IMPORT_MISSING", "the store has no definition with this hash", "add the file of the definition or correct the hash"};
static const Fault too_many = {"IMPORT_LIMIT", "a check reads more than 4096 stored definitions or 32 MiB of them", "import fewer modules"};

enum { MAX_STORED = 4096, STORED_BYTES = 33554432 };

/* Each use of a family reads its parsed text, also after the loader has parsed
   later items. Thus a stored family has its own copy. */
typedef struct {
    File file;
    Slot slots[];
} FamilyText;

/* A definition is open until its dependencies and then its text are
   checked. below is the definition that needs it. */
typedef struct Stored Stored;
struct Stored {
    Stored *older, *below;
    int open, affected;
    Lexer rest;
    StoredText row;
    Identity identity;
    Global global;
    FamilyText *family;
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
    Fresh *offered[NAME_BUCKETS];
    const Stored *now;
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
            free(s->family);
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
   are, and also a fault that is not known. */
static const Fault *limit_or_damage(const Fault *why)
{
    static const char *const limits[] = {"CHECK_FUEL", "FAMILY_LIMIT", "POLY_LIMIT", "IMPORT_LIMIT"};
    size_t i;
    for (i = 0; why != NULL && i < sizeof limits / sizeof *limits; i++)
        if (strcmp(why->code, limits[i]) == 0)
            return why;
    return &store_invalid;
}

/* The position is that of the import. The fault is in the file that the unit
   had last. That is the text of a family if the fault was in its expansion. */
void report_stored(Kernel *k)
{
    const File *last = loader.unit.file;
    Diagnostic *error;
    if (k->unit != &loader.unit)
        return;
    k->unit = loader.importer;
    error = &k->unit->file->error;
    memset(error, 0, sizeof *error);
    error->fault = limit_or_damage(last->error.fault);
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

int names_hash(Text token, const char *hash)
{
    char name[HASH_LEN + 1];
    lower_hash(name, token);
    return strcmp(name, hash) == 0;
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

static const Fresh *offer_of(const char *hash)
{
    Text key = {hash, HASH_LEN};
    const Fresh *fresh = loader.offered[name_bucket(key)];
    while (fresh != NULL && strcmp(fresh->row->hash, hash) != 0)
        fresh = fresh->older;
    return fresh;
}

/* The loader frees each text that it has, so it gets a copy. */
static void copy_fresh(Kernel *k, const Fresh *fresh, StoredText *row)
{
    static char printed[MAX_BYTES];
    Text text = fresh->text;
    char *copy;
    if (fresh->item != NULL) {
        Output out = {printed, 0, 0, 0, NULL, fresh->unit->known, NULL, fresh->row};
        print_resolved_item(&out, fresh->item);
        text.data = printed;
        text.len = out.len;
    }
    copy = malloc(text.len);
    if (copy == NULL)
        exhausted(k);
    memcpy(copy, text.data, text.len);
    row->text.data = copy;
    row->text.len = text.len;
    memcpy(row->type_hash, fresh->row->type_hash, sizeof row->type_hash);
}

/* A new text of an update comes before the store. It has its own limits. */
static Stored *fetch(Kernel *k, const char *hash, const Fault *absent, Stored *below)
{
    Text key = {hash, HASH_LEN};
    Stored *s, **bucket = &loader.buckets[name_bucket(key)];
    const Fresh *fresh = offer_of(hash);
    if (fresh == NULL && loader.count == MAX_STORED)
        fault(k, loader.at, &too_many);
    s = calloc(1, sizeof *s);
    if (s == NULL)
        exhausted(k);
    memcpy(s->identity.hash, hash, HASH_LEN);
    s->open = 1;
    s->below = below;
    s->older = *bucket;
    *bucket = s;
    s->affected = fresh != NULL && fresh->item == NULL;
    if (fresh != NULL)
        copy_fresh(k, fresh, &s->row);
    else
        refuse_unless(k, store_text(hash, &s->row));
    if (s->row.text.data == NULL)
        fault(k, loader.at, absent);
    if (fresh == NULL && s->row.text.len > STORED_BYTES - loader.bytes)
        fault(k, loader.at, &too_many);
    if (!hash_is(s->row.text, hash))
        fault(k, loader.at, &store_invalid);
    loader.count += fresh == NULL;
    loader.bytes += fresh == NULL ? s->row.text.len : 0;
    s->rest = lexer_of(s->row.text);
    return s;
}

/* The second parse of a text needs the same number of slots as the first. The
   copies and the stored texts have one common limit. */
static const Item *own_item(Kernel *k, Stored *s)
{
    size_t size = sizeof(FamilyText) + loader.file.used * sizeof(Slot);
    FamilyText *own;
    if (size > STORED_BYTES - loader.bytes)
        fault(k, loader.at, &too_many);
    own = calloc(1, size);
    if (own == NULL)
        exhausted(k);
    loader.bytes += size;
    s->family = own;
    own->file.arena = own->slots;
    own->file.source = s->row.text;
    loader.unit.file = &own->file;
    if (!parse_file(&own->file))
        longjmp(k->stop, 1);
    return own->file.items;
}

/* The text must be the resolved text of one item, and its type must have
   the type hash of the row. The body of a family is checked at each use, so
   its Global comes after the test of both hashes. */
static void check_stored(Kernel *k, Stored *s)
{
    Text blank = {"_", 1};
    File *file = &loader.file;
    const Item *item, *family;
    Identity made = {0};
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
    if (item == NULL || item->next != NULL || item->start.kind == IMPORT || !same_text(item->name, blank))
        fault(k, loader.at, &store_invalid);
    k->start = item->start.at;
    refuel(k);
    family = item->as.decl.sizes != NULL ? own_item(k, s) : NULL;
    if (family != NULL)
        family_hashes(k, family, &made);
    else
        s->global = *accepted_item(k, FROM_STORE, &none, item, &made);
    if (!hash_is(s->row.text, made.hash) || strcmp(made.type_hash, s->row.type_hash) != 0)
        fault(k, loader.at, &store_invalid);
    s->identity = made;
    if (family != NULL)
        s->global = *family_global(k, family, &s->identity);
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
            loader.now = top;
            check_stored(k, top);
            top->open = 0;
            top = top->below;
        }
    }
    return wanted;
}

void offer_text(Fresh *fresh)
{
    Text key = {fresh->row->hash, HASH_LEN};
    Fresh **bucket = &loader.offered[name_bucket(key)];
    fresh->older = *bucket;
    *bucket = fresh;
}

/* A checked item has its own entry. An affected definition holds its
   entry in the result of the update. */
void release_offers(void)
{
    size_t i;
    for (i = 0; i < NAME_BUCKETS; i++)
        while (loader.offered[i] != NULL) {
            Fresh *fresh = loader.offered[i];
            loader.offered[i] = fresh->older;
            fresh->older = NULL;
            if (fresh->item != NULL)
                free(fresh);
        }
}

int resolved_hashes(Text text, Identity *made)
{
    Text blank = {"_", 1};
    File *file = &loader.file;
    const Item *item;
    memset(arena, 0, file->used * sizeof *arena);
    memset(file, 0, sizeof *file);
    file->arena = arena;
    file->source = text;
    if (!parse_file(file))
        return 0;
    item = file->items;
    if (item == NULL || item->next != NULL || item->start.kind == IMPORT || !same_text(item->name, blank))
        return 0;
    hash_item(made, &none, item, NULL);
    hash_type(made, &none, item);
    return hash_is(text, made->hash);
}

const Global *load_fresh(Kernel *k, const char *hash)
{
    loader.importer = k->unit;
    loader.at = (Position){0, 0};
    k->start = loader.at;
    refuse_unless(k, store_read(k->root.file->store));
    return &load(k, hash, &store_invalid)->global;
}

/* As in report_stored, but the checker can refuse an affected definition.
   That is not damage. */
const Fault *stored_fault(int *refused)
{
    const Fault *why = loader.unit.file->error.fault;
    if (limit_or_damage(why) != &store_invalid)
        return why;
    *refused = loader.now->affected && why != NULL && why != &store_invalid;
    return *refused ? why : &store_invalid;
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
