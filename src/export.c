/* Source files from the store. A stored text has hashes and indexes, and a
   file has names. Each file is made in memory, parsed again and compared
   with the hashes of the store. Only then are the files written. */
#include <dirent.h>
#include <errno.h>
#include <setjmp.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "kernel.h"
#include "store.h"
#include "export.h"

static const Fault unnamed = {"EXPORT_UNNAMED", "the item uses a definition that has no current name", "add a file that names the definition"};
static const Fault cyclic = {"EXPORT_CYCLE", "modules use definitions of each other", "name the shared definitions in one more module"};
static const Fault ambiguous = {"EXPORT_AMBIGUOUS", "the item uses a definition, and this module cannot import a name of it", "give the definition a new name in its module"};
static const Fault no_order = {"EXPORT_SCOPE", "an item hides a built-in name that another item needs after it", "give the item that hides it a different name"};
static const Fault bad_file_name = {"EXPORT_NAME", "the module name cannot be a file name in the folder", "use at most 249 bytes and a name that differs from the others in more than case"};
static const Fault too_large = {"EXPORT_LIMIT", "the export is above a limit", "a file has at most 1048576 bytes, 65536 syntax slots and 32 files with its imports; an export has at most 65536 names and 256 MiB"};
static const Fault not_empty = {"EXPORT_FOLDER", "the target is not an empty folder", "give the path of a new folder or of an empty one"};
static const Fault cannot_save = {"IO", "cannot write the exported files", "check the folder, the permissions and the disk"};
static const Fault not_clean = {"IO", "cannot write the exported files, and the target is not clean", "remove what the export left at the target, then check the permissions and the disk"};

enum { MAX_NAMES = 65536, EXPORT_BYTES = 268435456, MAX_STEM = 249 };

typedef struct Definition Definition;
typedef struct NamedItem NamedItem;
typedef struct ModuleFile ModuleFile;

/* The uses and the built-in names of a text are in its order, and one can
   occur again. They point into the text. */
typedef struct HashUse HashUse;
struct HashUse {
    HashUse *next;
    Text hash;
    Definition *definition;
};

typedef struct FreeName FreeName;
struct FreeName {
    FreeName *next;
    Text name;
};

typedef struct NameUser NameUser;
struct NameUser {
    NameUser *next;
    NamedItem *item;
};

/* All names of the definition are in module and name order. chosen is the
   name in the module scope. The askers are the items of the module that use
   the definition, if the module has an own name of it. after is the queue of
   import_name. */
struct Definition {
    Definition *older;
    char hash[HASH_LEN + 1], type_hash[HASH_LEN + 1];
    Text text;
    HashUse *uses, **last_use;
    FreeName *free, **last_free;
    NamedItem *names, **last_name;
    int resolved, finished;
    const ModuleFile *scope;
    NamedItem *chosen;
    NameUser *askers, **last_asker;
    Definition *after;
};

/* A name in the scope of one module. The users need the built-in name. own is
   the item of the module and import the item of another module with the name.
   A search for a name of the definition search came here from wanted. */
typedef struct ScopeName ScopeName;
struct ScopeName {
    ScopeName *older;
    Text name;
    NameUser *users, **last_user;
    NamedItem *own, *import, *wanted;
    const Definition *search;
};

typedef enum { UNPLACED, ON_STACK, PLACED } Place;

/* One row of names. below, use and user are the state of the walk that puts
   the items in order. after is that order. missing is the number of uses and
   users that must still come before the item, and below also links the items
   that are ready. */
struct NamedItem {
    NamedItem *next, *same, *after, *below;
    ModuleFile *module;
    Text name;
    Definition *definition;
    unsigned rank;
    Place place;
    const HashUse *use;
    const NameUser *user;
    size_t missing;
};

struct ModuleFile {
    ModuleFile *next, *below;
    Text name, text;
    char *path, *target;
    NamedItem *items, **last_item;
    NamedItem *placed, **last_placed;
    NamedItem **imports;
    size_t imported;
    int finished;
    const ModuleFile *reached;
};

typedef struct Block Block;
struct Block {
    Block *older;
    void *data;
};

/* All memory is in the list of blocks until the next export. */
static struct {
    Block *blocks;
    Definition *definitions[NAME_BUCKETS];
    ScopeName *scope[NAME_BUCKETS];
    size_t scope_names;
    NamedItem *ready, **last_ready;
    ModuleFile *modules, **last_module;
    ExportCounts counts;
    size_t bytes, printed;
    int reading;
    File file;
    Status status;
    Diagnostic error;
    jmp_buf stop;
} job;

static Slot arena[MAX_SLOTS];
static char printed[MAX_BYTES];

/* The table none stays empty. The other one is the scope of one file. */
static Identities none, known;

static void stop(Status status, const Fault *why, const ModuleFile *module, const NamedItem *item)
{
    job.status = status;
    job.error = whole_file(why);
    if (module != NULL)
        job.error.path = module->path;
    if (item != NULL)
        job.error.def = item->name;
    longjmp(job.stop, 1);
}

static void refuse(const Fault *why, const ModuleFile *module, const NamedItem *item)
{
    stop(REFUSED, why, module, item);
}

/* A store that cannot be read is not a fault of one module. */
static void require(const Fault *why, const NamedItem *item)
{
    if (why == &store_io || why == &store_hot)
        stop(IO_FAULT, why, NULL, NULL);
    if (why != NULL)
        refuse(why, item != NULL ? item->module : NULL, item);
}

static void *own(void *data)
{
    Block *block = malloc(sizeof *block);
    if (block == NULL || data == NULL) {
        free(block);
        free(data);
        stop(IO_FAULT, &store_io, NULL, NULL);
    }
    block->data = data;
    block->older = job.blocks;
    job.blocks = block;
    return data;
}

static void own_text(Text text)
{
    if (text.data != NULL)
        own((char *)text.data);
}

static void *keep(size_t size)
{
    return own(calloc(1, size == 0 ? 1 : size));
}

static void release(void)
{
    while (job.blocks != NULL) {
        Block *block = job.blocks;
        job.blocks = block->older;
        free(block->data);
        free(block);
    }
    memset(arena, 0, job.file.used * sizeof *arena);
    memset(&job, 0, sizeof job);
}

static void close_store(void)
{
    if (job.reading)
        store_done();
    job.reading = 0;
}

/* The arena holds the items until the next call. */
static int parse(Text source)
{
    memset(arena, 0, job.file.used * sizeof *arena);
    memset(&job.file, 0, sizeof job.file);
    job.file.arena = arena;
    job.file.source = source;
    return parse_file(&job.file);
}

static Definition *definition_of(Text hash)
{
    Definition *d = job.definitions[name_bucket(hash)];
    while (d != NULL && memcmp(d->hash, hash.data, HASH_LEN) != 0)
        d = d->older;
    return d;
}

static ScopeName *in_scope(Text name)
{
    ScopeName *found = job.scope[name_bucket(name)];
    while (found != NULL && !same_text(found->name, name))
        found = found->older;
    return found;
}

static ScopeName *scope_entry(Text name)
{
    ScopeName *found = in_scope(name), **bucket = &job.scope[name_bucket(name)];
    if (found != NULL)
        return found;
    found = keep(sizeof *found);
    found->name = name;
    found->last_user = &found->users;
    found->older = *bucket;
    *bucket = found;
    job.scope_names++;
    return found;
}

static void clear_scope(void)
{
    memset(job.scope, 0, sizeof job.scope);
    job.scope_names = 0;
}

/* The two functions of the first print of a text. It keeps each hash, so its
   output must be the stored text. */
static Text record_use(void *view, Text hash)
{
    Definition *d = view;
    HashUse *use = keep(sizeof *use);
    use->hash.data = hash.data + 1;
    use->hash.len = HASH_LEN;
    *d->last_use = use;
    d->last_use = &use->next;
    return hash;
}

static void record_free(void *view, Text name)
{
    Definition *d = view;
    FreeName *found = keep(sizeof *found);
    found->name = name;
    *d->last_free = found;
    d->last_free = &found->next;
}

/* A stored text is input, not proof. It must be the resolved text of one
   item with both hashes of the row. */
static void inspect(Definition *d, const NamedItem *item)
{
    static const Text blank = {"_", 1};
    Naming naming = {"_v", NULL, record_use, record_free};
    Output out = {printed, 0, 0, 0};
    Identity identity;
    const Item *only;
    int valid = parse(d->text);
    only = job.file.items;
    if (!valid || only == NULL || only->next != NULL
        || (only->start.kind != DEF && only->start.kind != LAW && only->start.kind != CONTRACT))
        refuse(&store_invalid, item->module, item);
    naming.view = d;
    out.known = &none;
    out.naming = &naming;
    print_named_item(&out, only, blank);
    memset(&identity, 0, sizeof identity);
    hash_item(&identity, &none, only, NULL);
    hash_type(&identity, &none, only);
    if (out.full || out.len != d->text.len || memcmp(out.data, d->text.data, out.len) != 0
        || strcmp(identity.hash, d->hash) != 0 || strcmp(identity.type_hash, d->type_hash) != 0)
        refuse(&store_invalid, item->module, item);
}

static Definition *load_definition(const NamedItem *item, const char *hash)
{
    Text key = {hash, HASH_LEN};
    Definition *d = definition_of(key), **bucket = &job.definitions[name_bucket(key)];
    StoredText row;
    const Fault *why;
    if (d != NULL)
        return d;
    d = keep(sizeof *d);
    why = store_text(hash, &row);
    own_text(row.text);
    require(why, item);
    if (row.text.data == NULL)
        refuse(&store_invalid, item->module, item);
    job.bytes += row.text.len;
    if (job.bytes > EXPORT_BYTES)
        refuse(&too_large, item->module, item);
    memcpy(d->hash, hash, HASH_LEN);
    memcpy(d->type_hash, row.type_hash, HASH_LEN);
    d->text = row.text;
    d->last_use = &d->uses;
    d->last_free = &d->free;
    d->last_name = &d->names;
    inspect(d, item);
    d->older = *bucket;
    *bucket = d;
    return d;
}

static void load_names(ModuleFile *module)
{
    Text before = {NULL, 0};
    int more = 1;
    while (more) {
        StoredName row;
        const Fault *why = store_name(module->name, before, &row);
        own_text(row.name);
        require(why, NULL);
        more = row.name.data != NULL;
        if (more) {
            NamedItem *item = keep(sizeof *item);
            item->module = module;
            item->name = row.name;
            item->rank = job.counts.items++;
            if (job.counts.items > MAX_NAMES)
                refuse(&too_large, module, item);
            item->definition = load_definition(item, row.hash);
            *item->definition->last_name = item;
            item->definition->last_name = &item->same;
            *module->last_item = item;
            module->last_item = &item->next;
        }
        before = row.name;
    }
}

/* A file system can ignore the case of a name. The scope table holds the
   names in lower case while the modules are read. */
static ModuleFile *add_module(Text name)
{
    static const char suffix[] = ".rumor";
    ModuleFile *module = keep(sizeof *module);
    char *lower = keep(name.len);
    Text folded = {lower, name.len};
    size_t i;
    for (i = 0; i < name.len; i++)
        lower[i] = name.data[i] >= 'A' && name.data[i] <= 'Z' ? (char)(name.data[i] - 'A' + 'a') : name.data[i];
    module->name = name;
    module->path = keep(name.len + sizeof suffix);
    memcpy(module->path, name.data, name.len);
    memcpy(module->path + name.len, suffix, sizeof suffix);
    module->last_item = &module->items;
    module->last_placed = &module->placed;
    if (name.len > MAX_STEM || in_scope(folded) != NULL)
        refuse(&bad_file_name, module, NULL);
    scope_entry(folded);
    job.counts.modules++;
    if (job.counts.modules > MAX_NAMES)
        refuse(&too_large, module, NULL);
    *job.last_module = module;
    job.last_module = &module->next;
    return module;
}

static void load_modules(void)
{
    Text name = {NULL, 0};
    int more = 1;
    while (more) {
        const Fault *why = store_next_module(name, &name);
        own_text(name);
        require(why, NULL);
        more = name.data != NULL;
        if (more)
            load_names(add_module(name));
    }
}

/* A definition can be in the store without a current name. A hash that is
   not in the store is damage. */
static void resolve_uses(const NamedItem *item)
{
    Definition *d = item->definition;
    HashUse *use;
    for (use = d->resolved ? NULL : d->uses; use != NULL; use = use->next) {
        use->definition = definition_of(use->hash);
        if (use->definition == NULL) {
            char hash[HASH_LEN + 1] = {0};
            StoredText row;
            const Fault *why;
            memcpy(hash, use->hash.data, HASH_LEN);
            why = store_text(hash, &row);
            own_text(row.text);
            require(why, item);
            refuse(row.text.data == NULL ? &store_invalid : &unnamed, item->module, item);
        }
    }
    d->resolved = 1;
}

/* Returns the first item that uses a definition without a name in this
   module or in a finished one. Such a module cannot be ready. */
static const NamedItem *waiting(const ModuleFile *module)
{
    NamedItem *item;
    const HashUse *use;
    for (item = module->items; item != NULL; item = item->next)
        item->definition->scope = module;
    for (item = module->items; item != NULL; item = item->next)
        for (use = item->definition->uses; use != NULL; use = use->next)
            if (use->definition->scope != module && !use->definition->finished)
                return item;
    return NULL;
}

/* Imports this name, which is free. If its definition had a different name,
   that one goes to the definition that wanted it, and so on. */
static void take(NamedItem *name)
{
    while (name != NULL) {
        Definition *d = name->definition;
        const ScopeName *left = d->chosen == NULL ? NULL : in_scope(d->chosen->name);
        scope_entry(name->name)->import = name;
        d->chosen = name;
        name = left == NULL ? NULL : left->wanted;
    }
}

/* Selects the first name that has no other meaning in this module. If there
   is none, an import that has one of the names can take a different name.
   Returns 0 if no selection has a name for this definition and for all the
   imports. The names are those of finished modules, or all names. */
static int import_name(Definition *d, int all)
{
    Definition *at, *last = d;
    d->after = NULL;
    for (at = d; at != NULL; at = at->after) {
        NamedItem *name;
        for (name = at->names; name != NULL; name = name->same) {
            int offered = all || name->module->finished;
            ScopeName *entry = in_scope(name->name);
            if (offered && entry == NULL) {
                take(name);
                return 1;
            }
            if (offered && entry->import != NULL && entry->search != d) {
                entry->search = d;
                entry->wanted = name;
                last->after = entry->import->definition;
                last = last->after;
                last->after = NULL;
            }
        }
    }
    return 0;
}

static int by_rank(const void *a, const void *b)
{
    const NamedItem *left = *(NamedItem *const *)a, *right = *(NamedItem *const *)b;
    return (left->rank > right->rank) - (left->rank < right->rank);
}

static NameUser **add_user(NameUser **last, NamedItem *item)
{
    NameUser *user = keep(sizeof *user);
    user->item = item;
    *last = user;
    return &user->next;
}

static void forget_name(Definition *d)
{
    d->chosen = NULL;
    d->askers = NULL;
    d->last_asker = &d->askers;
}

/* First the own names, and then the built-in names that the items need. */
static void fill_scope(const ModuleFile *module)
{
    NamedItem *item;
    const HashUse *use;
    const FreeName *name;
    const NameUser *user;
    clear_scope();
    for (item = module->items; item != NULL; item = item->next) {
        scope_entry(item->name)->own = item;
        item->missing = 0;
        item->definition->scope = module;
        forget_name(item->definition);
        for (use = item->definition->uses; use != NULL; use = use->next)
            forget_name(use->definition);
    }
    for (item = module->items; item != NULL; item = item->next) {
        for (name = item->definition->free; name != NULL; name = name->next) {
            ScopeName *built_in = scope_entry(name->name);
            built_in->last_user = add_user(built_in->last_user, item);
        }
        for (use = item->definition->uses; use != NULL; use = use->next)
            if (use->definition->scope == module) {
                use->definition->last_asker = add_user(use->definition->last_asker, item);
                item->missing++;
            }
    }
    for (item = module->items; item != NULL; item = item->next)
        for (user = in_scope(item->name)->users; user != NULL; user = user->next)
            item->missing += user->item != item;
}

static void make_ready(NamedItem *item)
{
    item->below = NULL;
    *job.last_ready = item;
    job.last_ready = &item->below;
}

static void count_down(NamedItem *item)
{
    item->missing--;
    if (item->missing == 0)
        make_ready(item);
}

static void answer(const Definition *d)
{
    const NameUser *asker;
    for (asker = d->askers; asker != NULL; asker = asker->next)
        count_down(asker->item);
}

/* The first ready item of a definition gives the name for all its uses. */
static void define_ready(void)
{
    while (job.ready != NULL) {
        NamedItem *item = job.ready;
        const FreeName *name;
        job.ready = item->below;
        if (job.ready == NULL)
            job.last_ready = &job.ready;
        if (item->definition->chosen == NULL) {
            item->definition->chosen = item;
            answer(item->definition);
        }
        for (name = item->definition->free; name != NULL; name = name->next) {
            NamedItem *hiding = in_scope(name->name)->own;
            if (hiding != NULL && hiding != item)
                count_down(hiding);
        }
    }
}

/* No item is ready. Imports the first definition whose own names all come
   too late, if a different module has a name for it. */
static int import_late(const ModuleFile *module, int all)
{
    const NamedItem *item;
    const HashUse *use;
    for (item = module->items; item != NULL; item = item->next)
        for (use = item->missing == 0 ? NULL : item->definition->uses; use != NULL; use = use->next)
            if (use->definition->chosen == NULL && import_name(use->definition, all)) {
                answer(use->definition);
                return 1;
            }
    return 0;
}

/* Selects the name of each used definition. An own name must come before its
   uses, and an import is there from the start of the file. More finished
   modules only add names, so a module that fails can be tried again. */
static const Fault *settle(const ModuleFile *module, int all, const NamedItem **failed)
{
    NamedItem *item;
    const HashUse *use;
    fill_scope(module);
    for (item = module->items; item != NULL; item = item->next)
        for (use = item->definition->uses; use != NULL; use = use->next)
            if (use->definition->scope != module && use->definition->chosen == NULL
                && !import_name(use->definition, all)) {
                *failed = item;
                return &ambiguous;
            }
    job.ready = NULL;
    job.last_ready = &job.ready;
    for (item = module->items; item != NULL; item = item->next)
        if (item->missing == 0)
            make_ready(item);
    do
        define_ready();
    while (import_late(module, all));
    item = module->items;
    while (item != NULL && item->missing == 0)
        item = item->next;
    *failed = item;
    return item == NULL ? NULL : &no_order;
}

static void list_imports(ModuleFile *module)
{
    const ScopeName *name;
    size_t i, count = 0;
    module->imports = keep(job.scope_names * sizeof *module->imports);
    for (i = 0; i < NAME_BUCKETS; i++)
        for (name = job.scope[i]; name != NULL; name = name->older)
            if (name->import != NULL)
                module->imports[count++] = name->import;
    module->imported = count;
    qsort(module->imports, count, sizeof *module->imports, by_rank);
}

/* The number of files that a check of this module reads. */
static unsigned files_of(ModuleFile *root)
{
    ModuleFile *pending = root;
    unsigned count = 0;
    root->reached = root;
    root->below = NULL;
    while (pending != NULL) {
        const ModuleFile *module = pending;
        size_t i;
        pending = pending->below;
        count++;
        for (i = 0; i < module->imported; i++) {
            ModuleFile *next = module->imports[i]->module;
            if (next->reached != root) {
                next->reached = root;
                next->below = pending;
                pending = next;
            }
        }
    }
    return count;
}

static int is_digit(char c)
{
    return c >= '0' && c <= '9';
}

/* The prefix 0 is _v and the prefix N is _vN_. Returns the number of the
   prefix that can make this name, or absent. */
static size_t prefix_of(Text name, size_t absent)
{
    size_t i, number = 0;
    if (name.len < 3 || memcmp(name.data, "_v", 2) != 0)
        return absent;
    for (i = 2; i < name.len && is_digit(name.data[i]); i++)
        number = number > absent ? number : number * 10 + (size_t)(name.data[i] - '0');
    if (i == name.len)
        return 0;
    if (i == 2 || name.data[2] == '0' || name.data[i] != '_' || i + 1 == name.len)
        return absent;
    for (i++; i < name.len; i++)
        if (!is_digit(name.data[i]))
            return absent;
    return number < absent ? number : absent;
}

/* Selects the first prefix that makes no name of the scope. There is one
   more prefix than there are names. */
static void select_prefix(char *prefix, size_t size)
{
    size_t i, number = 0, absent = job.scope_names + 1;
    char *used = keep(absent + 1);
    const ScopeName *name;
    for (i = 0; i < NAME_BUCKETS; i++)
        for (name = job.scope[i]; name != NULL; name = name->older)
            used[prefix_of(name->name, absent)] = 1;
    while (number < absent && used[number])
        number++;
    if (number == 0)
        snprintf(prefix, size, "_v");
    else
        snprintf(prefix, size, "_v%u_", (unsigned)number);
}

/* Returns the next item that must come before this one, or NULL. An item
   comes after the items that it uses. An item with a built-in name comes
   after the other items that need the built-in name. */
static NamedItem *earlier(NamedItem *item)
{
    while (item->use != NULL) {
        NamedItem *used = item->use->definition->chosen;
        item->use = item->use->next;
        if (used->module == item->module)
            return used;
    }
    while (item->user != NULL) {
        NamedItem *user = item->user->item;
        item->user = item->user->next;
        if (user != item)
            return user;
    }
    return NULL;
}

static NamedItem *push(NamedItem *item, NamedItem *below)
{
    item->place = ON_STACK;
    item->below = below;
    item->use = item->definition->uses;
    item->user = in_scope(item->name)->users;
    return item;
}

/* The stack is a list, so a long chain of items is safe. */
static void order_items(ModuleFile *module)
{
    NamedItem *item;
    for (item = module->items; item != NULL; item = item->next) {
        NamedItem *top = item->place == UNPLACED ? push(item, NULL) : NULL;
        while (top != NULL) {
            NamedItem *first = earlier(top);
            if (first == NULL) {
                top->place = PLACED;
                *module->last_placed = top;
                module->last_placed = &top->after;
                top = top->below;
            } else if (first->place == ON_STACK)
                refuse(&no_order, module, top);
            else if (first->place == UNPLACED)
                top = push(first, top);
        }
    }
}

static Text chosen_name(void *view, Text hash)
{
    Text key = {hash.data + 1, HASH_LEN};
    (void)view;
    return definition_of(key)->chosen->name;
}

static void say(Output *out, const char *words)
{
    Text value = {words, strlen(words)};
    print_text(out, value);
}

static void print_imports(Output *out, const ModuleFile *module)
{
    size_t i;
    for (i = 0; i < module->imported; i++) {
        const NamedItem *item = module->imports[i];
        if (i == 0 || module->imports[i - 1]->module != item->module) {
            say(out, "import \"");
            say(out, item->module->path);
            say(out, "\" (");
        } else
            say(out, ", ");
        print_text(out, item->name);
        if (i + 1 == module->imported || module->imports[i + 1]->module != item->module)
            say(out, ")\n");
    }
}

static void print_module(ModuleFile *module)
{
    char prefix[24], *copy;
    Naming naming = {prefix, NULL, chosen_name, NULL};
    Output out = {printed, 0, 0, 0};
    const NamedItem *item;
    select_prefix(prefix, sizeof prefix);
    out.known = &none;
    out.naming = &naming;
    print_imports(&out, module);
    for (item = module->placed; item != NULL && !out.full; item = item->after) {
        if (out.len != 0)
            say(&out, "\n");
        if (!parse(item->definition->text))
            refuse(&store_invalid, module, item);
        print_named_item(&out, job.file.items, item->name);
    }
    job.printed += out.len;
    if (out.full || job.printed > EXPORT_BYTES)
        refuse(&too_large, module, NULL);
    copy = keep(out.len);
    memcpy(copy, out.data, out.len);
    module->text.data = copy;
    module->text.len = out.len;
}

/* Reads the text as an add reads it. Each item must have the name and both
   hashes of the store. */
static void compare_module(const ModuleFile *module)
{
    const NamedItem *wanted = module->placed;
    const Item *item;
    size_t i;
    memset(&known, 0, offsetof(Identities, rows));
    if (!parse(module->text))
        refuse(&too_large, module, NULL);
    for (i = 0; i < module->imported; i++) {
        const NamedItem *import = module->imports[i];
        Identity identity;
        memset(&identity, 0, sizeof identity);
        memcpy(identity.hash, import->definition->hash, HASH_LEN);
        memcpy(identity.type_hash, import->definition->type_hash, HASH_LEN);
        identity.name = import->name;
        if (adopt(&known, &identity) == NULL)
            refuse(&too_large, module, NULL);
    }
    for (item = job.file.items; item != NULL; item = item->next)
        if (item->start.kind != IMPORT) {
            Identity hashes;
            Resolved resolved;
            memset(&hashes, 0, sizeof hashes);
            resolved = hash_item(&hashes, &known, item, NULL);
            if (resolved.doubt != 0 || wanted == NULL || !same_text(item->name, wanted->name)
                || strcmp(hashes.hash, wanted->definition->hash) != 0)
                refuse(&store_invalid, module, wanted);
            hash_type(&hashes, &known, item);
            if (strcmp(hashes.type_hash, wanted->definition->type_hash) != 0)
                refuse(&store_invalid, module, wanted);
            identify(&known, item->name, &hashes);
            wanted = wanted->after;
        }
    if (wanted != NULL)
        refuse(&store_invalid, module, wanted);
}

/* The names of the module are settled. */
static void make_module(ModuleFile *module)
{
    NamedItem *item;
    list_imports(module);
    if (files_of(module) > MAX_FILES)
        refuse(&too_large, module, NULL);
    order_items(module);
    print_module(module);
    compare_module(module);
    module->finished = 1;
    for (item = module->items; item != NULL; item = item->next)
        item->definition->finished = 1;
}

/* Refuses a module that fails with the names of all modules. If it does not
   fail, only a cycle of modules stops it. order_items finds the item that has
   no place. */
static void require_names(ModuleFile *module)
{
    NamedItem *item;
    const NamedItem *failed;
    const Fault *why = settle(module, 1, &failed);
    if (why == &ambiguous)
        refuse(why, module, failed);
    if (why == &no_order) {
        for (item = module->items; item != NULL; item = item->next)
            if (item->definition->chosen == NULL)
                item->definition->chosen = item;
        order_items(module);
        refuse(why, module, failed);
    }
}

/* Each sweep is in name order. A module that is ready in sweep N needs a
   chain of N files, so the file limit also limits the sweeps. */
static void make_modules(void)
{
    ModuleFile *module;
    const NamedItem *item;
    int progress = 1;
    while (progress) {
        progress = 0;
        for (module = job.modules; module != NULL; module = module->next)
            if (!module->finished && waiting(module) == NULL && settle(module, 0, &item) == NULL) {
                make_module(module);
                progress = 1;
            }
    }
    for (module = job.modules; module != NULL; module = module->next)
        if (!module->finished)
            require_names(module);
    for (module = job.modules; module != NULL; module = module->next)
        if (!module->finished) {
            settle(module, 0, &item);
            refuse(&cyclic, module, item);
        }
}

/* At the end of the folder readdir does not change errno. */
static void require_empty(const char *folder)
{
    DIR *open = opendir(folder);
    const struct dirent *entry;
    int unread;
    if (open == NULL && errno == ENOTDIR)
        refuse(&not_empty, NULL, NULL);
    if (open == NULL)
        stop(IO_FAULT, &cannot_save, NULL, NULL);
    do {
        errno = 0;
        entry = readdir(open);
    } while (entry != NULL && (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0));
    unread = entry == NULL && errno != 0;
    closedir(open);
    if (unread)
        stop(IO_FAULT, &cannot_save, NULL, NULL);
    if (entry != NULL)
        refuse(&not_empty, NULL, NULL);
}

/* Returns 0 on a failure. Then the file is not there, it is the file of
   another program, or clean is 0. */
static int save(const ModuleFile *module, int *clean)
{
    FILE *out = fopen(module->target, "wx");
    int complete;
    if (out == NULL)
        return 0;
    complete = fwrite(module->text.data, 1, module->text.len, out) == module->text.len;
    complete = fclose(out) == 0 && complete;
    if (!complete)
        *clean = remove(module->target) == 0;
    return complete;
}

/* The paths are made first, because no step after mkdir can stop without
   the removal of the files. The answer gives the file of the first fault,
   also if a removal fails. */
static void save_modules(const char *folder)
{
    ModuleFile *module;
    const ModuleFile *saved;
    size_t len = strlen(folder);
    int made, clean = 1;
    for (module = job.modules; module != NULL; module = module->next) {
        size_t size = len + strlen(module->path) + 2;
        module->target = keep(size);
        snprintf(module->target, size, "%s/%s", folder, module->path);
    }
    made = mkdir(folder, 0777) == 0;
    if (!made && errno != EEXIST)
        stop(IO_FAULT, &cannot_save, NULL, NULL);
    if (!made)
        require_empty(folder);
    module = job.modules;
    while (module != NULL && save(module, &clean))
        module = module->next;
    if (module == NULL)
        return;
    for (saved = job.modules; saved != module; saved = saved->next)
        clean = remove(saved->target) == 0 && clean;
    if (made)
        clean = rmdir(folder) == 0 && clean;
    stop(IO_FAULT, clean ? &cannot_save : &not_clean, module, NULL);
}

Status store_export(const char *store, const char *folder, ExportCounts *counts, Diagnostic *error)
{
    release();
    job.last_module = &job.modules;
    counts->modules = 0;
    counts->items = 0;
    if (setjmp(job.stop) == 0) {
        const ModuleFile *module;
        const NamedItem *item;
        struct sqlite3 *db;
        job.reading = 1;
        require(store_open(store, 0, &db), NULL);
        load_modules();
        for (module = job.modules; module != NULL; module = module->next)
            for (item = module->items; item != NULL; item = item->next)
                resolve_uses(item);
        close_store();
        make_modules();
        save_modules(folder);
        *counts = job.counts;
    }
    close_store();
    *error = job.error;
    return job.status;
}
