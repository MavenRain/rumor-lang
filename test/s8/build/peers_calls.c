/* The calls for one build file peers-*.rumor, for merge.c and engines.c. The addresses
   are by hand from docs/IR.md, sections 6 to 8. The wanted cells are the right sides of
   the laws in the file *-cells.rumor of the same graph. A ring with 4 messages gets the
   calls of all entries, the other graphs get one `send` and one `receive`. Three things
   have no law and come from the text of docs/IR.md only: the result 1 for a cell above
   its largest value, with no byte changed, the copy that `begin` makes, and that no call
   changes a byte between two cells.
   All bytes of the state and of the `out` objects are read after each call, 4 bytes as
   one number, the first byte is the lowest. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

enum { STATE = 16368, MOST_STATE = 46, MOST_OUT = 11, ANSWER = 0, SENT = 2, OLD = 85 };

/* `sub` and `seed_a` are places in the state, `rank` is the last place in `out`, `bytes`
   is the size of the state. `work`, `in`, `edge`, `row` and `out` are addresses. */
typedef struct {
    const char *name;
    unsigned messages, edges, sub, seed_a, bytes, work, in, edge, row, out, rank;
} Graph;

static const Graph graphs[] = {
    {"peers-ring-2", 2, 4, 8, 14, 18, 16386, 16578, 16596, 16598, 16602, 6},
    {"peers-grid-2", 2, 7, 8, 18, 22, 16390, 16590, 16612, 16614, 16618, 6},
    {"peers-star-2", 2, 3, 8, 14, 18, 16386, 16578, 16596, 16598, 16602, 6},
    {"peers-complete-2", 2, 6, 8, 16, 20, 16388, 16584, 16604, 16606, 16610, 6},
    {"peers-ring-4", 4, 4, 32, 38, 42, 16410, 16788, 16830, 16832, 16840, 10},
    {"peers-grid-4", 4, 7, 32, 42, 46, 16414, 16800, 16846, 16848, 16856, 10},
    {"peers-star-4", 4, 3, 32, 38, 42, 16410, 16788, 16830, 16832, 16840, 10},
    {"peers-complete-4", 4, 6, 32, 40, 44, 16412, 16794, 16838, 16840, 16848, 10},
};

typedef struct {
    const Graph *graph;
    unsigned char state[MOST_STATE];
    unsigned char out[MOST_OUT];
} Cells;

typedef enum { POKE, PEEK, WANT } Line;

static void put(unsigned char *at, unsigned n)
{
    at[0] = (unsigned char)(n & 255);
    at[1] = (unsigned char)(n >> 8);
}

static void put_all(unsigned char *at, const unsigned *cells, size_t len)
{
    size_t i;
    for (i = 0; i < len; i++)
        put(at + 2 * i, cells[i]);
}

static unsigned long value(const unsigned char *at, size_t size)
{
    unsigned long n = 0;
    size_t i;
    for (i = size; i > 0; i--)
        n = n * 256 + at[i - 1];
    return n;
}

/* At least 4 bytes. If the length is no multiple of 4, the last number has bytes of the
   number before it, so no byte is left out and merge.c gets at most 16 results. */
static void lines(Line line, size_t address, const unsigned char *cells, size_t len)
{
    size_t i;
    for (i = 0; i < len; i += 4) {
        size_t at = len - i >= 4 ? i : len - 4;
        if (line == POKE)
            printf("poke %lu 4 %lu\n", (unsigned long)(address + at), value(cells + at, 4));
        else if (line == PEEK)
            printf("peek %lu 4\n", (unsigned long)(address + at));
        else
            printf(" %lu", value(cells + at, 4));
    }
}

/* Each byte after the state is 85 before the call. */
static void start(const char *kind, unsigned n, const Cells *before)
{
    const Graph *g = before->graph;
    printf("test %s_%u\n", kind, n);
    printf("fill %u %u %d\n", g->work, g->out + g->rank + 1 - g->work, OLD);
    lines(POKE, STATE, before->state, g->bytes);
}

static void finish(const char *entry, unsigned result, const Cells *after)
{
    const Graph *g = after->graph;
    printf("call %s\n", entry);
    lines(PEEK, STATE, after->state, g->bytes);
    lines(PEEK, g->out, after->out, g->rank + 1);
    printf("want %u", result);
    lines(WANT, STATE, after->state, g->bytes);
    lines(WANT, g->out, after->out, g->rank + 1);
    printf("\n");
}

static Cells old_cells(const Graph *g)
{
    Cells c;
    c.graph = g;
    memset(c.state, OLD, MOST_STATE);
    memset(c.out, OLD, MOST_OUT);
    return c;
}

/* A peer with this span, sub 1, a mesh that starts with 1 2 0 1, over 0 and these seeds.
   With an odd number of edges, the byte before seed_a is in no cell. It stays 85. */
static Cells peer(const Graph *g, const unsigned *span, unsigned a, unsigned b)
{
    static const unsigned char mesh[7] = {1, 2, 0, 1, 2, 0, 1};
    Cells c = old_cells(g);
    put_all(c.state, span, g->messages * g->messages);
    c.state[g->sub] = 1;
    memcpy(c.state + g->sub + 1, mesh, g->edges);
    c.state[g->sub + 1 + g->edges] = 0;
    put(c.state + g->seed_a, a);
    put(c.state + g->seed_a + 2, b);
    return c;
}

/* One cell of `begin` at its largest value and one above it. The old state is 85. */
static void begin(const Graph *g, unsigned at, unsigned size, unsigned max)
{
    unsigned over;
    for (over = 0; over < 2; over++) {
        Cells c = old_cells(g);
        start("begin", 2 * at + over, &c);
        printf("fill %u %u 0\npoke %u %u %u\n", g->in, g->bytes, g->in + at, size, max + over);
        if (over == 0) {
            memset(c.state, 0, g->bytes);
            c.state[at] = (unsigned char)(max & 255);
            if (size == 2)
                put(c.state + at, max);
        }
        finish("begin", over, &c);
    }
}

/* The cells of a ring with 4 messages. */
static void begins(const Graph *g)
{
    unsigned i;
    for (i = 0; i < 16; i++)
        begin(g, 2 * i, 2, 256);
    begin(g, 32, 1, 1);
    for (i = 33; i < 37; i++)
        begin(g, i, 1, 2);
    begin(g, 37, 1, 1);
    begin(g, 38, 2, 4092);
    begin(g, 40, 2, 4090);
}

/* Law ready_all: `yes` is the answer of each edge if sub is 1. If sub is 0 it is 0. */
static void readies(const Graph *g, const unsigned *span)
{
    static const unsigned char mesh[3][4] = {{0, 1, 2, 0}, {1, 2, 0, 1}, {2, 0, 1, 2}};
    static const unsigned char yes[3][4] = {{0, 0, 1, 0}, {0, 1, 0, 0}, {1, 0, 0, 1}};
    unsigned n;
    Cells c;
    for (n = 0; n < 24; n++) {
        unsigned sub = n / 12, m = n / 4 % 3, edge = n % 4;
        c = peer(g, span, 4000, 4001);
        c.state[g->sub] = (unsigned char)sub;
        memcpy(c.state + g->sub + 1, mesh[m], 4);
        start("ready", n, &c);
        printf("poke %u 1 %u\n", g->edge, edge);
        c.out[ANSWER] = sub == 1 ? yes[m][edge] : 0;
        finish("ready", 0, &c);
    }
    for (n = 0; n < 2; n++) {
        c = peer(g, span, 4000, 4001);
        c.state[g->sub] = 0;
        start("ready_top", n, &c);
        printf("poke %u 1 %u\n", g->edge, 3 + n);
        c.out[ANSWER] = n == 0 ? 0 : OLD;
        finish("ready", n, &c);
    }
}

/* Law received_once. The rank 0 stands for a refused call. */
static void receive(const Graph *g, const char *kind, unsigned n, const unsigned *row, const unsigned *before, const unsigned *after, unsigned rank)
{
    unsigned char cells[8];
    Cells c = peer(g, before, 4000, 4001);
    start(kind, n, &c);
    put_all(cells, row, g->messages);
    lines(POKE, g->row, cells, 2 * g->messages);
    put_all(c.state, after, g->messages * g->messages);
    if (rank != 0)
        c.out[g->rank] = (unsigned char)rank;
    finish("receive", rank == 0 ? 1 : 0, &c);
}

/* Laws top_cells_0_1 and top_cells_2_3. A cell of 257 gives the result 1. */
static void receive_tops(const Graph *g)
{
    static const unsigned none[16] = {0};
    unsigned i;
    for (i = 0; i < 4; i++) {
        unsigned row[4] = {0}, span[16] = {0};
        row[i] = 256;
        span[5 * i] = 1;
        receive(g, "receive_top", 2 * i, row, none, span, 1);
        row[i] = 257;
        receive(g, "receive_top", 2 * i + 1, row, none, none, 0);
    }
}

/* Law sent_once: the seeds before are 1 and 1, the seeds after are a and b. */
static void send(const Graph *g, const unsigned *span, const unsigned *sent, unsigned a, unsigned b)
{
    Cells c = peer(g, span, 1, 1);
    start("send", 0, &c);
    c = peer(g, span, a, b);
    put_all(c.out + SENT, sent, g->messages);
    finish("send", 0, &c);
}

static const Graph *find(const char *name)
{
    size_t i;
    for (i = 0; i < sizeof graphs / sizeof graphs[0]; i++)
        if (strcmp(graphs[i].name, name) == 0)
            return &graphs[i];
    return NULL;
}

/* The tables a (4093 cells from address 0) and b (4091 cells from address 8186), the
   same for each graph. Cell i is i % 257, as in the laws of peers-const-*.rumor. No call,
   so these are the bytes that an engine loads. 255 tests with 16 numbers and one with 12. */
static void tables(void)
{
    static unsigned char cells[STATE];
    size_t i, at;
    for (i = 0; i < 4093; i++)
        put(cells + 2 * i, (unsigned)(i % 257));
    for (i = 0; i < 4091; i++)
        put(cells + 8186 + 2 * i, (unsigned)(i % 257));
    for (at = 0; at < STATE; at += 64) {
        const size_t len = STATE - at >= 64 ? 64 : STATE - at;
        printf("test const_%lu\n", (unsigned long)(at / 64));
        lines(PEEK, at, cells + at, len);
        printf("want");
        lines(WANT, at, cells + at, len);
        printf("\n");
    }
}

int main(int argc, char **argv)
{
    static const unsigned one[4] = {1, 2, 0, 0}, unit[4] = {1, 0, 0, 1};
    static const unsigned sent_2[2] = {92, 238}, fresh_2[2] = {5, 20};
    static const unsigned counted[16] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
    static const unsigned two[16] = {1, 2, 0, 3, 0, 0, 0, 0, 0, 0, 1, 5, 0, 0, 0, 0};
    static const unsigned three[16] = {1, 0, 0, 187, 0, 1, 0, 165, 0, 0, 1, 5, 0, 0, 0, 0};
    static const unsigned sent[4] = {239, 32, 82, 132}, fresh[4] = {2, 7, 4, 7}, old[4] = {3, 6, 2, 19};
    const Graph *g = argc == 2 ? find(argv[1]) : NULL;
    int all;
    if (argc == 2 && strcmp(argv[1], "const") == 0) {
        printf("pages 1\n");
        tables();
        return 0;
    }
    if (g == NULL) {
        fputs("use: peers_calls const, or a name, for example peers-ring-4\n", stderr);
        return 2;
    }
    all = strcmp(g->name, "peers-ring-4") == 0;
    printf("pages 1\n");
    if (all) {
        begins(g);
        readies(g, counted);
        receive_tops(g);
    }
    if (g->messages == 2) {
        send(g, counted, sent_2, 2961, 3180);
        receive(g, "receive_new", 0, fresh_2, one, unit, 2);
    } else {
        send(g, counted, sent, 851, 3720);
        receive(g, "receive_new", 0, fresh, two, three, 3);
    }
    /* A row that is in the span. */
    if (all)
        receive(g, "receive_old", 0, old, two, two, 2);
    return 0;
}
