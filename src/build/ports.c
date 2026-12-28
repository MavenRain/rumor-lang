/* The types and the objects of the entries, section 8 of docs/IR.md. */
#include <string.h>
#include "lower.h"

/* The hashes of the types in std/entry.rumor. */
#define READY_HASH "729ea081ba85f9da0a9255572f143030251eb69f87ae5a1eae8dbf3648a07f1a"
#define SEND_HASH "b0e07fddb4937a26f14b209c2f4d8a352570abe03071980f1c0410a843354188"
#define RECEIVE_HASH "418ecf6174631df29d6335cbd01f80de4d1020676c33800962b97a22eafa67e7"

const Fault ir_entry = {
    .code = "IR_ENTRY", .message = "this is not an entry of a peer", .hint = "use the types of std/entry.rumor"
};

enum { STATE_PARTS = 6 };
static const char *const state_names[STATE_PARTS] = {"span", "sub", "mesh", "over", "seed_a", "seed_b"};
static const char *const begin_names[STATE_PARTS] = {"begin_span", "begin_sub", "begin_mesh",
                                                     "begin_over", "begin_a", "begin_b"};

const EntryShape entry_shape[ENTRY_SHAPES] = {
    {WANT_READY, "ready", "edge", "answer", 0, 0, 1},
    {WANT_SEND, "send", NULL, "sent", 0, 1, 1 + STATE_PARTS},
    {WANT_RECEIVE, "receive", "row", "rank", 1, 0, 1 + STATE_PARTS}
};

const char *entry_hash(unsigned want)
{
    if (want == WANT_READY)
        return READY_HASH;
    return want == WANT_SEND ? SEND_HASH : RECEIVE_HASH;
}

static int refuse_port(Lowering *l, const char *name, unsigned got, unsigned wanted)
{
    Text t = {name, strlen(name)};
    tree_refuse(l->t, &ir_entry, t, got, wanted);
    return 0;
}

static int peer_objects(Lowering *l, IrKind kind, const char *const *names, Value *peer, Slice *out)
{
    Cells cells;
    if (!cells_of(l->k, peer, &cells, l->no))
        return 0;
    if (cells.count != STATE_PARTS)
        return refuse_port(l, "state", cells.count, STATE_PARTS);
    return new_objects(l, kind, &cells, names, out);
}

int state_objects(Lowering *l, Value *peer, Slice *out)
{
    return peer_objects(l, IR_STATE, state_names, peer, out);
}

int begin_objects(Lowering *l, Value *peer, Slice *out)
{
    return peer_objects(l, IR_IN, begin_names, peer, out);
}

int port_object(Lowering *l, IrKind kind, const char *name, Value *type, unsigned parts, unsigned depth, Slice *out)
{
    Cells cells;
    if (!cells_of(l->k, type, &cells, l->no))
        return 0;
    if (cells.count != parts)
        return refuse_port(l, name, cells.count, parts);
    if (cells.part[0].depth != depth)
        return refuse_port(l, name, cells.part[0].depth, depth);
    cells.count = 1;
    return new_objects(l, kind, &cells, &name, out);
}
