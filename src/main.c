/* The langc commands: --version, check --json, fmt, hash and add. */
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include "identity.h"
#include "load.h"
#include "store.h"

#define VERSION "rumor-lang 0.1.0 (S3 checker)"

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

/* A store that cannot be read is not a refusal of the file. */
static Status load_checked(File *file, const char *store, const char *path)
{
    Status status = load(file, path);
    file->store = store;
    if (status != ACCEPTED || check_file(file))
        return status;
    return file->error.fault == &store_io || file->error.fault == &store_hot ? IO_FAULT : REFUSED;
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
    printf("}");
}

static int check_json(const char *store, const char *path)
{
    static File file;
    int status = load_checked(&file, store, path);
    printf("{\"schema\":\"rumor-check-v1\",\"ok\":%s,\"counts\":{\"parsed\":%u,\"typed\":%u,\"laws_discharged\":%u,\"tests_passed\":0,\"circuit_rows\":0},\"diagnostics\":[",
        status == ACCEPTED ? "true" : "false", file.parsed, file.typed, file.laws);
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
    Output out = {printed, 0, 0, 0};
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

/* Prints HASH TYPEHASH NAME for each def and law of the file. */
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

static int usage(void)
{
    fputs("usage: langc --version | langc [--db DB] check --json FILE | langc fmt [--check] FILE | langc [--db DB] hash FILE | langc [--db DB] add FILE\n", stderr);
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
        if (strcmp(argv[1], "check") != 0 && strcmp(argv[1], "hash") != 0 && strcmp(argv[1], "add") != 0)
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
    return usage();
}
