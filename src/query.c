#include <setjmp.h>
#include <stdlib.h>
#include <string.h>
#include <sqlite3.h>
#include "kernel.h"
#include "query.h"
#include "store.h"

static const Fault unknown = {"STORE_UNKNOWN", "the store has no such item", "write MODULE.NAME, or #HASH where a hash is permitted"};
static const Fault bad_name = {"STORE_NAME", "the new name is not a name or is a reserved word", "use a name that a def can have"};
static const Fault taken = {"STORE_CONFLICT", "the module has an item with the new name", "choose a name that this module does not have"};
static const Fault too_large = {"QUERY_LIMIT", "the answer is above the limit of a query", "see the limits of a query in docs/STORE.md"};
static const Fault later = {"NOT_YET", "there is no network to ask about", "topologies arrive in S7; see docs/PLAN.md"};

enum { MAX_FOUND = 4096, MAX_ANSWER = 4 * MAX_BYTES };

/* The rows stay here until the end, so a late fault prints none of them. */
static struct {
    sqlite3 *db;
    const Fault *why;
    jmp_buf stop;
    int rows;
    size_t used;
    char data[MAX_ANSWER];
} answer;

/* The users that a walk finds. An id is the place of a hash in hash order and
   starts at 1. An item waits for its dependencies that are also in the walk. */
static struct {
    int count, level[MAX_FOUND + 1], waits[MAX_FOUND + 1], order[MAX_FOUND];
} walk;

static void refuse(const Fault *why)
{
    answer.why = why;
    longjmp(answer.stop, 1);
}

static void require(int code)
{
    if (code != SQLITE_OK)
        refuse(store_sql_fault(answer.db, code));
}

/* store_done finalizes each statement that a fault leaves open. */
static sqlite3_stmt *prepare(const char *sql, const Text *values, int count)
{
    sqlite3_stmt *q = NULL;
    int i;
    require(sqlite3_prepare_v2(answer.db, sql, -1, &q, NULL));
    for (i = 0; i < count; i++)
        require(sqlite3_bind_text(q, i + 1, values[i].data, (int)values[i].len, SQLITE_STATIC));
    return q;
}

static sqlite3_stmt *prepare_id(const char *sql, sqlite3_int64 id)
{
    sqlite3_stmt *q = prepare(sql, NULL, 0);
    require(sqlite3_bind_int64(q, 1, id));
    return q;
}

/* Returns 1 for a row and 0 at the end. */
static int step(sqlite3_stmt *q)
{
    int code = sqlite3_step(q);
    if (code != SQLITE_ROW && code != SQLITE_DONE)
        require(code);
    return code == SQLITE_ROW;
}

/* The first column of the first row, or 0 when there is no row. */
static int number(sqlite3_stmt *q)
{
    int result = step(q) ? sqlite3_column_int(q, 0) : 0;
    sqlite3_finalize(q);
    return result;
}

static Text text_of(const char *data)
{
    Text text = {data, strlen(data)};
    return text;
}

static int is_token(Text text, Kind kind)
{
    Lexer lexer = lexer_of(text);
    Token first = lex(&lexer);
    return first.kind == kind && same_text(first.text, text);
}

static int is_name(Text text)
{
    return is_token(text, NAME) || is_token(text, QUALIFIED);
}

/* Copies 64 digits in lower case. Returns 0 for other text. */
static int copy_hash(char hash[HASH_LEN + 1], Text text)
{
    static const char digits[] = "0123456789abcdefABCDEF";
    size_t i;
    if (text.len != HASH_LEN)
        return 0;
    for (i = 0; i < HASH_LEN; i++) {
        const char *digit = text.data[i] != '\0' ? strchr(digits, text.data[i]) : NULL;
        if (digit == NULL)
            return 0;
        hash[i] = digit - digits < 16 ? *digit : digit[-6];
    }
    hash[HASH_LEN] = '\0';
    return 1;
}

/* Another program can write any type of value into a column. */
static Text text_at(sqlite3_stmt *q, int i)
{
    Text text = {NULL, 0};
    if (sqlite3_column_type(q, i) != SQLITE_TEXT)
        refuse(&store_invalid);
    text.data = (const char *)sqlite3_column_text(q, i);
    if (text.data == NULL)
        refuse(&store_io);
    text.len = (size_t)sqlite3_column_bytes(q, i);
    return text;
}

static void hash_at(sqlite3_stmt *q, int i, char hash[HASH_LEN + 1])
{
    Text text = text_at(q, i);
    if (!copy_hash(hash, text) || memcmp(hash, text.data, HASH_LEN) != 0)
        refuse(&store_invalid);
}

static void put(const char *data, size_t len)
{
    if (len > MAX_ANSWER - answer.used)
        refuse(&too_large);
    memcpy(answer.data + answer.used, data, len);
    answer.used += len;
}

static void put_word(const char *word)
{
    put(word, strlen(word));
}

/* Only printable ASCII and LF come here. */
static void put_text(Text text)
{
    size_t i;
    for (i = 0; i < text.len; i++) {
        if (text.data[i] == '\n') {
            put_word("\\n");
            continue;
        }
        if (text.data[i] == '"' || text.data[i] == '\\')
            put_word("\\");
        put(text.data + i, 1);
    }
}

static void begin_row(void)
{
    if (answer.rows == MAX_FOUND)
        refuse(&too_large);
    put_word(answer.rows++ > 0 ? "," : "");
}

/* The text and the type are valid until the statement ends. */
typedef struct {
    sqlite3_stmt *q;
    Text text, type;
    const char *kind;
    char type_hash[HASH_LEN + 1];
} Definition;

static int is_plain(Text text)
{
    size_t i;
    for (i = 0; i < text.len; i++)
        if (text.data[i] != '\n' && (text.data[i] < ' ' || text.data[i] > '~'))
            return 0;
    return 1;
}

static const char *kind_of(Text text)
{
    Lexer lexer = lexer_of(text);
    switch (lex(&lexer).kind) {
    case DEF:
        return "def";
    case LAW:
        return "law";
    case CONTRACT:
        return "contract";
    default:
        return NULL;
    }
}

/* The sizes of a family start directly after its name and one space. Returns
   their place, or 0 for an item without sizes. */
static size_t sizes_at(Text text)
{
    Lexer lexer = lexer_of(text);
    size_t at;
    lex(&lexer);
    lex(&lexer);
    at = lexer.pos + 1;
    return lex(&lexer).kind == LPAREN ? at : 0;
}

/* The type is between the first COLON and the ASSIGN of the declaration. A
   COLON in brackets before it belongs to a parameter and does not count. The
   only other ASSIGN is that of a let. It is in brackets, or it ends a let of
   the type that is open. The type of a family starts with its sizes. Returns
   no data for a text without a type. */
static Text type_of(Text text)
{
    Text type = {NULL, 0};
    Lexer lexer = lexer_of(text);
    size_t from = 0, sizes = sizes_at(text);
    int depth = 0, lets = 0;
    for (;;) {
        Kind kind = lex(&lexer).kind;
        if (kind == BAD || kind == END)
            return type;
        if (kind == COLON && from == 0 && depth == 0)
            from = lexer.pos;
        depth += (kind == LPAREN || kind == LBRACE) - (kind == RPAREN || kind == RBRACE);
        if (depth != 0)
            continue;
        if (kind == ASSIGN && lets == 0)
            break;
        lets += (kind == LET) - (kind == ASSIGN);
    }
    /* One space is after the COLON, and one is before the ASSIGN. */
    if (from == 0 || lexer.pos < from + 5)
        return type;
    from = sizes != 0 ? sizes : from + 1;
    type.data = text.data + from;
    type.len = lexer.pos - 3 - from;
    return type;
}

/* The prefix and the end are those of identity.c. */
static int has_hash(const char *hash, const char *prefix, Text text, const char *end)
{
    Sha3 digest = {{0}, 0};
    char made[HASH_LEN + 1];
    sha3_feed(&digest, prefix, strlen(prefix));
    sha3_feed(&digest, text.data, text.len);
    sha3_feed(&digest, end, strlen(end));
    sha3_finish(&digest, made);
    return strcmp(made, hash) == 0;
}

/* A row is a claim, so calculate both hashes again. Returns 0 when there is
   no row. The body of a family is not checked at any size. */
static int read_definition(const char *hash, Definition *d)
{
    Text key = text_of(hash);
    d->q = prepare("SELECT type_hash,text FROM definitions WHERE hash=?", &key, 1);
    if (!step(d->q)) {
        sqlite3_finalize(d->q);
        return 0;
    }
    hash_at(d->q, 0, d->type_hash);
    d->text = text_at(d->q, 1);
    if (d->text.len < 1 || d->text.len > MAX_BYTES || !is_plain(d->text) || d->text.data[d->text.len - 1] != '\n')
        refuse(&store_invalid);
    d->kind = kind_of(d->text);
    if (d->kind == NULL || !has_hash(hash, "rumor-v1\n", d->text, ""))
        refuse(&store_invalid);
    d->type = type_of(d->text);
    if (d->type.data == NULL || !has_hash(d->type_hash, "rumor-type-v1\n", d->type, "\n"))
        refuse(&store_invalid);
    return 1;
}

static void put_names(const char *hash)
{
    Text key = text_of(hash);
    sqlite3_stmt *q = prepare("SELECT module,name FROM names WHERE hash=? ORDER BY module,name", &key, 1);
    const char *before = "\"";
    while (step(q)) {
        Text module = text_at(q, 0), name = text_at(q, 1);
        if (!is_name(module) || !is_name(name))
            refuse(&store_invalid);
        put_word(before);
        put_text(module);
        put_word(".");
        put_text(name);
        put_word("\"");
        before = ",\"";
    }
    sqlite3_finalize(q);
}

static void put_item(const char *hash, int with_text)
{
    Definition d;
    if (!read_definition(hash, &d))
        refuse(&store_invalid);
    begin_row();
    put_word("{\"hash\":\"");
    put_word(hash);
    put_word("\",\"type_hash\":\"");
    put_word(d.type_hash);
    put_word("\",\"kind\":\"");
    put_word(d.kind);
    put_word("\",\"names\":[");
    put_names(hash);
    put_word("]");
    if (with_text) {
        put_word(",\"text\":\"");
        put_text(d.text);
        put_word("\"");
    }
    put_word("}");
    sqlite3_finalize(d.q);
}

typedef struct {
    Text module, name;
    sqlite3_int64 id;
    char hash[HASH_LEN + 1];
} NameRow;

/* Finds the row of MODULE.NAME. The module and the name can have points too,
   so try each point. The store refuses a second row with the same text. */
static int find_name(const char *arg, NameRow *row)
{
    const char *point;
    int found = 0;
    for (point = strchr(arg, '.'); point != NULL; point = strchr(point + 1, '.')) {
        Text values[2];
        sqlite3_stmt *q;
        values[0].data = arg;
        values[0].len = (size_t)(point - arg);
        values[1] = text_of(point + 1);
        if (!is_name(values[0]) || !is_name(values[1]))
            continue;
        q = prepare("SELECT id,hash FROM names WHERE module=? AND name=?", values, 2);
        if (step(q)) {
            if (found)
                refuse(&store_invalid);
            found = 1;
            row->module = values[0];
            row->name = values[1];
            row->id = sqlite3_column_int64(q, 0);
            hash_at(q, 1, row->hash);
        }
        sqlite3_finalize(q);
    }
    return found;
}

static int hash_argument(const char *arg, char hash[HASH_LEN + 1])
{
    return copy_hash(hash, text_of(arg + (arg[0] == '#')));
}

/* The definition of a hash that the ARG gives is intact. */
static void find_hash(const char *arg, char hash[HASH_LEN + 1])
{
    Definition d;
    if (!hash_argument(arg, hash) || !read_definition(hash, &d))
        refuse(&unknown);
    sqlite3_finalize(d.q);
}

/* The ARG is MODULE.NAME or a hash. A hash has no point. */
static void find_item(const char *arg, char hash[HASH_LEN + 1])
{
    NameRow row;
    Definition d;
    if (hash_argument(arg, hash)) {
        find_hash(arg, hash);
        return;
    }
    if (!find_name(arg, &row))
        refuse(&unknown);
    if (!read_definition(row.hash, &d))
        refuse(&store_invalid);
    sqlite3_finalize(d.q);
    memcpy(hash, row.hash, sizeof row.hash);
}

static void answer_name(const char *arg)
{
    NameRow row;
    if (!find_name(arg, &row))
        refuse(&unknown);
    put_item(row.hash, 0);
}

static void answer_hash(const char *arg)
{
    char hash[HASH_LEN + 1];
    find_hash(arg, hash);
    put_item(hash, 1);
}

static void answer_type(const char *arg)
{
    char hash[HASH_LEN + 1];
    Definition d;
    find_item(arg, hash);
    if (!read_definition(hash, &d))
        refuse(&store_invalid);
    begin_row();
    put_word("{\"type_hash\":\"");
    put_word(d.type_hash);
    put_word("\",\"type\":\"");
    put_text(d.type);
    put_word("\"}");
    sqlite3_finalize(d.q);
}

/* The item of each row, except that the item of the question is a fault. */
static void put_items(const char *sql, const char *hash, const char *self)
{
    Text key = text_of(hash);
    char found[HASH_LEN + 1];
    sqlite3_stmt *q = prepare(sql, &key, 1);
    while (step(q)) {
        hash_at(q, 0, found);
        if (strcmp(found, self) == 0)
            refuse(&store_invalid);
        put_item(found, 0);
    }
    sqlite3_finalize(q);
}

static void answer_refs(const char *arg)
{
    char hash[HASH_LEN + 1];
    find_item(arg, hash);
    put_items("SELECT dep FROM dependencies WHERE owner=? ORDER BY dep", hash, hash);
}

static void answer_callers(const char *arg)
{
    char hash[HASH_LEN + 1];
    find_item(arg, hash);
    put_items("SELECT owner FROM dependencies WHERE dep=? ORDER BY owner", hash, hash);
}

static void answer_signature(const char *arg)
{
    char type_hash[HASH_LEN + 1];
    if (!hash_argument(arg, type_hash))
        refuse(&unknown);
    put_items("SELECT hash FROM definitions WHERE type_hash=? ORDER BY hash", type_hash, "");
}

/* The last hash of the history must be the hash of the name row. */
static void read_history(const NameRow *row, int show)
{
    char hash[HASH_LEN + 1] = "";
    sqlite3_stmt *q = prepare_id("SELECT h.hash,d.hash IS NOT NULL FROM history h"
                                 " LEFT JOIN definitions d ON d.hash=h.hash WHERE h.id=? ORDER BY h.seq", row->id);
    while (step(q)) {
        hash_at(q, 0, hash);
        if (!sqlite3_column_int(q, 1))
            refuse(&store_invalid);
        if (show) {
            begin_row();
            put_word("{\"hash\":\"");
            put_word(hash);
            put_word("\"}");
        }
    }
    sqlite3_finalize(q);
    if (strcmp(hash, row->hash) != 0)
        refuse(&store_invalid);
}

static void answer_history(const char *arg)
{
    NameRow row;
    if (!find_name(arg, &row))
        refuse(&unknown);
    read_history(&row, 1);
}

/* An item with a lower id has a lower hash. */
static int by_level(const void *a, const void *b)
{
    int left = *(const int *)a, right = *(const int *)b;
    return walk.level[left] != walk.level[right] ? walk.level[left] - walk.level[right] : left - right;
}

/* A level is the length of the longest path of uses from the item of the
   question. An item gets its level after its dependencies in the walk have
   theirs. An item in a cycle, or above one, never gets a level. */
static void make_levels(void)
{
    sqlite3_stmt *q = prepare("SELECT o.id,count(*) FROM temp.walk o JOIN dependencies d ON d.owner=o.hash"
                              " JOIN temp.walk w ON w.hash=d.dep GROUP BY o.id", NULL, 0);
    int i, done, found = 0;
    for (i = 1; i <= walk.count; i++) {
        walk.level[i] = 1;
        walk.waits[i] = 0;
    }
    while (step(q))
        walk.waits[sqlite3_column_int(q, 0)] = sqlite3_column_int(q, 1);
    sqlite3_finalize(q);
    for (i = 1; i <= walk.count; i++)
        if (walk.waits[i] == 0)
            walk.order[found++] = i;
    for (done = 0; done < found; done++) {
        int from = walk.order[done];
        q = prepare_id("SELECT w.id FROM temp.walk o JOIN dependencies d ON d.dep=o.hash"
                       " JOIN temp.walk w ON w.hash=d.owner WHERE o.id=?", from);
        while (step(q)) {
            int to = sqlite3_column_int(q, 0);
            if (walk.level[to] <= walk.level[from])
                walk.level[to] = walk.level[from] + 1;
            if (--walk.waits[to] == 0)
                walk.order[found++] = to;
        }
        sqlite3_finalize(q);
    }
    if (found < walk.count)
        refuse(&store_invalid);
}

/* Finds all items that use this one, directly or through other items. The
   limit is on the search, so a large graph cannot make it long. */
static void find_users(const char *hash)
{
    Text key = text_of(hash);
    number(prepare("CREATE TEMP TABLE walk(id INTEGER PRIMARY KEY,hash TEXT UNIQUE NOT NULL)", NULL, 0));
    number(prepare("INSERT INTO temp.walk(hash) WITH RECURSIVE users(hash) AS (SELECT owner FROM dependencies WHERE dep=?"
                   " UNION SELECT d.owner FROM users u JOIN dependencies d ON d.dep=u.hash LIMIT 4097)"
                   " SELECT hash FROM users ORDER BY hash", &key, 1));
    walk.count = number(prepare("SELECT count(*) FROM temp.walk", NULL, 0));
    if (walk.count > MAX_FOUND)
        refuse(&too_large);
    if (number(prepare("SELECT EXISTS(SELECT 1 FROM temp.walk WHERE hash=? OR hash NOT IN (SELECT hash FROM definitions))", &key, 1)))
        refuse(&store_invalid);
    make_levels();
}

static void put_found(int id, int only_named)
{
    char hash[HASH_LEN + 1];
    Text key = {hash, HASH_LEN};
    sqlite3_stmt *q = prepare_id("SELECT hash FROM temp.walk WHERE id=?", id);
    if (!step(q))
        refuse(&store_invalid);
    hash_at(q, 0, hash);
    sqlite3_finalize(q);
    if (!only_named || number(prepare("SELECT EXISTS(SELECT 1 FROM names WHERE hash=?)", &key, 1)))
        put_item(hash, 0);
}

static void answer_dependents(const char *arg)
{
    char hash[HASH_LEN + 1];
    int id;
    find_item(arg, hash);
    find_users(hash);
    for (id = 1; id <= walk.count; id++)
        put_found(id, 0);
}

static void answer_affected(const char *arg)
{
    char hash[HASH_LEN + 1];
    int i;
    find_item(arg, hash);
    find_users(hash);
    qsort(walk.order, (size_t)walk.count, sizeof walk.order[0], by_level);
    for (i = 0; i < walk.count; i++)
        put_found(walk.order[i], 1);
}

/* A form without a function comes with a later slice. */
typedef struct {
    const char *word;
    void (*answer)(const char *arg);
} Query;

static const Query queries[] = {
    {"name", answer_name},
    {"hash", answer_hash},
    {"type", answer_type},
    {"refs", answer_refs},
    {"callers", answer_callers},
    {"dependents", answer_dependents},
    {"affected", answer_affected},
    {"history", answer_history},
    {"find-by-signature", answer_signature},
    {"topology", NULL},
    {"width", NULL},
    {"memory", NULL},
    {"frames", NULL}
};

static const Query *find_query(const char *form)
{
    size_t i;
    for (i = 0; i < sizeof queries / sizeof queries[0]; i++)
        if (strcmp(queries[i].word, form) == 0)
            return &queries[i];
    return NULL;
}

int query_known(const char *form)
{
    return find_query(form) != NULL;
}

static const Fault *try_query(const Query *query, const char *arg)
{
    if (setjmp(answer.stop) != 0)
        return answer.why;
    query->answer(arg);
    return NULL;
}

const Fault *store_query(const char *path, const char *form, const char *arg, Text *rows)
{
    const Query *query = find_query(form);
    const Fault *why;
    rows->data = "";
    rows->len = 0;
    if (query == NULL || query->answer == NULL)
        return &later;
    answer.rows = 0;
    answer.used = 0;
    why = store_open(path, 0, &answer.db);
    if (why == NULL)
        why = try_query(query, arg);
    store_done();
    if (why == NULL) {
        rows->data = answer.data;
        rows->len = answer.used;
    }
    return why;
}

/* The history gets the hash one more time, because each change of a name row
   adds a row to it. */
static const Fault *try_rename(const char *item, Text name)
{
    NameRow row;
    Text values[2];
    sqlite3_stmt *q;
    const Fault *why;
    if (setjmp(answer.stop) != 0)
        return answer.why;
    if (!find_name(item, &row))
        refuse(&unknown);
    values[0] = row.module;
    values[1] = name;
    if (number(prepare("SELECT EXISTS(SELECT 1 FROM names WHERE module=? AND name=?)", values, 2)))
        refuse(&taken);
    read_history(&row, 0);
    q = prepare("UPDATE names SET name=?1 WHERE id=?2", &name, 1);
    require(sqlite3_bind_int64(q, 2, row.id));
    number(q);
    why = store_renamed(values);
    if (why != NULL)
        refuse(why);
    number(prepare("COMMIT", NULL, 0));
    return NULL;
}

const Fault *store_rename(const char *path, const char *item, const char *name)
{
    const Fault *why;
    store_roll_back(path);
    if (!is_token(text_of(name), NAME))
        return &bad_name;
    why = store_open(path, 1, &answer.db);
    if (why == NULL)
        why = try_rename(item, text_of(name));
    store_done();
    return why == &store_hot ? &store_io : why;
}
