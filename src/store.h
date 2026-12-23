#ifndef RUMOR_STORE_H
#define RUMOR_STORE_H

#include "load.h"

/* The items of all files of one add: with a new name row, and with a name
   row that the store had. */
typedef struct {
    unsigned added, known;
} AddCounts;

/* Call after a successful check_file on this file. Add its items and
   imports in one transaction. On failure file->error holds the fault,
   both counts are zero and the store keeps its old rows. */
Status store_add(const char *path, File *file, AddCounts *counts);

/* The read side, for imports. store_read opens the store at the first import
   and never makes one. A NULL path means that there is no store. Each
   function returns NULL or a fault. After a fault only store_done is
   permitted. It closes the store, so that an add can write. */
extern const Fault store_invalid, store_io, store_hot;

/* Call before the check of an add. If an earlier write to the store stopped
   in the middle, this gives the old rows back. It makes no store. */
void store_roll_back(const char *path);

/* The caller frees the text and the name, also after a fault. A row that
   does not exist has no data. */
typedef struct {
    Text text;
    char type_hash[HASH_LEN + 1];
} StoredText;

typedef struct {
    Text name;
    char hash[HASH_LEN + 1];
} StoredName;

const Fault *store_read(const char *path);
const Fault *store_text(const char *hash, StoredText *row);
const Fault *store_module(Text module, int *found);

/* An empty cursor starts at the first row. Otherwise return the first
   row with a name after the given one. */
const Fault *store_name(Text module, Text before, StoredName *row);
void store_done(void);

#endif
