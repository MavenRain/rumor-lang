/* Keep the real IR limits. Leave no room for the first expression, in
   the draft or in the final program. Only lower.c gets these two changes. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "build/command.h"

static int fail_allocation, full_draft;

static void *allocate(size_t count, size_t size)
{
    return fail_allocation ? NULL : calloc(count, size);
}

static Ir *program(int full)
{
    Ir *p = ir_new();
    unsigned i;
    if (p != NULL && full)
        for (i = 0; i < IR_EXPRESSIONS; i++)
            if (ir_expression(p, IR_NUMBER, 0, 0, 0, 0) == 0) {
                ir_free(p);
                return NULL;
            }
    return p;
}

#define calloc allocate
#define ir_new() program(full_draft)
#include "build/lower.c"
#undef ir_new
#undef calloc

int main(int argc, char **argv)
{
    IrMemory memory;
    Refusal no = {0};
    Status status;
    Ir *p;
    int good;
    if (argc != 3)
        return 2;
    fail_allocation = strcmp(argv[1], "allocation") == 0;
    full_draft = strcmp(argv[1], "draft") == 0;
    if (!fail_allocation && !full_draft && strcmp(argv[1], "final") != 0)
        return 2;
    p = program(!fail_allocation && !full_draft);
    if (p == NULL)
        return 2;
    status = build_program(NULL, argv[2], WANT_READY, 65536, p, &memory, &no);
    if (fail_allocation)
        good = status == IO_FAULT && no.why == &ir_limit && no.got == sizeof(Lowering) && no.cap == 0;
    else
        good = status == REFUSED && no.why == &ir_limit && no.got == IR_EXPRESSIONS + 1 &&
               no.cap == IR_EXPRESSIONS && no.name.len == strlen("expressions") &&
               memcmp(no.name.data, "expressions", no.name.len) == 0;
    if (!good)
        fprintf(stderr, "wrong %s refusal for %s, got %s\n", argv[1], argv[2], no.why == NULL ? "none" : no.why->code);
    ir_free(p);
    return !good;
}
