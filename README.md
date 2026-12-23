# rumor-lang

Rumor is a language design for gossip networks that send coded packets. A
program gives its peers, their topology and their topics. The goal is a
checker that refuses each program that could fail at run time, and a
compiler that writes one artifact for each peer: a WASM module, a Solo5
unikernel or a microcontroller image.

**S2 adds a checker to the parser and the formatter.** TinyCC builds
`langc`. It parses the [syntax](docs/SYNTAX.md) and prints one canonical
form. `langc check` checks universes, dependent functions, `let`, the
interval and paths. It accepts `transport` and `hcomp` only in a finite
fragment. It refuses a part of the language from a later slice with
`NOT_YET`. There is no coder or network yet.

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

## Build and try S2

Run these commands from the repository root with TinyCC on the search
path.

```text
make check TCC=tcc
build/langc --version
build/langc fmt test/s1/gossip.rumor
build/langc check --json test/s2/lattice.rumor
build/langc check --json test/s1/gossip.rumor
```

The gate prints `s0 gate: ok`, `s1 gate: ok` and `s2 gate: ok`. The
version line is `rumor-lang 0.1.0 (S2 checker)`. The checker accepts the
laws in `lattice.rumor`. The last command gives `NOT_YET` and exit 1,
because S4 adds imports.

## Design and limits

Read the [request](docs/USER-ASK.md), [design](docs/DESIGN.md) and
[plan and gates](docs/PLAN.md). [AGENTS.md](AGENTS.md) gives the change
rules. The open owner decisions are in design section 14.

## Licence and funding

Choose [MIT](LICENSE-MIT) or [Apache-2.0](LICENSE-APACHE).

This work is open infrastructure for agents that need verifiable correctness. Sponsor it at https://github.com/sponsors/MavenRain.
