/* langc with a second program that makes base.rumor in the new folder before
   the first save of the export. */
#include <stdio.h>
#include <sys/stat.h>
#include <sys/types.h>

static int race_mkdir(const char *path, mode_t mode)
{
    char name[4096];
    int made = mkdir(path, mode);
    FILE *other;
    snprintf(name, sizeof name, "%s/base.rumor", path);
    other = made == 0 ? fopen(name, "w") : NULL;
    if (other != NULL) {
        fputs("other\n", other);
        fclose(other);
    }
    return made;
}

#define mkdir race_mkdir
#include "export.c"
