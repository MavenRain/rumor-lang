#ifndef RUMOR_EXPORT_H
#define RUMOR_EXPORT_H

#include "load.h"

typedef struct {
    unsigned modules, items;
} ExportCounts;

/* Writes one file for each module of the store into the folder. The folder
   must be absent or empty. An add of the files to a new store gives the same
   modules, names, hashes and texts. On failure error holds the fault, both
   counts are zero and the new files are removed. If a removal fails, the
   fault says so. The diagnostic is valid until the next call. */
Status store_export(const char *store, const char *folder, ExportCounts *counts, Diagnostic *error);

#endif
