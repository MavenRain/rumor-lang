/* Use the same output in successive updates. The last one has the same
   old hash as the first one but needs a different replacement. */
#include <stdio.h>
#include <string.h>
#include "load.h"
#include "update.h"

static char source[SOURCE_BYTES];
static Slot arena[MAX_SLOTS];
static File file;
static Update update;

static int expect(const char *db, const char *path, size_t count, const char *fault)
{
    Status status;
    memset(&file, 0, sizeof file);
    memset(arena, 0, sizeof arena);
    file.arena = arena;
    if (load_file(&file, source, path) != ACCEPTED)
        return 0;
    file.store = db;
    if (!check_begin(&file))
        return 0;
    status = update_store(db, &file, &update);
    check_end();
    if (fault == NULL && status == ACCEPTED && update.count == count &&
        update.added == NULL && (update.changed != NULL) == (count != 0) &&
        (update.affected != NULL) == (count != 0))
        return 1;
    if (fault != NULL && status == REFUSED && update.count == count &&
        update.added == NULL && update.changed == NULL && update.affected == NULL &&
        file.error.fault != NULL &&
        strcmp(file.error.fault->code, fault) == 0 && same_text(file.error.def, (Text){"caller.f", 8}))
        return 1;
    fprintf(stderr, "%s: expected %s (%zu affected), got %s (%zu affected)\n", path,
        fault != NULL ? fault : "success", count,
        file.error.fault != NULL ? file.error.fault->code : "success", update.count);
    return 0;
}

int main(int argc, char **argv)
{
    /* true to false, back to true, then to a Fin that caller.f cannot use. */
    return argc == 2 &&
        expect(argv[1], "test/s4/update/good/stable/new/base.rumor", 2, NULL) &&
        expect(argv[1], "test/s4/update/good/stable/new/base.rumor", 0, NULL) &&
        expect(argv[1], "test/s4/update/good/stable/old/base.rumor", 2, NULL) &&
        expect(argv[1], "test/s4/update/good/rows-old-import/new/base.rumor", 0, "UPDATE_REFUSED") ? 0 : 1;
}
