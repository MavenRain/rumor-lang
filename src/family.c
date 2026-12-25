/* Size families. A def or a law with sizes is a scheme. Its declaration checks
   only its names. A use with numerals checks its text as a closed item in the
   file of the family, with only the items that come before the family. */
#include <string.h>
#include "finite.h"

static const Fault family_args = {"FAMILY_ARGS", "a family needs all its sizes first", "give one size for each Size name"};
static const Fault family_limit = {"FAMILY_LIMIT", "too many expansions in one check", "use fewer different sizes"};

/* One check starts at most this number of expansions. */
enum { MAX_EXPANSIONS = 1024 };

/* The printer gives a name without its position. Its text is a part of the
   source of the file. */
static Position position_of(Text source, Text name)
{
    Position at = {1, 1};
    const char *c;
    for (c = source.data; c < name.data; c++) {
        at.col = *c == '\n' ? 1 : at.col + 1;
        at.line += *c == '\n';
    }
    return at;
}

/* No file declares a hash. Only a stored text can use one, and only that of an
   item that is already checked. */
static Text hash_found(void *view, Text hash)
{
    Kernel *k = view;
    if (stored_global(k, hash) == NULL)
        fault(k, position_of(k->unit->file->source, hash), &later_reference);
    return hash;
}

/* The name is not bound and no earlier item has it. */
static void name_found(void *view, Text name)
{
    Kernel *k = view;
    int dotted = memchr(name.data, '.', name.len) != NULL;
    if (dotted || !is_builtin(k, name))
        fault(k, position_of(k->unit->file->source, name), dotted ? &later_reference : &unknown_name);
}

/* A search that stopped early gives no correct names and no correct hash. */
static void pay(Kernel *k, unsigned units, unsigned doubt)
{
    if ((doubt & CUT_SHORT) != 0)
        fault(k, k->start, k->empty);
    charge(k, units);
}

/* Each name is bound, declared earlier or built in. The printer does the
   search. Its text is not used. */
static void check_names(Kernel *k, const Item *item)
{
    Naming naming = {"_v", k, hash_found, name_found};
    Sha3 digest = {{0}, 0};
    unsigned fuel = k->fuel, left = fuel;
    Output out = {NULL, 0, 0, 0, &digest, k->unit->known, NULL, NULL, &left, 0, &naming};
    print_resolved_item(&out, item);
    pay(k, fuel - left, out.doubt);
}

/* The list has one record for each hash, in the order of loading. Two families
   with one hash can have different homes, so each declaration has its own
   record. The result is the member family of a Global. */
static unsigned record_of(Kernel *k, const Item *item, const Identity *identity)
{
    Cell *made = cell(k);
    Family **place = &k->families;
    while (*place != NULL && strcmp((*place)->identity->hash, identity->hash) != 0) {
        spend(k);
        place = &(*place)->next;
    }
    if (*place == NULL)
        *place = &made->family;
    made->family.first = *place;
    made->family.item = item;
    made->family.identity = identity;
    made->family.home = k->unit;
    made->family.text = k->unit->file;
    return (unsigned)(made - k->cells) + 1;
}

static Family *family_of(Kernel *k, const Global *g)
{
    return &k->cells[g->family - 1].family;
}

/* The family has no Global before its names are checked, so it is not in scope
   in its own type and body. */
void family_hashes(Kernel *k, const Item *item, Identity *row)
{
    Resolved resolved;
    unsigned left;
    check_names(k, item);
    left = k->fuel;
    resolved = hash_item(row, k->unit->known, item, &left);
    pay(k, k->fuel - left, resolved.doubt);
    hash_type(row, k->unit->known, item);
}

/* The serial is a part of the key of each expansion, so no other item gets it. */
Global *family_global(Kernel *k, const Item *item, const Identity *identity)
{
    Global *g = &cell(k)->global;
    g->name = item->name;
    g->identity = identity;
    g->home = k->unit;
    g->serial = ++k->serial;
    g->family = record_of(k, item, identity);
    return g;
}

/* The numerals are computed in the scope and with the limit of the use. The
   new scope has nothing of the scope of the use. */
static Scope *size_scope(Kernel *k, Scope *use, const Selection *names, Arg **args)
{
    Scope *sizes = NULL;
    for (; names != NULL; names = names->next) {
        Scope *entry = &cell(k)->scope;
        entry->name = names->name;
        entry->size = size_term(k, use, (*args)->term);
        entry->outer = sizes;
        sizes = entry;
        *args = (*args)->next;
    }
    return sizes;
}

static int same_sizes(const Scope *a, const Scope *b)
{
    while (a != NULL && b != NULL && a->size == b->size) {
        a = a->outer;
        b = b->outer;
    }
    return a == NULL && b == NULL;
}

static const Expansion *find_expansion(Kernel *k, unsigned serial, const Scope *sizes)
{
    const Expansion *e;
    for (e = k->expansions; e != NULL; e = e->next) {
        spend(k);
        if (e->serial == serial && same_sizes(e->sizes, sizes))
            return e;
    }
    return NULL;
}

/* The members of the Kernel that belong to one item. All other members are for
   the whole check. */
typedef struct {
    Unit *unit;
    Position start;
    Text item;
    unsigned fuel, limit;
    const Fault *empty;
    Unit *outermost;
    Text innermost;
    const Scope *innermost_sizes;
} Suspended;

static Suspended suspend(const Kernel *k)
{
    Suspended use;
    use.unit = k->unit;
    use.start = k->start;
    use.item = k->item;
    use.fuel = k->fuel;
    use.limit = k->limit;
    use.empty = k->empty;
    use.outermost = k->outermost.unit;
    use.innermost = k->innermost;
    use.innermost_sizes = k->innermost_sizes;
    return use;
}

/* The fuel that the expansion did not use goes back to the total. The use has
   its own fuel again. */
static void resume(Kernel *k, const Suspended *use)
{
    k->rest += k->fuel;
    k->unit = use->unit;
    k->start = use->start;
    k->item = use->item;
    k->fuel = use->fuel;
    k->limit = use->limit;
    k->empty = use->empty;
    k->outermost.unit = use->outermost;
    k->innermost = use->innermost;
    k->innermost_sizes = use->innermost_sizes;
}

/* The text is checked as an item in the file of the family. The new entry comes
   after the check, so an open expansion is not an entry and gives no result.
   The home of a stored family gets its text for this time. A fault keeps the
   text there, because the fault and its report use the file of one unit. */
static const Expansion *expand(Kernel *k, Token name, const Global *g, Scope *sizes)
{
    Family *family = family_of(k, g);
    File *open = family->home->file;
    Suspended use = suspend(k);
    const Global *result;
    Expansion *made;
    if (k->expanded == MAX_EXPANSIONS)
        fault(k, name.at, &family_limit);
    k->expanded++;
    k->typed++;
    if (k->outermost.unit == NULL) {
        k->outermost.unit = k->unit;
        k->outermost.item = k->item;
        k->outermost.at = name.at;
    }
    k->innermost = name.text;
    k->innermost_sizes = sizes;
    k->unit = family->home;
    k->unit->file = family->text;
    k->item = family->item->name;
    k->start = family->item->start.at;
    k->limit = g->serial;
    k->fuel = 0;
    refuel(k);
    result = checked_text(k, sizes, family->item);
    made = &cell(k)->expansion;
    made->serial = g->serial;
    made->sizes = sizes;
    made->type = result->type;
    made->value = result->value;
    made->next = k->expansions;
    k->expansions = made;
    family->first->used++;
    resume(k, &use);
    family->home->file = open;
    return made;
}

const Expansion *family_use(Kernel *k, Scope *s, Token name, const Global *g, Arg **args)
{
    const Selection *names = family_of(k, g)->item->as.decl.sizes, *size = names;
    const Arg *arg = args != NULL ? *args : NULL;
    const Expansion *found;
    Scope *sizes;
    for (; size != NULL && arg != NULL; arg = arg->next) {
        spend(k);
        size = size->next;
    }
    if (size != NULL)
        fault(k, name.at, &family_args);
    sizes = size_scope(k, s, names, args);
    found = find_expansion(k, g->serial, sizes);
    return found != NULL ? found : expand(k, name, g, sizes);
}
