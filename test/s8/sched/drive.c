/* A test tool, not trusted code. It joins the peer artifact of `langc build`, one lowered
   call of the scheduler and its lowered first state in one module, and it adds a fixed
   driver that copies ports.
     drive build DIR SCENE DRIVER OUT
     drive link DIR SCENE DRIVER OUT
     drive same DIR SCENE MODULE
     drive terms DIR SCENE ENGINE PROGRAM EXPORT MODULE FROM TO
     drive sum ENGINE PROGRAM MODULE FROM TO
   DIR has peer.wasm and peer.json, and next_NAME and open_NAME as .wasm and .ir. The scene
   gives the NAME. In `same`, MODULE stands for MODULE.wasm.
   The bodies of the peer stay byte for byte. In the other bodies only the number of a
   called function moves: `same` tests it. Each artifact has a page of its own as its
   memory, and the driver puts this page at address 0 for a call.
   `link` writes the driver alone. It imports the entries and the memory of one instance of
   peer.wasm for each peer, of next_NAME.wasm and of open_NAME.wasm. The state of a peer
   stays in its instance. wasmtime joins these files when ENGINE is linked.
   `terms` runs one engine, and ENGINE is wasmtime, interp or linked. It prints closed Rumor
   terms and one law for each call from FROM to TO. `sum` prints one number for the whole
   memory after each of these calls, for a module of `build`. The caller compares the texts
   of the engines. Both endpoints are decimal numbers from 0 to 1000, inclusive.
   The driver knows no order, no landing, no rank and no end. DRIVER is right, or the name
   of a wrong driver for a test of refusal. */
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

enum { BYTES = 1 << 20, ARTIFACTS = 3, PAGE = 65536, OBJECTS = 2048, SECTIONS = 12, WORDS = 16, LINE = 1 << 17 };
enum { PEER, NEXT, OPEN, HOST, PEERS = 4, INSTANCES = PEERS + 2, ENTRIES = 3, BANKS = 8 * PAGE, COUNT = BANKS + 4096, PAGES = 9 };
enum { CALL_LIMIT = 1000 };
typedef struct { size_t len; unsigned char data[BYTES]; } Buffer;
typedef struct { char kind[8], name[24]; unsigned long len, max; unsigned size, at; } Object;
typedef struct {
    Buffer file;
    size_t start[SECTIONS], end[SECTIONS];
    Object object[OBJECTS];
    unsigned objects, functions, first;
} Artifact;

static Artifact art[ARTIFACTS];
static Buffer part, code, body, out, answer;
static unsigned instructions, moved;
static char line[LINE];

static void stop(const char *why)
{
    fprintf(stderr, "drive: %s\n", why);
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
    if (len > BYTES - b->len)
        stop("too many bytes");
    memcpy(b->data + b->len, data, len);
    b->len += len;
}

static void number(Buffer *b, uint64_t n)
{
    for (; n > 127; n /= 128)
        put(b, (unsigned)(n % 128) + 128);
    put(b, (unsigned)n);
}

/* Return the start of a field that fits in its section or function body. */
static size_t take(size_t *at, size_t len, size_t limit)
{
    const size_t start = *at;
    if (start > limit || len > limit - start)
        stop("a section of an artifact");
    *at += len;
    return start;
}

static unsigned read_number(const Buffer *b, size_t *at, size_t limit)
{
    unsigned n = 0;
    unsigned shift = 0;
    for (; *at < limit && shift < 35; shift += 7) {
        const unsigned byte = b->data[(*at)++];
        if (shift == 28 && byte > 15)
            break;
        n += (byte % 128) << shift;
        if (byte < 128)
            return n;
    }
    stop("a number in an artifact");
    return 0;
}

static unsigned image(unsigned a) { return (a + 1) * PAGE; }

/* In one module all is in memory 0. In a linked module each instance has its own memory, in
   the order of the imports, and the memory of the driver (HOST) is the last one. */
static const char *const instances[] = {"p0", "p1", "p2", "p3", "next", "open"};
static const char *const peer_entries[] = {"ready", "send", "receive"};
static int linked;
static unsigned peer;

static unsigned memory(unsigned a) { return !linked ? 0 : a == PEER ? peer : a - NEXT + PEERS; }
static unsigned home(unsigned a) { return linked || a == HOST ? 0 : image(a); }

/* The objects of the IR text, at the addresses of the memory rule. */
static unsigned object_end(const Object *o)
{
    if (o->at > PAGE || o->len > (PAGE - o->at) / o->size)
        stop("the objects of an artifact");
    return o->at + (unsigned)o->len * o->size;
}

static void read_objects(Artifact *a, const char *name)
{
    unsigned at = 0;
    FILE *in;
    snprintf(line, LINE, "%s.json", name);
    in = fopen(line, "r");
    while (in != NULL && fgets(line, LINE, in) != NULL) {
        Object *o = &a->object[a->objects];
        if (sscanf(line, "{\"name\":\"%23[^\"]\",\"kind\":\"%7[^\"]\",\"address\":%u,\"len\":%lu,\"max\":%lu",
                   o->name, o->kind, &o->at, &o->len, &o->max) != 5)
            continue;
        o->size = o->max < 256 ? 1 : o->max < 65536 ? 2 : 4;
        object_end(o);
        if (++a->objects == OBJECTS)
            stop("the objects of an artifact");
    }
    if (in != NULL) {
        fclose(in);
        return;
    }
    snprintf(line, LINE, "%s.ir", name);
    in = fopen(line, "r");
    if (in == NULL)
        stop("an IR text");
    while (fgets(line, LINE, in) != NULL) {
        Object *o = &a->object[a->objects];
        if (sscanf(line, "%7s %23s %lu %lu", o->kind, o->name, &o->len, &o->max) != 4 ||
            (strcmp(o->kind, "const") != 0 && strcmp(o->kind, "in") != 0 && strcmp(o->kind, "state") != 0 &&
             strcmp(o->kind, "out") != 0 && strcmp(o->kind, "work") != 0))
            continue;
        o->size = o->max < 256 ? 1 : o->max < 65536 ? 2 : 4;
        o->at = (at + o->size - 1) / o->size * o->size;
        at = object_end(o);
        if (++a->objects == OBJECTS)
            stop("the objects of an artifact");
    }
    fclose(in);
}

static void read_artifact(Artifact *a, const char *name)
{
    size_t at = 8;
    unsigned i;
    FILE *in;
    snprintf(line, LINE, "%s.wasm", name);
    in = fopen(line, "rb");
    if (in == NULL)
        stop("an artifact");
    a->file.len = fread(a->file.data, 1, BYTES, in);
    if (fgetc(in) != EOF || ferror(in) || fclose(in) != 0)
        stop("reading an artifact");
    if (a->file.len < at || memcmp(a->file.data, "\0asm\1\0\0\0", at) != 0)
        stop("the header of an artifact");
    while (at < a->file.len) {
        const unsigned id = a->file.data[at++];
        const unsigned len = read_number(&a->file, &at, a->file.len);
        if (id >= SECTIONS || a->start[id] != 0)
            stop("a section of an artifact");
        a->start[id] = take(&at, len, a->file.len);
        a->end[id] = at;
    }
    at = a->start[3];
    a->functions = read_number(&a->file, &at, a->end[3]);
    /* The writer uses one byte for each type index. */
    if (a->functions != a->end[3] - at || a->functions > 127)
        stop("the functions of an artifact");
    at = a->start[10];
    if (read_number(&a->file, &at, a->end[10]) != a->functions)
        stop("the body count of an artifact");
    for (i = 0; i < a->functions; i++) {
        const unsigned len = read_number(&a->file, &at, a->end[10]);
        take(&at, len, a->end[10]);
    }
    if (at != a->end[10])
        stop("the end of the code section");
}

static const Object *find(unsigned a, const char *kind, const char *name)
{
    unsigned i;
    for (i = 0; i < art[a].objects; i++)
        if (strcmp(art[a].object[i].kind, kind) == 0 && (name == NULL || strcmp(art[a].object[i].name, name) == 0))
            return &art[a].object[i];
    stop(name == NULL ? "no such port" : name);
    return NULL;
}

static size_t ports(unsigned a, const Object *first)
{
    const Object *p = first;
    while (p < art[a].object + art[a].objects && strcmp(p->kind, first->kind) == 0)
        p++;
    return (size_t)(p - first);
}

static unsigned state_len(unsigned a)
{
    const Object *o = find(a, "state", NULL);
    const unsigned from = o->at;
    unsigned to = from;
    for (; o < art[a].object + art[a].objects && strcmp(o->kind, "state") == 0; o++) {
        if (o->at < to)
            stop("the state layout");
        to = object_end(o);
    }
    if (a == PEER && to - from > (COUNT - BANKS) / PEERS)
        stop("the peer banks");
    return to - from;
}

static unsigned entry(unsigned a, const char *wanted)
{
    const Buffer *b = &art[a].file;
    const size_t limit = art[a].end[7];
    size_t at = art[a].start[7];
    unsigned count = read_number(b, &at, limit);
    unsigned found = art[a].functions;
    for (; count > 0; count--) {
        const size_t len = read_number(b, &at, limit);
        const size_t from = take(&at, len, limit);
        const unsigned kind = b->data[take(&at, 1, limit)];
        const unsigned place = read_number(b, &at, limit);
        if (kind == 0 && place >= art[a].functions)
            stop("the index of an entry");
        if (kind == 0 && len == strlen(wanted) && memcmp(b->data + from, wanted, len) == 0)
            found = place;
    }
    if (at != limit)
        stop("the end of the export section");
    if (found == art[a].functions)
        stop("no such entry");
    return art[a].first + found;
}

/* The number of an imported entry. The peers come first, with 3 entries each. */
static unsigned import_of(unsigned a, const char *wanted)
{
    unsigned i = 0;
    if (a != PEER)
        return PEERS * ENTRIES + a - NEXT;
    while (i < ENTRIES && strcmp(peer_entries[i], wanted) != 0)
        i++;
    if (i == ENTRIES)
        stop("no such entry");
    return peer * ENTRIES + i;
}

/* Locate call operands by decoding instructions. A literal 16 is not a call. */
static size_t after_locals(const Buffer *b, size_t at, size_t limit)
{
    unsigned n;
    for (n = read_number(b, &at, limit); n > 0; n--) {
        read_number(b, &at, limit);
        take(&at, 1, limit);
    }
    return at;
}

static size_t call_operand(const Buffer *b, size_t *at, size_t limit)
{
    while (*at < limit) {
        const unsigned op = b->data[(*at)++];
        unsigned n;
        if (op == 0x10) {
            const size_t pos = take(at, 1, limit);
            if (b->data[pos] > 127)
                stop("a function number above 127");
            return pos;
        } else if (op >= 0x02 && op <= 0x04)
            take(at, 1, limit);
        else if (op == 0x0c || op == 0x0d || op == 0x41 || op == 0x42 || (op >= 0x20 && op <= 0x24)) {
            n = op == 0x42 ? 10 : 5;
            while (b->data[take(at, 1, limit)] > 127)
                if (--n == 0)
                    stop("a long instruction operand");
        } else if (op == 0x0e) {
            for (n = read_number(b, at, limit); n > 0; n--)
                read_number(b, at, limit);
            read_number(b, at, limit);
        } else if (op >= 0x28 && op <= 0x3e) {
            read_number(b, at, limit);
            read_number(b, at, limit);
        } else if (op == 0xfc) {
            n = read_number(b, at, limit);
            if (n != 10 && n != 11)
                stop("an instruction of an artifact");
            take(at, n == 10 ? 2 : 1, limit);
        } else if (op > 1 && op != 0x05 && op != 0x0b && op != 0x0f && op != 0x1a && op != 0x1b && (op < 0x45 || op > 0xc4))
            stop("an instruction of an artifact");
    }
    return limit;
}

static void move_calls(Artifact *a, size_t at, size_t limit)
{
    Buffer *b = &a->file;
    size_t pos;
    at = after_locals(b, at, limit);
    while ((pos = call_operand(b, &at, limit)) < limit) {
        if (b->data[pos] >= a->functions || b->data[pos] + a->first > 127)
            stop("the index of a call");
        b->data[pos] += (unsigned char)a->first;
        moved++;
    }
}

static void op(unsigned byte)
{
    instructions++;
    put(&body, byte);
}

static void op1(unsigned byte, unsigned more)
{
    op(byte);
    put(&body, more);
}

static void constant(uint64_t n)
{
    int i;
    op(0x41);
    for (i = 0; i < 4; i++)
        put(&body, (unsigned)(n >> (7 * i)) % 128 + 128);
    put(&body, (unsigned)(n >> 28) & 7);
}

/* A load or a store in the memory of an artifact or of the driver. */
static void reach(unsigned a, unsigned byte, unsigned align, unsigned offset)
{
    op1(byte, linked ? align + 0x40 : align);
    if (linked)
        put(&body, memory(a));
    number(&body, offset);
}

static void memory_copy(unsigned to, unsigned from)
{
    op(0xfc);
    put(&body, 0x0a);
    put(&body, memory(to));
    put(&body, memory(from));
}

static void copy(unsigned to, unsigned at, unsigned from, unsigned there, unsigned len)
{
    constant(at);
    constant(there);
    constant(len);
    memory_copy(to, from);
}

static void move(unsigned to, const Object *t, unsigned from, const Object *f)
{
    if (t->len != f->len || t->max != f->max)
        stop("two ports that differ");
    copy(to, home(to) + t->at, from, home(from) + f->at, (unsigned)t->len * t->size);
}

static void zero(unsigned a, unsigned at, unsigned len)
{
    constant(at);
    constant(0);
    constant(len);
    op(0xfc);
    put(&body, 0x0b);
    put(&body, memory(a));
}

static void trap_if(void)
{
    op1(0x04, 0x40);
    op(0x00);
    op(0x0b);
}

/* One call of an entry. A result that is not 0 is a fault, and the run stops. */
static void run(unsigned a, const char *name)
{
    if (!linked)
        copy(HOST, 0, a, image(a), PAGE);
    op(0x10);
    number(&body, linked ? import_of(a, name) : entry(a, name));
    trap_if();
    if (!linked)
        copy(a, image(a), HOST, 0, PAGE);
}

/* The wrong drivers. forget loses the new state of a sender. keep takes the row of a landing
   as the row of the sender. swap changes the banks 0 and 1, and 2 and 3, in each call.
   noedge does not copy the edge. assume answers 1 and does not call `ready`. code starts
   with a key cell of the mesh that stands for no value. */
enum { RIGHT, FORGET, KEEP, SWAP, NO_EDGE, ASSUME, CODE };
static const char *const drivers[] = {"right", "forget", "keep", "swap", "noedge", "assume", "code"};
static unsigned shut;
static int mode;

/* The number of the peer that the scheduler asks. */
static void asked(void)
{
    constant(home(NEXT) + find(NEXT, "state", "peer")->at);
    reach(NEXT, 0x2d, 0, 0);
    if (mode == SWAP) {
        constant(1);
        op(0x73);
    }
}

static void bank(void)
{
    constant(BANKS);
    asked();
    constant(state_len(PEER));
    op(0x6c);
    op(0x6a);
}

static void run_peer(const char *name, int keep)
{
    const unsigned state = home(PEER) + find(PEER, "state", NULL)->at;
    if (linked) {
        if (!keep)
            copy(HOST, BANKS, PEER, state, state_len(PEER));
        run(PEER, name);
        if (!keep)
            copy(PEER, state, HOST, BANKS, state_len(PEER));
        return;
    }
    constant(state);
    bank();
    constant(state_len(PEER));
    memory_copy(PEER, HOST);
    run(PEER, name);
    if (!keep)
        return;
    bank();
    constant(state);
    constant(state_len(PEER));
    memory_copy(HOST, PEER);
}

static void give(unsigned answer_1)
{
    constant(answer_1);
    op(0x0f);
}

static void is_zero(const char *tag)
{
    constant(home(NEXT) + find(NEXT, "state", tag)->at);
    reach(NEXT, 0x2d, 0, 0);
    op(0x45);
}

static void unless(const char *tag)
{
    is_zero(tag);
    op1(0x04, 0x40);
}

/* The opening returns false. After a call, done must agree with the
   end tag of the request, even when the caller asks for another turn. */
static void check_done(unsigned a)
{
    const Object *o = find(a, "out", "done");
    if (o->len != 1 || o->max != 1)
        stop("the done port");
    constant(home(a) + o->at);
    reach(a, 0x2d, 0, 0);
    if (a == NEXT) {
        is_zero("ask_1");
        op(0x47);
    }
    trap_if();
}

static void open_body(void)
{
    body.len = 0;
    put(&body, 0);
}

static void close_body(void)
{
    op(0x0b);
    number(&code, body.len);
    put_all(&code, body.data, body.len);
}

/* The start states of the 4 peers are test data of this tool, and the law `start_state`
   tests them: all have the subscription, all edges on (but not the closed edge of a scene)
   and the seed 1 1, and peer 0 has the two unit rows. The build has no form for `put`, so
   no lowered term gives a mesh. */
static void write_bank(unsigned i, const char *name, unsigned index, unsigned n)
{
    const Object *o = find(PEER, "state", name);
    const unsigned place = linked ? 0 : BANKS + i * state_len(PEER) - find(PEER, "state", NULL)->at;
    if (i >= PEERS || index >= o->len)
        stop("a peer start field");
    peer = i;
    constant(place + o->at + index * o->size);
    constant(n);
    reach(PEER, 0x3a, 0, 0);
}

static void write_start(void)
{
    static const char *const reply[] = {"reply_ready", "reply_row", "reply_rank"};
    const Object *to = find(NEXT, "state", NULL), *from = find(OPEN, "state", NULL);
    const unsigned len = state_len(NEXT);
    const size_t count = ports(NEXT, to);
    unsigned i;
    if (ports(OPEN, from) != count || state_len(OPEN) != len)
        stop("the two states of the scheduler");
    for (i = 0; i < count; i++)
        if (strcmp(to[i].name, from[i].name) != 0 || to[i].len != from[i].len || to[i].max != from[i].max ||
            to[i].at - to->at != from[i].at - from->at)
            stop("the two states of the scheduler");
    open_body();
    for (i = 0; i < 3; i++) {
        const Object *o = find(NEXT, "in", reply[i]);
        zero(NEXT, home(NEXT) + o->at, (unsigned)o->len * o->size);
    }
    zero(HOST, COUNT, 4);
    run(OPEN, "advance");
    check_done(OPEN);
    copy(NEXT, home(NEXT) + to->at, OPEN, home(OPEN) + from->at, len);
    if (linked)
        for (peer = 0; peer < PEERS; peer++)
            zero(PEER, find(PEER, "state", NULL)->at, state_len(PEER));
    else
        zero(HOST, BANKS, PEERS * state_len(PEER));
    write_bank(0, "span", 0, 1);
    write_bank(0, "span", 3, 1);
    for (i = 0; i < 4; i++) {
        write_bank(i, "sub", 0, 1);
        write_bank(i, "seed_a", 0, 1);
        write_bank(i, "seed_b", 0, 1);
    }
    for (i = 0; i < 16; i++)
        write_bank(i / 4, "mesh", i % 4, i + 1 == shut ? 1 : mode == CODE && i == 0 ? 3 : 2);
    close_body();
}

/* The entry that the scheduler asks, at one peer, and the copies of its ports. */
static void write_ask(int forget)
{
    unless("ask_3");
    if (mode != NO_EDGE)
        move(PEER, find(PEER, "in", "edge"), NEXT, find(NEXT, "state", "edge"));
    if (mode != ASSUME)
        run_peer("ready", 1);
    if (mode == ASSUME) {
        constant(home(NEXT) + find(NEXT, "in", "reply_ready")->at);
        constant(1);
        reach(NEXT, 0x3a, 0, 0);
    } else
        move(NEXT, find(NEXT, "in", "reply_ready"), PEER, find(PEER, "out", "answer"));
    give(1);
    op(0x0b);
    unless("ask_4");
    run_peer("send", !forget);
    move(NEXT, find(NEXT, "in", "reply_row"), PEER, find(PEER, "out", "sent"));
    give(1);
    op(0x0b);
    move(PEER, find(PEER, "in", "row"), NEXT, find(NEXT, "state", "row"));
    run_peer("receive", 1);
    move(NEXT, find(NEXT, "in", "reply_rank"), PEER, find(PEER, "out", "rank"));
    if (mode == KEEP)
        move(NEXT, find(NEXT, "in", "reply_row"), PEER, find(PEER, "in", "row"));
}

/* A linked module has the code of an ask one time for each instance of the peer. */
static void write_step(int forget)
{
    open_body();
    run(NEXT, "advance");
    check_done(NEXT);
    constant(COUNT);
    constant(COUNT);
    reach(HOST, 0x28, 2, 0);
    constant(1);
    op(0x6a);
    reach(HOST, 0x36, 2, 0);
    unless("ask_1");
    give(0);
    op(0x0b);
    unless("ask_2");
    give(1);
    op(0x0b);
    if (!linked) {
        write_ask(forget);
        constant(1);
        close_body();
        return;
    }
    for (peer = 0; peer < PEERS; peer++) {
        asked();
        constant(peer);
        op(0x46);
        op1(0x04, 0x40);
        write_ask(forget);
        give(1);
        op(0x0b);
    }
    op(0x00);
    close_body();
}

/* The states of the instances, copied to the places that they have in a module of `build`. */
static void gather(void)
{
    const unsigned len = state_len(PEER);
    for (peer = 0; peer < PEERS; peer++)
        copy(HOST, BANKS + peer * len, PEER, find(PEER, "state", NULL)->at, len);
    copy(HOST, image(NEXT), NEXT, 0, PAGE);
}

/* look CALLS AT: a new start, exactly CALLS turns, then 16 words from AT.
   The late trace calls the scheduler twice more after its first end. */
static void write_look(unsigned first)
{
    unsigned i;
    open_body();
    op1(0x10, first);
    op1(0x20, 0);
    constant(CALL_LIMIT);
    op(0x4b);
    trap_if();
    op1(0x20, 0); /* Save the request below the loop for comparison with COUNT. */
    op1(0x02, 0x40);
    op1(0x03, 0x40);
    op1(0x20, 0);
    op(0x45);
    op1(0x0d, 1);
    op1(0x20, 0);
    constant(1);
    op(0x6b);
    op1(0x21, 0);
    op1(0x10, first + 1);
    op(0x1a);
    op1(0x0c, 0);
    op(0x0b);
    op(0x0b);
    constant(COUNT);
    reach(HOST, 0x28, 2, 0);
    op(0x47);
    trap_if();
    if (linked)
        gather();
    for (i = 0; i < WORDS; i++) {
        op1(0x20, 1);
        reach(HOST, 0x28, 0, 4 * i);
    }
    close_body();
}

/* twice CALLS AT: a whole run, and then look in the same instance. */
static void write_twice(unsigned first)
{
    open_body();
    op1(0x10, first);
    op1(0x03, 0x40);
    constant(COUNT);
    reach(HOST, 0x28, 2, 0);
    constant(CALL_LIMIT);
    op(0x4f);
    trap_if();
    op1(0x10, first + 1);
    op1(0x0d, 0);
    op(0x0b);
    op1(0x20, 0);
    op1(0x20, 1);
    op1(0x10, first + 2);
    close_body();
}

/* sum CALLS 0: the run of look, then one number for each of 16 equal parts of the memory. */
static void write_sum(unsigned first)
{
    const unsigned len = PAGES * PAGE / WORDS;
    unsigned i;
    body.len = 0;
    put_all(&body, (const unsigned char *)"\1\2\x7f", 3);
    op1(0x20, 0);
    constant(0);
    op1(0x10, first + 2);
    for (i = 0; i < WORDS; i++)
        op(0x1a);
    for (i = 0; i < WORDS; i++) {
        constant(i * len);
        op1(0x21, 2);
        constant(0);
        op1(0x21, 3);
        op1(0x02, 0x40);
        op1(0x03, 0x40);
        op1(0x20, 2);
        constant((i + 1) * len);
        op(0x46);
        op1(0x0d, 1);
        op1(0x20, 3);
        constant(31);
        op(0x6c);
        op1(0x20, 2);
        reach(HOST, 0x28, 2, 0);
        op(0x6a);
        op1(0x21, 3);
        op1(0x20, 2);
        constant(4);
        op(0x6a);
        op1(0x21, 2);
        op1(0x0c, 0);
        op(0x0b);
        op(0x0b);
        op1(0x20, 3);
    }
    close_body();
}

static void section(unsigned id)
{
    put(&out, id);
    number(&out, part.len);
    put_all(&out, part.data, part.len);
    part.len = 0;
}

/* The types of start, of an entry and a step, and of look. */
static void write_types(void)
{
    unsigned i;
    put_all(&out, (const unsigned char *)"\0asm\1\0\0", 8);
    put_all(&part, (const unsigned char *)"\3\x60\0\0\x60\0\1\x7f\x60\2\x7f\x7f\x10", 13);
    for (i = 0; i < WORDS; i++)
        put(&part, 0x7f);
    section(1);
}

static void write_file(const char *name)
{
    FILE *file = fopen(name, "wb");
    if (file == NULL || fwrite(out.data, 1, out.len, file) != out.len || fclose(file) != 0)
        stop("the module file");
}

static void write_module(const char *name)
{
    unsigned a, total = 0, segments = 0, driver;
    size_t at;
    for (a = 0; a < ARTIFACTS; a++) {
        art[a].first = total;
        total += art[a].functions;
        if (art[a].end[1] - art[a].start[1] != 8 ||
            memcmp(art[a].file.data + art[a].start[1], "\2\x60\0\0\x60\0\1\x7f", 8) != 0)
            stop("the types of an artifact");
    }
    if (total + 5 > 127)
        stop("too many functions");
    write_types();
    number(&part, total + 5);
    for (a = 0; a < ARTIFACTS; a++) {
        at = art[a].start[3];
        read_number(&art[a].file, &at, art[a].end[3]);
        put_all(&part, art[a].file.data + at, art[a].end[3] - at);
    }
    put_all(&part, (const unsigned char *)"\0\1\2\2\2", 5);
    section(3);
    put_all(&part, (const unsigned char *)"\1\1\x09\x09", 4);
    section(5);
    put_all(&part, (const unsigned char *)"\3\4look\0", 7);
    number(&part, total + 2);
    put_all(&part, (const unsigned char *)"\5twice\0", 7);
    number(&part, total + 3);
    put_all(&part, (const unsigned char *)"\3sum\0", 5);
    number(&part, total + 4);
    section(7);
    number(&part, total + 5);
    for (a = 0; a < ARTIFACTS; a++) {
        uint64_t n;
        size_t from;
        at = art[a].start[10];
        n = read_number(&art[a].file, &at, art[a].end[10]);
        from = at;
        for (; a != PEER && n > 0; n--) {
            const size_t len = read_number(&art[a].file, &at, art[a].end[10]);
            const size_t start = take(&at, len, art[a].end[10]);
            move_calls(&art[a], start, at);
        }
        put_all(&part, art[a].file.data + from, art[a].end[10] - from);
    }
    write_start();
    fprintf(stderr, "start %u instructions\n", instructions);
    instructions = 0;
    write_step(mode == FORGET);
    driver = instructions;
    write_look(total);
    write_twice(total);
    write_sum(total);
    fprintf(stderr, "step %u instructions, look, twice and sum %u, functions %u, moved calls %u\n", driver, instructions - driver, total + 5, moved);
    put_all(&part, code.data, code.len);
    section(10);
    code.len = 0;
    for (a = 0; a < ARTIFACTS; a++) {
        const size_t limit = art[a].end[11];
        unsigned n = 0;
        at = art[a].start[11];
        if (at != 0)
            n = read_number(&art[a].file, &at, limit);
        for (; n > 0; n--, segments++) {
            unsigned place, len;
            const Buffer *b = &art[a].file;
            if (b->data[take(&at, 1, limit)] != 0 || b->data[take(&at, 1, limit)] != 0x41)
                stop("a data segment");
            place = read_number(b, &at, limit);
            if (b->data[take(&at, 1, limit)] != 0x0b)
                stop("a data segment");
            len = read_number(b, &at, limit);
            if (place > PAGE || len > PAGE - place)
                stop("a data segment outside its page");
            body.len = 0;
            constant(image(a) + place);
            put(&code, 0);
            put_all(&code, body.data, body.len);
            put(&code, 0x0b);
            number(&code, len);
            put_all(&code, b->data + take(&at, len, limit), len);
        }
        if (at != limit)
            stop("the end of the data section");
    }
    number(&part, segments);
    put_all(&part, code.data, code.len);
    section(11);
    write_file(name);
}

static void import(const char *from, const char *name)
{
    number(&part, strlen(from));
    put_all(&part, (const unsigned char *)from, strlen(from));
    number(&part, strlen(name));
    put_all(&part, (const unsigned char *)name, strlen(name));
}

/* The driver alone: the memories of the instances, their entries, and start, step and look. */
static void write_linked(const char *name)
{
    const unsigned first = PEERS * ENTRIES + INSTANCES - PEERS;
    unsigned i, k;
    write_types();
    number(&part, INSTANCES + first);
    for (i = 0; i < INSTANCES; i++) {
        import(instances[i], "memory");
        put_all(&part, (const unsigned char *)"\2\0\1", 3);
    }
    for (i = 0; i < INSTANCES; i++)
        for (k = 0; k < (i < PEERS ? ENTRIES : 1); k++) {
            import(instances[i], i < PEERS ? peer_entries[k] : "advance");
            put_all(&part, (const unsigned char *)"\0\1", 2);
        }
    section(2);
    put_all(&part, (const unsigned char *)"\3\0\1\2", 4);
    section(3);
    put_all(&part, (const unsigned char *)"\1\1\x09\x09", 4);
    section(5);
    put_all(&part, (const unsigned char *)"\1\4look\0", 7);
    number(&part, first + 2);
    section(7);
    number(&part, 3);
    write_start();
    fprintf(stderr, "start %u instructions\n", instructions);
    instructions = 0;
    write_step(mode == FORGET);
    fprintf(stderr, "step %u instructions, imports %u\n", instructions, INSTANCES + first);
    write_look(first);
    put_all(&part, code.data, code.len);
    section(10);
    write_file(name);
}

static const char *program;
static int interp;
static char joined[INSTANCES][1100];
static int joins;

static void engine(const char *name, const char *path)
{
    interp = strcmp(name, "interp") == 0;
    program = path;
    if (!interp && strcmp(name, "wasmtime") != 0)
        stop("no such engine");
}

/* wasmtime and the files of a linked run. Each peer has its own instance of one file. */
static void join(const char *path, const char *dir, const char *next)
{
    engine("wasmtime", path);
    for (; joins < INSTANCES; joins++) {
        const int a_peer = joins < PEERS;
        if (snprintf(joined[joins], sizeof joined[joins], "%s=%s/%s%s%s.wasm", instances[joins], dir,
                     a_peer ? "peer" : instances[joins], a_peer ? "" : "_", a_peer ? "" : next) >= (int)sizeof joined[joins])
            stop("a long name");
    }
}

/* Wasmtime prints signed words, one per line. wasm-interp prints
   comma-separated unsigned words with an i32 prefix after the arrow. */
static void read_words(const char *text, uint32_t *words)
{
    const char *from = interp ? strstr(text, "=>") : text;
    unsigned i;
    if (from == NULL)
        stop("an engine word");
    if (interp)
        from += 2;
    for (i = 0; i < WORDS; i++) {
        char *next;
        long long n;
        if (i && interp && *from++ != ',')
            stop("an engine word");
        if (i && !interp && !strspn(from, " \t\r\n"))
            stop("an engine word");
        from += strspn(from, " \t\r\n");
        if (interp) {
            if (strncmp(from, "i32:", 4) != 0)
                stop("an engine word");
            from += 4;
        }
        errno = 0;
        n = strtoll(from, &next, 10);
        if (next == from || errno == ERANGE ||
            (interp ? n < 0 || n > UINT32_MAX : n < INT32_MIN || n > INT32_MAX))
            stop("an engine word");
        words[i] = (uint32_t)n;
        from = next;
    }
    if (from[strspn(from, " \t\r\n")])
        stop("an engine word");
}

static void ask(const char *module, const char *export, unsigned calls, unsigned at, uint32_t *words)
{
    static char text[4096], a[32], b[32], c[64], d[64], e[64];
    char *wasmtime[2 * INSTANCES + 8] = {(char *)program, "run"};
    char *other[] = {(char *)program, (char *)module, c, d, e, NULL};
    int pipes[2], status = 0, i;
    unsigned args = 2;
    size_t len = 0;
    ssize_t got;
    pid_t child = -1;
    snprintf(a, sizeof a, "%u", calls);
    snprintf(b, sizeof b, "%u", at);
    snprintf(c, sizeof c, "--run-export=%s", export);
    snprintf(d, sizeof d, "--argument=i32:%u", calls);
    snprintf(e, sizeof e, "--argument=i32:%u", at);
    for (i = 0; i < joins; i++) {
        wasmtime[args++] = "--preload";
        wasmtime[args++] = joined[i];
    }
    wasmtime[args++] = "--invoke";
    wasmtime[args++] = (char *)export;
    wasmtime[args++] = (char *)module;
    wasmtime[args++] = a;
    wasmtime[args] = b;
    if (pipe(pipes) != 0 || (child = fork()) < 0)
        stop("a process");
    if (child == 0) {
        dup2(pipes[1], 1);
        close(pipes[0]);
        close(pipes[1]);
        if (!interp && freopen("/dev/null", "w", stderr) == NULL)
            _exit(126);
        execvp(interp ? other[0] : wasmtime[0], interp ? other : wasmtime);
        _exit(127);
    }
    close(pipes[1]);
    while ((got = read(pipes[0], text + len, sizeof text - 1 - len)) > 0)
        len += (size_t)got;
    close(pipes[0]);
    text[len] = 0;
    if (waitpid(child, &status, 0) != child || status != 0)
        stop(interp ? "wasm-interp stopped" : "wasmtime stopped");
    if (got < 0 || len == sizeof text - 1 || memchr(text, 0, len) != NULL)
        stop("an engine word");
    read_words(text, words);
}

static void read_range(const char *module, const char *export, unsigned calls, unsigned at, unsigned len)
{
    unsigned i, j;
    if (len > BYTES)
        stop("a state range");
    answer.len = 0;
    for (i = 0; i < len; i += 4 * WORDS) {
        uint32_t words[WORDS];
        ask(module, export, calls, at + i, words);
        for (j = 0; j < 4 * WORDS && j < len - i; j++)
            put(&answer, words[j / 4] >> (j % 4 * 8) & 255);
    }
}

/* A type in prefix form: * product, + sum, ? option, n number, b Bool, u unit, w row. */
static int64_t base;
static const Object *cell;
static int quiet;

static void say(const char *text)
{
    if (!quiet)
        fputs(text, stdout);
}

static unsigned value(unsigned index)
{
    int64_t at;
    unsigned v;
    if (cell->size == 0 || cell->size > 2 || index >= cell->len)
        stop("a cell of the state");
    at = cell->at - base + (int64_t)index * cell->size;
    if (at < 0 || (uint64_t)at + cell->size > answer.len)
        stop("a cell of the state");
    v = answer.data[at];
    if (cell->size == 2)
        v += 256 * answer.data[at + 1];
    if (quiet && v != 0)
        stop("an arm that is not taken is not 0");
    if (v > cell->max)
        stop("a code that is too large");
    return v;
}

static unsigned most(unsigned index, unsigned limit)
{
    const unsigned v = value(index);
    if (v > limit)
        stop("a code that is too large");
    return v;
}

static void show(unsigned n)
{
    char text[16];
    snprintf(text, sizeof text, "%u", n);
    say(text);
}

static const char *term(const char *type);

static const char *hidden(const char *type, int hide)
{
    quiet += hide;
    type = term(type);
    quiet -= hide;
    return type;
}

static const char *term(const char *type)
{
    const char form = *type++;
    unsigned i, tag;
    if (form == 'u')
        say("unit");
    else if (form == 'n')
        show(value(0));
    else if (form == 'b')
        say(most(0, 1) == 0 ? "false" : "true");
    else if (form == 'w') {
        say("(table (fun (j : Fin ");
        show((unsigned)cell->len);
        say(") => select j {");
        for (i = 0; i < cell->len; i++) {
            say(i == 0 ? "" : ", ");
            show(value(i));
        }
        say("}))");
    } else if (form == '*') {
        say("(pair ");
        type = term(type);
        say(" ");
        type = term(type);
        say(")");
        return type;
    } else {
        tag = most(0, 1);
        cell++;
        say(tag == 0 ? (form == '+' ? "(inl " : "none") : (form == '+' ? "(inr " : "(some "));
        type = hidden(type, form == '+' ? tag != 0 : tag == 0);
        if (form == '+')
            type = hidden(type, tag == 0);
        say(form == '?' && tag == 0 ? "" : ")");
        return type;
    }
    cell += form == 'u' ? 0 : 1;
    return type;
}

#define FRAME "**nbw"
#define SLOT "*?n" FRAME
#define REPLY_TYPE "*b*wn"
#define OUT_TYPE "**+u+u+u+uu*n" FRAME "?+u+u+u+nu"
#define SCHED_TYPE "*n*+n+u+u+uu**" SLOT "*" SLOT SLOT "**nnb"

#include "scenes.h"

/* Every leaf except unit uses one port. Each choice also uses a tag. */
static size_t fields(const char *type)
{
    size_t n = 0;
    for (; *type; type++)
        if (*type != '*' && *type != 'u')
            n++;
    return n;
}

static const Scene *scene_of(const char *name)
{
    unsigned i;
    for (i = 0; i < sizeof scenes / sizeof scenes[0]; i++)
        if (strcmp(scenes[i].name, name) == 0)
            return &scenes[i];
    stop("no such scene");
    return NULL;
}

/* A peer from its six objects: span, sub, mesh, over, seed_a, seed_b. A key cell of the
   mesh is 0 for no value, else value + 1. The mark has no cell: its type has one value. */
static void peer_term(unsigned bank_no)
{
    unsigned i, open = 0;
    cell = find(PEER, "state", NULL);
    if (ports(PEER, cell) != 6)
        stop("the peer state ports");
    base = (int64_t)cell->at - bank_no * state_len(PEER);
    say("pair (pair (mark 1 2) (table (fun (i : Fin 2) => select i {");
    for (i = 0; i < 2; i++)
        printf("%stable (fun (j : Fin 2) => select j {%u, %u})", i == 0 ? "" : ", ", value(2 * i), value(2 * i + 1));
    cell++;
    printf("}))) (pair %s (pair ", most(0, 1) == 0 ? "false" : "true");
    cell++;
    for (i = 0; i < cell->len; i++)
        if (most(i, 2) != 0) {
            printf("(put %u %s ", i, value(i) == 1 ? "false" : "true");
            open++;
        }
    say("blank");
    for (; open > 0; open--)
        say(")");
    cell++;
    if (value(0) != 0)
        stop("a mesh that is over its size");
    cell++;
    printf(" (pair %u ", value(0));
    cell++;
    printf("%u)))\n", value(0));
}

/* The states FROM to TO as closed terms, and one law for each call between them. */
static void terms(const char *module, const char *export, unsigned from, unsigned to, const Scene *scene)
{
    const Object *in = find(NEXT, "in", "reply_ready"), *rank = find(NEXT, "in", "reply_rank"), *state = find(NEXT, "state", NULL);
    unsigned t, i;
    if (ports(NEXT, state) != fields(OUT_TYPE SCHED_TYPE) || ports(NEXT, in) != fields(REPLY_TYPE) ||
        rank != in + fields(REPLY_TYPE) - 1)
        stop("the scheduler ports");
    fputs(scene->head, stdout);
    for (t = from; ; t++) {
        read_range(module, export, t, BANKS, 4 * state_len(PEER));
        for (i = 0; i < 4; i++) {
            printf("def p%u_%u : Peer 4 1 2 := ", t, i);
            peer_term(i);
        }
        read_range(module, export, t, image(NEXT) + in->at, rank->at + rank->size - in->at);
        base = in->at;
        printf("def r%u : Reply 2 := ", t);
        cell = in;
        term(REPLY_TYPE);
        read_range(module, export, t, image(NEXT) + state->at, state_len(NEXT));
        base = state->at;
        printf("\ndef o%u : Out 4 4 2 := ", t);
        cell = state;
        term(OUT_TYPE);
        printf("\ndef s%u : Sched 4 2 16 := ", t);
        term(SCHED_TYPE);
        printf("\ndef w%u : Loop := pair (pair (pair p%u_0 p%u_1) (pair p%u_2 p%u_3)) (pair r%u s%u)\n", t, t, t, t, t, t, t);
        if (t == 0)
            printf("law start_state : Path Loop w0 (%s) := refl\n", scene->start);
        if (t > from)
            printf("law call_%u : Path (Product Loop Exchange) (%s w%u) (pair w%u (pair o%u r%u)) := refl\n", t, scene->call, t - 1, t, t, t);
        if (scene->last != NULL && t == scene->end) {
            printf("law last_state : Path (Rest 4 1 2) (loop_rest w%u) (%s) := refl\n", t, scene->last);
            printf("law last_place : Path Wide_place (loop_place w%u) (%s) := refl\n", t, scene->place);
        }
        if (t == to)
            break;
    }
}

/* One number for the whole memory after each of FROM to TO calls. */
static void sums(const char *module, unsigned from, unsigned to)
{
    for (; ; from++) {
        uint32_t words[WORDS], all = 0;
        unsigned i;
        ask(module, "sum", from, 0, words);
        for (i = 0; i < WORDS; i++)
            all = all * 31 + words[i];
        printf("%u:%08x\n", from, (unsigned)all);
        if (from == to)
            break;
    }
}

/* Compares each body of a made module with the body in its artifact. */
static void same(const char *name)
{
    static Artifact made;
    unsigned a, i, first = 0;
    size_t at, there;
    read_artifact(&made, name);
    there = made.start[10];
    read_number(&made.file, &there, made.end[10]);
    for (a = 0; a < ARTIFACTS; first += art[a++].functions) {
        const Buffer *src = &art[a].file;
        unsigned differ = 0;
        at = art[a].start[10];
        read_number(src, &at, art[a].end[10]);
        for (i = 0; i < art[a].functions; i++) {
            const size_t len = read_number(src, &at, art[a].end[10]);
            const size_t start = take(&at, len, art[a].end[10]);
            size_t pos = start, scan = first ? after_locals(src, start, at) : at;
            const unsigned char *copy;
            if (read_number(&made.file, &there, made.end[10]) != len)
                stop("the length of a body");
            copy = made.file.data + take(&there, len, made.end[10]);
            while (pos < at) {
                const size_t operand = call_operand(src, &scan, at);
                if (memcmp(src->data + pos, copy + (pos - start), operand - pos) != 0)
                    stop("a byte that is not the operand of a call");
                if (operand == at)
                    break;
                if (src->data[operand] >= art[a].functions || src->data[operand] + first != copy[operand - start])
                    stop("a wrong call operand");
                differ++;
                pos = operand + 1;
            }
        }
        printf("artifact %u: %u bodies, first function %u, %u bytes differ\n", a, art[a].functions, first, differ);
    }
    if (made.functions != first + 5)
        stop("the function count of the merged module");
}

/* The three artifacts of a scene. */
static const Scene *read_scene(const char *dir, const char *name)
{
    static const char *const kinds[] = {"peer", "next_", "open_"};
    static char path[1024];
    const Scene *scene = scene_of(name);
    int i;
    for (i = 0; i < ARTIFACTS; i++) {
        if (snprintf(path, sizeof path, "%s/%s%s", dir, kinds[i], i == PEER ? "" : scene->next) >= (int)sizeof path)
            stop("a long name");
        read_artifact(&art[i], path);
        read_objects(&art[i], path);
    }
    return scene;
}

static unsigned calls(const char *s)
{
    unsigned n = 0;
    if (!*s)
        stop("a call range");
    for (; *s; s++) {
        if (*s < '0' || *s > '9')
            stop("a call range");
        n = n * 10 + (unsigned)(*s - '0');
        if (n > CALL_LIMIT)
            stop("a call range");
    }
    return n;
}

int main(int argc, char **argv)
{
    const int want_terms = argc == 10 && strcmp(argv[1], "terms") == 0;
    const int want_sum = argc == 7 && strcmp(argv[1], "sum") == 0;
    const Scene *scene;
    unsigned from = 0, to = 0;
    if (want_terms || want_sum) {
        from = calls(argv[argc - 2]);
        to = calls(argv[argc - 1]);
        if (from > to)
            stop("a call range");
    }
    scene = argc > 4 && !want_sum ? read_scene(argv[2], argv[3]) : NULL;
    linked = argc == 6 && strcmp(argv[1], "link") == 0;
    if (linked || (argc == 6 && strcmp(argv[1], "build") == 0)) {
        while (mode <= CODE && strcmp(drivers[mode], argv[4]) != 0)
            mode++;
        if (mode > CODE)
            stop("no such driver");
        shut = scene->cut;
        if (linked)
            write_linked(argv[5]);
        else
            write_module(argv[5]);
    } else if (argc == 5 && strcmp(argv[1], "same") == 0)
        same(argv[4]);
    else if (want_terms) {
        if (strcmp(argv[4], "linked") == 0)
            join(argv[5], argv[2], scene->next);
        else
            engine(argv[4], argv[5]);
        terms(argv[7], argv[6], from, to, scene);
    } else if (want_sum) {
        engine(argv[2], argv[3]);
        sums(argv[4], from, to);
    } else
        stop("build DIR SCENE DRIVER OUT | link DIR SCENE DRIVER OUT | same DIR SCENE MODULE | terms DIR SCENE ENGINE PROGRAM EXPORT MODULE FROM TO | sum ENGINE PROGRAM MODULE FROM TO");
    if (fflush(stdout) != 0 || ferror(stdout))
        stop("the output");
    return 0;
}
