/* The scenes of drive.c: the text of the laws. No value of a run stands here. A made file
   is in build/s8/sched, and its imports start there. `next` is the name of the cell. `last`
   and `place` are the state of the pure side after the call `end`,
   or NULL for a scene with no such law. `cut` is 0, or
   1 + 4 * peer + edge for the closed edge of a peer. */
typedef struct { const char *name, *next, *head, *start, *call, *last, *place; unsigned end, cut; } Scene;

#define HEAD \
    "import \"../../../std/coding.rumor\"\nimport \"../../../std/span_type.rumor\" (learn_2)\nimport \"../../../std/draw.rumor\" (draws_2)\n" \
    "import \"../../../std/packet_mode.rumor\" (mark)\nimport \"../../../std/graph.rumor\"\nimport \"../../../std/peers.rumor\"\n" \
    "import \"../../../std/run.rumor\"\nimport \"../../../std/lossy_run.rumor\"\nimport \"../../../test/s7/gossip/run_scene.rumor\"\n" \
    "import \"../../../test/s8/run/scene.rumor\"\nimport \"../../../test/s8/run/scene_queue.rumor\"\n" \
    "import \"../../../std/sched.rumor\" (Reply, Out, Sched)\nimport \"../../../test/s8/sched/world.rumor\"\n"
#define SLOW_CALL "wide_call learn_2 draws_2 (ring_4 cap_1) slow_5 (three_parts rush rush rush)"

static const Scene scenes[] = {
    {"slow", "slow", HEAD "import \"../../../test/s8/run/chain_5_log.rumor\" (state_5_1)\n", "loop_from 0 (outset (pair 2 10))",
     SLOW_CALL, "state_5_1", "fresh 4", 28, 0},
    {"pass", "pass", HEAD, "loop_from 0 (outset (pair 2 10))",
     "wide_call learn_2 draws_2 (ring_4 cap_2) slow_5 (three_parts straight straight straight)",
     "second (half_by learn_2 draws_2 cap_2 slow_5 (straight 0) (straight 1) (outset (pair 2 10)))", "fresh 2", 14, 0},
    {"shut0", "slow", HEAD, "loop_from 0 (rest_of 4 1 2 scene_shut still_2 (pair 2 10))", SLOW_CALL,
     "second (half_by learn_2 draws_2 cap_1 slow_5 (rush 0) (rush 1) (rest_of 4 1 2 scene_shut still_2 (pair 2 10)))", "fresh 2", 12, 1},
    {"shut3", "slow", HEAD "import \"../../../test/s8/sched/shut.rumor\"\n", "loop_from 0 (rest_of 4 1 2 scene_shut_3 still_2 (pair 2 10))",
     SLOW_CALL, NULL, NULL, 0, 4},
    {"shut2_0", "slow", HEAD "import \"../../../test/s8/sched/shut.rumor\"\n", "loop_from 0 (rest_of 4 1 2 scene_shut_2_0 still_2 (pair 2 10))",
     SLOW_CALL, NULL, NULL, 0, 9},
    {"shut2_1", "slow", HEAD "import \"../../../test/s8/sched/shut.rumor\"\n", "loop_from 0 (rest_of 4 1 2 scene_shut_2_1 still_2 (pair 2 10))",
     SLOW_CALL, NULL, NULL, 0, 10},
    /* Not a run from step 1. The clock starts at place 8: 4 steps, and then the ticks from call 29. */
    {"late", "late", HEAD, "loop_from 8 (outset (pair 2 10))",
     "wide_call learn_2 draws_2 (ring_4 cap_2) slow_3 (three_parts rush rush rush)",
     "second (drain 4 1 2 vacant_2 learn_2 rank_2 (ring_4 cap_2) (second (leg learn_2 draws_2 cap_2 slow_3 rush (outset (pair 2 10)))))",
     "fresh 15", 40, 0}};
