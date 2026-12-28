/* A short write alone, and replacement of both files during the second
   write, whether it fails or succeeds. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int writes, complete, replaced, after_check, busy;
static char spare[128];

static void replace(const char *path, const char *moved)
{
    FILE *other;
    if (rename(path, moved) != 0)
        exit(2);
    other = fopen(path, "wx");
    if (other == NULL || fputs("other", other) < 0 || fclose(other) != 0)
        exit(2);
}

static size_t second_write(const void *data, size_t size, size_t count, FILE *out)
{
    if (++writes != 2)
        return fwrite(data, size, count, out);
    if (replaced) {
        replace("out/peer.wasm", "first");
        replace("out/topology.json", "second");
    }
    return complete ? fwrite(data, size, count, out) : 0;
}

/* Change the first path right after the build checks it for removal. */
static int checked(const char *path, struct stat *st)
{
    int result = lstat(path, st);
    if (after_check && result == 0 && strcmp(path, "out/peer.wasm") == 0) {
        after_check = 0;
        replace(path, "first");
    }
    return result;
}

/* A second writer takes the name just before the first one is restored. */
static int restore(const char *from, const char *to)
{
    if (busy) {
        FILE *newer = fopen(to, "wx");
        if (newer == NULL || fputs("newer", newer) < 0 || fclose(newer) != 0 ||
            strlen(from) >= sizeof spare)
            exit(2);
        strcpy(spare, from);
    }
    return link(from, to);
}

#define link restore
#define lstat checked
#define fwrite second_write
#include "build/command.c"
#undef fwrite
#undef lstat
#undef link

static const NewFile files[] = {{"peer.wasm", "one", 3}, {"topology.json", "two", 3}};

static int kept(const char *path, const char *wanted)
{
    char text[6];
    FILE *in = fopen(path, "r");
    int good;
    if (in == NULL)
        return 0;
    good = fread(text, 1, sizeof text, in) == 5 && memcmp(text, wanted, 5) == 0;
    return fclose(in) == 0 && good;
}

static int changed(int succeeds)
{
    Refusal no = {0};
    int good;
    writes = 0;
    replaced = 1;
    complete = succeeds;
    good = !save("out", files, 2, &no) && no.why == &not_clean &&
           kept("out/peer.wasm", "other") && kept("out/topology.json", "other");
    if (!good)
        fputs("wrong: the build must fail and keep the other files\n", stderr);
    if (good && (unlink("first") || unlink("second") || unlink("out/peer.wasm") || unlink("out/topology.json") ||
                 rmdir("out")))
        exit(2);
    return good;
}

static int late_change(int conflict)
{
    Refusal no = {0};
    writes = complete = replaced = 0;
    after_check = 1;
    busy = conflict;
    if (save("out", files, 2, &no) || after_check || no.why != &not_clean ||
        !kept("out/peer.wasm", busy ? "newer" : "other"))
        return 0;
    if (busy) {
        char *name = strrchr(spare, '/');
        if (strncmp(spare, "out/.rumor.", 11) != 0 || name == NULL || strcmp(name, "/peer.wasm") ||
            !kept(spare, "other") || strstr(no.why->hint, ".rumor.") == NULL)
            return 0;
        if (unlink(spare) != 0)
            exit(2);
        *name = 0;
        if (rmdir(spare) != 0)
            exit(2);
    }
    if (unlink("first") || unlink("out/peer.wasm") || rmdir("out"))
        exit(2);
    return 1;
}

int main(void)
{
    char folder[] = "race.XXXXXX";
    Refusal no = {0};
    struct stat st;
    if (chdir("build/s8/build") != 0 || mkdtemp(folder) == NULL || chdir(folder) != 0)
        return 2;
    if (save("out", files, 2, &no) || no.why != &cannot_save ||
        lstat("out", &st) == 0 || errno != ENOENT) {
        fputs("wrong: the build must clean up a short write\n", stderr);
        return 1;
    }
    if (!changed(0) || !changed(1))
        return 1;
    if (!late_change(0) || !late_change(1)) {
        fputs("wrong: the build lost a replacement during cleanup\n", stderr);
        return 1;
    }
    return chdir("..") == 0 && rmdir(folder) == 0 ? 0 : 2;
}
