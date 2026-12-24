#ifndef RUMOR_IDENTITY_H
#define RUMOR_IDENTITY_H

#include "syntax.h"

/* The hashes of one item. The newer item is in the same bucket. */
struct Identity {
    char hash[HASH_LEN + 1], type_hash[HASH_LEN + 1];
    Text name;
    Identity *newer;
};

/* An item uses at least 3 arena slots: the item, its type and its body.
   Thus the items of a parsed file always fit in the rows. The other rows
   are for imported names. */
enum { MAX_ITEMS = MAX_SLOTS / 3, MAX_ROWS = MAX_SLOTS };

/* The rows are last: check_file clears only the part before them. Each
   bucket has the names of the same bucket in the scope of the file, one time
   each and in the same order. Thus a search for a name here has no more steps
   than the search of the checker. The content hash comes before the check, so
   its search has a limit: the fuel of the item. */
struct Identities {
    size_t used;
    Identity *names[NAME_BUCKETS], *newest[NAME_BUCKETS];
    /* Imported names also get rows here. Thus the order of the rows is the
       order in which the names came into the scope of the file. */
    Identity rows[MAX_ROWS];
};

/* The length of a resolved text and the doubts of the printer about it. */
typedef struct {
    size_t len;
    unsigned doubt;
} Resolved;

/* Gives the content hash of an item and does not add the item. The item can
   be unchecked. Each step of the search for a name subtracts 1 from search.
   After CUT_SHORT the hash is not correct. NULL is a search without limit. */
Resolved hash_item(Identity *row, const Identities *known, const Item *item, unsigned *search);

/* Gives the type hash of a checked item and does not add the item. */
void hash_type(Identity *row, const Identities *known, const Item *item);

/* Adds a checked def, law or contract under its name and with its hashes. The
   caller gives the items in file order, so a use resolves only to an earlier
   item. */
const Identity *identify(Identities *known, Text name, const Identity *hashes);

/* Adds an item of another file under its name and with its hashes. Imports
   come before items. Returns NULL when there is no row for it. */
const Identity *adopt(Identities *known, const Identity *item);

/* Returns NULL for a name without an item. */
const Identity *identity_of(const Identities *known, Text name);

#endif
