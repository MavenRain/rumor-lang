# Working on rumor-lang

Rumor targets gossip networks that send coded packets. See the
[README](README.md) for the task table and funding link. Treat the
[request](docs/USER-ASK.md) as final. Read the
[design](docs/DESIGN.md) and the current slice of the
[plan](docs/PLAN.md) before a change.

## S1 interface

- `build/langc --version` prints `rumor-lang 0.0.1 (S1 parser)`.
- `build/langc check --json FILE` writes one `rumor-check-v1` line. An
  empty file or a file with only comments passes with zero counts. A
  parsed file with content gives `NOT_YET` and `counts.parsed`.
- `build/langc fmt FILE` prints the canonical form. `build/langc fmt
  --check FILE` gives `FMT_DIFF` and exit 1 on a difference.
- Exit 0 is success, 1 is a refusal and 2 is an IO or usage fault. The
  grammar, the limits and the codes are in [SYNTAX.md](docs/SYNTAX.md).
- There is no kernel, store, coder or network yet. S2 adds the kernel.

## Gate

Run `make check TCC=tcc`. Require exit 0, `s0 gate: ok` and
`s1 gate: ok`. The gate builds C99 with TinyCC and `-Wall -Werror`. Each
test is an input file and an expected-output file. In `test/s1/`, a
`.rumor` file is valid and a `.bad` file is refused by the parser.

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
