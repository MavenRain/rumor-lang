/* Test code. `merge ARTIFACT CALLS OUT`: the functions and the data of an
   artifact, byte for byte, and after them one function for each test of the
   file CALLS. Each test is an export without a parameter. Its results are the
   numbers that `call` and `peek` give, at most 16.
     pages N          test NAME          call ENTRY
     poke TO SIZE N   peek FROM SIZE     fill TO LEN BYTE   copy TO FROM LEN
     end N            bank FROM LEN
   `end` and `bank` stand before the first test. The bytes below N are the memory of
   the peer, and a bank is memory of the tests, so it may not begin below N. With
   `end`, each range of a test must be in the peer or in the bank.
   The program engines.c reads the lines `want`. No code here comes from
   src/build/wasm.c, so a wrong form there cannot hide here. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { BYTES = 8388608, RESULTS = 16, SECTIONS = 12, LINE = 1024 };

typedef struct {
    size_t len;
    unsigned char data[BYTES];
} Buffer;

static Buffer artifact, part, functions, exports, code, body, out;
static size_t start[SECTIONS], end[SECTIONS];
static uint64_t own, tests, results, pages = 1, peer_end, bank, bank_end;
static char name[LINE];

static void stop(const char *why)
{
    fprintf(stderr, "merge: %s\n", why);
    exit(1);
}

static void put(Buffer *b, unsigned byte)
{
    if (b->len == BYTES)
        stop("too many bytes");
    b->data[b->len++] = (unsigned char)byte;
}

static void put_all(Buffer *b, const unsigned char *data, size_t len)
{
    size_t i;
    for (i = 0; i < len; i++)
        put(b, data[i]);
}

static void number(Buffer *b, uint64_t n)
{
    for (; n > 127; n /= 128)
        put(b, (unsigned)(n % 128) + 128);
    put(b, (unsigned)n);
}

/* i32.const in the longest form, 5 bytes: the last one has the sign. */
static void constant(uint64_t n)
{
    const unsigned high = (unsigned)(n >> 28) & 15;
    int i;
    put(&body, 0x41);
    for (i = 0; i < 4; i++)
        put(&body, (unsigned)(n >> (7 * i)) % 128 + 128);
    put(&body, high > 7 ? high + 0x70 : high);
}

static uint64_t read_number(size_t *at, size_t limit)
{
    uint64_t n = 0;
    unsigned shift = 0;
    for (; *at < limit && shift < 35; shift += 7) {
        const unsigned byte = artifact.data[(*at)++];
        if (shift == 28 && byte > 15)
            break;
        n += (uint64_t)(byte % 128) << shift;
        if (byte < 128)
            return n;
    }
    stop("a number in the artifact");
    return 0;
}

static void read_sections(void)
{
    size_t at = 8;
    if (artifact.len < at || memcmp(artifact.data, "\0asm\1\0\0\0", at) != 0)
        stop("a section of the artifact");
    while (at < artifact.len) {
        const unsigned id = artifact.data[at++];
        const uint64_t len = read_number(&at, artifact.len);
        if (id == 0 || id == 2 || id >= SECTIONS || start[id] != 0 || len > artifact.len - at)
            stop("a section of the artifact");
        start[id] = at;
        end[id] = at + (size_t)len;
        at = end[id];
    }
}

static uint64_t entry(const char *wanted)
{
    size_t at = start[7];
    uint64_t count = read_number(&at, end[7]);
    for (; count > 0; count--) {
        const uint64_t len = read_number(&at, end[7]);
        const size_t from = at;
        unsigned kind;
        uint64_t place;
        if (len >= end[7] - at)
            stop("a section of the artifact");
        at += (size_t)len;
        kind = artifact.data[at++];
        place = read_number(&at, end[7]);
        if (kind == 0 && len == strlen(wanted) && memcmp(artifact.data + from, wanted, (size_t)len) == 0)
            return place;
    }
    stop("no such entry");
    return 0;
}

/* The operator for a cell of 1, 2 or 4 bytes, its alignment and offset 0. */
static void memory(uint64_t size, unsigned one, unsigned two, unsigned four)
{
    if (size != 1 && size != 2 && size != 4)
        stop("a cell size");
    put(&body, size == 1 ? one : size == 2 ? two : four);
    put(&body, (unsigned)size / 2);
    put(&body, 0);
}

static void range(uint64_t at, uint64_t len)
{
    const int in_peer = at <= peer_end && len <= peer_end - at;
    const int in_bank = at >= bank && at <= bank_end && len <= bank_end - at;
    if (peer_end != 0 && !in_peer && !in_bank)
        stop("a range that is not in the peer and not in the bank");
}

static void finish(void)
{
    if (name[0] == 0)
        return;
    if (results == 0 || results > RESULTS)
        stop("the number of results of a test");
    put(&body, 0x0b);
    number(&functions, 1 + results);
    number(&exports, strlen(name));
    put_all(&exports, (const unsigned char *)name, strlen(name));
    put(&exports, 0);
    number(&exports, own + tests);
    number(&code, body.len);
    put_all(&code, body.data, body.len);
    tests++;
}

static void read_line(const char *line)
{
    static char word[LINE], text[LINE];
    unsigned long long a = 0, b = 0, c = 0;
    const int count = sscanf(line, "%1023s %1023s", word, text);
    const int numbers = sscanf(line, "%*s %llu %llu %llu", &a, &b, &c);
    if (count < 1 || word[0] == '#' || strcmp(word, "want") == 0)
        return;
    if (strcmp(word, "pages") == 0 && numbers == 1 && a <= 65536 && peer_end == 0 && name[0] == 0)
        pages = a;
    else if (strcmp(word, "end") == 0 && numbers == 1 && a != 0 && a <= pages * 65536 &&
             peer_end == 0 && name[0] == 0)
        peer_end = a;
    else if (strcmp(word, "bank") == 0 && numbers == 2 && peer_end != 0 && name[0] == 0) {
        if (a < peer_end || a > pages * 65536 || b > pages * 65536 - a)
            stop("the place of the bank");
        bank = a;
        bank_end = a + b;
    } else if (strcmp(word, "test") == 0 && count == 2) {
        finish();
        strcpy(name, text);
        body.len = 0;
        results = 0;
        put(&body, 0);
    } else if (name[0] == 0)
        stop("an operation before the first test");
    else if (strcmp(word, "call") == 0 && count == 2) {
        put(&body, 0x10);
        number(&body, entry(text));
        results++;
    } else if (strcmp(word, "peek") == 0 && numbers == 2) {
        range(a, b);
        constant(a);
        memory(b, 0x2d, 0x2f, 0x28);
        results++;
    } else if (strcmp(word, "poke") == 0 && numbers == 3) {
        range(a, b);
        constant(a);
        constant(c);
        memory(b, 0x3a, 0x3b, 0x36);
    } else if (strcmp(word, "fill") == 0 && numbers == 3) {
        range(a, b);
        constant(a);
        constant(c);
        constant(b);
        put_all(&body, (const unsigned char *)"\xfc\x0b", 3);
    } else if (strcmp(word, "copy") == 0 && numbers == 3) {
        range(a, c);
        range(b, c);
        constant(a);
        constant(b);
        constant(c);
        put_all(&body, (const unsigned char *)"\xfc\x0a\0", 4);
    } else
        stop(line);
}

static void section(unsigned id)
{
    put(&out, id);
    number(&out, part.len);
    put_all(&out, part.data, part.len);
    part.len = 0;
}

/* The section of the artifact with more members after its own ones. */
static void longer(unsigned id, const Buffer *more)
{
    size_t at = start[id];
    const uint64_t count = read_number(&at, end[id]);
    if (count != own || count > end[id] - at)
        stop("a section of the artifact");
    number(&part, count + tests);
    put_all(&part, artifact.data + at, end[id] - at);
    put_all(&part, more->data, more->len);
    section(id);
}

static void write_types(void)
{
    static const unsigned char two[] = {2, 0x60, 0, 0, 0x60, 0, 1, 0x7f};
    unsigned i, j;
    if (end[1] - start[1] != sizeof two || memcmp(artifact.data + start[1], two, sizeof two) != 0)
        stop("the types of the artifact");
    number(&part, 2 + RESULTS);
    put_all(&part, two + 1, sizeof two - 1);
    for (i = 1; i <= RESULTS; i++) {
        put(&part, 0x60);
        put(&part, 0);
        put(&part, i);
        for (j = 0; j < i; j++)
            put(&part, 0x7f);
    }
    section(1);
}

int main(int argc, char **argv)
{
    static char line[LINE];
    FILE *in = argc == 4 ? fopen(argv[1], "rb") : NULL;
    FILE *calls = argc == 4 ? fopen(argv[2], "r") : NULL;
    FILE *file;
    size_t at;
    if (in == NULL || calls == NULL)
        stop("the files");
    artifact.len = fread(artifact.data, 1, BYTES, in);
    if (fgetc(in) != EOF || ferror(in) || fclose(in) != 0)
        stop("the files");
    read_sections();
    at = start[3];
    own = read_number(&at, end[3]);
    while (fgets(line, LINE, calls) != NULL) {
        if (strchr(line, '\n') == NULL && !feof(calls))
            stop("the files");
        read_line(line);
    }
    if (ferror(calls) || fclose(calls) != 0)
        stop("the files");
    finish();
    put_all(&out, artifact.data, 8);
    write_types();
    longer(3, &functions);
    put(&part, 1);
    put(&part, 1);
    number(&part, pages);
    number(&part, pages);
    section(5);
    number(&part, tests);
    put_all(&part, exports.data, exports.len);
    section(7);
    longer(10, &code);
    if (start[11] != 0) {
        put_all(&part, artifact.data + start[11], end[11] - start[11]);
        section(11);
    }
    file = fopen(argv[3], "wb");
    return file == NULL || fwrite(out.data, 1, out.len, file) != out.len || fclose(file) != 0;
}
