/* Test code. `ir_cases rows FILE...`: each row is NAME|CODE|PROGRAM, and CODE
   is OK for a program that ir_check must accept. `ir_cases text FILE...`: each
   file is one program that ir_check must accept. */
#include <stdio.h>
#include <string.h>
#include "ir_read.h"

enum { ROW = 1048576 };

static char row[ROW];

/* The code of the refusal, OK, or SYNTAX for a text that is not in the
   grammar. SYNTAX is never a wanted code. */
static const char *code_of(Text program, Refusal *no)
{
    Ir *p = ir_new();
    IrMemory memory;
    const char *code = "SYNTAX";
    if (p == NULL)
        return "no memory";
    if (ir_read(program, p))
        code = ir_check(p, (uint64_t)1 << 32, &memory, no) ? "OK" : no->why->code;
    ir_free(p);
    return code;
}

static int wrong(const char *name, const char *code, const char *want)
{
    if (strcmp(code, want) == 0)
        return 0;
    printf("wrong: %s gives %s and not %s\n", name, code, want);
    return 1;
}

static int rows(const char *path)
{
    FILE *in = fopen(path, "r");
    unsigned all = 0, bad = 0;
    if (in == NULL)
        return 1;
    while (fgets(row, ROW, in) != NULL) {
        char *want = strchr(row, '|');
        char *program = want != NULL ? strchr(want + 1, '|') : NULL;
        Refusal no;
        all++;
        if (program == NULL || want == row) {
            printf("wrong: %s line %u needs a name, a code and a program\n", path, all);
            bad++;
            continue;
        }
        *want++ = '\0';
        *program++ = '\0';
        bad += (unsigned)wrong(row, code_of((Text){program, strlen(program)}, &no), want);
    }
    fclose(in);
    printf("s8 %s: %u cases, %u wrong\n", path, all, bad);
    return all == 0 || bad != 0;
}

static int text(const char *path)
{
    FILE *in = fopen(path, "r");
    Refusal no;
    size_t len;
    if (in == NULL)
        return 1;
    len = fread(row, 1, ROW, in);
    fclose(in);
    return len == ROW || wrong(path, code_of((Text){row, len}, &no), "OK");
}

int main(int argc, char **argv)
{
    int i, bad = argc < 3;
    for (i = 2; i < argc; i++)
        bad |= strcmp(argv[1], "rows") == 0 ? rows(argv[i]) : text(argv[i]);
    return bad;
}
