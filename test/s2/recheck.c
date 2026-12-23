/* A second check of the same syntax must report the same counts. */
#include <stdio.h>
#include <string.h>
#include "syntax.h"

static Slot arena[MAX_SLOTS];

static int twice(const char *source, int success)
{
    File file = {0};
    unsigned run;
    memset(arena, 0, sizeof arena);
    file.arena = arena;
    file.source.data = source;
    file.source.len = strlen(source);
    if (!parse_file(&file))
        return 0;
    for (run = 1; run <= 2; run++) {
        int accepted = check_file(&file);
        if (accepted != success || file.parsed != (success ? 2u : 3u)
            || file.typed != 2 || file.laws != 1) {
            fprintf(stderr, "check %u got accepted=%d parsed=%u typed=%u laws=%u\n",
                    run, accepted, file.parsed, file.typed, file.laws);
            return 0;
        }
        if (!success && (file.error.fault == NULL
                         || strcmp(file.error.fault->code, "PATH_BOUNDARY") != 0))
            return 0;
    }
    return 1;
}

int main(void)
{
    int accepted = twice("def a : I := 0\nlaw ok : Path I a 0 := refl\n", 1);
    int refused = twice("def a : I := 0\nlaw ok : Path I a 0 := refl\n"
                        "law bad : Path I a 1 := refl\n", 0);
    return accepted && refused ? 0 : 1;
}
