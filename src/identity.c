/* The content hash of an item is the hash of its resolved text. */
#include <string.h>
#include "identity.h"

const Identity *identity_of(const Identities *known, Text name)
{
    const Identity *row = known->names[name_bucket(name)];
    while (row != NULL && !same_text(row->name, name))
        row = row->older;
    return row;
}

static void hash_text(char hash[HASH_LEN + 1], const char *prefix, void (*print)(Output *, const Item *), const Identities *known, const Item *item)
{
    Sha3 digest = {{0}, 0};
    Output out = {NULL, 0, 0, 0, &digest, known, NULL};
    sha3_feed(&digest, prefix, strlen(prefix));
    print(&out, item);
    sha3_finish(&digest, hash);
}

/* The newest item of a bucket is first. */
static const Identity *publish(Identities *known, Identity *row)
{
    const Identity **newest = &known->names[name_bucket(row->name)];
    row->older = *newest;
    *newest = row;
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

const Identity *identify(Identities *known, const Item *item)
{
    Identity *row = &known->rows[known->used++];
    hash_text(row->hash, "rumor-v1\n", print_resolved_item, known, item);
    hash_text(row->type_hash, "rumor-type-v1\n", print_resolved_type, known, item);
    row->name = item->name;
    return publish(known, row);
}
