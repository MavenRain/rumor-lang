/* Builds the entry `ready` of a build file.
       show text FILE BYTES [DB]       prints the IR
       show wasm FILE BYTES OUT [DB]   writes the artifact
       show entries NAMES ...          the same for other entries, for example begin,send
   BYTES is the cap of the memory, and DB is the store for the imports. A refusal
   prints its code, its name, the number and the cap, then the place if it has one,
   and the exit code is 1. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "build/command.h"
#include "build/wasm.h"

static void place(const Refusal *no)
{
    if (no->at.line != 0)
        fprintf(stderr, " at %s%s%u:%u", no->path != NULL ? no->path : "", no->path != NULL ? ":" : "", no->at.line,
                no->at.col);
    fputs("\n", stderr);
}

static int refused(const Refusal *no)
{
    if (no->why != NULL) {
        fprintf(stderr, "refused %s %.*s %llu %llu", no->why->code, (int)no->name.len, no->name.data,
                (unsigned long long)no->got, (unsigned long long)no->cap);
        place(no);
    }
    return 1;
}

static int write_bytes(const Ir *p, const IrMemory *memory, const char *path)
{
    Refusal no = {0};
    Bytes bytes = {NULL, 0};
    FILE *out;
    int good;
    if (!wasm_write(p, memory, &bytes, &no))
        return refused(&no);
    out = fopen(path, "wb");
    good = out != NULL && fwrite(bytes.data, 1, bytes.len, out) == bytes.len;
    if (out != NULL && fclose(out) != 0)
        good = 0;
    free(bytes.data);
    return good ? 0 : 2;
}

/* The entries in a list of names with commas, or 0 for a wrong name. */
static unsigned wanted(const char *list)
{
    static const struct { const char *name; unsigned want; } all[] = {
        {"begin", WANT_BEGIN}, {"ready", WANT_READY}, {"send", WANT_SEND}, {"receive", WANT_RECEIVE}
    };
    unsigned want = 0;
    while (*list != '\0') {
        size_t len = strcspn(list, ","), i = 0;
        while (i < sizeof all / sizeof *all && !(strlen(all[i].name) == len && memcmp(all[i].name, list, len) == 0))
            i++;
        if (i == sizeof all / sizeof *all)
            return 0;
        want |= all[i].want;
        list += len;
        list += *list == ',';
    }
    return want;
}

int main(int argc, char **argv)
{
    int named = argc > 3 && strcmp(argv[1], "entries") == 0;
    unsigned want = named ? wanted(argv[2]) : WANT_READY;
    int count = named ? argc - 2 : argc;
    char **arg = named ? argv + 2 : argv;
    int text = (count == 4 || count == 5) && strcmp(arg[1], "text") == 0;
    int wasm = (count == 5 || count == 6) && strcmp(arg[1], "wasm") == 0;
    const char *store = count == 5 + wasm ? arg[4 + wasm] : NULL;
    Refusal no = {0};
    IrMemory memory;
    Ir *p;
    int status;
    if (want == 0 || (!text && !wasm)) {
        fputs("usage: show [entries NAMES] text FILE BYTES [DB] | show [entries NAMES] wasm FILE BYTES OUT [DB]\n", stderr);
        return 2;
    }
    p = ir_new();
    if (p == NULL)
        return 2;
    status = build_program(store, arg[2], want, strtoull(arg[3], NULL, 10), p, &memory, &no);
    if (status == ACCEPTED)
        status = text ? (ir_print(p, stdout) ? 0 : 2) : write_bytes(p, &memory, arg[4]);
    else
        refused(&no);
    ir_free(p);
    return status;
}
