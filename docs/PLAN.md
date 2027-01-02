# rumor-lang plan (updated in S7, 2026-12-26)

Read the [request](USER-ASK.md) and the [design](DESIGN.md). S0 is the
seed. S0 to S5 exist. S5 has string literals, grids, powers, boxes and
scalar box numerals. It checks arithmetic on grids and vectors, vector
construction and indexing, and proofs by cases on a `Fin n` variable.
It also has cut quotients, dotted names, size families and the packet
module `std/packet.rumor`. `add` puts size families into the store, and
`update` replaces them. S6 is partial. It has the numbers modulo p,
`residue`, `index`, encode, recode, decode and `Span` for the mode `decode`.
`Span` for the mode `exact` and the check against the integer coding paper
are open. S7 has the gossip model for the mode `decode`: topics, graphs,
peers, mesh control, a seeded `draw`, outcomes, four graph checks and a
reference run. The section [Gaps of S7](#gaps-of-s7) lists what is open.
S8 has a shared IR, a WASM writer and [scheduler tests](IR.md#what-the-target-s8-sched-shows)
for T1. Agreement on the event list of a full run is still open. The rows
after S8 are future work.

## Rules for each slice and handoff

- Use the shell only for `errgrep` or `langc run` and `langc check` on an
  Errand script. No command chains, pipes, substitutions or environment
  prefixes. Put two or more commands in one Errand script.
- Write laws first. For example, use `def lawNAME : Path T LHS RHS := refl`.
  Run `langc check --json` and confirm the intended refusal. Implement
  the behaviour above its law. Check again until it passes. Never weaken
  a law.
- Use the most precise type for `Path` and the exact family for `PathP`.
  Bundle related observations with the same inputs in a compound type
  under one outer `Path`. Keep independent proofs separate. Report any
  primitive the language forces.
- Write expected results before code. Use the Makefile gate in S0 and
  Rumor fixtures as soon as S1 parses them. Keep old gates green. Give
  every new refusal a diagnostic fixture.
- Use TinyCC for the C99 host. Keep text in simple ASCII English with no
  trailing white space or local paths. Leave `USER-ASK.md` verbatim.
- Zero knowledge belongs in the core plan. Keep S12 and S13 in every
  revision. Record incomplete evidence as a gap.
- Gates use only this machine: memory queues, loopback sockets and
  emulators. A public network, a real board or a Linux machine is an
  owner run.
- Report measured results as they are, also when coding costs more than
  plain gossip.
- Close a slice with a green gate. S0 had explicit instructions for a
  signed-off seed and a first push. For later slices wait for the
  owner's `oo[...]` instruction to review with Parley, fix findings,
  sign off the commit and push. Carry the rules into the next prompt.
- The repository is public since 2026-12-22, by order of the owner. Each
  push is therefore public at once. Each other outward action needs an
  owner go. This includes any registry entry, a public peer, deployment,
  payment setup and a campaign.

## Slices

Each gate must exit 0. A refusal fixture passes only when its expected
status, position, code and hint agree.

| Slice | Deliverable | Gate |
| --- | --- | --- |
| S0 | Request, design, plan, README task table, AGENTS.md, licences and TinyCC stub. Public repository with Sponsors enabled. | `make check TCC=tcc` compares version, empty success, one-definition `NOT_YET` and a directory `IO` error. Require `s0 gate: ok`. Check public visibility, sponsor flag, main commit and tree. |
| S1 | Lexer, parser, grammar, canonical `fmt`, `fmt --check`, four import forms and `counts.parsed`. Reserve `topology` and `peer`, and `prove` for S13. S7 keeps the first two reserved and has library types instead. | Check all syntax forms, comments, order, depth and size limits. Print valid files twice and compare bytes. Refuse nonempty parsed input until S2. |
| S2 | Kernel core: universes, Pi, normalisation by evaluation, definitional equality, Dedekind interval, Path, PathP, transport and hcomp on the finite fragment. | Check computation and boundary laws, exact `laws_discharged`, type refusals and `CHECK_FUEL`. |
| S3 | F1: cell and cocell signatures, finite monoids, Tw(M), defined Tw(2), fold, observe, symbolic counts, built-in finite types and `trunc -1` on finite types. | Check both context actions, idempotence and commutation in `Set`, the last-wins monoid, Sigma into a proposition, counts and finiteness refusals. |
| S4 | SQLite store, SHA3-256 DAG, modules, import resolution, `add`, `update`, `rename`, `export`, queries, contracts and atomic update. | Measure typing reuse and one-row rename. Check cycles, ambiguity, the affected preview, changed bodies with stable types and rollback of every table on a failed obligation. |
| S5 | Packet model: `Dyadic`, `Node`, `Coeff`, `Row`, `Packet`, `native`, `combine`, `join`, `flip`, `src`, `tgt`, `Ends`, the width bound W and string literals. | Laws L1 to L5 count in `laws_discharged`. L11 is a property of the trusted typing rules: closed laws at the bound count, and fixtures at the bound + 1 must be refused. Domain checks D1 to D3. |
| S6 | Coding: `Gen`, encode, recode, `Span`, `residue`, decode, and the topic modes `exact` and `decode`. Begin with the integer coding paper of design section 16. `Span` for `exact` is the span modulo each of 14 primes ([design section 3.5](DESIGN.md#35-network-values-as-quotients)). | Laws L6 to L9. For `Span` in the mode `exact`: L7 and L8 on given rows, and witness laws for open rows (this part is not met yet). The stronger law for each row is planned for S22. Domain checks D4, D5 and the S6 part of D6. S21 completes D6. The rows of each constant packet agree with an independent classical RLNC over F_p. |
| S7 | Gossip model: `Topic`, `Topology`, `Peer` cells, mesh control, seeded `draw`, outcomes, topology checks and the reference semantics. | Laws L10 and L12 on ring, grid, star and full graphs, for the mode `decode` with 2 and 4 messages ([gaps](#gaps-of-s7)). The query forms `topology`, `width`, `memory` and `frames`. Fixtures for `TOPO_SPLIT`, `TOPO_DEGREE`, `TOPO_LINK` and `FRAME_SMALL`. A match without an arm is refused. |
| S8 | Shared IR, WASM writer and target T1 (one host process) with loss and delay by seed. Measurement report `docs/MEASURE.md`. | Law L14 on T1 (this part is [not met yet](IR.md#what-the-target-s8-sched-shows)). Equal seeds give equal runs. Count bytes, rounds and decode success for plain gossip, classical RLNC, `decode` and `exact` on four topologies with loss 0, 5 and 20 percent. |
| S9 | Own wire format and target T2 (WASI runtime, one process for each peer, loopback TCP). | Law L13 and altered frames. The S7 programs reach the T1 results for a run without loss. A stopped peer gives `PeerGone`. |
| S10 | Target T3 (browser tabs, WebRTC data channels, own glue). Begin with the WebRTC limits. | Two and four tabs on this machine decode one generation. A closed tab gives `PeerGone`. |
| S11 | Target T4 (Solo5 images, own bounded network stack, simulated tender). Begin with one pinned Solo5 release. | The S9 cases on the simulated tender. State table of the TCP part. The owner runs the `spt` or `hvt` gate on Linux. A mixed network of T2 and T4 peers decodes. |
| S12 | Zero knowledge 1. Begin with a literature and source check. Implement the proof field, hashes, Merkle commitments, transcript and zero-knowledge FRI in C99. | Record sources, parameters and assumptions. Cross-check vectors and reject altered commitments and invalid openings. Review masking and the BCS hypotheses in the QROM. |
| S13 | Zero knowledge 2. AIR for the source and relay statements, range checks for W, `--prove`, `verify`, proof chains and a size table. | Reject a row outside the span, a coefficient outside its bound, a wrong input set and a replayed proof. Two witnesses with one statement give equal trace shape. |
| S14 | Target T5 (firmware): RV32IM writer from the shared IR, serial link, static memory report. Radio driver interface. | Run the S7 programs in QEMU and compare with T1. `MEM_OVER` fixture. The owner runs one real board. |
| S15 | libp2p 1 on T2: protocol negotiation, Noise, stream multiplexing, peer identity and protobuf. Begin with the specifications. | Test vectors and altered records. A handshake and an echo with a rust-libp2p or go-libp2p peer on loopback. |
| S16 | libp2p 2: gossipsub messages, message identity, signature policy, seen cache and scoring limits. | A mixed mesh with standard peers on loopback carries recoded packets between Rumor peers. Measure score loss and cache growth at the standard peers. |
| S17 | SKILL.md examples g1 to g5 and TinyCC `langc mcp` stdio tools. | Run each example and replay tool requests and errors. |
| S18 | `docs/TOKENS.md`: equal programs in Rumor, Python and Rust. | Each program passes the same T1 cases. Count with one fixed tokenizer and record its version. |
| S19 | Full Glue and univalence, local truncation, square packets with `fill` and the proposed primitive Tw(2). The exact row form and the wire row form equal by univalence. | Inverse and transport laws. Corner and edge laws of `fill`. Transport L6 across the two row forms. Compare reduction with defined Tw(2). Keep K1 open without a model argument. |
| S20 | Publication: funding files, llms.txt, OpenAPI, a priced x402 route, MCP registry entry, AgentFund milestones and measurement. | Validate metadata locally. Test the 402 price and paid response with fixtures. Record approval per outward action. Measure actual calls and payments only after approved deployment. |
| S21 | Only the defining module can read closed content. Close `DPacket` and the rows of a `DReception`. On a `decode` topic only the library makes a reception, relays, recodes and starts a run. Require reduced forms for `Span`. New trusted code needs the approval of the owner before S21 begins. | Refuse row reads and library-only operations outside the library. Check both program types, the source of the digests and the forms of `Span`. The [S21 checks](#s21-checks-for-closed-content) complete D6. |
| S22 | The span law for each row: L7 and L8 as equal values of `Span` for the mode `exact`, and not only on given rows. Begin with an open row of one column, which goes over the limit for polynomials in S6. Get owner approval before adding trusted code or raising a limit. | Laws for order, a repeated row, one more row and a recoded row, for each row of 8 columns with numbers from -32768 to 32768. Each law has a false partner that the checker refuses. |

## S21 checks for closed content

Decided on 2026-12-26: the owner delegated the choice. This is the scope
of S21:

- On a `decode` topic only the library makes a reception, relays, recodes
  and starts a run.
- The digest function and the signed digests come from the topic.
- The caller supplies source messages and a `DProgram` for two messages
  or a `DProgram_4` for four. Each program gets only the decode outcome.
- `Span` has only reduced forms.

This decides the scope only. New trusted code for S21 needs the approval
of the owner before S21 begins.

Closed rows alone are not enough. In S6 the checker accepts a program
that reads no row and still learns one. The program holds a packet with
the row (1, 5, 25, 40): two coefficients and two symbols. With `dreceive`
and `dreceive_next` it puts a packet of its own beside this packet. Then
it starts a run with `drun_2` and a digest function of its own, which
gives one digest for all messages. It does this for two packets of its
own. The first `decoded` outcome gives the symbols 25 and 40. The second
gives 20 in place of 25, and the difference is the coefficient 5. The
program thus learns the row up to a factor, and here the first
coefficient is 1. Add such a program to the refused cases.

Closing `DPacket` alone leaves two ways to read rows. In S6 a
`DReception` is a plain product. Also, `drun_with` and `drun_4_with` pass
its rows to a settle function supplied by the caller. S21 must hide the
rows in both places. How to do this is open.

Check that `first`, `nth`, `index`, a path, a transport, an import with a
selection, the store and the text of an error do not reveal closed
content. Check that the library can still relay, recode and settle.
For both program types, check that the program receives the decoded
messages, `NotYet` with the rank or `Polluted`. Refuse a caller that
replaces either the digest function or the signed digests of the topic.

Move these accepted S6 programs in `test/s6/coding` to the refused cases.
Check that each fails on the row read it tests. Change the setup if
needed so that a refusal to make a reception or start a run does not
mask the row read. Test those refusals separately.

- `packet_mode_index.rumor` reads a packet row with `drow_at` and `index`.
- `decode_program_leak.rumor` reads a row through `drun_with`.
- `decode_program_4_leak.rumor` reads part of a row through `drun_4_with`.

Move or change every other test outside the library that reads a row.
Keep what each test checks. For example, `decode_program_laws.rumor` has
the law `received_rows`. Check files without laws too. In
`packet_mode_control.rumor`, both `field_path` and `field_symbol` use
`dsrc` to read a row.

Change `decode_program_closed.rumor` too, or move it to the refused
cases. It makes a packet with `dpacket`, recodes it with `drecode_2`,
makes a reception and starts a run. It reads no row, but the rule in
[design section 5.6](DESIGN.md#56-the-classical-case) does not permit
these steps in a program.

The type `Span m` of S6 also has tables that are not reduced. The idea
for S21 is a type that only its own module can make. Then each span comes
from `nothing`, `learn` and `sum`. This idea is not tested. In S21, check
that the library can still build spans with these operations and that
the checker refuses a table that is not reduced where it expects a
`Span`. Until then, make each span from `nothing`
([design section 3.5](DESIGN.md#35-network-values-as-quotients)).

## Domain checks for S5 to S16

- D1: with a constant coefficient, mu of `combine` agrees with the module
  operation at nodes and at points between nodes. With a non-constant
  coefficient it agrees at nodes, and one fixture shows the difference
  between nodes.
- D2: `join p (flip p)` is not a one-node packet, and its class in `Ends`
  is the unit.
- D3: at the largest inputs (c = 1 with h = 5, and c = 127 with h = 4),
  a symbol reaches its bound W and does not pass it, and a coefficient
  reaches c * (r * c)^h. The type for c = 127 and h = 5 is refused with
  `SIZE_LIMIT`.
- D4: encode, two recodings and decode give the generation. With one row
  too few the outcome is `NotYet`.
- D5: one false row gives `Polluted`, never a wrong message.
- D6: a program that observes a rational row on a `decode` topic is
  refused. In S6 the functions of the `exact` packet refuse a packet of
  the mode `decode`, and only remainders modulo p come out of it. With
  `index` a program can put the remainders on a grid. That gives no more
  information. In S6, `DProgram` for two messages and `DProgram_4` for
  four messages get only the outcome of decode. The checker refuses a
  packet reader in place of either program. A program that imports the
  packet module can still read a coded row. S21 refuses that and completes
  D6.
- D7 (S7 to S16): on a split topology the program is refused. After the
  missing edge is added it passes.
- D8 (S9 to S16): a cut link at each step gives an outcome and never a
  trap.

## Gaps of S7

S7 has the gossip model in the modules `length`, `draw`, `gossip`, `each`,
`graph`, `peers` and `run` in `std/`. The gate accepts 168 laws in the 50
files of `test/s7/gossip` and refuses 210 programs. These points are open:

- The model is for the mode `decode`. The mode `exact` has no `Topic`, and
  the mode `exact` of S6 has no `Span`. So S6 stays partial.
- L10 and L12 are checked for `decode` with 2 and 4 messages only. There is
  no law for 8 or more messages, and none for the default of 32.
- L10 for one control step is a law for each peer and each control cell. It
  is checked for 3, 4, 6 and 7 edges, in generation 1. L10 for two runs is
  checked on fixed rows only. There is no law for two runs with open rows.
  For 2 messages the checker refuses two open rows in two orders with
  `POLY_LIMIT`. The laws for two schedules with the same rows compare two
  pairs of schedules, each at one peer. At full rank such a law does not see
  which rows came. The laws `part_2`, `part_4` and `same_part` have a rank
  that is not full, so they see it.
- A row must not change the subscription, the mesh or the seed of a peer.
  The law `rows_keep` says this for one fixed first row and each local
  state. For an open row and an open peer the checker gives `POLY_LIMIT`.
- L12 and the graph checks hold for the graphs in the tests, not for each
  graph. L12 is about sets of names of messages. One law joins these names
  with the rank of a span, in one case. No law does it for each peer, for
  each graph or for `Event`, and no law joins them with the span itself.
  The rounds of L12 read neither the frame cap nor the queue cap nor the
  link kind. So a round also runs on a graph that a review refuses.
- With 4 messages there is one L12 law for each subscriber, and no law for
  all of them together. No `Event` with 4 messages was run.
- An `Event` has one combination of messages. So a run that forwards rows
  without a new combination has no list of events.
- The closed reviews of a graph have six shapes (peers and edges): 4 and 2,
  4 and 3, 4 and 4, 4 and 6, 6 and 7, 8 and 8. There is no closed review for
  another shape, and no review for more than 8 peers or 8 edges. There is
  no function `ring n`.
- A review gives the lowest fault first only with the folds of
  `std/each.rumor`. The proof `Fair` says nothing about the order. That
  `Fair` covers each type of state is an argument on paper, not a law.
- No check reads the queue cap, and a queue cap of 0 is accepted. Loops and
  double edges give no fault. A packet with more than one row has no frame
  check.
- A peer that sends to itself uses a draw. The law `loop_seed` says this for
  one graph and one start seed, not for each graph and each seed.
- The closed reviews, such as `review_4_4`, take the set of subscribers from
  the caller. Their verdict is about that set, not about a run.
- Only `log_run` refuses a bad graph before a run. It has 4 peers, 4 edges
  and 2 messages, and it does not look at the mesh. The inner functions,
  such as `event_by` and `log_by`, stay visible and do no review.
- A crowd takes any `Span 2`, also a table that a program writes by hand.
  Start each peer with `new_peer` and change its span only with
  `publish_2`. No type enforces this.
- That a peer is on after `graft` is a law only from the empty mesh.
- No law says that the numbers of `draw` are well spread. A seed that never
  moves is not refused.
- The program must turn `peerDown` into `peer_gone`. No law says that it
  does.
- The query `memory` gives the queues of each edge. The memory of a whole
  program is not known before S8, and the query says so.
- A query finds an item by the table `names` of the store. If somebody
  changes a row of that table by hand, the name can have the hash of
  another checked item. The query then answers for that other item.
- Later slices: loss and delay (S8), a second check of the header of 44
  bytes (S9), `webrtc` for a WASI peer (S10, refused until then), and hiding
  the source of a packet (S21).

## Owner decisions

The owner decided DECIDE-1 on 2026-12-23. The name is `rumor-lang`.
DECIDE-2 through DECIDE-15 are open. DECIDE-16 through DECIDE-20 give the choices that S5
uses. The owner decided DECIDE-21 through DECIDE-25 on 2026-12-25.

Four more points of DECIDE-22, DECIDE-23 and DECIDE-25 were decided on
2026-12-26: the owner delegated the choice.

- `Span` for the mode `exact` is the span modulo each of the 14 primes in
  [design section 3.5](DESIGN.md#35-network-values-as-quotients). S6 needs
  L7 and L8 on given rows, and witness laws for open rows. The stronger
  law for each row is planned for S22. The library does not have
  this module yet, and the laws are only in trial programs that are not
  in this repository. So this part of the S6 gate is not met.
- Several primes for `settle`: S6 stops at 2 and 4 messages. For 8
  messages there is no module, because the laws for 8 rows that were
  tried did not fit the limits of the checker. No proof excludes 8, and 5
  to 7 were not tried.
- S21 enforces more than closed rows. The section
  [S21 checks](#s21-checks-for-closed-content) gives the scope. New
  trusted code needs the approval of the owner before S21 begins.
- `Span` with only reduced forms is not in S6. It moved to S21.

The check against the integer coding paper of design section 16 is also
still open in S6.

For the open decisions, use the defaults in
[DESIGN.md section 14](DESIGN.md#14-owner-decisions) until the owner
rules. Carry that list, the risks in section 15 and the inputs in
section 16 into every handoff.
