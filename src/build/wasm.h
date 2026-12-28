#ifndef RUMOR_WASM_H
#define RUMOR_WASM_H

#include <stddef.h>
#include "ir.h"

/* The largest artifact. */
enum { WASM_BYTES = 1048576 };

typedef struct {
    unsigned char *data;
    size_t len;
} Bytes;

/* Only after ir_check, with its memory. 1 is good, and then the caller frees
   the data. */
int wasm_write(const Ir *p, const IrMemory *memory, Bytes *out, Refusal *no);

#endif
