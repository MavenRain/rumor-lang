# Working on rumor-lang

Rumor targets gossip networks that send coded packets. See the
[README](README.md) for the task table and funding link. Treat the
[request](docs/USER-ASK.md) as final. Read the
[design](docs/DESIGN.md) and the current slice of the
[plan](docs/PLAN.md) before a change.

## Interface (S3 to S7)

- `build/langc --version` prints `rumor-lang 0.1.0 (S7 gossip)`.
- `build/langc check --json FILE` writes one `rumor-check-v1` line. An
  empty file or a file with only comments passes with zero counts. The
  checker stops at the first refusal. `counts.typed` is the number of
  accepted definitions and laws. An accepted `law` also adds one to
  `counts.laws_discharged`.
- `NOT_YET` marks a part of the language that a later slice adds.
  `CHECK_FUEL`, `POLY_LIMIT`, `TRANSPORT_FILL` and `HCOMP_FILL` are limits
  of the checker. They do not mean that a law is false.
- `build/langc fmt FILE` prints the canonical form. `build/langc fmt
  --check FILE` gives `FMT_DIFF` and exit 1 on a difference.
- Exit 0 is success, 1 is a refusal and 2 is an IO or usage fault. The
  grammar, the checker rules, the limits and the codes are in
  [SYNTAX.md](docs/SYNTAX.md).
- S3 checks finite types, quotients, `select` and `trunc -1`. Other
  truncation levels give `NOT_YET`. A `contract` is checked as a `law`.
- In a term, a string literal must fit both the 256-byte limit and the
  capacity of `Bytes n`. Each escape counts as one byte. Without an
  expected type, the checker sets `n` to the decoded length.
- In `box (grid e) m`, a numeral `n` means `n / 2^e` and must fit `m`
  before reduction. A box on a power holds vectors and has no scalar
  numerals. Use `table`, `nth`, `concat` and `pick` for vector operations.
  A `select` at an expected `Path` checks one proof per index.
- [Numbers modulo p](docs/SYNTAX.md#numbers-modulo-p) have the type
  `carrier (mod p)` for an odd prime `p`. `residue p x` maps a number of a
  box to them. `index x` gives one of them as an element of `Fin p`.
- A [cut quotient](docs/SYNTAX.md#cut-quotients) holds histories. Use
  `empty`, `push`, `append`, `repeat`, `widen` and `fold` for them. The
  name of an item can have dots, such as `packet.join`.
- A [size family](docs/SYNTAX.md#size-families), such as
  `def F (n : Size) : Type := Fin n`, is checked for each use with the
  numbers of that use. A law with size parameters is proved only at those
  sizes and does not count in `laws_discharged`. `counts.families` is the
  number of size families. `counts.families_unused` is the number of those
  without an accepted use. `add` and `update` store a size family also
  without a use, so a stored law with size parameters is not a proof for all
  sizes.
- The packet model is `std/packet.rumor` (42 items). Import it by its path.
- `build/langc hash FILE` prints `HASH TYPEHASH NAME` for each item of an
  accepted file. `check` and `hash` load imports of files. A diagnostic in
  an imported file has a `file` field. [STORE.md](docs/STORE.md) gives the
  rules.
- `build/langc [--db DB] add FILE` checks FILE and adds its items to the
  store. It writes one `rumor-add-v1` line. The default DB is `rumor.db`
  in the working folder. `check` and `hash` also take `--db DB`, for
  imports from the store.
- `build/langc [--db DB] update FILE` gives the names of changed items their
  new definitions and checks each affected caller again. `rename
  MODULE.OLD NEW`, `query FORM ARG` and `export DIR` also take `--db DB`.
  A typing result is used again only in the same run.
- The coding modules are `coding`, `received`, `settle`, `settle_4`,
  `settle_bytes`, `settle_primes`, `settle_primes_4`, `decode_program`,
  `decode_program_4`, `packet_mode`, `packet_residue` and `span_type` in
  `std/`. They work with numbers modulo 257. Only `settle_primes` and
  `settle_primes_4` take rows of whole numbers, and they work modulo 257
  and a second prime, 263 or 4093. Import each one by its path.
- The gossip modules are `length`, `draw`, `gossip`, `each`, `graph`,
  `peers` and `run` in `std/`. They are for the mode `decode`. `topology`
  and `peer` stay reserved words: use the types `Topology` and `Peer`.
- The queries `topology`, `width`, `memory` and `frames` read a topic or a
  graph from the store. An item of another type gives `QUERY_TYPE`.
- No program sends packets on a real network yet. The
  [gaps of S7](docs/PLAN.md#gaps-of-s7) are in the plan.

## Gate

Run `make check TCC=tcc`. Require exit 0, `s0 gate: ok`, `s1 gate: ok`,
`s2 gate: ok`, `s3 gate: ok`, `s4 gate: ok`, `s5 gate: ok`, `s6 mod: ok`,
`s6 store: ok`, `s6 coding: ok`, `s7 gossip: ok` and a line such as
`s8 wasm: ok` for each of the 18 targets of S8. Start the last run before a
change is accepted from a clean build, because `make` compares only file
times.
The gate builds C99 with TinyCC and `-Wall -Werror`.
Each fixture pairs an input with its expected output. The parser
accepts a `.rumor` file and refuses a `.bad` file. In `test/s2/`,
`test/s3/`, `test/s5/strings/term/`, `test/s5/quot/`, `test/s5/packet/`
and `test/s6/mod/`, a `.stderr` file beside a `.rumor` file means the
checker must refuse it. In S3 and S5, a case with a `.fmt` file tests
only formatting.
`s5` runs `s5-quot`, which checks grids, powers, boxes, scalar and vector
arithmetic, and proofs by cases. Run `make s5-quot TCC=tcc` to check just
those fixtures. `s5` also runs `s5-packet`: the packet module, 91 laws in
`laws.rumor`, 5 laws in `big.rumor` and 26 programs that must be refused.
Run `make s6-mod TCC=tcc` to check just the cases of numbers modulo `p` in
`test/s6/mod/`. There, each line of `accepted.cases` has the number of
laws, `|` and a program. Each line of `refused.cases` has a program, `|`
and the expected refusal. In a program, `\n` is a new line.
Run `make s6-store TCC=tcc` to check `add`, `query`, `export`, `rename` and
`update` with numbers modulo `p`. The files are in `test/s6/store/`.
Run `make s6-coding TCC=tcc` to check the laws of the coding modules in
`test/s6/coding/`. There, `laws.expected` has the number of laws of each
program. Each line of a `refused-GROUP.cases` file has a name, `|`, the
exact error, `|` and a program with a false law. `refused.expected` has the
number of cases of each group.
Run `make s7-gossip TCC=tcc` to check the gossip model. The laws and the
refused programs are in `test/s7/gossip/`, in the form of
`test/s6/coding/`, and the queries are in `test/s7/query/`. This target also
compares the six hashes in `src/gossip.h` with the items in
`std/graph.rumor` and `std/gossip.rumor`. If a change of these files gives an
item a new hash, write the new hash into the header.
The import cases of size families are in `test/s5/import/`.
In `test/s4/`, a `.hashes` file has the expected output of `langc hash`.
The import cases are in `test/s4/import/`. A `.stderr` file there also
means a refusal.
The C test in `test/s2/recheck.c` checks the counts on two
calls with the same parsed file, both for success and for refusal.

## Changes

- Give each operation one canonical spelling.
- Follow the [slice rules](docs/PLAN.md) for work and handoffs. Use
  Errand for scripts. Check the laws before the implementation. Use
  TinyCC for the C99 host and C tests.
- Write the law or expected output first. See the intended refusal. Then
  implement the change and run the gate again. Never relax the law.
- Use the most precise type for `Path` and the exact family for `PathP`.
  Keep related observations in one outer `Path` when the inputs agree.
- `Path` means equality. A coded packet is a function on the rational
  segment, not a `Path`. Read design section 5 before you change either.
- Cover each new diagnostic with a fixture and expected output.
- Use plain ASCII and simple English. Remove trailing white space. Leave
  the verbatim request alone. Keep local paths out of the repository.
- Gates use this machine only. Public peers, real boards and Linux
  machines belong to the owner.
- Use the defaults in design section 14 until the owner rules. Record a
  new owner decision in the docs first. Keep zero knowledge in S12 and
  S13.
- Under `o[...]`, stage the work and do not commit. Only an explicit
  `oo[...]` requests review with ctxcat-review and Parley, fixes, a
  signed-off commit and a push to the origin. The origin is public, so
  each push is public at once.
- Wait for an explicit instruction before registry submission,
  deployment, payment setup or a campaign.

## Funding

This work is open infrastructure for agents that need verifiable correctness. Sponsor it at https://github.com/sponsors/MavenRain.
