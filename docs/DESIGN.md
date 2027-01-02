# rumor-lang design (draft, updated in S7, 2026-12-26)

The name is `rumor-lang` (NAME in section 14). A rumor spreads by gossip and
each teller retells it. Source files use `.rumor`. This draft states the
intended language. S0 to S5 exist: the parser, the canonical printer, the
kernel, the finite types, the quotients, the hashes, the imports, the store
with its commands, the string literals, the numbers, the vectors, the size
families and the packet module. S6 is partial: the numbers modulo p,
`residue`, `index`, encode, recode, decode and `Span` for the mode `decode`
exist. `Span` for the mode `exact` and the check against the integer coding
paper of section 16 do not exist. S8 is partial: the lowering, the WASM writer
and `langc build` exist. The scheduler of T1 is in `std/sched.rumor`, and
`langc build` does not build it. The rest is
intended. Statements about outside systems come from memory unless section 16 names a source. The slice that uses each one
starts with a check of the source.

## 1. Summary

Rumor is a total, univalent, cubical language for gossip networks that
send coded packets. A packet is a piecewise linear family of rational
combinations of the messages in one generation. A peer is a term of a
cell monad whose cells are the gossipsub operations. The network is a
behaviour of the dual comonad. The guest program gives the topology as a
value, and the compiler checks it.

The checker refuses a program that could fail at run time: a number that
could pass its width, a buffer without a cap, a wait without a deadline,
a match without all arms, a topic whose subscribers are not connected, or
a peer that does not fit in its memory. A condition of the network (loss,
a lost peer, too few packets to decode) is a typed outcome that the
program must handle. It is not a run-time error.

## 2. Requirement map

| R | Request | Section | Slices |
| --- | --- | --- | --- |
| R1 | Refuse each program that could cause a run-time error | 6.6, 7 | S2 to S16 |
| R2 | TinyCC is the host compiler | 8 | S0 on |
| R3 | One type former: finite observational quotients of cell monads and duals | 3 | S3 |
| R4 | Univalent, Dedekind, cubical kernel; Glue, computational paths, local truncation; twisted interval; twisted finite monoids | 4 | S2, S3, S19 |
| R5 | Minimum base types and operations for the pasted denotational design | 5, 6 | S5, S6, S7 |
| R6 | WASM modules that gossip over a guest topology | 8 | S8, S9, S10 |
| R7 | Solo5 unikernels that gossip over a guest topology | 8 | S11 |
| R8 | More targets by multiple choice: microcontroller firmware | 8 | S14 |
| R9 | libp2p wire compatibility after an own format | 8.7 | S15, S16 |
| R10 | One portable file, hash identity, names as metadata, constant-time rename, text as input | 11 | S4 |
| R11 | Update as one checked transaction, typing reuse, all affected obligations, precise diagnostics and queries | 11 | S4 |
| R12 | Agent surface | 12 | S17, S18 |
| R13 | Funding, payment and discovery | 13 | S20 |
| R14 | Owner standing rule: zero knowledge in the core plan | 9 | S12, S13 |

## 3. The one type former (R3)

### 3.1 Parts

A presentation has a finite signature and a monoid. Section 3.3 says which
monoids are allowed.

- `cell {c1 : A1, ...}` gives operations with finite arity types. The
  free monad on the signature gives trees of cells (histories).
- `cocell {o1 : A1 -> B1, ...}` gives observations. The cofree comonad
  gives behaviours that answer them.
- A monoid M and an image map from each cell to M.

`quot (cell S) by M` makes two trees equal when their images in M are
equal. `quot (cocell S) by M` makes two behaviours equal when they give
the same answers up to the depth bound of M. A quotient is a value of the
universe, so a function can take a presentation and give its quotient.

### 3.2 Bidirectional observation

The twisted finite monoid Tw(M) has the pairs (l, r) of M as elements. A
pair acts on m as l m r. Contexts compose on both sides:
(l', r') after (l, r) is (l' l, r r'). For a relay, the left part
observes the past of a packet: the span already known and the recodings
already used. The right part observes its future: which later decodes the
packet can change. A packet inside the known span changes none.

The computational interval is the twisted interval Tw(2). It is not built
in. An S3 test program defines it from the Dedekind interval, and the
checker accepts its laws. S19 asks if a primitive Tw(2) gives better
reduction (DECIDE-2).

### 3.3 Rule F1 (finiteness)

Each presentation has a finite signature and finite arities. Its monoid
is a table with at most 16 elements, or the exact dyadic numbers, or
vectors of them, under addition. With numbers, the type also holds a
bound (`cut M m`), so each type is finite. Equality of quotient elements
is decidable by images. Class counts stay symbolic until a request needs
digits. Each capacity (number width, symbols, generation size, nodes,
recodings, peers) is part of a type. A size is a numeral: a definition
with size parameters is checked again for the numerals of each use. So a
law holds for the sizes that were checked, and not for all sizes.

### 3.4 Finite data types

The checker has these types built in: `Fin n`, `Unit`, `Bool`, `Option A`,
`Sum A B`, `Product A B`, `Sigma A F`, `List n A` (at most n elements),
`Bytes n`, `Word`, `Set n A` and `Map n K V`. They are a stated exception
to the rule that data types come only from `quot` (DECIDE-1). The reason
is a limit of the checker: a checked monoid table has at most 16 elements,
so a quotient cannot give `Bytes 32` or `Fin 1000`. Types that a program
defines come only from `quot`.

`box M m` holds the exact numbers n / 2^e, or vectors of them, with
abs(n) at most m. It is the type of the images of a cut quotient. It also
exists by itself, so in effect it is a second built-in data type
(DECIDE-18). `Packet` and `Ends` are `quot` types in the module
`std/packet.rumor`. The checker has no rule for them. The numbers, the
vectors, the size families, the cut quotient and the dotted names are new
parts of the trusted checker. S6 adds the numbers modulo p, with sum,
product, `residue` and `index` (DECIDE-21). A fault in one of them can make a false law
pass. The rules also refuse each number above the bound of its type (law
L11).

`Set n A` and `Map n K V` have one element `over` for each result above
the capacity n. Functions between finite types are kernel Pi terms. An
h-proposition is `trunc -1 A`.

### 3.5 Network values as quotients

- `Packet`: the observation is the row at each node (section 5.3).
- `Ends`: the coarser quotient that observes only `src` and `tgt`.
- `Span`: cell `learn : Row` over the monoid of subspaces under sum. The
  order and repetition of received packets do not matter. This is the
  answer to the question: which histories can no later decode tell apart?
  The proof for each row is planned for S22.
  In S6, for the mode `decode`, `Span m` of `std/span_type.rumor` is a named
  type and not this quotient. Its value is the reduced form over F_p, with
  `learn_2`, `sum_2`, `inside_2` and the same for 4 and 8 columns. The type
  also has tables that are not reduced, and the checker does not refuse
  them. On those tables L7 is false and a row can be lost, so make each
  span from `nothing`. S21 will require reduced forms (DECIDE-23).
- `Mesh`: cells `graft` and `prune` over a monoid in which the last cell
  for each edge wins.

For the mode `exact`, `Span` has one form of the rows modulo each prime
of a list (DECIDE-23). The list has 14 primes: 727, 733, 739, 743, 751,
757, 761, 769, 773, 787, 797, 809, 811 and 821. The rows have 8 columns
with whole numbers from -32768 to 32768. The library does not have this
module yet. The laws and the example below come from trial programs that
are not in this repository.

The product of the 14 primes is
25423979597611148149079982279430339248433. This is larger than 2^132, the
largest size of a minor of such rows. A minor with n rows and n columns
has size at most (2^15)^n * n^(n/2) (the Hadamard bound). For n up to 8
this is at most 2^120 * 2^12 = 2^132. A Hadamard matrix with 8 rows,
times 2^15, has this size.

A product above this bound is sufficient for rows in this range. Take two
lists of such rows with equal values, and a row of one list that is
outside the rational span of the other. Add this row to the other list. The rational rank becomes
larger by one, so a minor with that number of rows is not 0. At a prime
that does not divide the minor, the rank also becomes larger, so the two
values differ there. The values are equal, so each of the 14 primes
divides the minor, and their product divides it too. But the minor is not
0, and its size is smaller than the product. So there is no such row, and
equal values give equal rational spans. This argument is on paper. No law
in the language states it. It does not cover recoded rows: a combination
of 8 rows can have numbers up to 2^33, and then the bound is larger than
the product.

The converse is false: the value is finer than the rational span. The
rows (727, 0, ..., 0) and (1, 0, ..., 0) have the same rational span.
Modulo 727 the first row is 0 and its form is empty, but the form of the
second row is not empty. So the two values differ. Modulo 733 the two
forms are equal.

The checker accepts these laws for 8 given rows, as paths between values
for all 14 primes. For each law it refuses a false partner.

- L7, order: the given order and the full reverse order give the same
  value. Order is shown for this one pair only.
- L7, repetition: one of the 8 rows, repeated, does not change the value.
  Repetition is shown for this one row only.
- L7, monotone: a combination of the 8 rows does not change the value of
  the span that has one more row. The new row is fixed:
  (0, 0, 0, 0, 1, 0, 0, 0).
- L8: a combination of the 8 rows does not change the value of their span.

The last two laws are for each combination of the 8 rows with 8
coefficients from -32768 to 32768.

Calculated by hand, the 8 rows have rank 5 modulo each of the 14 primes.
So these laws do not test a prime of the list at which the rank becomes
smaller. Only the example with the one row (727, 0, ..., 0) does.

Other trial laws are for open rows. They are the witness laws
`den * A = X B` for the lists of rows A and B: each row of A, times the
number `den`, is a combination of the rows of B with the coefficients X.
The number `den` is given and is not 0: it is 2 in one law and 1 in the
others. With `den` = 0 the equation would say nothing. The laws cover
order, a repeated row, one more row and recoding, for 2 rows
with 3 columns and for 4 rows with 4 columns, with numbers from -255 to
255. They state an inclusion of rational spans, and not that two values
of `Span` are equal.

All this is weaker than L7 and L8 for each row. An open row of one column
already goes over the limit for polynomials: a trial of the law for a
repeated row, modulo 257, gave `POLY_LIMIT`. S6 does not permit a higher
limit or new trusted code. The full statement is a goal for S22.

## 4. Kernel (R4)

- Universes `Type 0 : Type 1 : ...`, Pi, and definitional equality by
  normalisation by evaluation. Each item has a check budget. Exhaustion
  gives `CHECK_FUEL`, never a hang.
- The Dedekind interval I: 0, 1, meet and join, with no primitive
  reversal. Path, PathP, transport and homogeneous composition compute on
  the finite fragment.
- Glue types and univalence: an equivalence of finite types gives a path
  in the universe, and transport along it computes (S19). One use: the
  exact row form and the packed wire row form are equal types, so a law on
  one moves to the other.
- Local truncation `trunc n A` for a finite level n. S3 gives level -1 on
  finite types. S19 gives the rest.
- `law NAME : Path A a b := term` adds one to `laws_discharged` when it
  checks.
- Canonicity and a model for the full kernel are open (risk K1).

## 5. Meaning of a coded packet (R5)

### 5.1 Changes from the pasted design

The request asks for the minimum domain that implements the pasted
design. Five statements in it cannot hold as written. The owner ruled on
the first one. The others follow from that ruling.

| Item | Pasted statement | Problem | This design |
| --- | --- | --- | --- |
| C1 | Coefficients are maps from the cubical interval I to a ring R | A finite field and the Dedekind reals are sets. A path in a set has equal endpoints, so each such packet is constant. I is also a lattice, not a ring. | Coefficients are functions on a segment of rationals (owner ruling). I stays the interval of the kernel, where `Path` means equality. |
| C2 | `combine` takes a coefficient family and gives a packet again | The product of two piecewise linear functions is quadratic on each piece. | A packet is observed at its nodes. `combine` works node by node (5.3). |
| C3 | Packets form an infinity-groupoid under composition | A packet followed by its reverse is not the constant family. | `join` gives a category with reversal. The groupoid laws hold in the quotient `Ends`. |
| C4 | Constant packets are classical RLNC over a finite field | Rationals are not a finite field. | Constant packets reduce to classical RLNC over a prime field F_p by the map `residue` (5.6). GF(2^8) is not reachable this way, because there 2 = 0. |
| C5 | Decode at the endpoints | Correct, but too narrow. | Decode uses the rows at any nodes that together have full rank. |

### 5.2 Base types (the minimum)

- `Dyadic m e`: n / 2^e with n an integer and |n| at most m. Sums and
  products give a larger m and a larger e in the type. There is no
  rounding.
- `Node n`: the n + 1 points 0, 1/n, ..., 1 of the segment. `Node 0` has
  one point.
- `Coeff c n`: a value of size at most c at each node.
- `Gen k s`: a generation of k messages with s symbols of 8 bits each.
- `Row k s m e`: k coefficients and s symbols of type `Dyadic`.
- `Packet g n h`: a row at each node of `Node n`, with h recodings left.

Text, sockets, addresses and clocks are not base types of the guest. They
belong to the runtime of each target.

### 5.3 Semantic domain

For a generation m_1 to m_k, a packet c means a function on the rational
segment from 0 to 1:

```text
mu(c)(t) = sum over j of gamma_j(t) * m_j
```

Each gamma_j is linear between two neighbouring nodes, so its values at
the nodes fix it. The sum above is exact at every t, because
interpolation is linear. The finite quotient is: two packets are equal
when their rows are equal at each node.

mu is a morphism at the nodes. Between two nodes, the meaning of a
combination with a non-constant coefficient is the linear interpolant of
the two node values, not the exact quadratic. With a constant coefficient
the law holds at every t. DECIDE-3 gives the alternative, which is exact
polynomials with a degree that grows by one at each recoding.

### 5.4 Operations

| Operation | Meaning |
| --- | --- |
| `native j` | The constant packet of message j. It has one node. |
| `combine g p q` | p + g * q at each node (DECIDE-5). `add` is `combine 1`. `scale g q` is `combine g zero q`. |
| `join p q` | p and then q on one longer node list. Its type needs a proof of `tgt p = src q`. |
| `flip p` | The nodes in reverse order. |
| `src p`, `tgt p` | The rows at the first and the last node. |
| `fill` | The square between four packets that agree at the corners, by bilinear correction (S19). |

`join` is strictly associative and a one-node packet is its unit, because
a join only appends node lists. `hcomp` on a packet with two sides is
`join (flip u) (join p v)`.

### 5.5 Number width

Let k be the generation size, c the largest coefficient and r the largest
number of packets in one recoding. After the source and h recodings, each
symbol has size at most

```text
W(h) = 255 * k * c * (r * c)^h
```

This is the bound of a symbol. A coefficient has size at most
c * (r * c)^h. A row has one bound in its type, so the type holds W, and
no number can overflow. A bound is at most 2^62 - 1. For k = 32 and
r = 4:

| c | h | W | Bits for each 8-bit symbol, with the sign | Growth |
| --- | --- | --- | --- | --- |
| 1 | 5 | 8355840 | 24 | 3 times |
| 127 | 4 | 69015832156446720 | 57 | 7.125 times |
| 127 | 5 | about 3.5 * 10^19 | refused with `SIZE_LIMIT` | none |

With c = 127 the hop cap is thus at most 4.

Small coefficients are therefore the default: -1, 0 and 1 (DECIDE-4).
Reduction modulo 3 maps a uniform choice from these to a uniform choice
in F_3, and rank over the rationals is at least the rank over F_3. So
decoding over the rationals succeeds at least as often as RLNC over F_3
with the same number of rows.

When h is 0, a relay forwards the packet and does not recode it. Forwarding
does not grow the numbers, so the cap never stops delivery.

### 5.6 The classical case

For an odd prime p, `residue p` maps each dyadic number to F_p. It is a
ring homomorphism, so it maps a packet to n + 1 classical RLNC rows and
keeps `combine`, `join` and the ends.

Decode uses it. For p larger than 255, solve the system in F_p. Each
recovered symbol is exact, because a symbol is between 0 and 255. If the
rank in F_p is too small, exact elimination over the rationals decides.
The S6 functions for rows modulo 257 stop at this prime. At low rank
they give `NotYet` if the rows agree and `Polluted` if they disagree.

For bounded rows of whole numbers, `settle_primes` and `settle_primes_4`
solve the rows modulo two primes. If one prime gives full rank, the
candidate messages must explain the rows modulo both primes and match
the signed digests. The bounds make the row check exact. At low rank
the two primes can disagree with elimination over the rationals in
either direction (DECIDE-22). For this method S6 stops at 2 and 4
messages. No proof excludes 8 messages, and 5 to 7 were not tried.

A topic names its observation, and this sets the cost of the wire:

- `exact` (default): programs can observe rational rows. The numbers grow
  and the recoding cap applies. Section 3.5 gives `Span` for this mode.
- `decode`: the intended observation is the decode outcome. Rank means
  rank in F_p. The decoded messages never tell a packet from its residue,
  so the runtime may send residues. The `NotYet` outcome can differ: the
  rational rank of the same rows can be larger than their rank in F_p.
  The width is fixed and there is no recoding cap. This is classical RLNC
  over F_p (DECIDE-6).
  In S6 the type of a packet has this mode (DECIDE-25). It has g and k and
  no h, and `packet_residue` maps an exact packet to its residue. The type
  refuses the rational rows, but it does not hide the coded rows: `drow_at`
  gives a row over F_p, and `index` gives its remainders from 0 to p - 1.
  For two messages of two bytes each, a program on a `decode` topic has
  type `DProgram A` from `std/decode_program.rumor`. For four messages of
  one byte each, it has type `DProgram_4 A` from `std/decode_program_4.rumor`.
  In both cases the library settles the received packets and passes only
  the outcome to the program. This is `NotYet` with the rank, `Polluted`,
  or the decoded messages. S6 has both types and their laws. The topics
  come in a later slice.
  The rule is that only the library makes a reception, relays, recodes and
  starts a run. S6 does not check this rule. S21 must enforce it
  (DECIDE-25).
  Limit: a program that imports `std/packet_mode.rumor` can still take a
  packet and read a row. It can also recode a packet with `drecode_2` and
  make a packet from its own rows with `dpacket`. A program that is made
  from a packet can hold it. S21 adds a type whose content only its own
  module can read.
  Closed rows alone are not enough. A program that reads no row can put a
  packet of its own beside a packet that it holds, settle with a digest
  function of its own, and learn the hidden row up to a common factor
  from two `decoded` outcomes. In S21 the topic will supply the digest
  function and the signed digests. The caller will supply source messages
  and a `DProgram` for two messages or a `DProgram_4` for four. In either
  case the program will see only the decode outcome.
  See the [S21 checks](PLAN.md#s21-checks-for-closed-content).

### 5.7 What this coding costs

- A packet with n segments holds n + 1 rows. It adds at most n + 1 to the
  rank of a receiver. A non-constant packet therefore gives no more
  information for each row than a constant packet.
- In `exact` mode each row is also wider than a row over F_p.
- An experiment of the owner in 2026-06 found no gain from coding on small
  networks where each peer has a link to each other peer. Sparse networks
  with loss and many hops are the case where a gain is possible.
- S8 measures plain gossip, classical RLNC, `decode` and `exact` on the
  same topologies. The README states the result, also when it is bad.

## 6. Gossip domain (R5)

The program below is the first sketch. The checker does not accept it. S7
adds no syntax: the model is a library in `std/`, for the mode `decode`. There
the sizes are in the types, as in `Topic 1 4 1` and `Topology 4 3`, and there
is no function `ring n`. The file `test/s7/query/net.rumor` has a topic and a
graph that the checker accepts.

```text
import "std/gossip.rumor" (Topic, Topology, Peer, ring, subscribe, relay)

def news : Topic := topic (messages 32) (symbols 1024) (recodings 5) exact

def net : Topology 8 := ring 8 memory

def main : Peer net news Report :=
  bind (subscribe news) (relay (inputs 4) (seconds 30))
```

### 6.1 Topology

`Topology n e` is a finite graph with n peers and e edges. Each edge has a
link kind (`memory`, `tcp`, `webrtc`, `ethernet`, `radio`), a frame cap and
a queue cap. Each direction of an edge has its own queue. So an edge has two
queues, each with the queue cap of the edge. A table `Sites n` gives the
target and the link cap of each peer, and a table `Subs n` says which peers
subscribe. The program builds the graph with ordinary functions. The library
has `ring_4`, `star_4`, `complete_4`, `grid_2_3` and `ring_8`, and the
functions `edges` and `even` for a table of edges. The function `review` has
these checks:

- `TOPO_SPLIT`: the subscribers of a topic are not connected.
- `TOPO_DEGREE`: a peer has more links than its cap.
- `TOPO_LINK`: the two ends of an edge cannot use its link kind, for
  example a browser tab and a unikernel on `webrtc`. A WASI peer on
  `webrtc` is refused until S10 shows that it works.
- `FRAME_SMALL`: a packet does not fit in the frames of an edge.

The mesh changes at run time with `graft` and `prune`, but only inside
this graph.

### 6.2 Operations

Cells of `Peer`: `subscribe`, `unsubscribe`, `publish`, `graft`, `prune`,
`ihave`, `iwant`, `draw` (one random coefficient) and `wait` with a
deadline. Observations of the network: `message`, `peerUp`, `peerDown`
and `tick`.

`ihave` announces the rank and a hash of the known span. `iwant` asks for
fresh combinations. A recoded packet is a new message, because its bytes
differ from the bytes of its inputs.

### 6.3 Denotation

- A topic means its generation.
- `publish t p` adds the rows of p to the dissemination process of t.
- The knowledge of a peer is an element of `Span`. It only grows.
- The control operations have no part in the meaning. Two runs that
  deliver the same rows to a peer give it equal knowledge (law L10).

### 6.4 Randomness

`draw` reads a stream from a seed. In one host process the seed is an
argument, so a run repeats exactly. Other targets take a seed from their
host. Coefficients need spread, not secrecy.

### 6.5 Pollution

A bad peer can send a row that is not in the span of the generation. One
such row can spoil each packet that uses it. The source signs a hash of
each message. A decode that does not match gives `Polluted` (DECIDE-8).
S13 gives stronger evidence by proof. A homomorphic signature for integer
coefficients is known (section 16). It rests on factoring, so it is not
safe against a quantum computer.

### 6.6 Meaning of run-time error

These are errors, and the checker excludes them: a trap, an index out of
range, an overflow, a division by zero, memory or stack exhaustion, an
unbounded wait and an unhandled outcome. These are outcomes, and the
program must handle them: `NotYet rank`, `Polluted`, `LinkDown`,
`PeerGone`, `Late`. A hardware fault and a host that stops a peer are
outside the claim. No program can promise delivery on a network with
loss.

## 7. Laws

| Law | Statement |
| --- | --- |
| L1 | Packets of one topic form a module: `add`, `zero` and `scale` obey the module laws, within the width in the type. |
| L2 | mu of `combine g p q` is mu(p) + g * mu(q) at each node, and at every t when g is constant. S5 checks it for k = 2. |
| L3 | `join` is associative and has units. `flip` reverses a join. |
| L4 | In `Ends`, join, unit and flip obey the groupoid laws. |
| L5 | `combine` distributes over `join` when the parts have equal node counts. |
| L6 | `residue p` keeps `combine`, `join`, `src` and `tgt`. |
| L7 | `Span` is idempotent, commutative and monotone. |
| L8 | Each recoded row is in the span of the input rows. |
| L9 | Decode after encode gives the generation when the rank is k. |
| L10 | Control operations do not change `Span`. |
| L11 | Each number is inside the bound W of its type. This is a property of the trusted typing rules (section 3.4). It is not a law in the language, because no term can state it. Closed laws show that the bound is reached, and fixtures show that the bound + 1 is refused. |
| L12 | On a connected topology with no loss, forwarding without recoding brings each subscriber to full rank. |
| L13 | Parse after print gives the same frame, for each frame type. |
| L14 | Each target gives the same event list as the reference semantics for the same seed and schedule. |

S7 checks L10 and L12 for the mode `decode` with 2 and 4 messages, on the
graphs of its tests. They are not proved for each graph. See the
[gaps of S7](PLAN.md#gaps-of-s7).

L12 does not mention random recoding, because random rows can be
dependent. That case gives `NotYet`.

## 8. Compilation targets (R2, R6 to R9)

The host is `langc`, C99 built by TinyCC with `-Wall -Werror`. All targets
share one small first-order IR with bounded loops, integers only and
static memory. `langc build` writes one `peer.wasm` for all peers of one type
and one `topology.json` with links, caps, memory figures and artifact hashes.

| Target | Link | Slice |
| --- | --- | --- |
| T1: WASM, one host process | Memory queues | S8 |
| T2: WASM, WASI runtime | TCP by `wasi:sockets` | S9 |
| T3: WASM, browser tabs | WebRTC data channels | S10 |
| T4: Solo5 unikernels | TCP on an own bounded stack over Ethernet frames | S11 |
| T5: microcontroller firmware | Serial line in the gate, radio on a board | S14 |

### 8.1 T1, one host process

The first target and the reference for the others. A scheduler module
moves frames between peers by a seeded schedule with loss and delay.

### 8.2 T2, WASI runtime

One process for each peer. Its addresses come from `topology.json`. These
peers can also have links to Solo5 peers.

### 8.3 T3, browser tabs

`langc` writes the JavaScript glue. It has no packages. WebRTC needs a
signalling path to set up a link. The default is an offer that a person
copies, and a small signalling peer on T2 is the option (DECIDE-13). A
browser tab cannot link to a Solo5 peer directly. A WASI peer can bridge
only when S10 shows that it can speak WebRTC, else the topology check
refuses the edge.

### 8.4 T4, Solo5

Solo5 gives Ethernet frames, not sockets, so the runtime has a bounded
stack: ARP, IPv4 without fragments and TCP with fixed buffers. TinyCC
compiles the C99 unit of a peer to an object and the Solo5 linker links
it. Solo5 does not run on macOS. A local simulated tender runs in the
gate, and the `spt` or `hvt` gate needs a Linux machine (DECIDE-12).

### 8.5 T5, microcontroller

A check of public sources did not confirm that mainline TinyCC can write
code for ARM Cortex-M (Thumb) or 32-bit RISC-V. So `langc` writes the
machine code from the shared IR. The default is RV32IM in QEMU first,
then one real board that the owner names (DECIDE-11). The compiler
refuses a peer whose static memory is larger than the board (`MEM_OVER`).

### 8.6 Own wire format

A frame has a version, a topic hash, a kind, node count, recodings left,
exponent, rows and a checksum. Each length is known from the topic type.
A frame that does not parse is dropped and counted. There is one
canonical byte form for each value.

### 8.7 libp2p

S15 and S16 add the libp2p stack on T2: protocol negotiation, Noise,
stream multiplexing, identity and the gossipsub messages. The baseline is
gossipsub v1.1. A recoded packet goes out as a new message signed by the
relay, because the signature of the first author does not cover it.
Standard peers forward these messages without recoding. They cannot
decode them without this library.

## 9. Zero knowledge (R14)

- Statement of a source: each row of this packet is a combination of the
  messages under a public commitment, and each number is inside its bound.
  Hidden: the messages.
- Statement of a relay: this packet is a combination of r packets from a
  public set of packet hashes, with coefficients inside the bound. Hidden:
  the coefficients and which packets were used.
- A chain of proofs up to the recoding cap links a packet to its source.
  One recursive proof for the chain is a later option.
- Method: a hash-based STARK with an AIR over Goldilocks and a quadratic
  extension, LogUp range checks, FRI with zero-knowledge masking, Merkle
  commitments and a Fiat-Shamir transcript on SHA3-256. No lattice,
  pairing or discrete-log assumption (DECIDE-9).
- A proof is larger than a normal packet. A peer makes it on request, not
  for each packet. Firmware peers do not make proofs.

## 10. Modules and imports

The request does not name imports. The types of section 3.4 are built in,
so they do not need a prelude. A program in more than one file needs
imports, so the plan has four forms, before all other items (DECIDE-10):

- `import "path/file.rumor"` imports all definitions of a file.
- `import "path/file.rumor" (a, b)` imports a selection.
- `import Module` imports a module from the store by name.
- `import #HASH as name` pins one exact definition.

Refusals: `IMPORT_ORDER`, `IMPORT_AMBIGUOUS`, `IMPORT_CYCLE`,
`IMPORT_MISSING`.

## 11. Codebase store and updates (R10, R11)

- One portable file: a SQLite database `rumor.db`. Tables: definitions
  (hash, type hash, resolved text), dependencies, modules, names and
  history. An obligation is a definition whose text starts with `law` or
  `contract`. No result is stored, because a row of the store is a claim and
  not evidence.
- The hash is SHA3-256 of the canonical resolved form. Dependencies enter
  by hash, so the definitions form a Merkle DAG. A rename changes one name
  row, so its cost does not grow with the number of callers.
- Text is input: `langc add FILE` and `langc update FILE`. `langc export
  DIR` writes text views.
- An update is one transaction. Parse, resolve and check the file. Find the
  affected set by reverse dependencies and check each affected caller again.
  Then commit all tables or roll back all. Network tests use T1 with a fixed
  seed.
- An unchanged type hash does not keep the typing of a caller, because the
  checker unfolds definitions. For example, `law l : Path Bool b true :=
  refl` is false after `b` changes from `true` to `false`, and the type hash
  of `b` is the same. A typing result is used again only in the same run, for
  the same content hash and the same resolved text, after the first check
  succeeded.
- Queries: `name`, `hash`, `refs`, `callers`, `type`, `dependents`,
  `find-by-signature`, `history`, `affected`, and for networks `topology`,
  `width` (bits of a number, and its bits in a packet), `memory` and
  `frames`.
- A refusal is one JSON object: `code`, `def`, `line`, `col`, `message`,
  `hint`.

## 12. Agent surface (R12)

- One canonical form per operation. `langc fmt` prints it.
  `langc fmt --check` gives `FMT_DIFF` and exit 1 on a difference.
- `langc check --json FILE` writes one `rumor-check-v1` line: `ok`,
  `counts` (`parsed`, `typed`, `laws_discharged`), `entries` and
  `diagnostics` with fix hints.
- SKILL.md with five graded examples: g1 a law on `Span`; g2 encode and
  decode of a small generation; g3 a refused split topology and its fix;
  g4 one program on T1 and T2; g5 a proof that a relay followed the rules.
- `langc mcp`, in C99 built by TinyCC, serves `check`, `check_json`,
  `fmt`, the queries, `simulate` on T1 and `verify`.
- AGENTS.md, and a README table that says when to use Rumor.
- `docs/TOKENS.md` compares token counts for equal programs in Rumor,
  Python and Rust, with one fixed tokenizer.
- Discovery: an entry in the public MCP registries, an OpenAPI description
  and the price in the 402 response.

## 13. Funding and payment (R13)

- FUNDING.yml (from the owner's account defaults), funding.json, llms.txt
  and `.well-known/ai-donate.json` on a site.
- Paid x402 tools, from 0.01 to 0.20 US dollars for each call: `check` a
  program, `topology` (connection, frames and memory of a network),
  `simulate` with a fixed budget and `verify` a proof.
- AgentFund milestones: S8 (first network), S13 (relay proof) and S16
  (libp2p compatibility).
- Human channels stay first. Measure calls and payments before a campaign.
  Each outward step needs an owner go.

## 14. Owner decisions

The name, the targets, the WASM hosts, the wire order, the rational
coefficients and DECIDE-1 are decided. The other items below use the default until the
owner rules. DECIDE-16 to DECIDE-20 give the choices that S5 uses, and
DECIDE-21 to DECIDE-25 give those of S6.

| Item | Question | Default |
| --- | --- | --- |
| NAME | Name of the language | Decided: the name is `rumor-lang`. Source files use `.rumor`. |
| DECIDE-1 | Reading of "only type formers" | Decided. Owner answer of 2026-12-23: the types of section 3.4 are built into the checker, as a stated exception. Types that a program defines come only from `quot`. `Set n A` and `Map n K V` have one overflow element, `over`. Pi, Path, PathP, Glue, universes and truncation are kernel formers. |
| DECIDE-2 | Tw(2) | Defined in S3. A primitive is a proposal for S19. |
| DECIDE-3 | Meaning of `combine` between nodes | Observe packets at nodes. The alternative is exact polynomials: the degree, and so the number of rows, grows by one at each recoding. |
| DECIDE-4 | Coefficient set | -1, 0 and 1 at each node. |
| DECIDE-5 | Meaning of `combine g p q` | p + g * q, so that one coefficient gives both sum and scaling. |
| DECIDE-6 | Observation of a topic | `exact`. A program can choose `decode`, with fixed width. |
| DECIDE-7 | Default sizes | 32 messages, 4 inputs and 5 recodings. |
| DECIDE-8 | Protection against pollution | Signed message hashes, checked at decode. |
| DECIDE-9 | Proof system | Hash-based STARK, no lattice. |
| DECIDE-10 | Imports | The four forms of section 10. |
| DECIDE-11 | Microcontroller | RV32IM in QEMU first. The owner names the board and the radio. |
| DECIDE-12 | Linux machine for the Solo5 gate | The simulated tender only, until the owner names a machine. |
| DECIDE-13 | Browser signalling | Copy the offer by hand. No hosted service. |
| DECIDE-14 | gossipsub version for S16 | v1.1 as baseline, then check the later versions. |
| DECIDE-15 | Payment rail, prices, AgentFund | No default. Explicit owner approval for each. |
| DECIDE-16 | Generation in a packet type | A generation number. Known limit: two generations with the same number mix without a refusal. A program can also take the rows with `fold` and push them under another number. |
| DECIDE-17 | Sizes | Families with size parameters, checked for each use. A law holds for the sizes that were checked, not for all sizes. |
| DECIDE-18 | `box` as a type of its own | A stated part of the trusted checker (section 3.4). |
| DECIDE-19 | Number limit 2^62 - 1 | A larger bound gives `SIZE_LIMIT`. This refuses c = 127 with h = 5. |
| DECIDE-20 | L11 | A property of the typing rules, with counted closed laws at the bound and refusals at the bound + 1. |
| DECIDE-21 | Numbers modulo p | Decided. Owner answers of 2026-12-25: a built-in type with sum, product, `residue` and `index`, as a stated exception. p is an odd prime, and the first p is 257. Default of S6, not an owner answer: p is at most 65535. |
| DECIDE-22 | Elimination | Decided. Owner answer of 2026-12-25: written in Rumor, with no new trusted code. If k = 8 does not fit the fuel, the laws cover the largest k that fits. State of S6, for closed coefficient matrices: one law gives decode after encode for k = 2 and for k = 4. For k = 8 there are five laws, one after the other, and no law joins them. The library has no decoder for other k, so it is not known if a k from 5 to 7 fits in one law. Second owner answer of 2026-12-25: exact elimination over the rationals is part of S6, and solving modulo several primes is accepted as the final method. State of this part: `std/settle_primes.rumor` settles 2 or 3 rows of whole numbers for 2 messages of 2 bytes. It uses the primes 257 and 263 for coefficients up to 66 and symbols up to 33660, and the primes 257 and 4093 for coefficients up to 725 and symbols up to 369750. `std/settle_primes_4.rumor` settles 4 rows of whole numbers for 4 messages of 1 byte. It uses the primes 257 and 263 for coefficients up to 8 and symbols up to 8160, and the primes 257 and 4093 for coefficients up to 16 and symbols up to 16320. The types of the two general functions refuse bounds that are too large for the two primes. The laws are for closed rows. For 8 messages there is no module, because the laws for 8 rows that were tried did not fit the limits of the checker. Decided on 2026-12-26: the owner delegated the choice. For this method S6 stops at 2 and 4 messages. No proof excludes 8, and 5 to 7 were not tried. If the rank is below the number of messages, both primes can miss that the rows disagree, and the outcome is `not_yet` and not `polluted`. For such a rank the outcome can also be `polluted` for rows that agree over the rationals, if no whole number messages explain them. In these two cases it is not equal to elimination over the rationals. S6 is not complete. |
| DECIDE-23 | What `Span` observes | Decided. For `decode`: the reduced echelon form over F_p. Owner answers of 2026-12-25: `Span m` allows only reduced forms, and for `exact` it is the echelon forms modulo several primes, with laws for the witnesses. Decided on 2026-12-26: the owner delegated the choice. For `exact` the list is the 14 primes from 727 to 821 in section 3.5. S6 needs L7 and L8 on given rows, and witness laws for open rows. The stronger law for each row is planned for S22. `Span` with only reduced forms is not in S6. It moved to S21. The idea there is a type that only its own module can make, and this idea is not tested. State of S6: the library has neither part yet. The type of `decode` still allows tables that are not reduced, so make each span from `nothing`. There is no `Span` for `exact` in the library. |
| DECIDE-24 | Digests in decode | Decided. Owner answer of 2026-12-25: the digest function and the signed digests are inputs. The real hash comes with S8. |
| DECIDE-25 | Mode of a packet | Decided. The mode is in the type. An `exact` packet is the `Packet` of S5. Owner answer of 2026-12-25: in S6 a program on a `decode` topic gets only the outcome (`DProgram` or `DProgram_4`). A type whose content only its own module can read is a separate later slice, S21. Until then a program that imports the packet module can read a row. Decided on 2026-12-26: the owner delegated the choice. In S21 only the library makes a reception, relays, recodes and starts a run on a `decode` topic. The digest function and the signed digests come from the topic. The caller supplies source messages and either a `DProgram` or a `DProgram_4`. Closed rows alone are not enough (section 5.6). New trusted code for S21 needs the approval of the owner before S21 begins. |

## 15. Risks

- K1: the cubical model and canonicity of the full kernel are open.
- N1: `exact` coding can cost more bandwidth than plain gossip on every
  topology that S8 measures. The laws and proofs stay valid. The README
  must then say so and recommend `decode` or no coding.
- N2: an own TCP stack for Solo5 and an own Noise code for libp2p are
  known sources of defects. Use the test vectors and state tables of the
  standards.
- N3: a relay that signs recoded packets can lose score with standard
  gossipsub peers, or fill their caches of seen messages. S16 measures it.
- T1: machine code for a microcontroller from `langc` is a second back
  end. The shared IR must stay small.
- T2: browsers can change WebRTC rules for local pages.
- P1: a bad peer can stop decoding until S13. The program then gets
  `Polluted`, not a wrong message.

## 16. Inputs to check in a slice

- S2, S19: model results for Dedekind cubes, Glue and a twisted interval.
- S6: Gennaro, Katz, Krawczyk and Rabin, "Secure Network Coding over the
  Integers", PKC 2010 (eprint 2009/569). It codes over the integers with
  small coefficients and gives a homomorphic signature. Only its summary
  was read on 2026-12-22.
- S9: the state of `wasi:sockets` in the pinned runtime.
- S10: WebRTC data channel limits and local page rules.
- S11: one Solo5 release, its network calls and its linker rules. A forum
  notice of version 0.12.0 was seen on 2026-12-22, without details.
- S12: sources and parameters for the proof system.
- S14: TinyCC code generators. Sources seen on 2026-12-22 name ARM and
  64-bit RISC-V, and Thumb only in a fork.
- S15, S16: the libp2p specifications. The protocol names
  `/meshsub/1.1.0`, `/meshsub/1.2.0` and `/meshsub/1.3.0` were seen on
  2026-12-22. The text of versions 1.2 and 1.3 was not read.
