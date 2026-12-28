/* topology_case EXPECTED FOLDER: compares FOLDER/topology.json with a text made by
   hand. In that text the mark @SHA3@ is the hash of FOLDER/peer.wasm. The names of
   the const and work objects are free, so they are not compared.
   topology_case start EXPECTED FOLDER: compares only the first rows, up to the last
   row of the text made by hand. */
#include <stdio.h>
#include <string.h>
#include "sha3.h"

enum { ROW = 512, SHOWN = 6 };

static int hash_of(const char *path, char hash[HASH_LEN + 1])
{
    static unsigned char bytes[65536];
    FILE *in = fopen(path, "rb");
    Sha3 s = {0};
    size_t len;
    int good;
    if (in == NULL)
        return 0;
    while ((len = fread(bytes, 1, sizeof bytes, in)) > 0)
        sha3_feed(&s, bytes, len);
    good = !ferror(in);
    fclose(in);
    sha3_finish(&s, hash);
    return good;
}

static const char *fixed(const char *row)
{
    static const char prefix[] = "{\"name\":\"", work[] = "\",\"kind\":\"work\"", constant[] = "\",\"kind\":\"const\"";
    const char *name, *end;
    if (strncmp(row, prefix, sizeof prefix - 1) != 0)
        return row;
    name = row + sizeof prefix - 1;
    end = name + strspn(name, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_0123456789");
    if (end == name || (*name >= '0' && *name <= '9'))
        return row;
    if (strncmp(end, work, sizeof work - 1) == 0 || strncmp(end, constant, sizeof constant - 1) == 0)
        return end;
    return row;
}

static void expand(const char *row, const char *hash, char to[ROW])
{
    const char *mark = strstr(row, "@SHA3@");
    size_t before = mark != NULL ? (size_t)(mark - row) : strlen(row);
    snprintf(to, ROW, "%.*s%s%s", (int)before, row, mark != NULL ? hash : "", mark != NULL ? mark + 6 : "");
}

/* An empty text after the last row. */
static int next_row(FILE *in, char row[ROW])
{
    row[0] = '\0';
    return fgets(row, ROW, in) != NULL;
}

/* Both files are read to the end, also after the shorter one stopped. With `start`
   the end is the last row of the text made by hand. */
static int more(FILE *want, FILE *have, int start, char mark[ROW], char out[ROW])
{
    int wanted = next_row(want, mark);
    int found = next_row(have, out);
    return start ? wanted : wanted + found > 0;
}

static unsigned compare(FILE *want, FILE *have, int start, const char *hash)
{
    char mark[ROW], row[ROW], out[ROW];
    unsigned rows = 0, wrong = 0;
    while (more(want, have, start, mark, out)) {
        expand(mark, hash, row);
        rows++;
        if (strcmp(fixed(row), fixed(out)) == 0)
            continue;
        wrong++;
        if (wrong <= SHOWN)
            printf("row %u\n  wanted %s\n  got    %s\n", rows, row, out);
    }
    printf("topology: %u rows, %u wrong\n", rows, wrong);
    return rows == 0 || ferror(want) || ferror(have) || wrong != 0;
}

int main(int argc, char **argv)
{
    char path[1024], hash[HASH_LEN + 1];
    const char *expected, *folder;
    FILE *want, *have;
    int wrong;
    int start = argc == 4 && strcmp(argv[1], "start") == 0;
    if (!start && argc != 3)
        return 2;
    expected = argv[start + 1];
    folder = argv[start + 2];
    snprintf(path, sizeof path, "%s/peer.wasm", folder);
    if (!hash_of(path, hash)) {
        printf("no peer.wasm in %s\n", folder);
        return 1;
    }
    snprintf(path, sizeof path, "%s/topology.json", folder);
    want = fopen(expected, "rb");
    have = fopen(path, "rb");
    if (want == NULL || have == NULL) {
        printf("no file %s\n", want == NULL ? expected : path);
        if (want != NULL)
            fclose(want);
        if (have != NULL)
            fclose(have);
        return 1;
    }
    wrong = compare(want, have, start, hash);
    fclose(want);
    fclose(have);
    return wrong;
}
