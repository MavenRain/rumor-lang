/* The calls for a run of 4 steps on ring_4 with 2 messages, for merge.c and engines.c:
   0 to 1, 0 to 3, 1 to 2, 2 to 3. The artifact has all four entries. Its addresses
   are by hand from docs/IR.md, sections 6 to 8. The bank of peer i is at
   65536 + 32 * i, above the page of the peer.
   `run_calls RUN PLAN` prints the calls.
     RUN   equal  all peers start with the seed 1 1. Laws: run_4.rumor.
           seeds  each peer starts with a different seed. Laws: run_4_seeds.rumor.
     PLAN  good   the run.
           peer   the row of step 4 goes to peer 1.
           order  the steps 1 and 2 are exchanged.
           banks  the banks 1 and 2 are exchanged at the end.
   The wanted cells are the right sides of the laws, for each PLAN. So the engines must
   refuse `peer` and `order` for each RUN, and `banks` for the run `seeds`. In the run
   `equal` the peers 1 and 2 are equal at the end, so `banks` cannot be found there.
   All 18 bytes of each state are read, 4 bytes as one number, the first byte is the
   lowest. The copy that `begin` makes has no law. It comes from docs/IR.md only. */
#include <stdio.h>
#include <string.h>

enum {
    PEERS = 4, STEPS = 4, CELLS = 12, BYTES = 18, RUNS = 2, PLANS = 4,
    STATE = 16368, WORK = 16386, WORK_SIZE = 192, IN_STATE = 16578, EDGE = 16596,
    IN_ROW = 16598, OPEN = 16602, OUT_ROW = 16604, RANK = 16608, END = 16609,
    BANK = 65536, BANK_SIZE = 32
};

/* The cells of a peer: 4 cells of the span, sub, 4 cells of the mesh, over, seed_a, seed_b. */
static const unsigned sizes[CELLS] = {2, 2, 2, 2, 1, 1, 1, 1, 1, 1, 2, 2};

typedef struct {
    const char *name;
    unsigned start[PEERS][CELLS];
    unsigned rows[STEPS][2];
    unsigned ranks[STEPS];
    unsigned end[PEERS][CELLS];
} Run;

typedef struct {
    unsigned from, to, edge;
} Step;

typedef struct {
    const char *name;
    Step steps[STEPS];
    int exchanged;
} Plan;

static const Run runs[RUNS] = {
    {"equal",
     {{1, 0, 0, 1, 1, 2, 2, 2, 2, 0, 1, 1},
      {0, 0, 0, 0, 1, 2, 2, 2, 2, 0, 1, 1},
      {0, 0, 0, 0, 1, 2, 2, 2, 2, 0, 1, 1},
      {0, 0, 0, 0, 1, 2, 2, 2, 2, 0, 1, 1}},
     {{173, 230}, {216, 202}, {173, 230}, {173, 230}},
     {1, 1, 1, 2},
     {{1, 0, 0, 1, 1, 2, 2, 2, 2, 0, 851, 3720},
      {1, 138, 0, 0, 1, 2, 2, 2, 2, 0, 2961, 3180},
      {1, 138, 0, 0, 1, 2, 2, 2, 2, 0, 2961, 3180},
      {1, 0, 0, 1, 1, 2, 2, 2, 2, 0, 1, 1}}},
    {"seeds",
     {{1, 0, 0, 1, 1, 2, 2, 2, 2, 0, 1, 2},
      {0, 0, 0, 0, 1, 2, 2, 2, 2, 0, 2, 3},
      {0, 0, 0, 0, 1, 2, 2, 2, 2, 0, 3, 4},
      {0, 0, 0, 0, 1, 2, 2, 2, 2, 0, 4, 5}},
     {{135, 127}, {22, 165}, {49, 48}, {220, 226}},
     {1, 1, 1, 2},
     {{1, 0, 0, 1, 1, 2, 2, 2, 2, 0, 851, 2398},
      {1, 237, 0, 0, 1, 2, 2, 2, 2, 0, 1619, 918},
      {1, 237, 0, 0, 1, 2, 2, 2, 2, 0, 277, 3878},
      {1, 0, 0, 1, 1, 2, 2, 2, 2, 0, 4, 5}}}};

static const Plan plans[PLANS] = {
    {"good", {{0, 1, 0}, {0, 3, 3}, {1, 2, 1}, {2, 3, 2}}, 0},
    {"peer", {{0, 1, 0}, {0, 3, 3}, {1, 2, 1}, {2, 1, 1}}, 0},
    {"order", {{0, 3, 3}, {0, 1, 0}, {1, 2, 1}, {2, 3, 2}}, 0},
    {"banks", {{0, 1, 0}, {0, 3, 3}, {1, 2, 1}, {2, 3, 2}}, 1}};

static unsigned bank(unsigned peer)
{
    return BANK + BANK_SIZE * peer;
}

static void copy(unsigned to, unsigned from, unsigned size)
{
    printf("copy %u %u %u\n", to, from, size);
}

/* The working memory of the peer has no zeros before a call. */
static void call(const char *entry)
{
    printf("fill %u %u 85\ncall %s\n", WORK, WORK_SIZE, entry);
}

static void test(const Run *run, const char *name)
{
    unsigned i, c, at;
    printf("test %s\n", name);
    for (i = 0; i < PEERS; i++)
        for (c = 0, at = bank(i); c < CELLS; at += sizes[c], c++)
            printf("poke %u %u %u\n", at, sizes[c], run->start[i][c]);
}

/* The row and the rank of each step are read only if `loud` is not 0. */
static void steps(const Plan *plan, int loud)
{
    unsigned i;
    for (i = 0; i < STEPS; i++) {
        const Step *s = &plan->steps[i];
        copy(STATE, bank(s->from), BYTES);
        call("send");
        copy(bank(s->from), STATE, BYTES);
        if (loud)
            printf("peek %u 4\n", OUT_ROW);
        copy(IN_ROW, OUT_ROW, 4);
        copy(STATE, bank(s->to), BYTES);
        call("receive");
        copy(bank(s->to), STATE, BYTES);
        if (loud)
            printf("peek %u 1\n", RANK);
    }
    if (plan->exchanged) {
        copy(bank(PEERS), bank(1), BYTES);
        copy(bank(1), bank(2), BYTES);
        copy(bank(2), bank(PEERS), BYTES);
    }
}

static void peek_state(unsigned at)
{
    printf("peek %u 4\npeek %u 4\npeek %u 4\npeek %u 4\npeek %u 2\n", at, at + 4, at + 8, at + 12, at + 16);
}

/* The numbers that peek_state reads. */
static void want_state(const unsigned *cells)
{
    unsigned char bytes[BYTES + 2] = {0};
    unsigned c, i, at = 0;
    for (c = 0; c < CELLS; at += sizes[c], c++) {
        bytes[at] = (unsigned char)(cells[c] & 255);
        if (sizes[c] == 2)
            bytes[at + 1] = (unsigned char)(cells[c] >> 8);
    }
    for (i = 0; i < BYTES; i += 4)
        printf(" %lu", bytes[i] + 256ul * bytes[i + 1] + 65536ul * bytes[i + 2] + 16777216ul * bytes[i + 3]);
}

/* `begin` for two peers. */
static void begins(const Run *run, const char *name, unsigned first)
{
    unsigned i;
    test(run, name);
    for (i = first; i < first + 2; i++) {
        copy(IN_STATE, bank(i), BYTES);
        printf("fill %u %u 85\n", STATE, BYTES);
        call("begin");
        peek_state(STATE);
    }
    printf("want");
    for (i = first; i < first + 2; i++) {
        printf(" 0");
        want_state(run->start[i]);
    }
    printf("\n");
}

/* Each edge of the run is open for its two peers at the start. */
static void opens(const Run *run, const Plan *plan)
{
    unsigned i;
    test(run, "open");
    for (i = 0; i < 2 * STEPS; i++) {
        const Step *s = &plan->steps[i / 2];
        copy(STATE, bank(i % 2 == 0 ? s->from : s->to), BYTES);
        printf("poke %u 1 %u\n", EDGE, s->edge);
        call("ready");
        printf("peek %u 1\n", OPEN);
    }
    printf("want 0 1 0 1 0 1 0 1 0 1 0 1 0 1 0 1\n");
}

static void frames(const Run *run, const Plan *plan)
{
    unsigned i;
    test(run, "frames");
    steps(plan, 1);
    printf("want");
    for (i = 0; i < STEPS; i++)
        printf(" 0 %lu 0 %u", run->rows[i][0] + 65536ul * run->rows[i][1], run->ranks[i]);
    printf("\n");
}

static void ends(const Run *run, const Plan *plan)
{
    static const char *const names[PEERS] = {"peer_0", "peer_1", "peer_2", "peer_3"};
    unsigned i;
    for (i = 0; i < PEERS; i++) {
        test(run, names[i]);
        steps(plan, 0);
        peek_state(bank(i));
        printf("want 0 0 0 0 0 0 0 0");
        want_state(run->end[i]);
        printf("\n");
    }
}

int main(int argc, char **argv)
{
    unsigned r = 0, p = 0;
    if (argc == 3) {
        while (r < RUNS && strcmp(argv[1], runs[r].name) != 0)
            r++;
        while (p < PLANS && strcmp(argv[2], plans[p].name) != 0)
            p++;
    }
    if (argc != 3 || r == RUNS || p == PLANS) {
        fprintf(stderr, "usage: run_calls equal|seeds good|peer|order|banks\n");
        return 2;
    }
    printf("# Made by run_calls.c: %s %s.\npages 2\n", runs[r].name, plans[p].name);
    printf("end %u\nbank %u %u\n", END, BANK, BANK_SIZE * (PEERS + 1));
    begins(&runs[r], "begin_0_1", 0);
    begins(&runs[r], "begin_2_3", 2);
    opens(&runs[r], &plans[p]);
    frames(&runs[r], &plans[p]);
    ends(&runs[r], &plans[p]);
    return fflush(stdout) == 0 ? 0 : 1;
}
