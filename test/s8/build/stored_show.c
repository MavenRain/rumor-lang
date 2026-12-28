/* The store changes after the check and before the lowering.
       stored_show FILE DB ITEM [SQL]
   checks FILE with the store DB, runs the SQL, which must change one row, and
   gets the text of ITEM. It prints `text`, or the refusal with exit code 1.
   With `-` for the SQL the store is taken away, and with `/` a folder is in its
   place. Then the entry `ready` of FILE is lowered, and ITEM has no use. */
#include <setjmp.h>
#include <sqlite3.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include "build/command.h"
#include "build/lower.h"
#include "build/tree.h"

static char source[SOURCE_BYTES];
static Slot arena[MAX_SLOTS];
static File file;

static int one_row(const char *path, const char *sql)
{
    sqlite3 *db = NULL;
    int good = sqlite3_open_v2(path, &db, SQLITE_OPEN_READWRITE, NULL) == SQLITE_OK &&
               sqlite3_exec(db, sql, NULL, NULL, NULL) == SQLITE_OK && sqlite3_changes(db) == 1;
    if (!good)
        fprintf(stderr, "sql: %s\n", sqlite3_errmsg(db));
    return sqlite3_close(db) == SQLITE_OK && good;
}

static int no_store(const char *path, const char *how)
{
    return remove(path) == 0 && (strcmp(how, "-") == 0 || mkdir(path, 0700) == 0);
}

static int refused(const Refusal *no)
{
    if (no->why == NULL)
        fprintf(stderr, "no text and no refusal\n");
    else
        fprintf(stderr, "refused %s %.*s %llu %llu\n", no->why->code, (int)no->name.len, no->name.data,
                (unsigned long long)no->got, (unsigned long long)no->cap);
    return 1;
}

static int lower_entry(Kernel *k, Lowering *l, Refusal *no)
{
    Entries entries = {0};
    if (setjmp(k->stop) != 0) {
        no->why = k->unit->file->error.fault;
        return 0;
    }
    refuel(k);
    entries.want = WANT_READY;
    /* `ready` is the first line of entry_shape. */
    entries.entry[0] = visible_global(k, (Text){entry_shape[0].name, strlen(entry_shape[0].name)});
    return entries.entry[0] != NULL && lower(l, &entries);
}

/* The name of the refusal can stand in a text that lowering_free frees. */
static int lower_ready(Kernel *k, Refusal *no)
{
    Ir *p = ir_new();
    Lowering *l = p != NULL ? lowering_new(k, p, no) : NULL;
    int good = l != NULL && lower_entry(k, l, no);
    int status = good ? (puts("lowered") < 0 ? 2 : 0) : refused(no);
    lowering_free(l);
    ir_free(p);
    return status;
}

static int show(Kernel *k, Trees *t, const char *name, const Refusal *no)
{
    const Global *g;
    if (setjmp(k->stop) != 0) {
        fprintf(stderr, "stopped %s\n", k->unit->file->error.fault->code);
        return 1;
    }
    refuel(k);
    g = visible_global(k, (Text){name, strlen(name)});
    if (g == NULL)
        return 2;
    if (tree_text(t, g) != NULL)
        return puts("text") < 0 ? 2 : 0;
    return refused(no);
}

int main(int argc, char **argv)
{
    const Unit *unit, *root = NULL;
    Refusal no = {0};
    Trees *t;
    int status = 2, away = argc == 5 && (strcmp(argv[4], "-") == 0 || strcmp(argv[4], "/") == 0);
    if (argc != 4 && argc != 5) {
        fputs("usage: stored_show FILE DB ITEM [SQL]\n", stderr);
        return 2;
    }
    file.arena = arena;
    if (load_file(&file, source, argv[1]) != ACCEPTED)
        return 2;
    file.store = argv[2];
    if (!check_begin(&file)) {
        fprintf(stderr, "fault %s\n", file.error.fault->code);
        return 2;
    }
    for (unit = checked_units(); unit != NULL; unit = unit->next)
        root = unit;
    ((Kernel *)root)->unit = (Unit *)root;
    t = away ? NULL : trees_new((Kernel *)root, &no);
    if (away && no_store(argv[2], argv[4]))
        status = lower_ready((Kernel *)root, &no);
    if (t != NULL && (argc == 4 || one_row(argv[2], argv[4])))
        status = show((Kernel *)root, t, argv[3], &no);
    trees_free(t);
    check_end();
    return status;
}
