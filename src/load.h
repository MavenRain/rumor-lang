#ifndef RUMOR_LOAD_H
#define RUMOR_LOAD_H

#include <stdio.h>
#include "syntax.h"

typedef enum { ACCEPTED = 0, REFUSED = 1, IO_FAULT = 2 } Status;

/* One byte more than the limit shows that a file is too large. */
enum { SOURCE_BYTES = MAX_BYTES + 1 };

/* A diagnostic without a position. */
Diagnostic whole_file(const Fault *fault);

typedef enum { ROOT_SOURCE, IMPORT_SOURCE } SourceKind;

typedef struct {
    FILE *stream;
    SourceId id;
} Input;

/* A NULL stream means that the file could not be opened or that its folder
   has no identity. Otherwise the caller must pass the input to read_input
   or close the stream. */
Input open_input(const char *path, SourceKind kind);
Status read_input(File *file, char *source, Input input);

/* The caller gives a zeroed file with its arena, and SOURCE_BYTES bytes for
   the source. The file borrows path for relative imports, so keep it valid
   through each check. A refusal is in file->error. */
Status load_file(File *file, char *source, const char *path);

#endif
