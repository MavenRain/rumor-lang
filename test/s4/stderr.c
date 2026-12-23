/* Prints one diagnostic with the printer of langc. An import string cannot
   have DEL, so only this program can give that byte to the printer. */
#define main langc_main
#include "main.c"
#undef main

int main(void)
{
    static const Fault fault = {"IO", "message", "hint"};
    Diagnostic d = whole_file(&fault);
    d.path = "a\nb\rc\td\177e\\f\"g\037h.rumor";
    d.at = (Position){2, 3};
    complain(&d);
    return 0;
}
