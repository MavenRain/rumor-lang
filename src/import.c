/* Imports of files. Each file has its own scope and is checked one time for
   each folder that its path gives, because its imports are relative to that
   folder. The device and the inode identify the file and the folder, so a
   different spelling of a path does not hide a cycle. */
#include <stdlib.h>
#include <string.h>
#include "kernel.h"
#include "load.h"

static const Fault later_store = {"NOT_YET", "an import from the store has no checker", "import a file; the store arrives later in S4; see docs/PLAN.md"};
static const Fault no_file = {"IMPORT_MISSING", "cannot read the imported file", "give a path relative to the importing file"};
static const Fault no_member = {"IMPORT_MISSING", "the file does not declare this name", "select a def or a law of that file"};
static const Fault cycle = {"IMPORT_CYCLE", "the file imports itself", "move the shared items to a file without this import"};
static const Fault ambiguous = {"IMPORT_AMBIGUOUS", "two imports give this name different definitions", "select other names or rename one item"};
static const Fault too_many = {"IMPORT_LIMIT", "a check reads more than 32 files", "join some of the files"};

/* The unit is first so that the list of units also owns the imported files.
   Names and diagnostics point into them until the next check. */
typedef struct {
    Unit unit;
    File file;
    Identities known;
    char source[SOURCE_BYTES];
    Slot arena[MAX_SLOTS];
} Loaded;

void release_imports(Kernel *k)
{
    /* The root is last. Only the imported units own their paths. */
    while (k->units != NULL && k->units != &k->root) {
        Unit *unit = k->units;
        k->units = unit->next;
        free((char *)unit->path);
        free((Loaded *)unit);
    }
}

size_t folder_length(const char *path)
{
    const char *slash = strrchr(path, '/');
    return slash != NULL ? (size_t)(slash - path) + 1 : 0;
}

static char unescaped(char c)
{
    return c == 'n' ? '\n' : c == 'r' ? '\r' : c == 't' ? '\t' : c;
}

/* The folder of the importing file and then the text of the string. */
static char *path_of(Kernel *k, Text string)
{
    size_t i, len = folder_length(k->unit->path);
    char *path = malloc(len + string.len);
    if (path == NULL)
        exhausted(k);
    memcpy(path, k->unit->path, len);
    for (i = 1; i + 1 < string.len; i++) {
        int escape = string.data[i] == '\\';
        i += (size_t)escape;
        path[len++] = escape ? unescaped(string.data[i]) : string.data[i];
    }
    path[len] = '\0';
    return path;
}

static Unit *new_unit(Kernel *k, Position at, char *path, Input input)
{
    Loaded *made;
    Status status;
    if (k->unit_count == MAX_FILES) {
        fclose(input.stream);
        free(path);
        fault(k, at, &too_many);
    }
    made = calloc(1, sizeof *made);
    if (made == NULL) {
        fclose(input.stream);
        free(path);
        exhausted(k);
    }
    made->file.arena = made->arena;
    made->unit.file = &made->file;
    made->unit.known = &made->known;
    made->unit.path = path;
    status = read_input(&made->file, made->source, input);
    if (status == IO_FAULT) {
        free(made);
        free(path);
        fault(k, at, &no_file);
    }
    /* A parse refusal also leaves a diagnostic in the imported file. */
    made->unit.next = k->units;
    k->units = &made->unit;
    if (status == REFUSED) {
        k->unit = &made->unit;
        longjmp(k->stop, 1);
    }
    return &made->unit;
}

static int same_id(FileId a, FileId b)
{
    return a.device == b.device && a.inode == b.inode;
}

static Unit *unit_of(Kernel *k, Token source)
{
    char *path;
    Input input;
    Unit *unit;
    if (source.text.data[1] == '/')
        fault(k, source.at, &no_file);
    path = path_of(k, source.text);
    input = open_input(path, IMPORT_SOURCE);
    if (input.stream == NULL) {
        free(path);
        fault(k, source.at, &no_file);
    }
    for (unit = k->units; unit != NULL; unit = unit->next)
        if (same_id(unit->file->id.file, input.id.file) && same_id(unit->file->id.folder, input.id.folder)) {
            free(path);
            if (fclose(input.stream) != 0)
                fault(k, source.at, &no_file);
            if (unit->open)
                fault(k, source.at, &cycle);
            return unit;
        }
    unit = new_unit(k, source.at, path, input);
    check_items(k, unit);
    return unit;
}

/* Two equal hashes are one definition, so a repeated import is harmless. */
static void bring(Kernel *k, Position at, const Global *member)
{
    Global **slot, *g;
    k->fuel = ITEM_FUEL;
    slot = global_slot(k, k->unit, member->name);
    if (*slot != NULL) {
        if (strcmp((*slot)->identity->hash, member->identity->hash) != 0)
            fault(k, at, &ambiguous);
        return;
    }
    g = &cell(k)->global;
    *g = *member;
    g->next = NULL;
    g->identity = adopt(k->unit->known, member->identity);
    if (g->identity == NULL)
        exhausted(k);
    *slot = g;
}

/* An imported name of the other file is not a member of it. */
static const Global *member(Kernel *k, Unit *unit, Text name)
{
    const Global *g;
    k->fuel = ITEM_FUEL;
    g = *global_slot(k, unit, name);
    return g != NULL && g->home == unit ? g : NULL;
}

void import_item(Kernel *k, const Item *item)
{
    Token source = item->as.import.source;
    const Selection *name = item->as.import.names;
    const Item *each;
    Unit *unit;
    if (source.kind != STRING)
        fault(k, item->start.at, &later_store);
    unit = unit_of(k, source);
    k->start = item->start.at;
    k->item.len = 0;
    if (name == NULL) {
        if (k->unit->all_from[unit->index])
            return;
        for (each = unit->file->items; each != NULL; each = each->next)
            if (each->start.kind != IMPORT)
                bring(k, source.at, member(k, unit, each->name));
        k->unit->all_from[unit->index] = 1;
        return;
    }
    for (; name != NULL; name = name->next) {
        const Global *g = member(k, unit, name->name);
        if (g == NULL)
            fault(k, name->at, &no_member);
        bring(k, name->at, g);
    }
}
