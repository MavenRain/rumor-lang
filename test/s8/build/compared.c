/* Test code. `compared ARTIFACT MERGED` tests point 1 of "Tests of an artifact" in
   docs/IR.md. It reads the bytes of the two modules by itself, and no code here
   comes from src/build. It prints one line for each part, `good` or `wrong`. The
   exit code is 0 only if all parts are good, 1 if a part is wrong, and 2 if the
   bytes of a module have no good form.
   `compared ARTIFACT MERGED CONTROL OUT` writes MERGED with one change to OUT:
     data     one other bit in the last byte of the first data segment
     code     the last number of the last function of the artifact is 1, not 0
     import   one more import. It is a global, so no function gets a new number
     cut      the last byte is not there */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { BYTES = 8388608, SECTIONS = 12 };

/* A range of bytes. `number` is the type of a function or the address of a segment. */
typedef struct {
    size_t from, to, number, address_at;
} Item;

typedef struct {
    size_t count;
    Item *items;
} List;

typedef struct {
    const char *name;
    unsigned char *data;
    size_t len, customs, imports;
    Item sections[SECTIONS];
    List types, functions, bodies, segments;
} Module;

static void stop(const char *name, const char *why)
{
    fprintf(stderr, "compared: %s: %s\n", name, why);
    exit(2);
}

/* `end` is never above the length of the file. */
static unsigned byte_at(const Module *m, size_t *at, size_t end)
{
    if (*at >= end)
        stop(m->name, "a number goes over the end");
    return m->data[(*at)++];
}

/* A number without a sign, at most 32 bits in at most 5 bytes. */
static size_t number(const Module *m, size_t *at, size_t end)
{
    size_t n = 0;
    unsigned shift;
    for (shift = 0; shift < 35; shift += 7) {
        const unsigned byte = byte_at(m, at, end);
        if (shift == 28 && byte > 15)
            stop(m->name, "a number above 32 bits");
        n |= (size_t)(byte % 128) << shift;
        if (byte < 128)
            return n;
    }
    stop(m->name, "a number of more than 5 bytes");
    return 0;
}

/* A length in bytes or a count of members. Each member has at least 1 byte. */
static size_t length(const Module *m, size_t *at, size_t end)
{
    const size_t n = number(m, at, end);
    if (n > end - *at)
        stop(m->name, "a length goes over the end");
    return n;
}

/* The place of a segment: i32.const with a number that has a sign, then `end`. */
static size_t place(const Module *m, size_t *at, size_t end, size_t *address_at)
{
    size_t n = 0;
    unsigned shift = 0, byte;
    if (byte_at(m, at, end) != 0x41)
        stop(m->name, "a segment without i32.const");
    *address_at = *at;
    do {
        if (shift > 28)
            stop(m->name, "a number of more than 5 bytes");
        byte = byte_at(m, at, end);
        n |= (size_t)(byte % 128) << shift;
        shift += 7;
    } while (byte > 127);
    if (byte_at(m, at, end) != 0x0b)
        stop(m->name, "a segment with a longer place");
    if (shift < 32 && (byte & 64) != 0)
        n |= ~(size_t)0 << shift;
    return n & 0xffffffff;
}

static void read_type(const Module *m, size_t *at, size_t end, Item *item)
{
    size_t parameters, results;
    item->from = *at;
    if (byte_at(m, at, end) != 0x60)
        stop(m->name, "a type that is not a function");
    parameters = length(m, at, end);
    *at += parameters;
    results = length(m, at, end);
    *at += results;
    item->to = *at;
}

static void read_function(const Module *m, size_t *at, size_t end, Item *item)
{
    item->from = *at;
    item->number = number(m, at, end);
    item->to = *at;
}

static void read_body(const Module *m, size_t *at, size_t end, Item *item)
{
    const size_t len = length(m, at, end);
    item->from = *at;
    *at += len;
    item->to = *at;
}

static void read_segment(const Module *m, size_t *at, size_t end, Item *item)
{
    if (number(m, at, end) != 0)
        stop(m->name, "a segment that is not active in memory 0");
    item->number = place(m, at, end, &item->address_at);
    read_body(m, at, end, item);
}

/* All members of a section. A section that is not there has none. */
static List list(const Module *m, unsigned id, void (*read)(const Module *, size_t *, size_t, Item *))
{
    const Item s = m->sections[id];
    List l = {0, NULL};
    size_t at = s.from, i;
    if (s.to == 0)
        return l;
    l.count = length(m, &at, s.to);
    l.items = calloc(l.count + 1, sizeof *l.items);
    if (l.items == NULL)
        stop(m->name, "no memory");
    for (i = 0; i < l.count; i++)
        read(m, &at, s.to, &l.items[i]);
    if (at != s.to)
        stop(m->name, "bytes after the last member of a section");
    return l;
}

static void read_sections(Module *m)
{
    size_t at = 8, last = 0;
    if (m->len < 8 || memcmp(m->data, "\0asm\1\0\0\0", 8) != 0)
        stop(m->name, "not a module");
    while (at < m->len) {
        const unsigned id = byte_at(m, &at, m->len);
        const size_t len = length(m, &at, m->len);
        if (id == 0)
            m->customs++;
        else if (id >= SECTIONS || id <= last)
            stop(m->name, "a section is not known or not in order");
        else {
            m->sections[id].from = at;
            m->sections[id].to = at + len;
            last = id;
        }
        at += len;
    }
}

static Module module(const char *path)
{
    Module m = {0};
    FILE *in = fopen(path, "rb");
    size_t i;
    m.name = path;
    m.data = malloc(BYTES + 1);
    if (in == NULL || m.data == NULL)
        stop(path, "cannot read the file");
    m.len = fread(m.data, 1, BYTES + 1, in);
    if (ferror(in) || m.len > BYTES)
        stop(path, "cannot read the file, or it is too long");
    fclose(in);
    read_sections(&m);
    m.types = list(&m, 1, read_type);
    m.functions = list(&m, 3, read_function);
    m.bodies = list(&m, 10, read_body);
    m.segments = list(&m, 11, read_segment);
    if (m.sections[2].to != 0) {
        size_t at = m.sections[2].from;
        m.imports = length(&m, &at, m.sections[2].to);
    }
    if (m.functions.count != m.bodies.count)
        stop(path, "not one code for each function");
    for (i = 0; i < m.functions.count; i++)
        if (m.functions.items[i].number >= m.types.count)
            stop(path, "a function without a type");
    return m;
}

static int same(const Module *a, Item x, const Module *b, Item y)
{
    return x.to - x.from == y.to - y.from && memcmp(a->data + x.from, b->data + y.from, x.to - x.from) == 0;
}

static int same_function(const Module *a, const Module *b, size_t i)
{
    const Item x = a->types.items[a->functions.items[i].number];
    const Item y = b->types.items[b->functions.items[i].number];
    return same(a, x, b, y) && same(a, a->bodies.items[i], b, b->bodies.items[i]);
}

static int same_segment(const Module *a, const Module *b, size_t i)
{
    const Item x = a->segments.items[i], y = b->segments.items[i];
    return x.number == y.number && same(a, x, b, y);
}

/* How many members, from the first one, are equal in both modules. */
static size_t equal(const Module *a, const Module *b, size_t in_a, size_t in_b, int (*one)(const Module *, const Module *, size_t))
{
    size_t i = 0;
    while (i < in_a && i < in_b && one(a, b, i))
        i++;
    return i;
}

static int compare(const Module *a, const Module *b)
{
    const size_t functions = equal(a, b, a->functions.count, b->functions.count, same_function);
    const size_t segments = equal(a, b, a->segments.count, b->segments.count, same_segment);
    const int imports_good = a->imports == 0 && b->imports == 0;
    const int customs_good = a->customs == 0;
    const int functions_good = a->functions.count > 0 && functions == a->functions.count;
    const int segments_good = segments == a->segments.count && segments == b->segments.count;
    printf("%s imports: artifact %zu, merged %zu\n", imports_good ? "good" : "wrong", a->imports, b->imports);
    printf("%s custom sections: artifact %zu\n", customs_good ? "good" : "wrong", a->customs);
    printf("%s functions: artifact %zu, merged %zu, equal from the first %zu\n", functions_good ? "good" : "wrong", a->functions.count, b->functions.count, functions);
    printf("%s data segments: artifact %zu, merged %zu, equal from the first %zu\n", segments_good ? "good" : "wrong", a->segments.count, b->segments.count, segments);
    return imports_good && customs_good && functions_good && segments_good;
}

static size_t last_function(const Module *a, const Module *b)
{
    if (a->functions.count == 0 || a->functions.count > b->functions.count)
        stop(b->name, "no function to change");
    return a->functions.count - 1;
}

static void write_control(const Module *a, const Module *b, const char *control, const char *path)
{
    static const unsigned char import[] = {2, 8, 1, 1, 'x', 1, 'y', 3, 0x7f, 0}, extra[] = {0, 2, 1, 'x'};
    const size_t cut = b->sections[1].to;
    const int more = strcmp(control, "import") == 0, custom = strcmp(control, "custom") == 0;
    size_t len = b->len;
    FILE *out;
    if (strcmp(control, "data") == 0) {
        if (b->segments.count == 0 || b->segments.items[0].to == b->segments.items[0].from)
            stop(b->name, "no data to change");
        b->data[b->segments.items[0].to - 1] ^= 1;
    } else if (strcmp(control, "code") == 0) {
        const size_t last = last_function(a, b);
        unsigned char *end;
        if (b->bodies.items[last].to - b->bodies.items[last].from < 3)
            stop(b->name, "no function to change");
        end = b->data + b->bodies.items[last].to - 3;
        if (end[0] != 0x41 || end[1] != 0 || end[2] != 0x0b)
            stop(b->name, "the last function does not end with i32.const 0");
        end[1] = 1;
    } else if (strcmp(control, "address") == 0) {
        if (b->segments.count == 0)
            stop(b->name, "no address to change");
        b->data[b->segments.items[b->segments.count - 1].address_at] ^= 1;
    } else if (strcmp(control, "type") == 0) {
        const size_t last = last_function(a, b);
        const Item t = b->types.items[b->functions.items[last].number];
        b->data[t.to - 1] ^= 1;
    } else if (strcmp(control, "cut") == 0)
        len--;
    else if (!custom && (!more || cut == 0 || b->imports != 0))
        stop(control, "no such control, or it cannot be made from this module");
    out = fopen(path, "wb");
    if (out == NULL
        || fwrite(b->data, 1, more ? cut : len, out) != (more ? cut : len)
        || (more && fwrite(import, 1, sizeof import, out) != sizeof import)
        || (more && fwrite(b->data + cut, 1, len - cut, out) != len - cut)
        || (custom && fwrite(extra, 1, sizeof extra, out) != sizeof extra)
        || fclose(out) != 0)
        stop(path, "cannot write the file");
}

int main(int argc, char **argv)
{
    Module artifact, merged;
    if (argc != 3 && argc != 5)
        stop("use", "compared ARTIFACT MERGED [data|code|import|address|type|custom|cut OUT]");
    artifact = module(argv[1]);
    merged = module(argv[2]);
    if (argc == 3)
        return compare(&artifact, &merged) ? 0 : 1;
    write_control(&artifact, &merged, argv[3], argv[4]);
    return 0;
}
