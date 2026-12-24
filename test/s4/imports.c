/* Run each case in build/s4. The checker gets a fresh file and scope. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sqlite3.h>
#include "kernel.h"
#include "load.h"
#include "store.h"
#include "update.h"

static char source[SOURCE_BYTES];
static Slot arena[MAX_SLOTS];
static File file;

/* The test build routes the allocations of the files in S4_COUNTED through
   these calls. SQLite keeps its own memory, which is not counted. */
static size_t live;

/* The calls that find no memory. */
enum { NO_MALLOC = 1, NO_CALLOC = 2 };
static unsigned no_memory;

void *import_malloc(size_t bytes)
{
    void *p = (no_memory & NO_MALLOC) != 0 ? NULL : malloc(bytes);
    live += p != NULL;
    return p;
}

void *import_calloc(size_t count, size_t bytes)
{
    void *p = (no_memory & NO_CALLOC) != 0 ? NULL : calloc(count, bytes);
    live += p != NULL;
    return p;
}

void import_free(void *p)
{
    live -= p != NULL;
    free(p);
}

static int load(const char *path)
{
    memset(&file, 0, sizeof file);
    memset(arena, 0, sizeof arena);
    file.arena = arena;
    return load_file(&file, source, path) == ACCEPTED;
}

static int put(const char *path, const char *text)
{
    FILE *f = fopen(path, "w");
    int ok;
    if (f == NULL)
        return 0;
    ok = fputs(text, f) >= 0;
    return fclose(f) == 0 && ok;
}

static int scopes(void)
{
    const char *path = "scopes.rumor";
    return put(path, "def answer : Bool := true\n")
        && load(path) && check_file(&file)
        && load(path) && check_file(&file)
        && file.typed == 1;
}

/* Keep the old inode alive while a new file takes its name. The original
   import points back to the loaded root. It must fail in that root. */
static int replaced(void)
{
    const char *path = "current.rumor";
    return put(path, "import \"saved.rumor\"\n") && load(path)
        && rename(path, "saved.rumor") == 0 && put(path, "")
        && !check_file(&file) && file.error.fault != NULL
        && strcmp(file.error.fault->code, "IMPORT_CYCLE") == 0
        && file.error.path == NULL;
}

/* A selection followed by full imports gives all the names. Copying
   every binding on every repeat would use 512 * 1024 cells. */
static int repeated(void)
{
    const char *path = "repeated.rumor";
    FILE *f = fopen("many.rumor", "w");
    int i;
    if (f == NULL)
        return 0;
    for (i = 0; i < 512; i++)
        fprintf(f, "def item%d : Bool := true\n", i);
    if (fclose(f) != 0)
        return 0;
    f = fopen(path, "w");
    if (f == NULL)
        return 0;
    fputs("import \"many.rumor\" (item0)\n", f);
    for (i = 0; i < 1024; i++)
        fputs("import \"many.rumor\"\n", f);
    fputs("law last : Path Bool item511 true := refl\n", f);
    return fclose(f) == 0 && load(path) && check_file(&file)
        && file.parsed == 1026 && file.typed == 1 && file.laws == 1;
}

/* The loader must remember which of the two siblings belongs to the root. */
static int relative(void)
{
    return put("sibling.rumor", "def answer : Bool := false\n")
        && put("nested/sibling.rumor", "def answer : Bool := true\n")
        && put("nested/root.rumor", "import \"sibling.rumor\"\n"
               "law correct : Path Bool answer true := refl\n")
        && load("nested/root.rumor") && check_file(&file)
        && file.typed == 1 && file.laws == 1;
}

/* Names and diagnostics must last until the next check. An empty check
   after each case must leave no imported file or path allocated. */
static int lifetime(void)
{
    const char *path = "lifetime.rumor";
    const char *child = "child.rumor";
    static const struct {
        const char *text, *fault;
    } cases[] = {
        {"def x : Bool := true\n", NULL},
        {"def x : Bool := missing\n", "NAME_UNKNOWN"},
        {"def x : Bool := true\nimport \"other.rumor\"\n", "IMPORT_ORDER"}
    };
    Text name = {"x", 1};
    size_t i;
    int ok = 1;
    if (!put(path, "import \"child.rumor\"\n"))
        return 0;
    for (i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        const char *fault = cases[i].fault;
        if (!put(child, cases[i].text) || !load(path))
            return 0;
        if (check_file(&file)) {
            const Identity *id = identity_of(file.known, name);
            if (fault != NULL || id == NULL || !same_text(id->name, name))
                return 0;
        } else if (fault == NULL || file.error.fault == NULL
                   || strcmp(file.error.fault->code, fault) != 0
                   || file.error.path == NULL || strcmp(file.error.path, child) != 0)
            return 0;
        if (fault != NULL) {
            if (!put(child, cases[0].text) || !check_file(&file))
                return 0;
            if (file.error.fault != NULL || file.error.path != NULL || file.error.def.len != 0) {
                fprintf(stderr, "%s: stale diagnostic after successful recheck\n", fault);
                ok = 0;
            }
        }
        if (!put("empty.rumor", "") || !load("empty.rumor") || !check_file(&file))
            return 0;
        if (live != 0) {
            fprintf(stderr, "%s: %lu live import allocations\n",
                    fault != NULL ? fault : "success", (unsigned long)live);
            ok = 0;
        }
    }
    return ok;
}

/* A second call uses the same process and result, including after a
   rollback and a refusal that comes before opening the store. */
static int store_reuse(void)
{
    const char *path = "reuse.rumor", *db = "reuse.db";
    AddCounts counts = {0, 0};
    return put(db, "") && put(path, "def answer : Bool := true\n")
        && load(path) && check_file(&file)
        && store_add(db, &file, &counts) == ACCEPTED
        && counts.added == 1 && counts.known == 0
        && store_add(db, &file, &counts) == ACCEPTED
        && counts.added == 0 && counts.known == 1
        && put(path, "def extra : Bool := true\ndef answer : Bool := false\n")
        && load(path) && check_file(&file)
        && store_add(db, &file, &counts) == REFUSED
        && counts.added == 0 && counts.known == 0
        && load(path) && (file.path = "bad name.rumor", check_file(&file))
        && store_add(db, &file, &counts) == REFUSED
        && file.error.fault != NULL && strcmp(file.error.fault->code, "STORE_NAME") == 0
        && counts.added == 0 && counts.known == 0
        && put(path, "def extra : Bool := true\ndef answer : Bool := true\n")
        && load(path) && check_file(&file)
        && store_add(db, &file, &counts) == ACCEPTED
        && counts.added == 1 && counts.known == 1;
}

static int change_store(const char *db, const char *sql)
{
    sqlite3 *handle = NULL;
    int ok = sqlite3_open(db, &handle) == SQLITE_OK
        && sqlite3_exec(handle, sql, NULL, NULL, NULL) == SQLITE_OK;
    return sqlite3_close(handle) == SQLITE_OK && ok;
}

/* The items of the last check are allocated now. An empty check must free
   them all. */
static int freed_after(const char *step)
{
    const char *path = "stored-empty.rumor";
    size_t held = live;
    if (!put(path, "") || !load(path) || !check_file(&file))
        return 0;
    if (held == 0 || live != 0)
        fprintf(stderr, "%s: %lu import allocations, then %lu\n", step,
                (unsigned long)held, (unsigned long)live);
    return held != 0 && live == 0;
}

/* Start each case with its own valid store. */
static int seed(const char *db, const char *base)
{
    AddCounts counts = {0, 0};
    return put(db, "") && load(base) && check_file(&file)
        && store_add(db, &file, &counts) == ACCEPTED && counts.added == 2;
}

/* A module with no rows is valid. A row with no name is not. */
static int empty_module(void)
{
    const char *db = "vacant.db";
    AddCounts counts = {0, 0};
    if (!put(db, "") || !put("vacant.rumor", "")
        || !load("vacant.rumor") || !check_file(&file)
        || store_add(db, &file, &counts) != ACCEPTED || counts.added || counts.known
        || !put("usevacant.rumor", "import vacant\n") || !load("usevacant.rumor"))
        return 0;
    file.store = db;
    return check_file(&file) && file.typed == 0 && file.laws == 0;
}

/* A blob sorts after every text cursor. Check the first row directly before
   asking the loader to walk the module, so a regression cannot loop. */
static int bad_first_name(const char *db)
{
    Text module = {"base", 4}, first = {"", 0};
    StoredName row = {0};
    int ok = store_read(db) == NULL && store_name(module, first, &row) == &store_invalid;
    import_free((char *)row.name.data);
    store_done();
    return ok;
}

/* The names and hashes of stored items must last until the next check. An
   empty check after them must leave nothing allocated. The same is true for
   the diagnostic of a stored item that is refused. */
static int stored(void)
{
    const char *base = "base.rumor", *user = "user.rumor", *db = "stored.db";
    static const char blob_name[] = "UPDATE names SET name=CAST(name AS BLOB)";
    static const char *const damage[] = {
        "UPDATE definitions SET text='def _ : Bool := false'",
        "UPDATE names SET name=name||' x'",
        "UPDATE names SET name='' WHERE name='sure'",
        "UPDATE names SET hash=CAST(hash AS BLOB)",
        "UPDATE definitions SET type_hash=CAST(type_hash AS BLOB)",
        "UPDATE definitions SET text=CAST(text AS BLOB)",
        blob_name
    };
    Text name = {"answer", 6};
    char hash[HASH_LEN + 1];
    const Identity *id;
    size_t i;
    int ok = 1;
    if (!empty_module())
        return 0;
    if (!put(base, "def answer : Bool := true\nlaw sure : Path Bool answer true := refl\n")
        || !put(user, "import base\nlaw last : Path Bool answer true := refl\n")
        || !seed(db, base))
        return 0;
    id = identity_of(file.known, name);
    if (id == NULL)
        return 0;
    memcpy(hash, id->hash, sizeof hash);
    for (i = 0; i < 2; i++) {
        if (!load(user))
            return 0;
        file.store = db;
        if (!check_file(&file) || file.typed != 1 || file.laws != 1)
            return 0;
        id = identity_of(file.known, name);
        if (id == NULL || !same_text(id->name, name) || strcmp(id->hash, hash) != 0)
            return 0;
    }
    if (!freed_after("stored items"))
        return 0;
    for (i = 0; i < sizeof damage / sizeof damage[0]; i++) {
        if (!seed(db, base) || !load(user))
            return 0;
        file.store = db;
        if (!check_file(&file) || file.typed != 1 || file.laws != 1) {
            fprintf(stderr, "bad store before %s\n", damage[i]);
            return 0;
        }
        if (!change_store(db, damage[i]) || !load(user))
            return 0;
        if (damage[i] == blob_name && !bad_first_name(db)) {
            fprintf(stderr, "expected STORE_INVALID on the first blob name\n");
            return 0;
        }
        file.store = db;
        if (check_file(&file) || file.error.fault == NULL || file.error.path != NULL
            || strcmp(file.error.fault->code, "STORE_INVALID") != 0
            || file.error.at.line != 1 || file.error.at.col != 8) {
            fprintf(stderr, "expected STORE_INVALID for %s\n", damage[i]);
            ok = 0;
        }
        if (!freed_after(damage[i]))
            return 0;
    }
    return ok;
}

/* A recovery attempt on one store must not change the diagnostic for a
   later read of another store that has a hot journal. */
static int hot_reader(void)
{
    const char *path = "reader.rumor";
    if (!put(path, "import base\n") || !load(path))
        return 0;
    file.store = "hot.db";
    if (check_file(&file) || file.error.fault != &store_hot)
        return 0;
    store_roll_back("from.db");
    return !check_file(&file) && file.error.fault == &store_hot;
}

static int worked(const char *path, unsigned typed, unsigned reused)
{
    int ok = load(path) && check_file(&file);
    Work work = checked_work();
    return ok && work.typed == typed && work.reused == reused;
}

/* Without memory for the accepted items, each item is checked. */
static int starved(void)
{
    const char *path = "starved.rumor";
    int ok = put(path, "def a : Bool := true\ndef b : Bool := true\n") && worked(path, 1, 1);
    for (no_memory = NO_MALLOC; no_memory <= NO_CALLOC && ok; no_memory++)
        ok = worked(path, 2, 0) && live == 0;
    no_memory = 0;
    return ok && worked(path, 1, 1);
}

/* A refused update has no result for the caller to keep. After the next
   check starts, even the memory for the diagnostic must be free. */
static int refused_update(void)
{
    Update result;
    Status status;
    if (!load("base.rumor"))
        return 0;
    file.store = "old.db";
    if (!check_begin(&file))
        return 0;
    status = update_store(file.store, &file, &result);
    check_end();
    if (status != REFUSED || file.error.fault == NULL ||
        strcmp(file.error.fault->code, "UPDATE_REFUSED") != 0 ||
        !same_text(file.error.def, (Text){"caller.c", 8}))
        return 0;
    if (!put("empty.rumor", "") || !worked("empty.rumor", 0, 0))
        return 0;
    if (live != 0)
        fprintf(stderr, "%zu allocations left after a refused update\n", live);
    return live == 0;
}

/* A check that uses its total of fuel leaves a full total to the next one. */
static int again(void)
{
    return load("total/over.rumor") && !check_file(&file) && file.error.fault != NULL
        && strcmp(file.error.fault->code, "CHECK_FUEL") == 0
        && load("total/alone.rumor") && check_file(&file) && file.laws == 24;
}

int main(int argc, char **argv)
{
    int ok;
    if (argc != 3 || chdir(argv[1]) != 0)
        return 2;
    if (strcmp(argv[2], "scopes") == 0)
        ok = scopes();
    else if (strcmp(argv[2], "starved") == 0)
        ok = starved();
    else if (strcmp(argv[2], "refused-update") == 0)
        ok = refused_update();
    else if (strcmp(argv[2], "replaced") == 0)
        ok = replaced();
    else if (strcmp(argv[2], "repeated") == 0)
        ok = repeated();
    else if (strcmp(argv[2], "relative") == 0)
        ok = relative();
    else if (strcmp(argv[2], "lifetime") == 0)
        ok = lifetime();
    else if (strcmp(argv[2], "store-reuse") == 0)
        ok = store_reuse();
    else if (strcmp(argv[2], "stored") == 0)
        ok = stored();
    else if (strcmp(argv[2], "hot-reader") == 0)
        ok = hot_reader();
    else if (strcmp(argv[2], "again") == 0)
        ok = again();
    else
        return 2;
    if (!ok)
        fprintf(stderr, "%s failed (%s in %s)\n", argv[2],
                file.error.fault != NULL ? file.error.fault->code : "no fault",
                file.error.path != NULL ? file.error.path : "root");
    return !ok;
}
