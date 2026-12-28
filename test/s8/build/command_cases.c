/* Test code. `command_cases LANGC TABLE FOLDER`: runs each row of TABLE (see
   command.cases) in a folder of its own, and compares the exit code, the two
   outputs and the files. */
#include <dirent.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include "sha3.h"

enum { LINE = 1024, WORDS = 10, LONG = 4097, FILES = 16, ROW = 512, OUTPUT = 8192, PART = 200 };
enum { ID, BEFORE, COMMAND, EXIT, CODE, NAME, NUMBERS, FIELDS };
static const char usage[] = "usage: langc [--db DB] build --memory BYTES FILE FOLDER\n";

/* All that is below a folder, in the order of the names, each file with its hash. */
typedef struct {
    int count;
    char row[FILES][ROW];
} Tree;

static int by_name(const void *a, const void *b)
{
    return strcmp(a, b);
}

static void read_text(const char *path, char *text, size_t size)
{
    FILE *in = fopen(path, "r");
    size_t len = in != NULL ? fread(text, 1, size - 1, in) : 0;
    text[len] = '\0';
    if (in != NULL)
        fclose(in);
}

static void hash_of(const char *path, char hash[HASH_LEN + 1])
{
    static unsigned char block[65536];
    Sha3 s = {{0}, 0};
    FILE *in = fopen(path, "rb");
    size_t len;
    if (in == NULL)
        exit(2);
    while ((len = fread(block, 1, sizeof block, in)) != 0)
        sha3_feed(&s, block, len);
    if (ferror(in) || fclose(in) != 0)
        exit(2);
    sha3_finish(&s, hash);
}

static void walk(const char *path, Tree *tree)
{
    DIR *folder = opendir(path);
    const struct dirent *entry;
    if (folder == NULL)
        exit(2);
    for (;;) {
        char next[ROW - HASH_LEN - 2], hash[HASH_LEN + 1] = "folder";
        struct stat s;
        errno = 0;
        entry = readdir(folder);
        if (entry == NULL) {
            if (errno != 0)
                exit(2);
            break;
        }
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
            continue;
        if (snprintf(next, sizeof next, "%s/%s", path, entry->d_name) >= (int)sizeof next)
            exit(2);
        if (lstat(next, &s) != 0 || (!S_ISDIR(s.st_mode) && !S_ISREG(s.st_mode)))
            exit(2);
        if (S_ISDIR(s.st_mode))
            walk(next, tree);
        else
            hash_of(next, hash);
        if (tree->count == FILES)
            exit(2);
        snprintf(tree->row[tree->count++], ROW, "%s %s", next, hash);
    }
    if (closedir(folder) != 0)
        exit(2);
}

static void tree_of(const char *path, Tree *tree)
{
    memset(tree, 0, sizeof *tree);
    walk(path, tree);
    qsort(tree->row, (size_t)tree->count, ROW, by_name);
}

static void put(const char *folder, const char *name)
{
    char path[ROW];
    FILE *out;
    snprintf(path, sizeof path, "%s%s", folder, name);
    out = fopen(path, "wx");
    if (out == NULL || fputs("kept\n", out) < 0 || fclose(out) != 0)
        exit(2);
}

/* In the child: a write that makes a file larger than this number of bytes fails with
   an error, not with a signal. NULL is no limit. */
static int limit_files(const char *most)
{
    struct rlimit size;
    if (most == NULL)
        return 1;
    if (signal(SIGXFSZ, SIG_IGN) == SIG_ERR || getrlimit(RLIMIT_FSIZE, &size) != 0)
        return 0;
    size.rlim_cur = (rlim_t)strtoull(most, NULL, 10);
    return setrlimit(RLIMIT_FSIZE, &size) == 0;
}

static int run(char **argv, const char *out, const char *err, const char *most)
{
    int status = 0;
    pid_t child = fork();
    if (child == 0) {
        if (freopen(out, "w", stdout) != NULL && freopen(err, "w", stderr) != NULL && limit_files(most))
            execv(argv[0], argv);
        _exit(127);
    }
    if (child < 0 || waitpid(child, &status, 0) != child || !WIFEXITED(status))
        return -1;
    return WEXITSTATUS(status);
}

static void expand(const char *word, const char *out, char *to)
{
    char *c;
    if (strncmp(word, "D/", 2) == 0)
        snprintf(to, LONG + 1, "test/s8/build/%s", word + 2);
    else
        snprintf(to, LONG + 1, "%s", strcmp(word, "OUT") == 0 ? out : strcmp(word, "R") == 0 ? "test/s8/build/entry.rumor" :
                 strcmp(word, "''") == 0 ? "" : word);
    for (c = to; *c != '\0'; c++)
        if (*c == '~')
            *c = ' ';
}

/* The path OUT, and what is there before the run. */
static void prepare(const char *before, const char *folder, char *out)
{
    size_t len;
    if (mkdir(folder, 0777) != 0)
        exit(2);
    snprintf(out, LONG + 1, strcmp(before, "above") == 0 ? "%s/no-such/out" : "%s/out", folder);
    if (strcmp(before, "empty") == 0 || strcmp(before, "keep") == 0 || strcmp(before, "hidden") == 0 ||
        strcmp(before, "folder") == 0)
        mkdir(out, 0777);
    if (strcmp(before, "keep") == 0)
        put(out, "/keep");
    if (strcmp(before, "hidden") == 0)
        put(out, "/.keep");
    if (strcmp(before, "folder") == 0) {
        char inside[LONG + 8];
        snprintf(inside, sizeof inside, "%s/sub", out);
        mkdir(inside, 0777);
    }
    if (strcmp(before, "file") == 0)
        put(out, "");
    if (strcmp(before, "long") != 0)
        return;
    for (len = strlen(out); len < LONG; len++)
        out[len] = len % PART == 0 ? '/' : 'n';
    out[LONG] = '\0';
}

/* The two numbers stand in the text as whole numbers. */
static int has_numbers(const char *text, const char *numbers)
{
    unsigned long long a, b;
    char wanted[LINE];
    if (sscanf(numbers, "%llu %llu", &a, &b) != 2)
        return strstr(text, numbers) != NULL;
    snprintf(wanted, sizeof wanted, ": got %llu, limit %llu: ", a, b);
    return strstr(text, wanted) != NULL;
}

static int good_refusal(char **field, const char *out, const char *err)
{
    char wanted[LINE];
    const char *end = strchr(err, '\n');
    if (strcmp(field[CODE], "usage") == 0)
        return *out == '\0' && strcmp(err, usage) == 0;
    snprintf(wanted, sizeof wanted, "langc: %s: ", field[CODE]);
    if (*out != '\0' || strncmp(err, wanted, strlen(wanted)) != 0 || end == NULL || end[1] != '\0')
        return 0;
    snprintf(wanted, sizeof wanted, ": %s: ", field[NAME]);
    return (strcmp(field[NAME], "-") == 0 || strstr(err, wanted) != NULL) &&
           (strcmp(field[NUMBERS], "-") == 0 || has_numbers(err, field[NUMBERS]));
}

static int good_files(const Tree *tree, const char *out)
{
    static const char *const names[] = {" folder", "/peer.wasm ", "/topology.json "};
    char wanted[ROW];
    int i, good = tree->count == 3;
    for (i = 0; good && i < 3; i++) {
        const int len = snprintf(wanted, sizeof wanted, "%s%s", out, names[i]);
        good = len >= 0 && len < (int)sizeof wanted &&
               strncmp(tree->row[i], wanted, (size_t)len) == 0 &&
               strlen(tree->row[i] + len) == (i == 0 ? 0 : HASH_LEN) &&
               (i == 0 || strspn(tree->row[i] + len, "0123456789abcdef") == HASH_LEN);
    }
    return good;
}

static int good_case(char *langc, char **field, const char *top)
{
    static char word[WORDS][LONG + 1], out[LONG + 1], text[2][OUTPUT];
    static Tree before, after;
    char folder[LINE], path[2][LINE], *argv[WORDS + 2] = {langc}, *part, *most = strchr(field[BEFORE], ' ');
    int count = 0, got, files;
    if (most != NULL)
        *most++ = '\0';
    snprintf(folder, sizeof folder, "%s/%s", top, field[ID]);
    snprintf(path[0], LINE, "%s.out", folder);
    snprintf(path[1], LINE, "%s.err", folder);
    prepare(field[BEFORE], folder, out);
    for (part = strtok(field[COMMAND], " "); part != NULL && count < WORDS; part = strtok(NULL, " ")) {
        expand(part, out, word[count]);
        argv[count + 1] = word[count];
        count++;
    }
    if (strcmp(field[BEFORE], "again") == 0) {
        got = run(argv, path[0], path[1], NULL);
        tree_of(folder, &before);
        if (got != 0 || !good_files(&before, out)) {
            printf("%s: the first run is not good\n", field[ID]);
            return 0;
        }
    } else
        tree_of(folder, &before);
    got = run(argv, path[0], path[1], most);
    tree_of(folder, &after);
    read_text(path[0], text[0], OUTPUT);
    read_text(path[1], text[1], OUTPUT);
    if (strcmp(field[CODE], "accepted") == 0)
        files = good_files(&after, out) && *text[1] == '\0';
    else
        files = memcmp(&before, &after, sizeof before) == 0 && good_refusal(field, text[0], text[1]);
    if (got == atoi(field[EXIT]) && files)
        return 1;
    printf("%s: exit %d, %d files, %.300s\n", field[ID], got, after.count, *text[1] != '\0' ? text[1] : "no text\n");
    return 0;
}

int main(int argc, char **argv)
{
    static char line[LINE];
    int all = 0, bad = 0;
    FILE *table = argc == 4 ? fopen(argv[2], "r") : NULL;
    if (table == NULL)
        return 2;
    while (fgets(line, sizeof line, table) != NULL) {
        char *field[FIELDS], *at = line;
        int i;
        line[strcspn(line, "\n")] = '\0';
        if (*line == '#' || *line == '\0')
            continue;
        for (i = 0; i < FIELDS && at != NULL; i++) {
            field[i] = at;
            at = strstr(at, " | ");
            if (at != NULL) {
                *at = '\0';
                at += 3;
            }
        }
        if (i != FIELDS || at != NULL)
            return 2;
        all++;
        bad += !good_case(argv[1], field, argv[3]);
        fflush(stdout);
    }
    fclose(table);
    printf("command: %d cases, %d wrong\n", all, bad);
    return all == 0 || bad != 0;
}
