/* Test code. `hashes FOLDER NAME...`: the SHA3-256 of FOLDER/NAME/peer.wasm and of
   FOLDER/NAME/topology.json for each NAME, one line for each file. */
#include <stdio.h>
#include "sha3.h"

static int hash_line(const char *folder, const char *name, const char *file)
{
    static unsigned char bytes[65536];
    static char path[4096];
    char hash[HASH_LEN + 1];
    Sha3 s = {0};
    FILE *in;
    size_t len;
    int bad;
    snprintf(path, sizeof path, "%s/%s/%s", folder, name, file);
    in = fopen(path, "rb");
    if (in == NULL) {
        fprintf(stderr, "hashes: no file %s\n", path);
        return 1;
    }
    while ((len = fread(bytes, 1, sizeof bytes, in)) > 0)
        sha3_feed(&s, bytes, len);
    bad = ferror(in) != 0;
    fclose(in);
    sha3_finish(&s, hash);
    printf("%s %s %s\n", hash, name, file);
    return bad;
}

int main(int argc, char **argv)
{
    int i, bad = argc < 3;
    for (i = 2; i < argc; i++) {
        bad |= hash_line(argv[1], argv[i], "peer.wasm");
        bad |= hash_line(argv[1], argv[i], "topology.json");
    }
    return bad;
}
