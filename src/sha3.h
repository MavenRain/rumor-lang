#ifndef RUMOR_SHA3_H
#define RUMOR_SHA3_H

#include <stddef.h>
#include <stdint.h>

/* The number of hex digits in a hash. */
enum { HASH_LEN = 64 };

/* A zeroed Sha3 is ready for the first byte. */
typedef struct {
    uint64_t lanes[25];
    unsigned offset;
} Sha3;

void sha3_feed(Sha3 *s, const void *input, size_t length);

/* Writes the hex digits and a NUL. Do not feed s after this. */
void sha3_finish(Sha3 *s, char out[HASH_LEN + 1]);

#endif
