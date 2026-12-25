/* A size parameter and a nested term share the same depth limit. */
#include <stdio.h>
#include <string.h>
#include "store.h"

static Slot arena[MAX_SLOTS];
static char printed[MAX_BYTES];

typedef enum { CANONICAL, TOO_DEEP, STORE_TOO_DEEP, STORED } Expect;

static int depth(unsigned sizes, const char *terms, Expect want, const char *db)
{
    char source[4096] = "def x : Fin 2 := 0\n\ndef F";
    size_t len = strlen(source);
    unsigned i;
    File file = {0};
    Output out = {printed, 0, 0, 0};
    AddCounts counts;
    Status status;
    int n;
    for (i = 0; i < sizes; i++) {
        n = snprintf(source + len, sizeof source - len, " (n%u : Size)", i);
        if (n < 0 || (size_t)n >= sizeof source - len)
            return 0;
        len += n;
    }
    n = snprintf(source + len, sizeof source - len,
                 " : %s\n\ndef next : I -> I := fun (a : I) => a\n", terms);
    if (n < 0 || (size_t)n >= sizeof source - len)
        return 0;
    len += n;
    memset(arena, 0, sizeof arena);
    file.arena = arena;
    file.path = "depth.rumor";
    file.source = (Text){source, len};
    if (!parse_file(&file))
        return want == TOO_DEEP && file.error.fault != NULL
            && strcmp(file.error.fault->code, "PARSE_DEPTH") == 0 && file.parsed == 1;
    print_file(&out, &file);
    if (want == TOO_DEEP || out.full || out.len != len || memcmp(printed, source, len) != 0)
        return 0;
    if (want == CANONICAL)
        return 1;
    if (!check_file(&file))
        return 0;
    status = store_add(db, &file, &counts);
    if (want == STORED)
        return status == ACCEPTED && counts.added == 3 && counts.known == 0;
    return status == REFUSED && counts.added == 0 && counts.known == 0
        && file.error.fault != NULL && strcmp(file.error.fault->code, "PARSE_DEPTH") == 0;
}

int main(int argc, char **argv)
{
    static const struct {
        unsigned sizes;
        const char *terms;
        Expect want;
    } cases[] = {
        {126, "I -> I := fun (i : I) => i", CANONICAL},
        {127, "Type := Fin n0", CANONICAL},
        {127, "Type 0 1 := Type 0 1", CANONICAL},
        {127, "I -> I := x", TOO_DEEP},
        {127, "Type := Fin (mul 2 n0)", TOO_DEEP},
        {128, "Type := I", TOO_DEEP},
        {129, "Type := I", TOO_DEEP},
        /* Resolving x adds parentheses around a hash. A refusal must roll back x. */
        {127, "Type := Fin x", STORE_TOO_DEEP},
        {126, "Type := Fin x", STORED}
    };
    size_t i;
    int ok = 1;
    if (argc != 2)
        return 2;
    for (i = 0; i < sizeof cases / sizeof cases[0]; i++)
        if (!depth(cases[i].sizes, cases[i].terms, cases[i].want, argv[1])) {
            fprintf(stderr, "failed with %u size parameters and %s\n", cases[i].sizes, cases[i].terms);
            ok = 0;
        }
    return ok ? 0 : 1;
}
