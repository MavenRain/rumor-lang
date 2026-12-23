/* rows DB prints all rows of a store, with no row number, so two stores with
   the same content give the same text. rows DB SQL changes a store. */
#include <stdio.h>
#include <sqlite3.h>

static const char dump[] =
    "SELECT d.hash||' '||d.type_hash||' '||n.module||'.'||n.name||char(10)||d.text"
    " ||coalesce((SELECT group_concat('uses #'||dep||char(10),'') FROM"
    "  (SELECT p.dep AS dep FROM dependencies p WHERE p.owner=d.hash"
    "   ORDER BY (SELECT min(module||'.'||name) FROM names WHERE hash=p.dep))),'')"
    " ||coalesce((SELECT group_concat('was #'||hash||char(10),'') FROM"
    "  (SELECT hash FROM history WHERE id=n.id ORDER BY seq)),'')"
    " FROM names n JOIN definitions d ON d.hash=n.hash ORDER BY n.module,n.name;"
    "SELECT 'modules '||(SELECT count(*) FROM modules)"
    " ||' definitions '||(SELECT count(*) FROM definitions)"
    " ||' dependencies '||(SELECT count(*) FROM dependencies)"
    " ||' names '||(SELECT count(*) FROM names)"
    " ||' history '||(SELECT count(*) FROM history)||char(10);";

static int print_row(void *unused, int columns, char **value, char **name)
{
    (void)unused;
    (void)name;
    return columns != 1 || value[0] == NULL || fputs(value[0], stdout) < 0;
}

int main(int argc, char **argv)
{
    sqlite3 *db = NULL;
    int ok = (argc == 2 || argc == 3)
        && sqlite3_open(argv[1], &db) == SQLITE_OK
        && sqlite3_exec(db, argc == 3 ? argv[2] : dump, print_row, NULL, NULL) == SQLITE_OK;
    if (!ok)
        fprintf(stderr, "rows: %s\n", db != NULL ? sqlite3_errmsg(db) : "usage: rows DB [SQL]");
    return sqlite3_close(db) == SQLITE_OK && ok && fflush(stdout) == 0 ? 0 : 1;
}
