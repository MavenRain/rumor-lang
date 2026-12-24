#ifndef RUMOR_QUERY_H
#define RUMOR_QUERY_H

#include "syntax.h"

/* Both functions return NULL or a fault, and neither makes a store.
   docs/STORE.md gives the rules. */

/* Gives a new name to the item MODULE.NAME. After a fault the store keeps
   its old rows. */
const Fault *store_rename(const char *path, const char *item, const char *name);

/* The form must be a known one. The rows are JSON objects with commas between
   them. They stay valid until the next call. After a fault there are none. */
int query_known(const char *form);
const Fault *store_query(const char *path, const char *form, const char *arg, Text *rows);

#endif
