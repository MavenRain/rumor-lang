/* The store is one SQLite database. A definition is a row under its content
   hash and never changes. A name row points to a definition. */
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sqlite3.h>
#include "kernel.h"
#include "store.h"

static const Fault bad_module = {"STORE_NAME", "the file name does not give a module name", "use a name that is not a reserved word, and then .rumor"};
static const Fault twin_module = {"STORE_NAME", "two files give one module name", "rename one of the files"};
static const Fault conflict = {"STORE_CONFLICT", "the store has another definition with this name", "choose a new name; update arrives later in S4"};
const Fault store_invalid = {"STORE_INVALID", "the file is not a Rumor store or it is damaged", "give the path of an intact rumor.db"};
const Fault store_io = {"IO", "cannot read or write the store", "check the path, the permissions and other writers"};
const Fault store_hot = {"IO", "an earlier write to the store stopped in the middle", "run add on this store once; keep the -journal file"};

/* The application id is the ASCII text RUMR. It is a positive 32-bit number,
   as SQLite needs. A database with a different id is refused. Dependencies
   are checked at the commit, so the files of one add can come in any
   order. */
enum { APPLICATION = 0x52554D52, VERSION = 1, BUSY_MS = 5000 };
static const char schema[] =
    "CREATE TABLE definitions(hash TEXT PRIMARY KEY NOT NULL,type_hash TEXT NOT NULL,text TEXT NOT NULL);"
    "CREATE INDEX definitions_type ON definitions(type_hash);"
    "CREATE TABLE dependencies(owner TEXT NOT NULL REFERENCES definitions(hash) DEFERRABLE INITIALLY DEFERRED,"
    " dep TEXT NOT NULL REFERENCES definitions(hash) DEFERRABLE INITIALLY DEFERRED,PRIMARY KEY(owner,dep));"
    "CREATE INDEX dependencies_dep ON dependencies(dep);"
    "CREATE TABLE modules(module TEXT PRIMARY KEY NOT NULL);"
    "CREATE TABLE names(id INTEGER PRIMARY KEY,module TEXT NOT NULL REFERENCES modules(module),"
    " name TEXT NOT NULL,hash TEXT NOT NULL REFERENCES definitions(hash),UNIQUE(module,name));"
    "CREATE INDEX names_hash ON names(hash);"
    "CREATE TABLE history(seq INTEGER PRIMARY KEY,id INTEGER NOT NULL REFERENCES names(id),"
    " hash TEXT NOT NULL REFERENCES definitions(hash));"
    "CREATE INDEX history_id ON history(id);";

typedef struct {
    sqlite3 *db;
    File *root;
    const Unit *root_unit;
    Text modules[MAX_FILES];
    AddCounts counts;
    Status status;
    jmp_buf stop;
    char text[MAX_BYTES];
} Store;

static void refuse(Store *s, Status status, const Fault *why)
{
    s->root->error = whole_file(why);
    s->status = status;
    longjmp(s->stop, 1);
}

/* The item is NULL for a fault of the whole file. */
static void refuse_in(Store *s, const Unit *unit, const Item *item, const Fault *why)
{
    s->root->error = whole_file(why);
    s->root->error.path = reported_path(s->root_unit, unit);
    if (item != NULL) {
        s->root->error.def = item->name;
        s->root->error.at = item->start.at;
    }
    s->status = REFUSED;
    longjmp(s->stop, 1);
}

static void sql_fault(Store *s, int code)
{
    if (sqlite3_extended_errcode(s->db) == SQLITE_READONLY_ROLLBACK)
        refuse(s, IO_FAULT, &store_hot);
    switch (code & 0xff) {
    case SQLITE_ERROR:
    case SQLITE_CORRUPT:
    case SQLITE_NOTADB:
    case SQLITE_CONSTRAINT:
    case SQLITE_MISMATCH:
        refuse(s, REFUSED, &store_invalid);
    default:
        refuse(s, IO_FAULT, &store_io);
    }
}

static void run(Store *s, const char *sql)
{
    int code = sqlite3_exec(s->db, sql, NULL, NULL, NULL);
    if (code != SQLITE_OK)
        sql_fault(s, code);
}

static sqlite3_stmt *query(Store *s, const char *sql, const Text *values, int count)
{
    sqlite3_stmt *q = NULL;
    int i, code = sqlite3_prepare_v2(s->db, sql, -1, &q, NULL);
    for (i = 0; i < count && code == SQLITE_OK; i++)
        code = sqlite3_bind_text(q, i + 1, values[i].data, (int)values[i].len, SQLITE_STATIC);
    if (code != SQLITE_OK)
        sql_fault(s, code);
    return q;
}

/* Returns 1 for a row and 0 at the end. */
static int step(Store *s, sqlite3_stmt *q)
{
    int code = sqlite3_step(q);
    if (code != SQLITE_ROW && code != SQLITE_DONE)
        sql_fault(s, code);
    return code == SQLITE_ROW;
}

static void change(Store *s, const char *sql, const Text *values, int count)
{
    sqlite3_stmt *q = query(s, sql, values, count);
    step(s, q);
    sqlite3_finalize(q);
}

/* The first column of the first row, or none when there is no row. */
static int number(Store *s, const char *sql, const Text *values, int count, int none)
{
    sqlite3_stmt *q = query(s, sql, values, count);
    int result = step(s, q) ? sqlite3_column_int(q, 0) : none;
    sqlite3_finalize(q);
    return result;
}

static int is_new(Store *s, int id, int version)
{
    return id == 0 && version == 0 && number(s, "SELECT count(*) FROM sqlite_master", NULL, 0, 1) == 0;
}

/* Another program can change the schema. A trigger, a view or a changed table
   can drop or change the rows of an insert. So each of the five tables must
   have the text of the schema above, and a trigger or a view is refused.
   Another table is permitted. No rows of the store are read. */
static void require_store(Store *s, int id, int version)
{
    const Text made = {schema, sizeof schema - 1};
    if (id != APPLICATION || version != VERSION ||
        number(s, "SELECT count(*) FROM sqlite_master WHERE type='table' AND instr(?,sql||';')>0", &made, 1, 0) != 5 ||
        number(s, "SELECT count(*) FROM sqlite_master WHERE type IN ('trigger','view')", NULL, 0, 1) != 0)
        refuse(s, REFUSED, &store_invalid);
}

/* Look at the file before SQLite opens it. The open of a FIFO can wait for
   ever, and SQLite takes a file of one byte for an empty database. */
static const Fault *file_fault(const struct stat *info)
{
    if (!S_ISREG(info->st_mode))
        return &store_io;
    return info->st_size == 1 ? &store_invalid : NULL;
}

/* The prefix keeps SQLite from giving a meaning to an empty name, to a name
   like :memory: or to a name like file:x. */
static void connect(Store *s, const char *path, int flags)
{
    char *name = sqlite3_mprintf("%s%s", path[0] == '/' ? "" : "./", path);
    int code = name != NULL ? sqlite3_open_v2(name, &s->db, flags, NULL) : SQLITE_NOMEM;
    sqlite3_free(name);
    if (code != SQLITE_OK)
        sql_fault(s, code);
    sqlite3_busy_timeout(s->db, BUSY_MS);
}

static void open_store(Store *s, const char *path)
{
    struct stat info;
    const Fault *why = stat(path, &info) == 0 ? file_fault(&info) : NULL;
    int id, version;
    if (why != NULL)
        refuse(s, why == &store_io ? IO_FAULT : REFUSED, why);
    connect(s, path, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE);
    run(s, "PRAGMA trusted_schema=OFF;PRAGMA foreign_keys=ON;BEGIN IMMEDIATE");
    id = number(s, "PRAGMA application_id", NULL, 0, 0);
    version = number(s, "PRAGMA user_version", NULL, 0, 0);
    if (is_new(s, id, version)) {
        char header[80];
        sqlite3_snprintf(sizeof header, header, "PRAGMA application_id=%d;PRAGMA user_version=%d", APPLICATION, VERSION);
        run(s, schema);
        run(s, header);
    } else
        require_store(s, id, version);
    run(s, "CREATE TEMP TABLE refs(dep TEXT PRIMARY KEY) WITHOUT ROWID");
}

static void close_store(Store *s)
{
    sqlite3_stmt *q;
    if (s->db == NULL)
        return;
    while ((q = sqlite3_next_stmt(s->db, NULL)) != NULL)
        sqlite3_finalize(q);
    if (!sqlite3_get_autocommit(s->db))
        sqlite3_exec(s->db, "ROLLBACK", NULL, NULL, NULL);
    sqlite3_close(s->db);
    s->db = NULL;
}

/* The file name without .rumor, if an import can name it. */
static Text module_of(Store *s, const Unit *unit)
{
    static const char suffix[] = ".rumor";
    const size_t end = sizeof suffix - 1;
    Text name = {unit->path + folder_length(unit->path), 0};
    Lexer lexer;
    Token first;
    name.len = strlen(name.data);
    if (name.len <= end || strcmp(name.data + name.len - end, suffix) != 0)
        refuse_in(s, unit, NULL, &bad_module);
    name.len -= end;
    lexer = lexer_of(name);
    first = lex(&lexer);
    if ((first.kind != NAME && first.kind != QUALIFIED) || !same_text(first.text, name))
        refuse_in(s, unit, NULL, &bad_module);
    return name;
}

static void name_modules(Store *s, const Unit *units)
{
    const Unit *unit, *other;
    for (unit = units; unit != NULL; unit = unit->next)
        s->modules[unit->index] = module_of(s, unit);
    for (unit = units; unit != NULL; unit = unit->next)
        for (other = unit->next; other != NULL; other = other->next)
            if (same_text(s->modules[unit->index], s->modules[other->index]))
                refuse_in(s, unit, NULL, &twin_module);
}

/* Collect distinct references from the resolved text. A new definition
   gets this set. An old one must already have exactly this set. */
static void dependencies(Store *s, Text owner, Text text, int fresh)
{
    size_t i;
    run(s, "DELETE FROM temp.refs");
    for (i = 0; i < text.len; i++)
        if (text.data[i] == '#') {
            Text dep = {text.data + i + 1, HASH_LEN};
            change(s, "INSERT INTO temp.refs VALUES(?) ON CONFLICT(dep) DO NOTHING", &dep, 1);
            i += HASH_LEN;
        }
    if (fresh)
        change(s, "INSERT INTO dependencies(owner,dep) SELECT ?,dep FROM temp.refs", &owner, 1);
    else if (number(s, "SELECT EXISTS(SELECT dep FROM temp.refs EXCEPT SELECT dep FROM dependencies WHERE owner=?1)"
                       " OR EXISTS(SELECT dep FROM dependencies WHERE owner=?1 EXCEPT SELECT dep FROM temp.refs)",
                       &owner, 1, 1))
        refuse(s, REFUSED, &store_invalid);
}

static void add_definition(Store *s, const Unit *unit, const Item *item, const Identity *row)
{
    Output out = {s->text, 0, 0, 0, NULL, unit->known, NULL, row};
    Text values[3] = {{row->hash, HASH_LEN}, {row->type_hash, HASH_LEN}, {s->text, 0}};
    int fresh;
    print_resolved_item(&out, item);
    if (out.full)
        refuse_in(s, unit, item, &limit_print);
    values[2].len = out.len;
    change(s, "INSERT INTO definitions(hash,type_hash,text) VALUES(?,?,?) ON CONFLICT(hash) DO NOTHING", values, 3);
    fresh = sqlite3_changes(s->db) != 0;
    if (!fresh && number(s, "SELECT type_hash=?2 AND text=?3 FROM definitions WHERE hash=?1", values, 3, 0) != 1)
        refuse(s, REFUSED, &store_invalid);
    dependencies(s, values[0], values[2], fresh);
}

static void add_item(Store *s, const Unit *unit, const Item *item)
{
    const Identity *row = identity_of(unit->known, item->name);
    Text values[3] = {{NULL, 0}, {NULL, 0}, {row->hash, HASH_LEN}};
    sqlite3_stmt *q;
    int known;
    values[0] = s->modules[unit->index];
    values[1] = item->name;
    add_definition(s, unit, item, row);
    q = query(s, "SELECT n.hash=?3,n.hash=(SELECT hash FROM history WHERE id=n.id ORDER BY seq DESC LIMIT 1)"
                 " FROM names n WHERE n.module=?1 AND n.name=?2", values, 3);
    known = step(s, q);
    if (known && !sqlite3_column_int(q, 1))
        refuse(s, REFUSED, &store_invalid);
    if (known && !sqlite3_column_int(q, 0))
        refuse_in(s, unit, item, &conflict);
    sqlite3_finalize(q);
    if (known) {
        s->counts.known++;
        return;
    }
    change(s, "INSERT INTO names(module,name,hash) VALUES(?,?,?)", values, 3);
    change(s, "INSERT INTO history(id,hash) VALUES(last_insert_rowid(),?)", &values[2], 1);
    s->counts.added++;
}

static void add_unit(Store *s, const Unit *unit)
{
    const Item *item;
    change(s, "INSERT INTO modules(module) VALUES(?) ON CONFLICT(module) DO NOTHING", &s->modules[unit->index], 1);
    for (item = unit->file->items; item != NULL; item = item->next)
        if (item->start.kind != IMPORT)
            add_item(s, unit, item);
}

Status store_add(const char *path, File *file, AddCounts *counts)
{
    static Store store;
    Store *s = &store;
    const Unit *units = checked_units(), *unit;
    *counts = (AddCounts){0, 0};
    if (units == NULL)
        return REFUSED;
    s->counts = *counts;
    s->root = file;
    s->status = ACCEPTED;
    for (unit = units; unit != NULL; unit = unit->next)
        s->root_unit = unit;
    if (setjmp(s->stop) == 0) {
        name_modules(s, units);
        open_store(s, path);
        for (unit = units; unit != NULL; unit = unit->next)
            add_unit(s, unit);
        run(s, "COMMIT");
        *counts = s->counts;
    }
    close_store(s);
    return s->status;
}

/* The read side. Only one store is open at a time. */
static Store reader;
static File reader_file;
static const Fault absent = {"IMPORT_MISSING", "there is no store", "add the file of the definition, or give the store with --db"};

void store_done(void)
{
    close_store(&reader);
}

/* SQLite rolls back when a connection that can write reads the store. A fault
   here is not reported, because the open that follows finds it again. */
void store_roll_back(const char *path)
{
    Store *s = &reader;
    struct stat info;
    if (stat(path, &info) != 0 || file_fault(&info) != NULL)
        return;
    s->root = &reader_file;
    if (setjmp(s->stop) == 0) {
        connect(s, path, SQLITE_OPEN_READWRITE);
        number(s, "SELECT count(*) FROM sqlite_master", NULL, 0, 0);
    }
    close_store(s);
}

const Fault *store_read(const char *path)
{
    Store *s = &reader;
    struct stat info;
    const Fault *why;
    int id, version;
    if (path == NULL)
        return &absent;
    if (s->db != NULL)
        return NULL;
    if (stat(path, &info) != 0)
        return errno == ENOENT || errno == ENOTDIR ? &absent : &store_io;
    why = file_fault(&info);
    if (why != NULL)
        return why;
    s->root = &reader_file;
    if (setjmp(s->stop) != 0)
        return reader_file.error.fault;
    connect(s, path, SQLITE_OPEN_READONLY);
    run(s, "PRAGMA trusted_schema=OFF;BEGIN");
    id = number(s, "PRAGMA application_id", NULL, 0, 0);
    version = number(s, "PRAGMA user_version", NULL, 0, 0);
    if (is_new(s, id, version))
        refuse(s, REFUSED, &absent);
    require_store(s, id, version);
    return NULL;
}

/* Check the stored type before SQLite can convert it. In particular, a blob
   sorts after every text value and cannot be used as a text cursor. */
static const unsigned char *text_column(Store *s, sqlite3_stmt *q, int i)
{
    if (sqlite3_column_type(q, i) != SQLITE_TEXT)
        refuse(s, REFUSED, &store_invalid);
    return sqlite3_column_text(q, i);
}

/* A copy of a nonempty text column. */
static Text column(Store *s, sqlite3_stmt *q, int i)
{
    Text copy = {NULL, 0};
    const unsigned char *data = text_column(s, q, i);
    int len = sqlite3_column_bytes(q, i);
    char *made;
    if (data == NULL || len < 1 || len > MAX_BYTES)
        refuse(s, REFUSED, &store_invalid);
    made = malloc((size_t)len);
    if (made == NULL)
        refuse(s, IO_FAULT, &store_io);
    memcpy(made, data, (size_t)len);
    copy.data = made;
    copy.len = (size_t)len;
    return copy;
}

static void hash_column(Store *s, sqlite3_stmt *q, int i, char hash[HASH_LEN + 1])
{
    const unsigned char *data = text_column(s, q, i);
    if (data == NULL || sqlite3_column_bytes(q, i) != HASH_LEN)
        refuse(s, REFUSED, &store_invalid);
    memcpy(hash, data, HASH_LEN);
    hash[HASH_LEN] = '\0';
}

const Fault *store_text(const char *hash, StoredText *row)
{
    Store *s = &reader;
    Text key = {hash, HASH_LEN};
    sqlite3_stmt *q;
    row->text = (Text){NULL, 0};
    if (setjmp(s->stop) != 0)
        return reader_file.error.fault;
    q = query(s, "SELECT type_hash,text FROM definitions WHERE hash=?", &key, 1);
    if (step(s, q)) {
        hash_column(s, q, 0, row->type_hash);
        row->text = column(s, q, 1);
    }
    sqlite3_finalize(q);
    return NULL;
}

const Fault *store_module(Text module, int *found)
{
    Store *s = &reader;
    if (setjmp(s->stop) != 0)
        return reader_file.error.fault;
    *found = number(s, "SELECT 1 FROM modules WHERE module=?", &module, 1, 0);
    return NULL;
}

const Fault *store_name(Text module, Text before, StoredName *row)
{
    Store *s = &reader;
    Text values[2] = {{NULL, 0}, {NULL, 0}};
    sqlite3_stmt *q;
    values[0] = module;
    values[1] = before;
    row->name = (Text){NULL, 0};
    if (setjmp(s->stop) != 0)
        return reader_file.error.fault;
    /* Read the first row even if its name is empty. Only later lookups
       have a valid lower bound. */
    if (before.len == 0)
        q = query(s, "SELECT name,hash FROM names WHERE module=?1 ORDER BY name LIMIT 1", values, 1);
    else
        q = query(s, "SELECT name,hash FROM names WHERE module=?1 AND name>?2 ORDER BY name LIMIT 1", values, 2);
    if (step(s, q)) {
        Lexer lexer;
        Token first;
        row->name = column(s, q, 0);
        hash_column(s, q, 1, row->hash);
        lexer = lexer_of(row->name);
        first = lex(&lexer);
        if (first.kind != NAME || !same_text(first.text, row->name))
            refuse(s, REFUSED, &store_invalid);
    }
    sqlite3_finalize(q);
    return NULL;
}
