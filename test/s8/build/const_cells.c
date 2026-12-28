/* Test code. `const_cells ARTIFACT [CELL]`: the data section of the artifact of a peer
   must have two segments, the tables a and b, and cell i of a table must be i % 257.
   The places are by hand from docs/IR.md: a has 4093 cells from address 0, b has 4091
   cells from address 8186. Each cell has 2 bytes, the first byte is the lowest.
   With CELL (0 to 8183, the cells of b come after the cells of a) the wanted value of
   this cell is one more. That is the control: one cell must be wrong.
   This file reads the artifact with its own code, so a wrong form in src/build/wasm.c
   cannot hide here. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MOST = 1048576, PRIME = 257, DATA = 11, CELLS = 8184, SHOWN = 6 };

typedef struct {
    unsigned long address, cells;
} Table;

static const Table tables[2] = {{0, 4093}, {8186, 4091}};

static unsigned char file[MOST];
static size_t length, at;

static void stop(const char *why)
{
    printf("const: wrong form: %s\n", why);
    exit(1);
}

static unsigned byte(void)
{
    if (at >= length)
        stop("the end of the file");
    return file[at++];
}

/* `sign` is 64 for a signed number, which must not be negative here, or else 0. */
static unsigned long number(unsigned sign)
{
    unsigned long n = 0;
    unsigned shift = 0, b = 128;
    for (; b >= 128; shift += 7) {
        b = byte();
        if (shift > 28 || (b < 128 && (b & sign) != 0))
            stop("a number");
        n += (unsigned long)(b & 127) << shift;
    }
    return n;
}

/* Goes to the data section and gives its end. */
static size_t data_section(void)
{
    at = 8;
    while (at < length) {
        const unsigned id = byte();
        const unsigned long size = number(0);
        if (size > length - at)
            stop("the size of a section");
        if (id == DATA)
            return at + size;
        at += size;
    }
    stop("no data section");
    return 0;
}

static unsigned table(const Table *t, unsigned long first, unsigned long control)
{
    unsigned long i;
    unsigned wrong = 0;
    if (number(0) != 0 || byte() != 0x41 || number(64) != t->address || byte() != 0x0b || number(0) != 2 * t->cells)
        stop("the head of a segment");
    if (2 * t->cells > length - at)
        stop("the size of a segment");
    for (i = 0; i < t->cells; i++) {
        const unsigned low = byte(), high = byte();
        const unsigned long have = low + 256 * high, want = i % PRIME + (first + i == control);
        if (have == want)
            continue;
        wrong++;
        if (wrong <= SHOWN)
            printf("cell %lu at %lu: wanted %lu, got %lu\n", i, t->address + 2 * i, want, have);
    }
    return wrong;
}

int main(int argc, char **argv)
{
    FILE *in = argc == 2 || argc == 3 ? fopen(argv[1], "rb") : NULL;
    const unsigned long control = argc == 3 ? strtoul(argv[2], NULL, 10) : CELLS;
    unsigned wrong;
    size_t end;
    if (in == NULL) {
        fputs("use: const_cells ARTIFACT [CELL]\n", stderr);
        return 2;
    }
    length = fread(file, 1, MOST, in);
    fclose(in);
    if (length < 8 || length == MOST || memcmp(file, "\0asm\1\0\0\0", 8) != 0)
        stop("the head of the file");
    end = data_section();
    if (number(0) != 2)
        stop("the number of segments");
    wrong = table(&tables[0], 0, control);
    wrong += table(&tables[1], tables[0].cells, control);
    if (at != end)
        stop("the end of the data section");
    printf("const: %d cells, %u wrong\n", CELLS, wrong);
    return wrong != 0;
}
