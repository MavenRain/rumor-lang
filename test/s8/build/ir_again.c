/* Test code. `ir_again FILE`: reads one IR program that ir_check must accept,
   and prints it with ir_print. */
#include <stdio.h>
#include "ir_read.h"

enum { BYTES = 1048576 };

static char bytes[BYTES];

int main(int argc, char **argv)
{
    FILE *in = argc == 2 ? fopen(argv[1], "r") : NULL;
    Ir *p;
    IrMemory memory;
    Refusal no;
    size_t len;
    int good;
    if (in == NULL)
        return 1;
    len = fread(bytes, 1, BYTES, in);
    good = !ferror(in) && len != BYTES;
    if (fclose(in) != 0 || !good)
        return 1;
    p = ir_new();
    good = p != NULL && ir_read((Text){bytes, len}, p) && ir_check(p, (uint64_t)1 << 32, &memory, &no) && ir_print(p, stdout);
    ir_free(p);
    return !good;
}
