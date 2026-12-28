#ifndef RUMOR_IR_READ_H
#define RUMOR_IR_READ_H

#include "build/ir.h"

/* Adds the program in the text to an empty Ir. The answer is 0 if the text is
   not in the grammar of docs/IR.md, section 2. All other rules are left to
   ir_check. */
int ir_read(Text text, Ir *p);

#endif
