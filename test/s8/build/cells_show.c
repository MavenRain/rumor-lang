/* Prints the cells of each type of a file, in the order of the text. The argument
   is FILE, and each item of it is a type without sizes. A line is
       NAME: CELLS; bytes N; values N
   A part of CELLS is its max. A part with an index has its lengths before the
   max, the outer one first. A refusal has its code in place of the cells and the
   bytes, or in place of the number of values. */
#include <setjmp.h>
#include <stdio.h>
#include <string.h>
#include "build/cells.h"
#include "load.h"

static char source[SOURCE_BYTES];
static Slot arena[MAX_SLOTS];
static File file;

static uint64_t cell_bytes(uint64_t max)
{
    if (max <= 255)
        return 1;
    return max <= 65535 ? 2 : 4;
}

/* The bytes of the part. */
static uint64_t show_part(const CellPart *part)
{
    uint64_t bytes = cell_bytes(part->max);
    unsigned i;
    for (i = 0; i < part->depth; i++) {
        printf("[%llu]", (unsigned long long)part->len[i]);
        bytes *= part->len[i];
    }
    printf("%s%llu", part->depth > 0 ? " " : "", (unsigned long long)part->max);
    return bytes;
}

static void show_cells(Kernel *k, Value *type)
{
    static Cells cells;
    Refusal no = {0};
    uint64_t bytes = 0;
    unsigned i;
    if (!cells_of(k, type, &cells, &no)) {
        printf("%s", no.why->code);
        return;
    }
    if (cells.count == 0)
        printf("none");
    for (i = 0; i < cells.count; i++) {
        printf("%s", i > 0 ? ", " : "");
        bytes += show_part(&cells.part[i]);
    }
    printf("; bytes %llu", (unsigned long long)bytes);
}

static void show_values(Kernel *k, Value *type)
{
    Refusal no = {0};
    uint64_t count = 0;
    if (values_of(k, type, &count, &no))
        printf("; values %llu\n", (unsigned long long)count);
    else
        printf("; values %s\n", no.why->code);
}

int main(int argc, char **argv)
{
    const Unit *unit, *root = NULL;
    const Item *item;
    Kernel *k;
    if (argc != 2) {
        fputs("usage: cells_show FILE\n", stderr);
        return 2;
    }
    file.arena = arena;
    if (load_file(&file, source, argv[1]) != ACCEPTED || !check_begin(&file)) {
        fprintf(stderr, "refused %s %u:%u\n", file.error.fault->code, file.error.at.line, file.error.at.col);
        return 1;
    }
    for (unit = checked_units(); unit != NULL; unit = unit->next)
        root = unit;
    k = (Kernel *)root;
    k->unit = (Unit *)root;
    if (setjmp(k->stop) != 0) {
        const Diagnostic *e = &k->unit->file->error;
        fprintf(stderr, "refused later %s %u:%u\n", e->fault->code, e->at.line, e->at.col);
        check_end();
        return 1;
    }
    for (item = file.items; item != NULL; item = item->next) {
        if (item->start.kind != IMPORT) {
            const Global *g;
            refuel(k);
            g = visible_global(k, item->name);
            printf("%.*s: ", (int)item->name.len, item->name.data);
            show_cells(k, g->value);
            show_values(k, g->value);
        }
    }
    check_end();
    return 0;
}
