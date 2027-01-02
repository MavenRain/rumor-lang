# rumor-lang

Rumor is a language design for gossip networks that send coded packets. A
program gives its peers, their topology and their topics. The goal is a
checker that refuses each program that could fail at run time, and a
compiler that writes one artifact for each type of peer: a WASM module, a
Solo5 unikernel or a microcontroller image.

**S3 adds finite types and quotients to the checker.** TinyCC builds
`langc`. It parses the [syntax](docs/SYNTAX.md) and prints one canonical
form. `langc check` checks universes, dependent functions, `let`, the
interval, paths, checked monoid tables and their twists, and the quotients
of cells and of cocells. The finite types `Fin n`, `Option A`, `List n A`,
`Set n A`, `Map n K V` and some others are built in. The checker accepts
`transport` and `hcomp` only in a small fragment, and `trunc` only at the
level -1. It refuses a part of the language from a later slice with
`NOT_YET`.

**S4 adds hashes, imports and a store.** `langc hash FILE` prints the
SHA3-256 content hash and type hash of each item. `langc add FILE` adds the
items to an SQLite store, and a file can import items from it. `langc update
FILE` gives the names of changed items their new definitions, and checks each
affected caller again. `langc rename MODULE.OLD NEW` changes the name of an
item, and `langc query FORM ARG` reads the store. `langc export DIR` writes
the modules of the store to source files. The checker uses a typing result
again only in the same run. The [store text](docs/STORE.md) gives the rules.

**S5 adds string literals, bounded numbers, vectors, histories, size
families and a packet module.** In a term, `"Hi\n"` has three bytes. It
fits `Bytes 3` or any larger capacity. Each literal can hold at most
256 bytes after decoding escapes. In `box (grid 2) 6`, the numeral `6`
means `6 / 4`. On a grid, `times` adds two numbers, `repeat` multiplies
two numbers, `minus` changes the sign and `widen` keeps the value in a box
that can hold the entire source range.

A value of `box (power 4 (grid 2)) 6` is a vector of four such numbers.
Use `table` to build a vector, `nth` to read one entry, `concat` to join
two vectors and `pick` to take a slice in either direction. On vectors,
`one` gives zeros, `times` adds and `repeat` scales by a number. A proof
about a variable index can use `select` to check each case.

A [cut quotient](docs/SYNTAX.md#cut-quotients) is a type of histories
with a bounded total. `empty` has no events, `push` adds an event,
`append` joins two histories and `repeat` repeats one. `widen` gives a
larger bound and `fold` gives the total. Two histories of one type are
equal if their totals are equal.

The name of an item can have dots, such as `packet.join`. A
[size family](docs/SYNTAX.md#size-families), such as
`def F (n : Size) : Type := Fin n`, has size parameters. The checker
checks its body for each use, with the numbers of that use. A law with
size parameters is proved only at the sizes that a use gives.

The module [std/packet.rumor](std/packet.rumor) has the packet model. A
program imports it by its path. `add` puts size families into the store,
and `update` replaces them. These commands do not check them for all
sizes. See the [store text](docs/STORE.md#size-families).

**S7 adds the gossip model for the mode `decode`.** The module
[std/gossip.rumor](std/gossip.rumor) has topics,
[std/graph.rumor](std/graph.rumor) has graphs of peers and their checks,
[std/peers.rumor](std/peers.rumor) has peers and mesh control, and
[std/run.rumor](std/run.rumor) has a reference run. The checker refuses a
false claim that a graph is accepted, and the code names the fault:
`TOPO_SPLIT`, `TOPO_DEGREE`, `TOPO_LINK` or `FRAME_SMALL`. The queries
`topology`, `width`, `memory` and `frames` read a topic or a graph from the
store. No program sends packets on a real network yet. The plan lists
[the gaps of S7](docs/PLAN.md#gaps-of-s7).

## When to use Rumor

| Task | Fit for the planned language |
| --- | --- |
| Send a set of messages to many peers over a sparse network with loss | Yes. |
| Simulate a gossip topology with a fixed seed before you deploy it | Yes. |
| Run the same peers as WASM modules, unikernels and firmware | Yes. |
| Refuse a topology that leaves a subscriber without a path | Yes. |
| Prove that a relay only combined packets that it received | Yes. |
| Exchange packets with standard libp2p peers | Later. The first versions use an own wire format. |
| Send data between a few peers that all have links to each other | No. Plain gossip costs less. |
| Get guaranteed delivery on a network with loss | No. A missing packet is a typed outcome. |
| Reduce bandwidth with rational coefficients | Not expected. The numbers grow at each recoding. The plan measures this. |
| Write a general network service | No. Use a general language. |

## Build and try

Run these commands from the repository root with TinyCC on the search
path. The build needs the SQLite library and its header `sqlite3.h`. The
tests also need the command line tool `sqlite3`, `wasmtime` 48.0.1 and
`wasm-interp` 1.0.39 of wabt.

```text
make check TCC=tcc
build/langc --version
build/langc fmt test/s1/gossip.rumor
build/langc check --json test/s2/lattice.rumor
build/langc check --json test/s3/set-table.rumor
build/langc hash test/s4/sets.rumor
build/langc check --json test/s4/import/all.rumor
build/langc check --json test/s5/strings/term/escapes.rumor
build/langc check --json test/s5/quot/numeral-bound.rumor
build/langc check --json test/s5/packet/laws.rumor
build/langc --db build/try.db add test/s4/store/base.rumor
build/langc --db build/try.db check --json test/s4/from/module.rumor
build/langc --db build/try.db query name base.two
build/langc --db build/try.db export build/try
build/langc --db build/net.db add test/s7/query/net.rumor
build/langc --db build/net.db query topology net.net
```

The gate prints one `gate: ok` line for each stage from s0 through s5,
and then `s6 mod: ok`, `s6 store: ok`, `s6 coding: ok` and
`s7 gossip: ok`. Each of the 18 targets of S8 in the gate prints a line
such as `s8 wasm: ok`. The version line is `rumor-lang 0.1.0 (S7 gossip)`. The
checker accepts the laws in `lattice.rumor` and the 9 laws about sets and
maps in `set-table.rumor`. The command `hash` prints one line for each item.
The checker accepts `all.rumor`, which imports a file. The six laws in
`escapes.rumor` check the five escapes separately and together.
`numeral-bound.rumor` checks zero and the largest allowed numerator. The
checker accepts the 91 laws about packets in `laws.rumor`.

`make s5-quot TCC=tcc` checks grids, boxes, vector operations and case
splits. See [the syntax guide](docs/SYNTAX.md) for the arithmetic bounds,
the rules for widening and examples of proofs by cases.
`make s5-packet TCC=tcc` checks the packet module, its laws and 26
programs that the checker must refuse. `make s7-gossip TCC=tcc` checks 168
laws and 210 refused programs of the gossip model, and the four queries
about a network.

The command `add` checks `base.rumor` and puts its 3 items in the store
`build/try.db`. It makes the store if there is none. A second run adds
nothing and counts the 3 items as `known`. The next command accepts
`module.rumor`, which imports the module `base` from that store. The
command `query` prints the row of the item `two` of that module. Without
`--db`, the store is `rumor.db` in the working folder. The command `export`
writes the 3 items to `build/try/base.rumor`. It refuses a folder that is
not empty, so a second run gives `EXPORT_FOLDER`. The last two commands put a
graph of four peers in the store `build/net.db` and print one row for each of
its 3 edges. See
[Queries about a network](docs/STORE.md#queries-about-a-network).

## Design and limits

Read the [request](docs/USER-ASK.md), [design](docs/DESIGN.md) and
[plan and gates](docs/PLAN.md). [AGENTS.md](AGENTS.md) gives the change
rules. The open owner decisions are in design section 14.
The [IR text](docs/IR.md) defines the lowering. The command
`langc build --memory BYTES FILE FOLDER` writes one `peer.wasm` and one
`topology.json`. The scheduler of
[target T1](docs/DESIGN.md#81-t1-one-host-process) is `std/sched.rumor`.
`make s8-sched TCC=tcc` checks its laws and runs it with a ring of 4 peers.
`langc build` does not build it, so this run needs two test tools. The IR
text says [what the run shows](docs/IR.md#what-the-target-s8-sched-shows)
and what it does not show. No peer runs in a browser or on a network yet.

## Licence and funding

Choose [MIT](LICENSE-MIT) or [Apache-2.0](LICENSE-APACHE).

This work is open infrastructure for agents that need verifiable correctness. Sponsor it at https://github.com/sponsors/MavenRain.
