/* A test tool, not trusted code: the ports of a scheduler cell. This file takes the
   place of src/build/ports.c, so that `show` can lower an entry with the type Turn.
   It has the text of src/build/ports.c under other names, and only the rows of the
   scheduler of its own. The state has the last answer of the scheduler and then its
   own state. */
#include "build/lower.h"
#include "turn_hash.h"

#define entry_shape peer_entry_shape
#define entry_hash peer_entry_hash
#define state_objects peer_state_objects
#define begin_objects peer_begin_objects
#define port_object peer_port_object
#include "build/ports.c"
#undef entry_shape
#undef entry_hash
#undef state_objects
#undef begin_objects
#undef port_object

/* A Sum or an Option is one cell for its tag and then the cells of its parts. So the
   4 tags of Ask, the 5 tags of an optional Kind with its age, and the 4 tags of Spot
   with its landing are cells of their own. */
enum { HELD_PARTS = 38, REPLY_PARTS = 3 };
static const char *const held_names[HELD_PARTS] = {
    "ask_1", "ask_2", "ask_3", "ask_4", "peer", "edge", "back", "row",
    "has_kind", "kind_1", "kind_2", "kind_3", "kind_4", "kind_age",
    "clock", "spot_1", "spot_land", "spot_2", "spot_3", "spot_4",
    "has_1", "age_1", "edge_1", "back_1", "row_1",
    "has_2", "age_2", "edge_2", "back_2", "row_2",
    "has_3", "age_3", "edge_3", "back_3", "row_3",
    "seed_a", "seed_b", "was_ready"
};
static const char *const reply_names[REPLY_PARTS] = {"reply_ready", "reply_row", "reply_rank"};

/* Only the first one is in use. */
const EntryShape entry_shape[ENTRY_SHAPES] = {
    {WANT_READY, "advance", "reply", "done", 0, 0, 1 + HELD_PARTS},
    {WANT_SEND, "send", NULL, "sent", 0, 0, 1},
    {WANT_RECEIVE, "receive", NULL, "rank", 0, 0, 1}
};

const char *entry_hash(unsigned want)
{
    return want == WANT_READY ? TURN_HASH : "";
}

int state_objects(Lowering *l, Value *held, Slice *out)
{
    Cells cells;
    if (!cells_of(l->k, held, &cells, l->no))
        return 0;
    if (cells.count != HELD_PARTS)
        return refuse_port(l, "state", cells.count, HELD_PARTS);
    return new_objects(l, IR_STATE, &cells, held_names, out);
}

/* The start bytes come from a Rumor term, so there is no `begin`. */
int begin_objects(Lowering *l, Value *held, Slice *out)
{
    (void)held;
    (void)out;
    return refuse_port(l, "begin", 0, 0);
}

/* The input has all parts of the reply. The output is the one of a peer. */
int port_object(Lowering *l, IrKind kind, const char *name, Value *type, unsigned parts, unsigned depth, Slice *out)
{
    Cells cells;
    if (kind != IR_IN)
        return peer_port_object(l, kind, name, type, parts, depth, out);
    if (!cells_of(l->k, type, &cells, l->no))
        return 0;
    if (cells.count != REPLY_PARTS)
        return refuse_port(l, name, cells.count, REPLY_PARTS);
    if (cells.part[0].depth != depth)
        return refuse_port(l, name, cells.part[0].depth, depth);
    return new_objects(l, kind, &cells, reply_names, out);
}
