/* Run each case in build/s4. The checker gets a fresh file and scope. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "identity.h"
#include "load.h"

static char source[SOURCE_BYTES];
static Slot arena[MAX_SLOTS];
static File file;

/* The test build routes the allocations of import.c through these calls. */
static size_t live;

void *import_malloc(size_t bytes)
{
    void *p = malloc(bytes);
    live += p != NULL;
    return p;
}

void *import_calloc(size_t count, size_t bytes)
{
    void *p = calloc(count, bytes);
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

int main(int argc, char **argv)
{
    int ok;
    if (argc != 3 || chdir(argv[1]) != 0)
        return 2;
    if (strcmp(argv[2], "scopes") == 0)
        ok = scopes();
    else if (strcmp(argv[2], "replaced") == 0)
        ok = replaced();
    else if (strcmp(argv[2], "repeated") == 0)
        ok = repeated();
    else if (strcmp(argv[2], "relative") == 0)
        ok = relative();
    else if (strcmp(argv[2], "lifetime") == 0)
        ok = lifetime();
    else
        return 2;
    if (!ok)
        fprintf(stderr, "%s failed (%s in %s)\n", argv[2],
                file.error.fault != NULL ? file.error.fault->code : "no fault",
                file.error.path != NULL ? file.error.path : "root");
    return !ok;
}
