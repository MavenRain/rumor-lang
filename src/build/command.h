#ifndef RUMOR_COMMAND_H
#define RUMOR_COMMAND_H

#include "../load.h"
#include "../store.h"
#include "lower.h"

/* The IR program of a build file with the entries in `want`. The memory must fit
   in `cap` bytes. If the result is not ACCEPTED, `no` has the reason. */
Status build_program(const char *store, const char *path, unsigned want, uint64_t cap, Ir *out, IrMemory *memory,
                     Refusal *no);

/* The command `build`. argv[1] is the word build. */
Status build_command(int argc, char **argv, const char *store);

#endif
