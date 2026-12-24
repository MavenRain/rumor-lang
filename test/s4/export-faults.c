/* langc with faults of the file system in the export. FAULT is "readdir", or
   the path that remove and rmdir cannot remove. */
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int at_fault(const char *name)
{
    const char *fault = getenv("FAULT");
    return fault != NULL && strcmp(fault, name) == 0;
}

/* The fault comes in place of the end of the folder. */
static struct dirent *fault_readdir(DIR *open)
{
    struct dirent *entry = readdir(open);
    if (entry == NULL && at_fault("readdir"))
        errno = EIO;
    return entry;
}

static int fault_remove(const char *path)
{
    if (!at_fault(path))
        return remove(path);
    errno = EACCES;
    return -1;
}

static int fault_rmdir(const char *path)
{
    if (!at_fault(path))
        return rmdir(path);
    errno = EACCES;
    return -1;
}

#define readdir fault_readdir
#define remove fault_remove
#define rmdir fault_rmdir
#include "export.c"
