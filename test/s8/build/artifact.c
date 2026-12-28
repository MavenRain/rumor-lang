/* Test code. `artifact write FILE.ir OUT`: reads one IR program that ir_check
   must accept, and writes its WASM artifact. `artifact bytes FILE.hex OUT`:
   writes the bytes of a text of hex numbers, where # starts a comment. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "build/wasm.h"
#include "ir_read.h"

enum { TEXT = 8388608 };

static char text[TEXT];
static unsigned char bytes[TEXT];

static int write_file(const char *name, const unsigned char *data, size_t len)
{
    FILE *out = fopen(name, "wb");
    const int good = out != NULL && fwrite(data, 1, len, out) == len;
    return (out == NULL || fclose(out) == 0) && good;
}

static int write_artifact(Text program, const char *name)
{
    Ir *p = ir_new();
    IrMemory memory;
    Refusal no;
    Bytes out = {NULL, 0};
    int good;
    if (p == NULL || !ir_read(program, p)) {
        printf("wrong: the text is not in the grammar\n");
        ir_free(p);
        return 0;
    }
    good = ir_check(p, (uint64_t)1 << 32, &memory, &no) && wasm_write(p, &memory, &out, &no);
    if (!good)
        printf("wrong: %s at %.*s\n", no.why->code, (int)no.name.len, no.name.data);
    good = good && write_file(name, out.data, out.len);
    free(out.data);
    ir_free(p);
    return good;
}

static int write_bytes(const char *hex, const char *name)
{
    size_t len = 0;
    while (*hex != 0) {
        char *end;
        const unsigned long byte = strtoul(hex, &end, 16);
        if (*hex == '#')
            hex += strcspn(hex, "\n");
        else if (*hex == ' ' || *hex == '\n')
            hex++;
        else if (end != hex + 2 || byte > 255)
            return 0;
        else {
            bytes[len++] = (unsigned char)byte;
            hex = end;
        }
    }
    return write_file(name, bytes, len);
}

int main(int argc, char **argv)
{
    FILE *in = argc == 4 ? fopen(argv[2], "r") : NULL;
    size_t len;
    if (in == NULL)
        return 1;
    len = fread(text, 1, TEXT - 1, in);
    if (ferror(in))
        len = TEXT - 1;
    if (fclose(in) != 0 || len == TEXT - 1)
        return 1;
    return !(strcmp(argv[1], "bytes") == 0 ? write_bytes(text, argv[3]) : write_artifact((Text){text, len}, argv[3]));
}
