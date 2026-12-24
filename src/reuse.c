/* Typing reuse inside one check. An item with the resolved text of an
   accepted item gets the type, the value and the hashes of that item. The
   text names each used item by content hash, so equal texts have equal
   dependencies. Nothing here lasts until the next check. */
#include <stdlib.h>
#include <string.h>
#include "kernel.h"

/* When all kept texts together reach this size, more items are checked but
   not kept. A test sets a small size. */
#ifndef KEPT_BYTES
#define KEPT_BYTES 33554432u
#endif

/* An item is open until the checker accepts it. */
typedef struct Accepted Accepted;
struct Accepted {
    Accepted *older;
    int open;
    Identity identity;
    Value *type, *value;
    Text text;
};

static struct {
    Accepted *buckets[NAME_BUCKETS];
    size_t bytes;
} kept;

void release_accepted(void)
{
    size_t i;
    for (i = 0; i < NAME_BUCKETS; i++)
        while (kept.buckets[i] != NULL) {
            Accepted *a = kept.buckets[i];
            kept.buckets[i] = a->older;
            free((char *)a->text.data);
            free(a);
        }
    memset(&kept, 0, sizeof kept);
}

static Accepted **bucket_of(const Identity *row)
{
    Text key = {row->hash, HASH_LEN};
    return &kept.buckets[name_bucket(key)];
}

/* The rule does not rest on the hash alone: the texts are compared too. */
static const Accepted *find(const Identity *row, Text text)
{
    const Accepted *a = *bucket_of(row);
    while (a != NULL && (a->open || strcmp(a->identity.hash, row->hash) != 0 || !same_text(a->text, text)))
        a = a->older;
    return a;
}

/* The block is in the list before a fault can occur. Without memory the item
   is only not kept. */
static Accepted *keep(const Identity *row, Text text)
{
    Accepted **bucket = bucket_of(row);
    Accepted *a = text.len > KEPT_BYTES - kept.bytes ? NULL : calloc(1, sizeof *a);
    if (a == NULL) {
        free((char *)text.data);
        return NULL;
    }
    a->open = 1;
    a->identity = *row;
    a->text = text;
    a->older = *bucket;
    *bucket = a;
    kept.bytes += text.len;
    return a;
}

/* The data is NULL for a text that is too long to keep. */
static Text copy_text(const Identities *known, const Item *item, size_t len)
{
    char *data = len <= MAX_BYTES ? malloc(len) : NULL;
    Output out = {NULL, 0, 0, 0, NULL, known, NULL, NULL, NULL, 0};
    Text text = {data, len};
    out.data = data;
    if (data != NULL)
        print_resolved_item(&out, item);
    return text;
}

/* A file cannot use a hash in a term, but a stored item must. */
static int exact(Origin origin, unsigned doubt)
{
    return (doubt & (origin == FROM_STORE ? ~(unsigned)HAS_HASH : ~0u)) == 0;
}

/* The search for names stops at the fuel of the item. The checker does the
   same search and pays for it, so it refuses an item that needs more. A
   reused item pays for this search only. */
Global *accepted_item(Kernel *k, Origin origin, const Identities *known, const Item *item, Identity *row)
{
    unsigned left = k->fuel;
    Resolved resolved = hash_item(row, known, item, &left);
    Text none = {NULL, 0};
    Text text = exact(origin, resolved.doubt) ? copy_text(known, item, resolved.len) : none;
    const Accepted *again = text.data != NULL ? find(row, text) : NULL;
    Accepted *fresh;
    Global *g;
    if (again != NULL) {
        free((char *)text.data);
        charge(k, k->fuel - left);
        g = &cell(k)->global;
        g->type = again->type;
        g->value = again->value;
        *row = again->identity;
        k->reused++;
        return g;
    }
    fresh = text.data != NULL ? keep(row, text) : NULL;
    k->typed++;
    g = checked_item(k, item);
    if ((resolved.doubt & CUT_SHORT) != 0)
        hash_item(row, known, item, NULL);
    hash_type(row, known, item);
    if (fresh != NULL) {
        fresh->identity = *row;
        fresh->type = g->type;
        fresh->value = g->value;
        fresh->open = 0;
    }
    return g;
}
