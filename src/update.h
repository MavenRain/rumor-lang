#ifndef RUMOR_UPDATE_H
#define RUMOR_UPDATE_H

#include "identity.h"
#include "store.h"

/* An old hash and the new one that takes its place in a text. */
typedef struct Swap Swap;
struct Swap {
    Swap *older;
    char old[HASH_LEN + 1], made[HASH_LEN + 1];
};

/* A name row that the command makes or moves. A new row has two equal
   hashes. */
typedef struct Move Move;
struct Move {
    Move *next;
    Text module, name;
    Swap swap;
};

/* A text that the store does not have yet. An item of a checked file has no
   text here. It is printed when a new text uses it. */
typedef struct Fresh Fresh;
struct Fresh {
    Fresh *older;
    const Identity *row;
    Text text;
    const struct Unit *unit;
    const Item *item;
};

/* An affected definition. The type hash is the old one. The text is the old
   one until its hashes are replaced. names is the first of its name rows in
   the list of affected names, or NULL. */
typedef struct {
    Swap swap;
    char type_hash[HASH_LEN + 1];
    Text text;
    Identity made;
    Fresh fresh;
    Move *names;
} Moved;

/* The affected definitions are in the order level, then old hash. All lists
   stay until the end of the process. */
typedef struct {
    Move *added, *changed, *affected;
    AddCounts counts;
    Moved *moved;
    size_t count;
    unsigned checked, reused;
} Update;

extern const Fault contract_changed;

/* Call after a successful check_begin on this file. On failure file->error
   holds the fault, the store keeps its old rows and the result is empty. */
Status update_store(const char *path, File *file, Update *u);

/* The three parts of the write transaction, in src/store.c. store_compare
   begins it and writes no row. If it succeeds, call one of the other two. */
Status store_compare(const char *path, File *file, Update *u);
Status store_refuse(const Moved *at, const Fault *why);
Status store_apply(Update *u);

/* Between store_compare and the other two. The text must be the correct one
   for the old hash. Returns NULL if the hashes in it are exactly those that
   the definition has in dependencies. */
const Fault *store_uses(const Moved *m);

/* In src/stored.c. An offered text is found before those of the store while
   checking the affected definitions. */
void offer_text(Fresh *fresh);
void release_offers(void);

/* Gives the hashes of a resolved text and does not check it. Returns 0 if the
   text is not the resolved text of one item. */
int resolved_hashes(Text text, Identity *made);

#endif
