/* Checks files one after the other in one process. Each row has the file, the
   result, the items that the checker typed and the items that it used again. */
#include <stdio.h>
#include <string.h>
#include "kernel.h"
#include "load.h"

static char source[SOURCE_BYTES];
static Slot arena[MAX_SLOTS];
static File file;

static int row(const char *store, const char *path)
{
    Work work;
    int ok;
    memset(&file, 0, sizeof file);
    memset(arena, 0, sizeof arena);
    file.arena = arena;
    if (load_file(&file, source, path) != ACCEPTED)
        return 0;
    file.store = store;
    ok = check_file(&file);
    work = checked_work();
    return printf("%s %s typed %u reused %u\n", path, ok ? "ok" : file.error.fault->code, work.typed, work.reused) > 0;
}

/* Arguments: the store and then the files. */
int main(int argc, char **argv)
{
    int i, ok = argc > 2;
    for (i = 2; ok && i < argc; i++)
        ok = row(argv[1], argv[i]);
    return ok ? 0 : 1;
}
