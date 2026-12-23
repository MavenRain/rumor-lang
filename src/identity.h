#ifndef RUMOR_IDENTITY_H
#define RUMOR_IDENTITY_H

#include "syntax.h"

typedef struct Identity Identity;

/* The hashes of one item. The older item is in the same bucket. */
struct Identity {
    char hash[HASH_LEN + 1], type_hash[HASH_LEN + 1];
    Text name;
    const Identity *older;
};

/* An item uses at least 3 arena slots: the item, its type and its body.
   Thus the items of a parsed file always fit in the rows. The other rows
   are for imported names. */
enum { MAX_ITEMS = MAX_SLOTS / 3, MAX_ROWS = MAX_SLOTS };

/* The rows are last: check_file clears only the part before them. */
struct Identities {
    size_t used;
    const Identity *names[NAME_BUCKETS];
    Identity rows[MAX_ROWS];
};

/* Hashes a checked def or law and adds it. The caller gives the items in
   file order, so a use resolves only to an earlier item. */
const Identity *identify(Identities *known, const Item *item);

/* Adds an item of another file under its name and with its hashes. Imports
   come before items. Returns NULL when there is no row for it. */
const Identity *adopt(Identities *known, const Identity *item);

/* Returns NULL for a name without an item. */
const Identity *identity_of(const Identities *known, Text name);

#endif
