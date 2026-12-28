/* The langc commands: --version, check --json, fmt, hash, add, update, rename,
   query and export. */
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include "export.h"
#include "identity.h"
#include "load.h"
#include "query.h"
#include "kernel.h"
#include "store.h"
#include "update.h"
#include "build/command.h"

#define VERSION "rumor-lang 0.1.0 (S7 gossip)"

static const Fault cannot_write = {"IO", "cannot write the output", "check the disk and the reader of stdout"};
static const Fault not_canonical = {"FMT_DIFF", "the file is not in canonical form", "run langc fmt FILE and save the output"};

static char source[SOURCE_BYTES];
static char printed[MAX_BYTES];
static Slot arena[MAX_SLOTS];

/* A control byte as \u00XX and a backslash as two. Each other byte stays.
   JSON permits DEL in a string, so the caller selects the control bytes. */
static void put_escaped(FILE *out, unsigned char byte, int control)
{
    if (control)
        fprintf(out, "\\u%04x", (unsigned)byte);
    else if (byte == '\\')
        fputs("\\\\", out);
    else
        putc(byte, out);
}

/* The path is a text from the user. The other texts are constants. */
static void complain(const Diagnostic *d)
{
    const char *path;
    fprintf(stderr, "langc: %s: ", d->fault->code);
    for (path = d->path; path != NULL && *path != '\0'; path++)
        put_escaped(stderr, (unsigned char)*path, (unsigned char)*path < ' ' || *path == 127);
    fprintf(stderr, "%s%u:%u: %s (%s)\n", d->path != NULL ? ":" : "", d->at.line, d->at.col, d->fault->message, d->fault->hint);
}

/* Flushes stdout. A failed write changes the status to an IO fault. */
static int finish(int status)
{
    Diagnostic d = whole_file(&cannot_write);
    if (fflush(stdout) == 0 && !ferror(stdout))
        return status;
    complain(&d);
    return IO_FAULT;
}

static Status load(File *file, const char *path)
{
    file->arena = arena;
    return load_file(file, source, path);
}

/* A store that cannot be read is not a refusal. */
static Status status_of(const Fault *why)
{
    if (why == NULL)
        return ACCEPTED;
    return why == &store_io || why == &store_hot ? IO_FAULT : REFUSED;
}

static Status load_with(int (*check_it)(File *), File *file, const char *store, const char *path)
{
    Status status = load(file, path);
    file->store = store;
    return status != ACCEPTED || check_it(file) ? status : status_of(file->error.fault);
}

static Status load_checked(File *file, const char *store, const char *path)
{
    return load_with(check_file, file, store, path);
}

static void json_string(const char *text)
{
    putchar('"');
    for (; *text != '\0'; text++) {
        if (*text == '"')
            putchar('\\');
        put_escaped(stdout, (unsigned char)*text, (unsigned char)*text < ' ');
    }
    putchar('"');
}

/* The list has the last size first, and the answer has the first size first.
   Each walk over the list fills one row, so a long list needs no recursion. */
enum { SIZE_ROW = 1024 };

static void json_sizes(const Scope *sizes)
{
    static uint64_t row[SIZE_ROW];
    const Scope *size;
    const char *comma = "";
    size_t left = 0, from, i;
    for (size = sizes; size != NULL; size = size->outer)
        left++;
    for (; left != 0; left = from) {
        from = left > SIZE_ROW ? left - SIZE_ROW : 0;
        for (size = sizes, i = 0; size != NULL && i < left; size = size->outer, i++)
            if (i >= from)
                row[i - from] = size->size;
        for (i = left - from; i != 0; i--) {
            printf("%s%llu", comma, (unsigned long long)row[i - 1]);
            comma = ",";
        }
    }
}

/* The part of a fault in an expansion. The position is in the file of the
   family. */
static void json_family(const Diagnostic *d)
{
    printf(",\"family\":{\"name\":\"%.*s\",\"sizes\":[", (int)d->family.len, d->family.data);
    json_sizes(d->sizes);
    printf("],\"line\":%u,\"col\":%u}", d->inner.line, d->inner.col);
}

/* A name has only letters, digits, underscores and single quotes. */
static void json_diagnostic(const Diagnostic *d)
{
    printf("{\"code\":\"%s\",\"def\":\"%.*s\",\"line\":%u,\"col\":%u,\"message\":", d->fault->code, (int)d->def.len, d->def.data, d->at.line, d->at.col);
    json_string(d->fault->message);
    printf(",\"hint\":");
    json_string(d->fault->hint);
    if (d->path != NULL) {
        printf(",\"file\":");
        json_string(d->path);
    }
    if (d->family.len != 0)
        json_family(d);
    printf("}");
}

static int check_json(const char *store, const char *path)
{
    static File file;
    int status = load_checked(&file, store, path);
    Work work = checked_work();
    printf("{\"schema\":\"rumor-check-v1\",\"ok\":%s,\"counts\":{\"parsed\":%u,\"typed\":%u,\"laws_discharged\":%u,\"tests_passed\":0,\"circuit_rows\":0",
        status == ACCEPTED ? "true" : "false", file.parsed, file.typed, file.laws);
    if (work.families != 0)
        printf(",\"families\":%u,\"families_unused\":%u", work.families, work.unused);
    printf("},\"diagnostics\":[");
    if (status != ACCEPTED) {
        json_diagnostic(&file.error);
        complain(&file.error);
    }
    printf("]}\n");
    return finish(status);
}

/* The position of the first byte that differs from the canonical text. */
static Position first_difference(const Text *left, const Output *right)
{
    Position at = {1, 1};
    size_t i;
    for (i = 0; i < left->len && i < right->len && left->data[i] == right->data[i]; i++) {
        at.col = left->data[i] == '\n' ? 1 : at.col + 1;
        at.line += left->data[i] == '\n';
    }
    return at;
}

static int fmt(const char *path, int compare)
{
    static File file;
    Output out = {printed, 0, 0, 0, NULL, NULL, NULL, NULL, NULL, 0, NULL};
    int status = load(&file, path);
    if (status == ACCEPTED) {
        print_file(&out, &file);
        if (out.full) {
            file.error = whole_file(&limit_print);
            status = REFUSED;
        } else if (compare && (out.len != file.source.len || memcmp(out.data, file.source.data, out.len) != 0)) {
            file.error = whole_file(&not_canonical);
            file.error.at = first_difference(&file.source, &out);
            status = REFUSED;
        }
    }
    if (status != ACCEPTED) {
        complain(&file.error);
        return status;
    }
    if (!compare)
        fwrite(out.data, 1, out.len, stdout);
    return finish(ACCEPTED);
}

/* Prints HASH TYPEHASH NAME for each def, law and contract of the file. */
static int hash(const char *store, const char *path)
{
    static File file;
    const Item *item;
    int status = load_checked(&file, store, path);
    if (status != ACCEPTED) {
        complain(&file.error);
        return status;
    }
    for (item = file.items; item != NULL; item = item->next) {
        const Identity *row = item->start.kind != IMPORT ? identity_of(file.known, item->name) : NULL;
        if (row != NULL)
            printf("%s %s %.*s\n", row->hash, row->type_hash, (int)row->name.len, row->name.data);
    }
    return finish(ACCEPTED);
}

static int add(const char *store, const char *path)
{
    static File file;
    AddCounts counts = {0, 0};
    int status;
    store_roll_back(store);
    status = load_checked(&file, store, path);
    if (status == ACCEPTED)
        status = store_add(store, &file, &counts);
    /* Only this command has already tried recovery. A reader can still
       advise running add, even after an earlier add in this process. */
    if (status == IO_FAULT && file.error.fault == &store_hot)
        file.error.fault = &store_io;
    printf("{\"schema\":\"rumor-add-v1\",\"ok\":%s,\"counts\":{\"added\":%u,\"known\":%u},\"diagnostics\":[",
        status == ACCEPTED ? "true" : "false", counts.added, counts.known);
    if (status != ACCEPTED) {
        json_diagnostic(&file.error);
        complain(&file.error);
    }
    printf("]}\n");
    return finish(status);
}

/* Ends the JSON line of a command that works on the whole store. */
static int answer(const Fault *why)
{
    printf("\"diagnostics\":[");
    if (why != NULL) {
        Diagnostic d = whole_file(why);
        json_diagnostic(&d);
        complain(&d);
    }
    printf("]}\n");
    return finish(status_of(why));
}

static int rename_item(const char *store, const char *item, const char *name)
{
    const Fault *why = store_rename(store, item, name);
    printf("{\"schema\":\"rumor-rename-v1\",\"ok\":%s,\"counts\":{\"renamed\":%d},", why == NULL ? "true" : "false", why == NULL);
    return answer(why);
}

/* The form is one of the known words, so it needs no escapes. */
static int query(const char *store, const char *form, const char *arg)
{
    Text rows = {"", 0};
    const Fault *why = store_query(store, form, arg, &rows);
    printf("{\"schema\":\"rumor-query-v1\",\"ok\":%s,\"form\":\"%s\",\"rows\":[", why == NULL ? "true" : "false", form);
    fwrite(rows.data, 1, rows.len, stdout);
    printf("],");
    return answer(why);
}

static int export(const char *store, const char *folder)
{
    ExportCounts counts;
    Diagnostic error;
    int status = store_export(store, folder, &counts, &error);
    printf("{\"schema\":\"rumor-export-v1\",\"ok\":%s,\"counts\":{\"modules\":%u,\"items\":%u},\"diagnostics\":[",
        status == ACCEPTED ? "true" : "false", counts.modules, counts.items);
    if (status != ACCEPTED) {
        json_diagnostic(&error);
        complain(&error);
    }
    printf("]}\n");
    return finish(status);
}

/* A new name has one hash. The others have the old one and the new one. */
static void json_moves(const char *field, const Move *m, int is_new)
{
    printf(",\"%s\":[", field);
    for (; m != NULL; m = m->next) {
        printf("{\"name\":\"%.*s.%.*s\",", (int)m->module.len, m->module.data, (int)m->name.len, m->name.data);
        if (is_new)
            printf("\"hash\":\"%s\"}", m->swap.made);
        else
            printf("\"old\":\"%s\",\"new\":\"%s\"}", m->swap.old, m->swap.made);
        if (m->next != NULL)
            putchar(',');
    }
    putchar(']');
}

/* After a refusal the lists are empty and all numbers are zero. */
static int update(const char *store, const char *path)
{
    static File file;
    static Update done;
    int status;
    store_roll_back(store);
    status = load_with(check_begin, &file, store, path);
    if (status == ACCEPTED) {
        status = update_store(store, &file, &done);
        check_end();
    }
    /* As in add. */
    if (status == IO_FAULT && file.error.fault == &store_hot)
        file.error.fault = &store_io;
    if (status != ACCEPTED)
        done = (Update){0};
    printf("{\"schema\":\"rumor-update-v1\",\"ok\":%s,\"counts\":{\"added\":%u,\"known\":%u},\"diagnostics\":[",
        status == ACCEPTED ? "true" : "false", done.counts.added, done.counts.known);
    if (status != ACCEPTED) {
        json_diagnostic(&file.error);
        complain(&file.error);
    }
    putchar(']');
    json_moves("added", done.added, 1);
    json_moves("changed", done.changed, 0);
    json_moves("affected", done.affected, 0);
    printf(",\"checked\":%u,\"reused\":%u}\n", done.checked, done.reused);
    return finish(status);
}

static int usage(void)
{
    fputs("usage: langc --version | langc [--db DB] check --json FILE | langc fmt [--check] FILE | langc [--db DB] hash FILE | langc [--db DB] add FILE | langc [--db DB] update FILE | langc [--db DB] rename MODULE.OLD NEW | langc [--db DB] query FORM ARG | langc [--db DB] export DIR | langc [--db DB] build --memory BYTES FILE FOLDER\n", stderr);
    return IO_FAULT;
}

int main(int argc, char **argv)
{
    const char *store = "rumor.db";
#ifdef SIGPIPE
    /* Let finish report a failed write when the reader goes away. */
    signal(SIGPIPE, SIG_IGN);
#endif
    if (argc == 2 && strcmp(argv[1], "--version") == 0) {
        puts(VERSION);
        return finish(ACCEPTED);
    }
    if (argc >= 5 && strcmp(argv[1], "--db") == 0) {
        store = argv[2];
        argv += 2;
        argc -= 2;
        if (strcmp(argv[1], "check") != 0 && strcmp(argv[1], "hash") != 0 && strcmp(argv[1], "add") != 0 && strcmp(argv[1], "update") != 0 &&
            strcmp(argv[1], "rename") != 0 && strcmp(argv[1], "query") != 0 && strcmp(argv[1], "export") != 0 &&
            strcmp(argv[1], "build") != 0)
            return usage();
    }
    if (argc == 4 && strcmp(argv[1], "check") == 0 && strcmp(argv[2], "--json") == 0)
        return check_json(store, argv[3]);
    if (argc == 4 && strcmp(argv[1], "fmt") == 0 && strcmp(argv[2], "--check") == 0)
        return fmt(argv[3], 1);
    if (argc == 3 && strcmp(argv[1], "fmt") == 0 && strcmp(argv[2], "--check") != 0)
        return fmt(argv[2], 0);
    if (argc == 3 && strcmp(argv[1], "hash") == 0)
        return hash(store, argv[2]);
    if (argc == 3 && strcmp(argv[1], "add") == 0)
        return add(store, argv[2]);
    if (argc == 3 && strcmp(argv[1], "update") == 0)
        return update(store, argv[2]);
    if (argc == 4 && strcmp(argv[1], "rename") == 0)
        return rename_item(store, argv[2], argv[3]);
    if (argc == 4 && strcmp(argv[1], "query") == 0 && query_known(argv[2]))
        return query(store, argv[2], argv[3]);
    if (argc == 3 && strcmp(argv[1], "export") == 0)
        return export(store, argv[2]);
    if (argc >= 2 && strcmp(argv[1], "build") == 0)
        return finish(build_command(argc, argv, store));
    return usage();
}
