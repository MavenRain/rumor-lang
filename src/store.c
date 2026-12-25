/* The store is one SQLite database. A definition is a row under its content
   hash and never changes. A name row points to a definition. */
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sqlite3.h>
#include "kernel.h"
#include "store.h"
#include "update.h"

static const Fault bad_module = {"STORE_NAME", "the file name does not give a module name", "use a name that is not a reserved word, and then .rumor"};
static const Fault twin_module = {"STORE_NAME", "two files give one module name", "rename one of the files"};
static const Fault conflict = {"STORE_CONFLICT", "the store has another definition with this name", "choose a new name, or run langc update FILE"};
static const Fault twin_name = {"STORE_CONFLICT", "another module and item of the store give the same joined name", "choose a new name for the item or for the file"};
const Fault contract_changed = {"CONTRACT_CHANGED", "a contract must stay a contract and keep its type", "keep the type, or give the new contract a new name"};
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
    /* The command update can give a name another definition. */
    int updating;
    /* A text to free when the store closes. */
    Text held;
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
static void point_at(Store *s, const Unit *unit, const Item *item, const Fault *why)
{
    s->root->error = whole_file(why);
    s->root->error.path = reported_path(s->root_unit, unit);
    if (item != NULL) {
        s->root->error.def = item->name;
        s->root->error.at = item->start.at;
    }
}

static void refuse_in(Store *s, const Unit *unit, const Item *item, const Fault *why)
{
    point_at(s, unit, item, why);
    s->status = REFUSED;
    longjmp(s->stop, 1);
}

const Fault *store_sql_fault(struct sqlite3 *db, int code)
{
    if (sqlite3_extended_errcode(db) == SQLITE_READONLY_ROLLBACK)
        return &store_hot;
    switch (code & 0xff) {
    case SQLITE_ERROR:
    case SQLITE_CORRUPT:
    case SQLITE_NOTADB:
    case SQLITE_CONSTRAINT:
    case SQLITE_MISMATCH:
        return &store_invalid;
    default:
        return &store_io;
    }
}

static void sql_fault(Store *s, int code)
{
    const Fault *why = store_sql_fault(s->db, code);
    refuse(s, why == &store_invalid ? REFUSED : IO_FAULT, why);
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

static const char begin_read[] = "PRAGMA trusted_schema=OFF;BEGIN";
static const char begin_write[] = "PRAGMA trusted_schema=OFF;PRAGMA foreign_keys=ON;BEGIN IMMEDIATE";

static void open_store(Store *s, const char *path)
{
    struct stat info;
    const Fault *why = stat(path, &info) == 0 ? file_fault(&info) : NULL;
    int id, version;
    if (why != NULL)
        refuse(s, why == &store_io ? IO_FAULT : REFUSED, why);
    connect(s, path, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE);
    run(s, begin_write);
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

static void release_held(Store *s)
{
    free((char *)s->held.data);
    s->held = (Text){NULL, 0};
}

static void close_store(Store *s)
{
    sqlite3_stmt *q;
    release_held(s);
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
    Lexer lexer = lexer_of(text);
    Token t;
    run(s, "DELETE FROM temp.refs");
    /* Only a HASH token is a reference. A string can hold the same bytes. */
    for (t = lex(&lexer); t.kind != END && t.kind != BAD; t = lex(&lexer))
        if (t.kind == HASH) {
            Text dep = {t.text.data + 1, HASH_LEN};
            change(s, "INSERT INTO temp.refs VALUES(?) ON CONFLICT(dep) DO NOTHING", &dep, 1);
        }
    if (fresh)
        change(s, "INSERT INTO dependencies(owner,dep) SELECT ?,dep FROM temp.refs", &owner, 1);
    else if (number(s, "SELECT EXISTS(SELECT dep FROM temp.refs EXCEPT SELECT dep FROM dependencies WHERE owner=?1)"
                       " OR EXISTS(SELECT dep FROM dependencies WHERE owner=?1 EXCEPT SELECT dep FROM temp.refs)",
                       &owner, 1, 1))
        refuse(s, REFUSED, &store_invalid);
}

/* The text stays until the next call. */
static Text resolved_text(Store *s, const Unit *unit, const Item *item, const Identity *row)
{
    Output out = {s->text, 0, 0, 0, NULL, unit->known, NULL, row};
    Text text = {s->text, 0};
    print_resolved_item(&out, item);
    if (out.too_deep)
        refuse_in(s, unit, item, &limit_depth);
    if (out.full)
        refuse_in(s, unit, item, &limit_print);
    text.len = out.len;
    return text;
}

/* The values are the content hash, the type hash and the text. */
static void add_definition(Store *s, const Text values[3])
{
    int fresh;
    change(s, "INSERT INTO definitions(hash,type_hash,text) VALUES(?,?,?) ON CONFLICT(hash) DO NOTHING", values, 3);
    fresh = sqlite3_changes(s->db) != 0;
    if (!fresh && number(s, "SELECT type_hash=?2 AND text=?3 FROM definitions WHERE hash=?1", values, 3, 0) != 1)
        refuse(s, REFUSED, &store_invalid);
    dependencies(s, values[0], values[2], fresh);
}

/* History must grow in sequence order. At the largest rowid SQLite would
   otherwise choose a free number below the last entry. */
static void append_history(Store *s, const Text key[2])
{
    change(s, "INSERT INTO history(id,hash) SELECT id,hash FROM names WHERE module=?1 AND name=?2"
              " AND NOT EXISTS(SELECT 1 FROM history WHERE seq=9223372036854775807)", key, 2);
    if (sqlite3_changes(s->db) != 1)
        refuse(s, REFUSED, &store_invalid);
}

/* The name of a module or of an item. Both can have points. */
static int is_name(Text name)
{
    Lexer lexer = lexer_of(name);
    Token first = lex(&lexer);
    return (first.kind == NAME || first.kind == QUALIFIED) && same_text(first.text, name);
}

/* MODULE.NAME must be the text of one row only. Another row can give this text
   with the parts divided at a different point: a point in the module gives a
   longer name, and a point in the name gives a longer module. The parts stay
   apart here, because the joined text can be too long for a token. */
static int has_twin(Store *s, const Text key[2])
{
    static const char *const others[2] = {
        "SELECT EXISTS(SELECT 1 FROM names WHERE module=?1 AND name=?2||'.'||?3)",
        "SELECT EXISTS(SELECT 1 FROM names WHERE module=?1||'.'||?2 AND name=?3)"};
    int part;
    size_t i;
    for (part = 0; part < 2; part++)
        for (i = 0; i < key[part].len; i++)
            if (key[part].data[i] == '.') {
                Text head = {key[part].data, i};
                Text tail = {key[part].data + i + 1, key[part].len - i - 1};
                Text values[3];
                values[0] = part == 0 ? head : key[0];
                values[1] = part == 0 ? tail : head;
                values[2] = part == 0 ? key[1] : tail;
                if (number(s, others[part], values, 3, 1))
                    return 1;
            }
    return 0;
}

/* The values are the module, the name and the new hash. */
static void move_name(Store *s, const Text values[3])
{
    change(s, "UPDATE names SET hash=?3 WHERE module=?1 AND name=?2", values, 3);
    append_history(s, values);
}

static void add_item(Store *s, const Unit *unit, const Item *item)
{
    const Identity *row = identity_of(unit->known, item->name);
    Text values[3] = {{NULL, 0}, {NULL, 0}, {row->hash, HASH_LEN}};
    Text definition[3] = {{row->hash, HASH_LEN}, {row->type_hash, HASH_LEN}, {NULL, 0}};
    sqlite3_stmt *q;
    int known, same;
    values[0] = s->modules[unit->index];
    values[1] = item->name;
    definition[2] = resolved_text(s, unit, item, row);
    add_definition(s, definition);
    q = query(s, "SELECT n.hash=?3,n.hash=(SELECT hash FROM history WHERE id=n.id ORDER BY seq DESC LIMIT 1)"
                 " FROM names n WHERE n.module=?1 AND n.name=?2", values, 3);
    known = step(s, q);
    if (known && !sqlite3_column_int(q, 1))
        refuse(s, REFUSED, &store_invalid);
    same = known && sqlite3_column_int(q, 0);
    if (known && !same && !s->updating)
        refuse_in(s, unit, item, &conflict);
    sqlite3_finalize(q);
    if (known) {
        s->counts.known++;
        if (!same)
            move_name(s, values);
        return;
    }
    if (has_twin(s, values))
        refuse_in(s, unit, item, &twin_name);
    change(s, "INSERT INTO names(module,name,hash) VALUES(?,?,?)", values, 3);
    append_history(s, values);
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

static Store writer;

/* The root is the last unit. */
static void begin(Store *s, File *file, const Unit *units)
{
    const Unit *unit;
    s->counts = (AddCounts){0, 0};
    s->root = file;
    s->status = ACCEPTED;
    s->updating = 0;
    for (unit = units; unit != NULL; unit = unit->next)
        s->root_unit = unit;
}

Status store_add(const char *path, File *file, AddCounts *counts)
{
    Store *s = &writer;
    const Unit *units = checked_units(), *unit;
    *counts = (AddCounts){0, 0};
    if (units == NULL)
        return REFUSED;
    begin(s, file, units);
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

/* The read side, which rename also uses. Only one store is open at a time. */
static Store reader;
static File reader_file;
static const Fault absent = {"IMPORT_MISSING", "there is no store", "add the file of the definition, or give the store with --db"};
static const Fault store_absent = {"STORE_MISSING", "there is no store", "add a file first, or give the store with --db"};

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

static const Fault *open_reader(const char *path, int flags, const char *begin)
{
    Store *s = &reader;
    struct stat info;
    const Fault *why;
    int id, version;
    if (stat(path, &info) != 0)
        return errno == ENOENT || errno == ENOTDIR ? &absent : &store_io;
    why = file_fault(&info);
    if (why != NULL)
        return why;
    s->root = &reader_file;
    if (setjmp(s->stop) != 0)
        return reader_file.error.fault;
    connect(s, path, flags);
    run(s, begin);
    id = number(s, "PRAGMA application_id", NULL, 0, 0);
    version = number(s, "PRAGMA user_version", NULL, 0, 0);
    if (is_new(s, id, version))
        refuse(s, REFUSED, &absent);
    require_store(s, id, version);
    return NULL;
}

const Fault *store_read(const char *path)
{
    if (path == NULL)
        return &absent;
    return reader.db != NULL ? NULL : open_reader(path, SQLITE_OPEN_READONLY, begin_read);
}

const Fault *store_open(const char *path, int writes, struct sqlite3 **db)
{
    const Fault *why;
    store_done();
    why = writes ? open_reader(path, SQLITE_OPEN_READWRITE, begin_write) : open_reader(path, SQLITE_OPEN_READONLY, begin_read);
    *db = reader.db;
    return why == &absent ? &store_absent : why;
}

const Fault *store_renamed(const Text key[2])
{
    Store *s = &reader;
    if (setjmp(s->stop) != 0)
        return reader_file.error.fault;
    if (has_twin(s, key))
        refuse(s, REFUSED, &twin_name);
    append_history(s, key);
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

static void read_text(Store *s, const char *hash, StoredText *row)
{
    Text key = {hash, HASH_LEN};
    sqlite3_stmt *q = query(s, "SELECT type_hash,text FROM definitions WHERE hash=?", &key, 1);
    if (step(s, q)) {
        hash_column(s, q, 0, row->type_hash);
        row->text = column(s, q, 1);
    }
    sqlite3_finalize(q);
}

const Fault *store_text(const char *hash, StoredText *row)
{
    Store *s = &reader;
    row->text = (Text){NULL, 0};
    if (setjmp(s->stop) != 0)
        return reader_file.error.fault;
    read_text(s, hash, row);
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
        row->name = column(s, q, 0);
        hash_column(s, q, 1, row->hash);
        if (!is_name(row->name))
            refuse(s, REFUSED, &store_invalid);
    }
    sqlite3_finalize(q);
    return NULL;
}

const Fault *store_next_module(Text before, Text *name)
{
    Store *s = &reader;
    sqlite3_stmt *q;
    *name = (Text){NULL, 0};
    if (setjmp(s->stop) != 0)
        return reader_file.error.fault;
    if (before.len == 0)
        q = query(s, "SELECT module FROM modules ORDER BY module LIMIT 1", NULL, 0);
    else
        q = query(s, "SELECT module FROM modules WHERE module>? ORDER BY module LIMIT 1", &before, 1);
    if (step(s, q)) {
        Lexer lexer;
        Token first;
        *name = column(s, q, 0);
        lexer = lexer_of(*name);
        first = lex(&lexer);
        if ((first.kind != NAME && first.kind != QUALIFIED) || !same_text(first.text, *name))
            refuse(s, REFUSED, &store_invalid);
    } else if (number(s, "SELECT 1 FROM names n WHERE NOT EXISTS (SELECT 1 FROM modules m WHERE m.module=n.module) LIMIT 1", NULL, 0, 0))
        refuse(s, REFUSED, &store_invalid);
    sqlite3_finalize(q);
    return NULL;
}

/* The work of update. These tables are in the temporary database, so the
   store gets no row before store_apply. items has each item of the checked
   files, and old is the hash of its name row. users has each definition that
   uses a changed one. moved has those that a name of no checked file reaches.
   A definition behind a changed item is there only for the levels. It is not
   needed, because its caller gets the new item. */
enum { MAX_MOVED = 4096, MOVED_BYTES = 33554432 };
static const Fault ambiguous = {"UPDATE_AMBIGUOUS", "two changed names had one definition, and another definition uses it", "change one of the two names in each update"};
static const Fault too_many = {"UPDATE_LIMIT", "the change affects more than 4096 definitions or 32 MiB of them", "change fewer items in one update"};
static const char work_tables[] =
    "CREATE TEMP TABLE items(seq INTEGER PRIMARY KEY,module TEXT NOT NULL,name TEXT NOT NULL,new TEXT NOT NULL,old TEXT,UNIQUE(module,name));"
    "CREATE TEMP TABLE changed(old TEXT NOT NULL,seq INTEGER NOT NULL,new TEXT NOT NULL,PRIMARY KEY(old,seq)) WITHOUT ROWID;"
    "CREATE TEMP TABLE users(hash TEXT PRIMARY KEY) WITHOUT ROWID;"
    "CREATE TEMP TABLE moved(hash TEXT PRIMARY KEY,needed INTEGER NOT NULL DEFAULT 0,waits INTEGER NOT NULL DEFAULT 0,level INTEGER NOT NULL DEFAULT 0);"
    "CREATE INDEX temp.moved_level ON moved(level,waits);";

#define OTHER_NAME " NOT EXISTS(SELECT 1 FROM temp.items i WHERE i.module=n.module AND i.name=n.name)"
#define REACHED "WITH RECURSIVE r(hash) AS (SELECT n.hash FROM temp.users u CROSS JOIN names n ON n.hash=u.hash WHERE" OTHER_NAME \
    " UNION SELECT d.dep FROM r CROSS JOIN dependencies d ON d.owner=r.hash CROSS JOIN temp.users u ON u.hash=d.dep"
static const char find_moved[] =
    "INSERT INTO temp.changed(old,seq,new) SELECT old,seq,new FROM temp.items WHERE old<>new;"
    "INSERT INTO temp.users(hash) WITH RECURSIVE u(hash) AS ("
    "SELECT d.owner FROM temp.changed c CROSS JOIN dependencies d ON d.dep=c.old"
    " UNION SELECT d.owner FROM u CROSS JOIN dependencies d ON d.dep=u.hash) SELECT hash FROM u;"
    "INSERT INTO temp.moved(hash) " REACHED ") SELECT hash FROM r;"
    "UPDATE temp.moved SET needed=1 WHERE hash IN (" REACHED
    " WHERE NOT EXISTS(SELECT 1 FROM temp.changed c WHERE c.old=d.dep)) SELECT hash FROM r);"
    "UPDATE temp.moved SET waits=(SELECT count(*) FROM dependencies d CROSS JOIN temp.moved m ON m.hash=d.dep WHERE d.owner=moved.hash);";

/* The hash of the name row, or 0 when there is no row. */
static int current(Store *s, const Text values[2], char hash[HASH_LEN + 1])
{
    sqlite3_stmt *q = query(s, "SELECT n.hash,n.hash=(SELECT hash FROM history WHERE id=n.id ORDER BY seq DESC LIMIT 1)"
                               " FROM names n WHERE n.module=?1 AND n.name=?2", values, 2);
    int known = step(s, q);
    if (known && !sqlite3_column_int(q, 1))
        refuse(s, REFUSED, &store_invalid);
    if (known)
        hash_column(s, q, 0, hash);
    sqlite3_finalize(q);
    return known;
}

/* A contract stays a contract and keeps its type. The old row is a claim, so
   its hashes are calculated again. */
static void keep_contract(Store *s, const Unit *unit, const Item *item, const char *old, const Identity *row)
{
    static const char keyword[] = "contract ";
    StoredText was = {{NULL, 0}, ""};
    Identity made = {0};
    int contract;
    read_text(s, old, &was);
    s->held = was.text;
    if (was.text.data == NULL || !resolved_hashes(was.text, &made) || strcmp(made.hash, old) != 0 || strcmp(made.type_hash, was.type_hash) != 0)
        refuse(s, REFUSED, &store_invalid);
    contract = was.text.len > sizeof keyword - 1 && memcmp(was.text.data, keyword, sizeof keyword - 1) == 0;
    if (contract && (item->start.kind != CONTRACT || strcmp(made.type_hash, row->type_hash) != 0))
        refuse_in(s, unit, item, &contract_changed);
    release_held(s);
}

static void compare_item(Store *s, const Unit *unit, const Item *item)
{
    const Identity *row = identity_of(unit->known, item->name);
    char old[HASH_LEN + 1] = "";
    Text values[4] = {{NULL, 0}, {NULL, 0}, {row->hash, HASH_LEN}, {old, HASH_LEN}};
    int known;
    values[0] = s->modules[unit->index];
    values[1] = item->name;
    known = current(s, values, old);
    change(s, known ? "INSERT INTO temp.items(module,name,new,old) VALUES(?,?,?,?)" : "INSERT INTO temp.items(module,name,new) VALUES(?,?,?)", values, known ? 4 : 3);
    if (strcmp(old, row->hash) == 0)
        return;
    resolved_text(s, unit, item, row);
    if (known)
        keep_contract(s, unit, item, old, row);
}

/* The number is the place of the item in the list of all items. An empty
   name leaves the name of the item in the diagnostic. */
static void refuse_at(Store *s, int number_of, Text def, const Fault *why)
{
    const Unit *unit;
    const Item *item;
    int seq = 0;
    for (unit = checked_units(); unit != NULL; unit = unit->next)
        for (item = unit->file->items; item != NULL; item = item->next) {
            seq += item->start.kind != IMPORT;
            if (item->start.kind == IMPORT || seq != number_of)
                continue;
            point_at(s, unit, item, why);
            if (def.len != 0)
                s->root->error.def = def;
            s->status = REFUSED;
            longjmp(s->stop, 1);
        }
    refuse(s, REFUSED, &store_invalid);
}

/* The level is the longest path of uses from a changed item. Each round takes
   the definitions that wait for no other one. In a cycle, all wait. */
static void set_levels(Store *s)
{
    char sql[400];
    int level = 0, placed = 1;
    while (placed != 0) {
        level++;
        sqlite3_snprintf(sizeof sql, sql, "UPDATE temp.moved SET level=%d WHERE level=0 AND waits=0", level);
        run(s, sql);
        placed = sqlite3_changes(s->db);
        sqlite3_snprintf(sizeof sql, sql,
            "UPDATE temp.moved SET waits=waits-(SELECT count(*) FROM dependencies d CROSS JOIN temp.moved m ON m.hash=d.dep"
            " WHERE d.owner=moved.hash AND m.level=%d) WHERE hash IN"
            " (SELECT d.owner FROM temp.moved m CROSS JOIN dependencies d ON d.dep=m.hash WHERE m.level=%d)", level, level);
        run(s, sql);
    }
    if (number(s, "SELECT count(*) FROM temp.moved WHERE level=0", NULL, 0, 1) != 0)
        refuse(s, REFUSED, &store_invalid);
}

/* Adds a name for each row and returns the new end of the list. */
static Move **list_names(Store *s, Move **end, const char *sql, const Text *values, int count)
{
    sqlite3_stmt *q = query(s, sql, values, count);
    while (step(s, q)) {
        Move *m = calloc(1, sizeof *m);
        if (m == NULL)
            refuse(s, IO_FAULT, &store_io);
        *end = m;
        end = &m->next;
        m->module = column(s, q, 0);
        m->name = column(s, q, 1);
        hash_column(s, q, 2, m->swap.old);
        hash_column(s, q, 3, m->swap.made);
        if (!is_name(m->module) || !is_name(m->name))
            refuse(s, REFUSED, &store_invalid);
    }
    sqlite3_finalize(q);
    return end;
}

/* Here the second hash is the last one of the history. */
static Move **list_affected(Store *s, Move **end, Moved *m)
{
    Text old = {m->swap.old, HASH_LEN};
    Move **last = list_names(s, end, "SELECT n.module,n.name,n.hash,(SELECT hash FROM history WHERE id=n.id ORDER BY seq DESC LIMIT 1)"
                                     " FROM names n WHERE n.hash=?1 AND" OTHER_NAME " ORDER BY n.module,n.name", &old, 1);
    const Move *name;
    m->names = *end;
    for (name = *end; name != NULL; name = name->next)
        if (strcmp(name->swap.old, name->swap.made) != 0)
            refuse(s, REFUSED, &store_invalid);
    return last;
}

static void read_moved(Store *s, Update *u)
{
    Move **end = &u->affected;
    sqlite3_stmt *q;
    size_t i, count = (size_t)number(s, "SELECT count(*) FROM temp.moved WHERE needed", NULL, 0, 0);
    int bytes = number(s, "SELECT min(total(length(CAST(d.text AS BLOB))),2147483647) FROM temp.moved m CROSS JOIN definitions d ON d.hash=m.hash WHERE m.needed", NULL, 0, 0);
    if (count > MAX_MOVED || bytes > MOVED_BYTES)
        refuse(s, REFUSED, &too_many);
    if (count == 0)
        return;
    u->moved = calloc(count, sizeof *u->moved);
    if (u->moved == NULL)
        refuse(s, IO_FAULT, &store_io);
    q = query(s, "SELECT m.hash,d.type_hash,d.text FROM temp.moved m LEFT JOIN definitions d ON d.hash=m.hash WHERE m.needed ORDER BY m.level,m.hash", NULL, 0);
    for (i = 0; i < count && step(s, q); i++) {
        hash_column(s, q, 0, u->moved[i].swap.old);
        hash_column(s, q, 1, u->moved[i].type_hash);
        u->moved[i].text = column(s, q, 2);
        u->count = i + 1;
    }
    sqlite3_finalize(q);
    for (i = 0; i < u->count; i++)
        end = list_affected(s, end, &u->moved[i]);
}

/* If this succeeds, the transaction stays open. */
Status store_compare(const char *path, File *file, Update *u)
{
    Store *s = &writer;
    const Unit *units = checked_units(), *unit;
    const Item *item;
    const Text none = {NULL, 0};
    int twice;
    if (units == NULL)
        return REFUSED;
    begin(s, file, units);
    if (setjmp(s->stop) != 0) {
        close_store(s);
        return s->status;
    }
    name_modules(s, units);
    open_store(s, path);
    run(s, work_tables);
    for (unit = units; unit != NULL; unit = unit->next)
        for (item = unit->file->items; item != NULL; item = item->next)
            if (item->start.kind != IMPORT)
                compare_item(s, unit, item);
    run(s, find_moved);
    twice = number(s, "SELECT c.seq FROM temp.changed c WHERE EXISTS(SELECT 1 FROM temp.changed o WHERE o.old=c.old AND o.new<>c.new AND o.seq<c.seq)"
                      " AND EXISTS(SELECT 1 FROM dependencies d CROSS JOIN temp.moved m ON m.hash=d.owner WHERE d.dep=c.old AND m.needed)"
                      " ORDER BY c.seq LIMIT 1", NULL, 0, 0);
    if (twice != 0)
        refuse_at(s, twice, none, &ambiguous);
    set_levels(s);
    list_names(s, &u->added, "SELECT module,name,new,new FROM temp.items WHERE old IS NULL ORDER BY module,name", NULL, 0);
    list_names(s, &u->changed, "SELECT module,name,old,new FROM temp.items WHERE old<>new ORDER BY module,name", NULL, 0);
    read_moved(s, u);
    return ACCEPTED;
}

const Fault *store_uses(const Moved *m)
{
    Store *s = &writer;
    const Text owner = {m->swap.old, HASH_LEN};
    if (setjmp(s->stop) != 0)
        return s->root->error.fault;
    dependencies(s, owner, m->text, 0);
    return NULL;
}

/* The position is that of the first changed item that the definition uses. A
   definition without a name has its old hash in the diagnostic. */
Status store_refuse(const Moved *at, const Fault *why)
{
    Store *s = &writer;
    if (setjmp(s->stop) == 0) {
        Text old = {NULL, HASH_LEN}, def = {s->text, 0};
        int first;
        if (why == &store_io || why == &store_hot)
            refuse(s, IO_FAULT, why);
        if (why == &store_invalid || at == NULL)
            refuse(s, REFUSED, why);
        old.data = at->swap.old;
        first = number(s, "WITH RECURSIVE u(hash) AS (SELECT dep FROM dependencies WHERE owner=?1"
                          " UNION SELECT d.dep FROM u CROSS JOIN dependencies d ON d.owner=u.hash)"
                          " SELECT min(c.seq) FROM u CROSS JOIN temp.changed c ON c.old=u.hash", &old, 1, 0);
        if (at->names != NULL)
            sqlite3_snprintf(sizeof s->text, s->text, "%.*s.%.*s", (int)at->names->module.len, at->names->module.data, (int)at->names->name.len, at->names->name.data);
        else
            sqlite3_snprintf(sizeof s->text, s->text, "#%s", at->swap.old);
        def.len = strlen(s->text);
        refuse_at(s, first, def, why);
    }
    close_store(s);
    return s->status;
}

Status store_apply(Update *u)
{
    Store *s = &writer;
    if (setjmp(s->stop) == 0) {
        const Unit *unit;
        const Move *name;
        size_t i;
        s->updating = 1;
        for (unit = checked_units(); unit != NULL; unit = unit->next)
            add_unit(s, unit);
        for (i = 0; i < u->count; i++) {
            const Moved *m = &u->moved[i];
            Text values[3] = {{m->made.hash, HASH_LEN}, {m->made.type_hash, HASH_LEN}, {NULL, 0}};
            values[2] = m->text;
            add_definition(s, values);
        }
        for (name = u->affected; name != NULL; name = name->next) {
            Text values[3] = {{NULL, 0}, {NULL, 0}, {name->swap.made, HASH_LEN}};
            values[0] = name->module;
            values[1] = name->name;
            move_name(s, values);
        }
        run(s, "COMMIT");
        u->counts = s->counts;
    }
    close_store(s);
    return s->status;
}
