/* Reads and parses one file. */
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "kernel.h"
#include "load.h"

static const Fault cannot_read = {"IO", "cannot read the file", "give the path of a readable file"};

Diagnostic whole_file(const Fault *fault)
{
    Diagnostic d = {NULL, {"", 0}, {0, 0}, NULL};
    d.fault = fault;
    return d;
}

static FileId id_of(const struct stat *found)
{
    FileId id;
    id.device = found->st_dev;
    id.inode = found->st_ino;
    return id;
}

/* The folder in the path as it was written. The added "." names the current
   folder if the path has no folder part. The result is 0 after a fault. */
static int find_folder(FileId *id, const char *path)
{
    size_t len = folder_length(path);
    char *folder = malloc(len + 2);
    struct stat found;
    int ok;
    if (folder == NULL)
        return 0;
    memcpy(folder, path, len);
    memcpy(folder + len, ".", 2);
    ok = stat(folder, &found) == 0;
    free(folder);
    if (ok)
        *id = id_of(&found);
    return ok;
}

Input open_input(const char *path, SourceKind kind)
{
    Input input = {NULL, {{0, 0}, {0, 0}}};
    struct stat id;
    int fd, flags = O_RDONLY;
    if (!find_folder(&input.id.folder, path))
        return input;
    if (kind == IMPORT_SOURCE) {
        /* Avoid opening devices. Check the open descriptor as well in
           case the path changed while we were opening it. */
        if (stat(path, &id) != 0 || !S_ISREG(id.st_mode))
            return input;
        flags |= O_NONBLOCK | O_NOCTTY;
    }
    fd = open(path, flags);
    if (fd < 0)
        return input;
    if (fstat(fd, &id) == 0 && (kind == ROOT_SOURCE || S_ISREG(id.st_mode))) {
        input.id.file = id_of(&id);
        input.stream = fdopen(fd, "rb");
    }
    if (input.stream == NULL)
        close(fd);
    return input;
}

Status read_input(File *file, char *source, Input input)
{
    FILE *f = input.stream;
    size_t len;
    int failed;
    file->error = whole_file(&cannot_read);
    if (f == NULL)
        return IO_FAULT;
    file->id = input.id;
    len = fread(source, 1, SOURCE_BYTES, f);
    failed = ferror(f);
    failed = fclose(f) != 0 || failed;
    if (failed)
        return IO_FAULT;
    if (len > MAX_BYTES) {
        file->error = whole_file(&limit_size);
        return REFUSED;
    }
    file->error = whole_file(NULL);
    file->source.data = source;
    file->source.len = len;
    return parse_file(file) ? ACCEPTED : REFUSED;
}

Status load_file(File *file, char *source, const char *path)
{
    file->path = path;
    return read_input(file, source, open_input(path, ROOT_SOURCE));
}
