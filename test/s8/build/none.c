/* Test code. In the copy of the checker for s8-bare, this is the whole command
   `build`. */
#include "build/command.h"

Status build_command(int argc, char **argv, const char *store)
{
    (void)argc;
    (void)argv;
    (void)store;
    return IO_FAULT;
}
