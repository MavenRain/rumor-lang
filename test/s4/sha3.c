/* Prints the SHA3-256 of N letters a, for sizes at the 136-byte block edge.
   The input goes in once whole and once in parts of 7 bytes. */
#include <stdio.h>
#include <string.h>
#include "sha3.h"

int main(void)
{
    static const size_t sizes[] = {0, 1, 135, 136, 137, 272};
    char data[272], whole[HASH_LEN + 1], parts[HASH_LEN + 1];
    size_t i, at;
    memset(data, 'a', sizeof data);
    for (i = 0; i < sizeof sizes / sizeof sizes[0]; i++) {
        Sha3 one = {{0}, 0}, many = {{0}, 0};
        sha3_feed(&one, data, sizes[i]);
        sha3_finish(&one, whole);
        for (at = 0; at < sizes[i]; at += 7)
            sha3_feed(&many, data + at, sizes[i] - at < 7 ? sizes[i] - at : 7);
        sha3_finish(&many, parts);
        if (strcmp(whole, parts) != 0)
            return 1;
        printf("%u %s\n", (unsigned)sizes[i], whole);
    }
    return 0;
}
