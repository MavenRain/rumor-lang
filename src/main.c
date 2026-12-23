/* The langc commands: --version, check --json and fmt. */
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include "syntax.h"

#define VERSION "rumor-lang 0.0.1 (S1 parser)"

enum { ACCEPTED = 0, REFUSED = 1, IO_FAULT = 2 };

static const Fault cannot_read = {"IO", "cannot read the file", "give the path of a readable file"};
static const Fault cannot_write = {"IO", "cannot write the output", "check the disk and the reader of stdout"};
static const Fault not_canonical = {"FMT_DIFF", "the file is not in canonical form", "run langc fmt FILE and save the output"};
static const Fault kernel_later = {"NOT_YET", "the file parses, but there is no checker yet", "the kernel arrives in S2; see docs/PLAN.md"};

/* One byte more than the limit shows that a file is too large. */
static char source[MAX_BYTES + 1];
static char printed[MAX_BYTES];
static Slot arena[MAX_SLOTS];

static void complain(const Diagnostic *d)
{
    fprintf(stderr, "langc: %s: %u:%u: %s (%s)\n", d->fault->code, d->at.line, d->at.col, d->fault->message, d->fault->hint);
}

static Diagnostic whole_file(const Fault *fault)
{
    Diagnostic d = {NULL, {"", 0}, {0, 0}};
    d.fault = fault;
    return d;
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

/* Reads and parses a file. A refusal is in file->error. */
static int load(File *file, const char *path)
{
    FILE *f = fopen(path, "rb");
    size_t len;
    int failed;
    file->error = whole_file(&cannot_read);
    if (f == NULL)
        return IO_FAULT;
    len = fread(source, 1, sizeof source, f);
    failed = ferror(f);
    failed = fclose(f) != 0 || failed;
    if (failed)
        return IO_FAULT;
    if (len > MAX_BYTES) {
        file->error = whole_file(&limit_size);
        return REFUSED;
    }
    file->error = whole_file(NULL);
    file->arena = arena;
    file->source.data = source;
    file->source.len = len;
    return parse_file(file) ? ACCEPTED : REFUSED;
}

static void json_string(const char *text)
{
    putchar('"');
    for (; *text != '\0'; text++) {
        if (*text == '"' || *text == '\\')
            putchar('\\');
        putchar(*text);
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
    printf("}");
}

/* The refusal of a parsed file, at its first item. An import has no def. */
static Diagnostic unchecked(const Item *first)
{
    Diagnostic d = whole_file(&kernel_later);
    d.at = first->start.at;
    if (first->start.kind != IMPORT)
        d.def = first->name;
    return d;
}

static int check_json(const char *path)
{
    static File file;
    int status = load(&file, path);
    if (status == ACCEPTED && file.items != NULL) {
        file.error = unchecked(file.items);
        status = REFUSED;
    }
    printf("{\"schema\":\"rumor-check-v1\",\"ok\":%s,\"counts\":{\"parsed\":%u,\"typed\":0,\"laws_discharged\":0,\"tests_passed\":0,\"circuit_rows\":0},\"diagnostics\":[",
        status == ACCEPTED ? "true" : "false", file.parsed);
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

static int usage(void)
{
    fputs("usage: langc --version | langc check --json FILE | langc fmt [--check] FILE\n", stderr);
    return IO_FAULT;
}

int main(int argc, char **argv)
{
#ifdef SIGPIPE
    /* Let finish report a failed write when the reader goes away. */
    signal(SIGPIPE, SIG_IGN);
#endif
    if (argc == 2 && strcmp(argv[1], "--version") == 0) {
        puts(VERSION);
        return finish(ACCEPTED);
    }
    if (argc == 4 && strcmp(argv[1], "check") == 0 && strcmp(argv[2], "--json") == 0)
        return check_json(argv[3]);
    if (argc == 4 && strcmp(argv[1], "fmt") == 0 && strcmp(argv[2], "--check") == 0)
        return fmt(argv[3], 1);
    if (argc == 3 && strcmp(argv[1], "fmt") == 0 && strcmp(argv[2], "--check") != 0)
        return fmt(argv[2], 0);
    return usage();
}
