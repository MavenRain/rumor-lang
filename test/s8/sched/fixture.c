/* The scheduler tests change one literal text and check references
   to current cells and linked traces before reading saved copies. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { LINE = 1 << 17 };

static int row(FILE *file, char *text)
{
    if (fgets(text, LINE, file) == NULL) {
        if (ferror(file))
            exit(1);
        return 0;
    }
    if (strchr(text, '\n') == NULL && !feof(file))
        exit(1);
    return 1;
}

static int change(FILE *file, const char *old, const char *new_text)
{
    static char text[LINE];
    int seen = 0;
    if (!*old) {
        fputs("wrong: empty old text\n", stderr);
        return 1;
    }
    while (row(file, text)) {
        char *at = strstr(text, old);
        if (at != NULL) {
            const char *tail = at + strlen(old);
            if (seen || strstr(at + 1, old) != NULL)
                return 1;
            *at = 0;
            printf("%s%s%s", text, new_text, tail);
            seen = 1;
        } else
            fputs(text, stdout);
    }
    return !seen || fflush(stdout) != 0 || ferror(stdout);
}

static int names(FILE *cells, FILE *traces)
{
    static char trace[LINE], cell[LINE];
    while (row(traces, trace)) {
        char *name = strchr(trace, '|');
        char *end;
        if (name == NULL)
            return 1;
        name++;
        end = strchr(name, '|');
        if (end == NULL || end == name)
            return 1;
        *end = 0;
        if (fseek(cells, 0, SEEK_SET) != 0)
            return 1;
        do {
            if (!row(cells, cell)) {
                fprintf(stderr, "wrong: no current cell named %s\n", name);
                return 1;
            }
        } while (strncmp(cell, name, end - name) != 0 || cell[end - name] != '|');
    }
    return 0;
}

/* The linked control uses the first row of trace-changed.cases. */
static int linked(FILE *changes, int count, char **parts)
{
    static char trace[LINE];
    char *end;
    int i;
    if (!row(changes, trace) || (end = strchr(trace, '|')) == NULL || end == trace)
        return 1;
    *end = 0;
    for (i = 0; i < count; i++)
        if (strcmp(trace, parts[i]) == 0)
            return 0;
    fprintf(stderr, "wrong: no current linked part named %s\n", trace);
    return 1;
}

int main(int argc, char **argv)
{
    if (argc == 5 && strcmp(argv[1], "change") == 0) {
        FILE *file = fopen(argv[4], "r");
        return file == NULL || change(file, argv[2], argv[3]);
    }
    if (argc == 4 && strcmp(argv[1], "cells") == 0) {
        FILE *cells = fopen(argv[2], "r"), *traces = fopen(argv[3], "r");
        return cells == NULL || traces == NULL || names(cells, traces);
    }
    if (argc >= 3 && strcmp(argv[1], "linked") == 0) {
        FILE *changes = fopen(argv[2], "r");
        return changes == NULL || linked(changes, argc - 3, argv + 3);
    }
    return 1;
}
