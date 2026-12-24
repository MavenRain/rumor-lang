/* The content hash of an item is the hash of its resolved text. */
#include <string.h>
#include "identity.h"

const Identity *identity_of(const Identities *known, Text name)
{
    const Identity *row = known->names[name_bucket(name)];
    while (row != NULL && !same_text(row->name, name))
        row = row->newer;
    return row;
}

static Resolved hash_text(char hash[HASH_LEN + 1], const char *prefix, void (*print)(Output *, const Item *), const Identities *known, const Item *item, unsigned *search)
{
    Sha3 digest = {{0}, 0};
    Output out = {NULL, 0, 0, 0, &digest, known, NULL, NULL, search, 0};
    Resolved resolved;
    sha3_feed(&digest, prefix, strlen(prefix));
    print(&out, item);
    sha3_finish(&digest, hash);
    resolved.len = out.len;
    resolved.doubt = out.doubt;
    return resolved;
}

/* The newest item of a bucket is last, as in the scope of the kernel. */
static const Identity *publish(Identities *known, Identity *row)
{
    size_t bucket = name_bucket(row->name);
    Identity *newest = known->newest[bucket];
    row->newer = NULL;
    *(newest != NULL ? &newest->newer : &known->names[bucket]) = row;
    known->newest[bucket] = row;
    return row;
}

const Identity *adopt(Identities *known, const Identity *item)
{
    Identity *row = &known->rows[known->used];
    if (known->used == MAX_ROWS - MAX_ITEMS)
        return NULL;
    known->used++;
    *row = *item;
    return publish(known, row);
}

Resolved hash_item(Identity *row, const Identities *known, const Item *item, unsigned *search)
{
    return hash_text(row->hash, "rumor-v1\n", print_resolved_item, known, item, search);
}

void hash_type(Identity *row, const Identities *known, const Item *item)
{
    hash_text(row->type_hash, "rumor-type-v1\n", print_resolved_type, known, item, NULL);
}

const Identity *identify(Identities *known, Text name, const Identity *hashes)
{
    Identity *row = &known->rows[known->used++];
    *row = *hashes;
    row->name = name;
    return publish(known, row);
}
