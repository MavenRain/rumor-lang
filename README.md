# rumor-lang

Rumor is a language design for gossip networks that send coded packets. A
program gives its peers, their topology and their topics. The goal is a
checker that refuses each program that could fail at run time, and a
compiler that writes one artifact for each peer: a WASM module, a Solo5
unikernel or a microcontroller image.

**S3 adds finite types and quotients to the checker.** TinyCC builds
`langc`. It parses the [syntax](docs/SYNTAX.md) and prints one canonical
form. `langc check` checks universes, dependent functions, `let`, the
interval, paths, checked monoid tables and their twists, and the quotients
of cells and of cocells. The finite types `Fin n`, `Option A`, `List n A`,
`Set n A`, `Map n K V` and some others are built in. The checker accepts
`transport` and `hcomp` only in a small fragment, and `trunc` only at the
level -1. It refuses a part of the language from a later slice with
`NOT_YET`. There is no coder or network yet.

**S4 is not complete.** Units A and B are done. `langc hash FILE` prints
the SHA3-256 content hash and type hash of each item, and `langc check`
loads imports of files. The [store text](docs/STORE.md) gives the rules.
The database, typing reuse, contracts, `update`, `rename`, the queries and
`export` are open.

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
path.

```text
make check TCC=tcc
build/langc --version
build/langc fmt test/s1/gossip.rumor
build/langc check --json test/s2/lattice.rumor
build/langc check --json test/s3/set-table.rumor
build/langc hash test/s4/sets.rumor
build/langc check --json test/s4/import/all.rumor
build/langc check --json test/s4/import/module.rumor
```

The gate prints one `gate: ok` line for each of s0, s1, s2, s3 and s4. The
version line is `rumor-lang 0.1.0 (S3 checker)`. The checker accepts the
laws in `lattice.rumor` and the 9 laws about sets and maps in
`set-table.rumor`. The command `hash` prints one line for each item. The
checker accepts `all.rumor`, which imports a file. The last command gives
`NOT_YET` and exit 1, because imports from the store are open.

## Design and limits

Read the [request](docs/USER-ASK.md), [design](docs/DESIGN.md) and
[plan and gates](docs/PLAN.md). [AGENTS.md](AGENTS.md) gives the change
rules. The open owner decisions are in design section 14.

## Licence and funding

Choose [MIT](LICENSE-MIT) or [Apache-2.0](LICENSE-APACHE).

This work is open infrastructure for agents that need verifiable correctness. Sponsor it at https://github.com/sponsors/MavenRain.
