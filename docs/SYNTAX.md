# Rumor syntax (S3 to S7)

A file is a list of imports and then a list of declarations. White space
has no meaning between tokens. The parser reads the whole file. It does
not load imports, resolve names or check types. `langc check` then loads
the imports, resolves the names and checks the types. The section
[Checks](#checks) gives its rules. `langc hash` runs the same checks and
prints the [hashes](STORE.md). `langc add` runs the same checks and adds
the items to the [store](STORE.md#database). `langc update` also runs the
same checks and gives changed items their new definitions. `langc rename`,
`langc query` and `langc export` use the store and take no source file.
`langc fmt` uses only the parser.

## Tokens

Use ASCII. A space, tab, CR or LF separates tokens. Lines and columns
start at 1, and a tab is one column. Outside a string, `--` starts a
comment that ends with its line. A comment holds printable ASCII and
tabs.

| Token | Spelling |
| --- | --- |
| NAME | A letter or underscore, then letters, digits, underscores or single quotes. At most 255 bytes. |
| QUALIFIED | Two or more names joined by dots with no spaces, as in `std.gossip`. At most 255 bytes. |
| NUM | One or more decimal digits. |
| STRING | Double quotes around printable ASCII on one line. The escapes are `\"`, `\\`, `\n`, `\r` and `\t`. In a term, a string is an element of `Bytes n`. |
| HASH | `#` and exactly 64 hex digits. |
| Punctuation | `(` `)` `{` `}` `,` `:` `:=` `->` `=>` `=`, and `-` before a digit |
| Item keywords | `import` `as` `def` `law` `contract` |
| Term keywords | `fun` `Type` `Fin` `Path` `PathP` `I` `meet` `join` `refl` `quot` `cell` `cocell` `by` `let` `in` `line` `at` `transport` `hcomp` `monoid` `present` `push` `observe` `select` `trunc` |
| Reserved | `topology`, `peer` and `prove` |

A keyword is never a name. In a dotted name only the full word counts,
so `std.peer` is valid. A reserved word gives `NOT_YET` where the parser
finds it. The hint for `prove` names its slice, S13. The words `topology`
and `peer` have no syntax of their own. Their hints name the types
`Topology` in `std/graph.rumor` and `Peer` in `std/peers.rumor`. Only a
face uses `=`. S3 adds the keywords `monoid`, `present`, `push`, `observe`,
`select` and `trunc`, and the token `-`. Only the level of `trunc` uses `-`.

The keywords `meet` and `join` are operations of the interval. A
definition cannot use the bare name `join` for the packet operation of
[design section 5.4](DESIGN.md#54-operations). A dotted name such as
`packet.join` is valid.

### Dotted names

The name of a `def`, a `law` or a `contract` can have dots, as in
`packet.join`. A name in the selection of an import can have dots too. A
dotted name is one name. Thus `packet` and `packet.join` are two
different items, and `packet.join` does not need an item `packet`. `fmt`
keeps the dots.

A binder, a `let`, a cell and the name after `as` take only a name
without dots. Thus a local variable `packet` does not hide `packet.join`.

In one file, the name after an `as` cannot be the first word of a dotted
item or of a dotted name in a selection. For example, `as packet` and
`def packet.join` together give `DOTTED_ALIAS`. An import without a
selection can bring `packet.join` beside `as packet`. The checker permits
this, because these are two different names.

In the store, the two parts of `MODULE.NAME` can have dots. Two items
cannot have the same joined text. For example, the item `packet.port` of
the module `std` and the item `port` of the module `std.packet` both give
`std.packet.port`. `add`, `update` and `rename` refuse the second item
with `STORE_CONFLICT`, and the store does not change. `rename` gives an
item only a name without dots. A checker without dotted names gives
`STORE_INVALID` when it loads a module that has one, for example in
`export` or in an import from the store.

## Grammar

Quotes mark literal tokens. Brackets mark an option. Braces mark zero or
more copies. A vertical bar separates choices.

```text
file        = { import }, { item }, EOF ;
import      = "import", ( STRING, [ selection ] | reference
                         | HASH, "as", NAME ) ;
selection   = "(", reference, { ",", reference }, ")" ;
reference   = NAME | QUALIFIED ;
item        = ( "def" | "law" ), reference, { size }, ":", term,
              ":=", term
            | "contract", reference, ":", term, ":=", term ;
size        = "(", NAME, ":", "Size", ")" ;
term        = ( "fun" | "line" ), binder, "=>", term
            | "let", NAME, ":", term, ":=", term, "in", term
            | binder, "->", term
            | application, [ "->", term ] ;
binder      = "(", NAME, ":", term, ")" ;
application = head, { atom } ;
head        = atom | "Type", NUM
            | "Fin", ( NUM | NAME | "(", term, ")" )
            | ( "Path" | "PathP" ), atom, atom, atom
            | ( "meet" | "join" ), atom, atom
            | ( "quot" | "present" ), "(", signature, ")", "by", atom
            | "quot", atom
            | "at", atom, atom
            | "transport", atom, atom, atom, atom
            | "hcomp", atom, atom, "{", [ face, { ",", face } ], "}"
            | "monoid", NUM, NUM, [ NUM ], indices
            | "push", NAME, atom, atom
            | "observe", atom, "{", [ query, { ",", query } ], "}"
            | "select", atom, "{", [ term, { ",", term } ], "}"
            | "trunc", [ "-" ], NUM, atom ;
signature   = "cell", "{", [ cell, { ",", cell } ], "}"
            | "cocell", "{", [ cocell, { ",", cocell } ], "}" ;
cell        = NAME, ":", term, [ ":=", ( indices | term ) ] ;
cocell      = NAME, ":", term, [ ":=", "{", [ answer, { ",", answer } ], "}" ] ;
indices     = "{", [ NUM, { ",", NUM } ], "}" ;
answer      = NUM, "->", NUM ;
query       = NAME, atom ;
face        = ( reference | NUM | HASH ), "=", NUM, "=>", term ;
atom        = reference | NUM | STRING | HASH | "Type" | "I" | "refl"
            | "(", term, ")" ;
```

- Application groups to the left and binds more tightly than an arrow.
  An arrow groups to the right.
- The body of `fun`, `line`, `let` and of a binder arrow extends as far
  as it can. An `in` belongs to the nearest open `let`.
- `at p i` has a path and an index. `transport F r s u` has a family, a
  start, an end and a value. `hcomp A u {i = 0 => t}` has a type, a base
  and a list of faces, which can be empty.
- A face has a dimension, an end and a tube. The parser accepts each
  number as an end. The checker accepts only 0 and 1.
- More atoms after `at`, `transport` or `hcomp` are arguments, so
  `at p i x` is `(at p i) x`.
- `Type` is level zero. At the head of an application it takes the next
  number as its level. Write `(Type 1)` to pass level one as an argument.
- The type of a `cocell` field is an arrow, as in `read : Id -> Post`.
- `monoid 2 0 {0, 1, 1, 1}` is a table: the size, the index of the unit,
  an optional depth bound and the products, row by row. An element is its
  index.
- `present (cell {grant : Fin 2 := {0, 1}}) by M` is a presentation. The
  row after `:=` gives the image in M for each index of the cell type.
  `quot P` is the quotient of a presentation P. `quot (cell S) by M` is
  short for `quot (present (cell S) by M)`.
- With `by (cut M m)`, the term after `:=` is the image function of the
  cell. This form has no presentation. See
  [Cut quotients](#cut-quotients).
- A row of a `cocell` field has an answer and the next element, as in
  `read : Id -> Post := {0 -> 1, 2 -> 0}`.
- `push c x q` adds the cell c with argument x to q. `observe q {o x}`
  asks q for its observations in order. `select x {a, b}` has one term for
  each index of the finite type of x. The checker checks every branch.
  When the index is known, evaluation needs only the selected branch.
- `trunc -1 A` has a level and a type. The `-` touches its digits.
- An import path has content. The four import forms are in
  [design section 10](DESIGN.md#10-modules-and-imports). The two forms
  with a path load a file. See [imports](STORE.md#imports). The forms with
  a module or a hash load items from the store. See
  [imports from the store](STORE.md#imports-from-the-store).
- An import list may repeat a name. Both `import "m.rumor" (a, a)` and
  `import "m.rumor" (a)` bind `a` once. If two imports give the same name
  different definitions, the code is `IMPORT_AMBIGUOUS`. A local
  declaration with an imported name gives `NAME_DUPLICATE`, even when
  the two definitions are equal.

## Canonical form

`langc fmt FILE` prints the canonical form. It has these rules:

- Each import and each declaration is on one line. An empty line comes
  before each declaration that is not first.
- One space separates tokens, with none inside brackets.
- Only necessary parentheses stay. `(f x) y` becomes `f x y`. A `fun`,
  `line`, `let` or arrow keeps them as an argument, before an argument
  and to the left of an arrow.
- A face is `i = 0 => t`. An empty list of faces, entries or rows is
  `{}`.
- A number has no leading zeros. The level `-0` becomes `0`. A hash is in
  lower case. `Type 0` becomes `Type`. Before a numeric argument the printer writes
  `(Type) 1`, for example. At the nesting limit it writes `Type 0 1`
  so the parentheses do not add a level.
- A comment above an item, inside it, or after it on its last line goes
  above the item. Each comment has its own line without trailing space.
  Comments after the last item go to the end of the file.

The fmt law: if `fmt` prints a file, then `fmt` prints the same bytes
from that output. The gate checks this for each valid fixture.

## Checks

`langc check` reads the declarations in order and stops at the first
refusal. A name is in scope only after its own declaration. The kernel
has these parts:

- Universes. `Type` has the type `Type 1`. A level is a number from 0 to
  65535. A type in one universe is not also in the next one.
- Functions with dependent types, and `let`. The body of a `let` can use
  the value of the name.
- The interval `I` with the ends 0 and 1, `meet` and `join`. There is no
  reversal.
- `Path A x y` in one type, and `PathP F x y` in a family `F` from `I`
  to a universe. A `line` makes a path and `at` uses one. `refl` needs an
  expected path with a constant family and equal ends.
- `transport` and `hcomp` in the fragment below.
- The finite types `Fin n`, and numbers as their elements.
- The monoids of checked tables, their elements and their products.
- Grids, powers and boxes, with numerals in scalar boxes.
- Vectors, their parts and their arithmetic.
- [Numbers modulo p](#numbers-modulo-p) and vectors of them.
- The case split of a path on a variable of a type `Fin n`.
- The quotients of cells and of cocells, and the
  [cut quotients](#cut-quotients).
- The built-in finite data types, such as `Option A` and `Set n A`.

The kernel evaluates two terms and then compares them. Functions and
paths have eta.

The type of a `law` or a `contract` must be a path. The checker checks the
two in the same way, and a later declaration can use them. The count
`laws_discharged` includes the laws and the contracts of FILE, but not a
law with [size parameters](#size-families). The
[store text](STORE.md#contracts) tells what a contract adds.

`Fin n` has the type `Type`. Its elements are the numbers from 0 to
`n - 1`, so `Fin 0` has no element. `Fin n` and `Fin m` are equal when
`n` and `m` are equal. A size and an element each have at most 128
digits. Leading zeros do not count: `Fin 003` is `Fin 3`.

`monoid size unit {table}` is a checked table. The size is 1 to 16, and
the elements are the numbers from 0 to `size - 1`. The table gives the
products `x y` in rows: first all products with `x` equal to 0, then all
products with `x` equal to 1. The checker refuses a table if the unit is
not a unit on both sides, or if the product is not associative.

`monoid size unit depth {table}` also gives the depth, which is the
length of the longest query. The depth is 1 to 16. Without a depth it is
16. Two tables are equal when the size, the unit, the depth and all
products are equal.

These names are built in, and each one takes all its arguments:

| Term | Meaning |
| --- | --- |
| `Monoid` | The type of tables, their twists, grids, `mod p` and powers. Its type is `Type 1`. |
| `grid e` | The monoid of numbers `n / 2^e` for integer `n`, with addition as the product. |
| `mod p` | The monoid of the numbers from 0 to `p - 1`, with addition modulo `p` as the product. See [Numbers modulo p](#numbers-modulo-p). |
| `power k M` | The monoid of vectors of length `k` over a grid, `mod p` or another power. |
| `box M m` | The type of elements of a grid, or of a power of a grid, with each numerator between `-m` and `m`, inclusive. |
| `carrier M` | The finite type of the elements of a table or twist, or the type of the elements of `mod p` or of a power of it. Its type is `Type`. |
| `one M` | The unit of a table or twist, or the zero of a grid, `mod p` or power. On a grid or a power of a grid its type is `box M 0`. |
| `times M x y` | The product of `x` and `y` in a table or twist, or their sum on a grid, `mod p` or power. |
| `minus x` | The number or vector `-x`, with the type of `x`. |
| `widen x` | The number or vector `x` at the expected box type, which must hold each element of the type of `x`. A history `x` of a cut quotient gets the expected bound, which must not be smaller. |
| `repeat g x` | The product of the number `g` and the number or vector `x`. Both are on a grid or both are modulo `p`. A grid exponent is the sum of the two exponents. For a history `x` of a cut quotient, the total is multiplied by `g`. |
| `table f` | The vector with the element `f i` at each position `i`. |
| `nth x i` | The element of the vector `x` at the position `i`. |
| `concat x y` | The elements of the vector `x`, then the elements of the vector `y`. |
| `pick x s d n` | The vector of `n` elements of `x`, from the position `s` with the step `d`. |
| `residue p x` | The number or vector `x` of a box, modulo `p`. |
| `index x` | The number `x` modulo `p`, as an element of `Fin p`. |
| `Tw M` | The twist of a table or twist. Its elements are pairs of elements of `M`. |
| `act M c x` | The action of the pair `c` on `x`: `first c`, then `x`, then `second c`, multiplied in `M`. |
| `pair x y` | The pair of `x` and `y`. |
| `first p` | The first part of a pair. |
| `second p` | The second part of a pair. |
| `Presentation` | The type of the values of `present`. Its type is `Type 1`. |
| `empty` | The history with no cells. |
| `append g h` | The history `g`, then the history `h`. |
| `fold h` | The image of the history `h` in the monoid. For a cut quotient, it is the total of `h`. |
| `unfold P s` | The behaviour of the state `s` in the presentation `P` of cocells. |
| `Unit` | The type with the one element `unit`. |
| `Bool` | The type with the elements `false` and `true`. |
| `Option A` | The type with the element `none`, and `some x` for each `x` of `A`. |
| `Sum A B` | The type with `inl x` for each `x` of `A`, and `inr y` for each `y` of `B`. |
| `unit`, `false`, `true` | The elements of `Unit` and `Bool`. |
| `none`, `some x` | The elements of an `Option`. |
| `inl x`, `inr y` | The elements of a `Sum`. |
| `List n A` | The type of the lists of at most `n` elements of `A`. |
| `Bytes n` | The same type as `List n (Fin 256)`. A string literal must fit both `n` and the limit of 256 decoded bytes. |
| `Word` | The type of 32 bytes in nested pairs: `pair b0 (pair b1 ...)`. |
| `nil`, `cons x l` | The elements of a `List` or of `Bytes`. |
| `Set n A` | The type of the sets of at most `n` elements of `A`, and `over`. |
| `Map n K V` | The type of the maps from `K` to `V` with at most `n` keys, and `over`. A key can have no item. |
| `over` | The one element of a `Set` or a `Map` for each result above the capacity. |
| `void`, `only x` | The set without elements, and the set with the one element `x`. |
| `union s t` | The set of the elements of `s` and the elements of `t`, or `over`. |
| `member x s` | `some true` if `x` is an element of `s`, `some false` if it is not, and `none` if `s` is `over`. |
| `blank`, `put a b m` | The map without items, and the map `m` with the item `b` for the key `a`, or `over`. |
| `get a m` | `some (some b)` if `m` has the item `b` for the key `a`, `some none` if it has no item, and `none` if `m` is `over`. |
| `Product A B` | The type of the pairs of an element of `A` and an element of `B`. |
| `Sigma A F` | The type of the pairs `pair x y` with `x` in `A` and `y` in `F x`. |
| `squash x` | The element of `trunc -1 A` that `x` gives. |
| `classes A` | The finite type with as many elements as `A`. Its size can be a formula. |
| `digits (classes A)` | The type `Fin n`, where `n` is the number of elements of `A`. |

**Grids and boxes.** `e`, `k` and `m` are sizes. A size is a decimal
numeral or a formula, see [Size families](#size-families). The largest
exponent is 61 and the largest bound is 4611686018427387903
(`2^62 - 1`). A power has length 0 to 4096. At most four powers can nest.
The product of their lengths must be at most 16384, counting each zero
as one for this limit.

In `box (grid 2) 6`, the numeral `6` means `6 / 4`. The checker tests
the numerator against the bound before reducing the fraction. Outside a
grid sum, a `repeat` or a `residue`, a grid numeral needs an expected
scalar box type. It cannot stand for a vector.

```rumor
def Half : Type := box (grid 1) 2

def oneHalf : Half := 1

def Row : Type := box (power 4 (grid 1)) 2

law half : Path Half oneHalf 1 := refl
```

`times (grid e) x y` has the sum of the bounds of `x` and `y` as its
bound. Both operands must use the same grid. A numeral `c` or `minus c`
as an operand takes its grid from `times` and its bound is `c`.
`minus x` keeps the bound of `x`.

`widen x` changes the type and keeps the number. The checker must be
able to infer the type of `x`, and `widen` needs an expected result type.
If `x` has type `box (grid e) m` and the expected type is `box (grid f) n`,
then `f` must be at least `e` and `n` must be at least `m * 2^(f - e)`.

```rumor
def Step : Type := box (grid 0) 3

law cancel : Path (Step -> box (grid 0) 6) (fun (x : Step) => times (grid 0) x (minus x)) (fun (x : Step) => 0) := refl

law finer : Path (Step -> box (grid 1) 6) (fun (x : Step) => widen (minus (minus x))) (fun (x : Step) => widen x) := refl
```

`repeat g x` multiplies a number or a vector `x` by the number `g`.
If `g` has type `box (grid e) p` and `x` has type `box (grid f) q`, the
result has type `box (grid (e + f)) (p * q)`. A numeral `c` or `minus c`
as an operand is on `grid 0` and its bound is `c`, unless the other operand
is a number or a vector modulo `p`. The checker must be able to infer the
type of each operand that is not a numeral. If `e + f` is above 61, the
code is `GRID_LIMIT`. If `p * q` is above `2^62 - 1`, the code is `SIZE_LIMIT`.
The first operand must be a scalar. A vector there gives `TYPE_MISMATCH`.
The second operand can be a vector. Then `repeat` multiplies each element
by `g`, and the length does not change. The rules for the exponent and
the bound are the same.

The checker expands a product of sums before it compares numbers. The order
of the factors in a product has no meaning, but each factor counts as many
times as it occurs: `x * x * y` is not `x * y * y`. In a comparison, a
product can have at most 8 open factors. Above this limit, the code is
`POLY_LIMIT`.

```rumor
def Side : Type := box (grid 0) 3

law area : Path (Side -> Side -> box (grid 0) 18) (fun (x : Side) => fun (y : Side) => repeat x (times (grid 0) x y)) (fun (x : Side) => fun (y : Side) => times (grid 0) (repeat y x) (repeat x x)) := refl
```

**Vectors.** A vector is an element of a `box` on a power, or of
`carrier (power n (mod p))`. Its positions start at 0. `table f` needs a
function from `Fin n` to `box M m`, and it gives an element of
`box (power n M) m`. If `M` is `mod p` or a power of it, a function to
`carrier M` gives an element of `carrier (power n M)`. `nth x i` needs a
vector of length `n` and an index in `Fin n`. The index can be a variable.
`concat x y` needs two vectors with the same `M` and, in a `box`, the
same `m`. Its length is the sum of the two lengths.

The checker compares vectors one entry at a time. If any dimension has
length zero, there are no numbers to compare. All values of that box
are equal, including entries read at a variable index. For example,
`box (power 2 (power 0 (grid 0))) 3` has one value, a vector of two empty
vectors. Its outer length is still two.

`pick x s d n` reads `n` positions of `x`: first `s`, then `s + d`, and so
on. `s` and `n` are sizes. The step `d` is `1` or `minus 1`. A
different step gives `PICK_STEP`. A position outside `x` gives
`PICK_RANGE`. If `n` is 0, `s` must not be larger than the length of `x`.

```rumor
def Pair : Type := box (power 2 (grid 0)) 5

def row : Pair := table (fun (i : Fin 2) => select i {3, minus 5})

law last : Path (box (grid 0) 5) (nth row 1) (minus 5) := refl

law turned : Path Pair (pick row 1 (minus 1) 2) (table (fun (i : Fin 2) => select i {minus 5, 3})) := refl

law joined : Path (box (power 4 (grid 0)) 5) (concat row row) (table (fun (i : Fin 4) => select i {3, minus 5, 3, minus 5})) := refl
```

On a power, `one M` is the vector of zeros. `times`, `minus` and `widen`
operate on each position, and their bounds obey the rules for numbers. A
numeral cannot be an operand of `times` on a power. It gives
`TYPE_MISMATCH`.

```rumor
def Scalar : Type := box (grid 0) 3

def Pair : Type := box (power 2 (grid 0)) 3

law zero : Path (Pair -> Pair) (fun (x : Pair) => times (power 2 (grid 0)) x (one (power 2 (grid 0)))) (fun (x : Pair) => x) := refl

law part : Path (Pair -> Pair -> box (grid 0) 6) (fun (x : Pair) => fun (y : Pair) => nth (times (power 2 (grid 0)) x y) 1) (fun (x : Pair) => fun (y : Pair) => times (grid 0) (nth x 1) (nth y 1)) := refl

law scaled : Path (Scalar -> Pair -> box (power 2 (grid 0)) 18) (fun (g : Scalar) => fun (x : Pair) => repeat g (times (power 2 (grid 0)) x x)) (fun (g : Scalar) => fun (x : Pair) => times (power 2 (grid 0)) (repeat g x) (repeat g x)) := refl
```

`refl` does not prove each true law about vectors. In the law `part`, the
position is the known number 1. If the position is a variable `i`, `refl`
gives `PATH_BOUNDARY`, although the law is true. Thus a refusal of `refl`
does not show that a law about vectors is false. For a variable position,
use a case split. `minus`, `times`, `repeat`, `residue` and `index` have the
same limit for a `select` on a variable `i`. For example, `refl` does not
prove that `minus (select i {x, y})` is `select i {minus x, minus y}`, but a
case split does.

**Case split.** Where a `Path` type is expected, a `select` on a variable
`i` of type `Fin n` needs one proof for each of the `n` cases. In branch
`j`, the variable `i` has the value `j`, also in the expected type.
For example, the following proof has two cases.

```rumor
def Pair : Type := box (power 2 (grid 0)) 3

def byCases : (x : Pair) -> (y : Pair) -> (i : Fin 2) -> Path (box (grid 0) 6) (nth (times (power 2 (grid 0)) x y) i) (times (grid 0) (nth x i) (nth y i)) := fun (x : Pair) => fun (y : Pair) => fun (i : Fin 2) => select i {refl, refl}

law whole : Path (Pair -> Pair -> Fin 2 -> box (grid 0) 6) (fun (x : Pair) => fun (y : Pair) => fun (i : Fin 2) => nth (times (power 2 (grid 0)) x y) i) (fun (x : Pair) => fun (y : Pair) => fun (i : Fin 2) => times (grid 0) (nth x i) (nth y i)) := line (t : I) => fun (x : Pair) => fun (y : Pair) => fun (i : Fin 2) => at (byCases x y i) t
```

The checker does these tests in this order, before it checks a branch:

1. The index is a local variable without a definition. If not, the code is
   `TYPE_MISMATCH`.
2. The type of the index is equal to `Fin n`, and `n` has digits. If not,
   the code is `TYPE_MISMATCH`. Thus `classes (Option Bool)` is refused,
   because its size is a formula. `classes Bool` is permitted, because it
   is equal to `Fin 2`.
3. `n` is 1 to 64. If not, the code is `SELECT_INDEX`. Thus an index of the
   type `Fin 0` is refused.
4. There is one branch for each element. If not, the code is
   `SELECT_SIZE`.
5. The path is between elements of a finite type, of a box, of a type of
   numbers or vectors modulo `p`, or of a data type that contains a box,
   such numbers or a cut quotient, and this type does not change along the
   path. If not, the code is `TYPE_MISMATCH`. The checker does this test
   before it gives a value to the index. Thus the type
   `select i {Fin 2, Fin 3}` is refused.
6. No name bound after the index uses the index in its type or in its
   definition. If one does, the code is `SELECT_SCOPE`.

There is no case split for a path between elements of a cut quotient. The
code is `NOT_YET`.

Because of test 6, put a `let` that uses the index into each branch. If
the type of a later argument uses the index, there is no case split.

Two box types agree only when the grid exponents, all vector lengths
and the bounds agree. There is no implicit widening. The checker accepts
boxes and cut quotients in `Product`, `Option`, `Sum` and `List`. A
`select` can return values of such a type. The type of a `select` cannot
be a cut quotient itself. The code is `NOT_YET`. The checker does not
assign ranks or compute class counts for a box, for a cut quotient or for
a type that contains one of them. This rule also applies to a product with
an empty factor or a list of capacity zero. In these rules and in the next
paragraph, a type of numbers modulo `p` counts as a box.

The index of `select`, its branches when selecting a type, the parts of
`Sigma`, `Set` and `Map`, the arguments of `classes`, `trunc -1` and
`squash`, and the types in a cell or cocell table must be free of boxes
and of cut quotients. The type of a cell with an image function can
contain them. A grid or a power of a grid cannot serve as a table for
`carrier`, `Tw`, `act` or `by`. After `by`, it needs a `cut`. `mod p` and
its powers can serve for `carrier`, but not for `Tw`, `act`, `by` or `cut`.

`Fin`, `Unit`, `Bool`, `Option`, `Sum`, `Product`, `Sigma`, `List`,
`Bytes`, `Word`, `Set` and `Map` are a stated exception to the rule that
data types come only from `quot`. A checked table has at most 16
elements, so a quotient cannot give `Bytes 32` or `Fin 1000`. Types that
a program defines come only from `quot`. See
[design section 3.4](DESIGN.md#34-finite-data-types).

A size that is a formula has no digits. Thus `classes (Set 2 Word)` is
accepted, although its size is too large to write. Two of these types are
equal when their formulas are equal. `classes (Option Bool)` is not equal
to `Fin 3`, but `digits (classes (Option Bool))` is. A numeral used as
a rank needs a size with digits.

In `Sigma A F`, `A` has 1 to 64 elements and `F` is a function from `A` to
finite types. To write such a function, use `select` with types as
branches: `fun (x : Bool) => select x {Bool, Fin 3}`. If all the types are
equal, `Sigma A F` is the same type as `Product A B`. A pair needs an
expected type to be an element of a `Sigma` that is not a `Product`.

`trunc -1 A` has at most one element, and `A` must be finite. All its
elements are equal, also variables. Thus two pairs of a `Sigma` with equal
first parts are equal when each `F x` is a `trunc -1`. If `A` has an
element, `select x {a}` gives a value from `x : trunc -1 A`. Other levels
give `NOT_YET`.

A local name or an earlier declaration with the same name hides a
built-in name. `M` must be a table, or a term that evaluates to one. In
`one` and `times`, it can also be a grid, `mod p` or a power. A variable
of the type `Monoid` is not sufficient.

On a grid, the checker combines equal terms, drops terms with coefficient
zero and compares the parts of a sum in any order. For a variable `x`,
`times (grid 0) x x` has one part with coefficient 2. A nonzero constant
counts as one part, and a product of open terms is also one part. Each
intermediate sum can have at most 64 parts, even when some parts cancel
later. The checker stores each coefficient and the constant
as a fraction `n / 2^e`, with `abs(n)` at most `2^62 - 1` and `e` at most 61.
When multiplying coefficients it cancels powers of two against the
denominator before checking the numerator limit. This does not change
the check on the product of the box bounds. Exceeding the comparison
limits gives `POLY_LIMIT`. The usual fuel limit also applies.

The other rules of this section are for tables and twists.

A product of known elements is an element. A product with a variable is
a word. The checker removes the units from a word, moves the parentheses
to the right and multiplies adjacent known elements. It does not change
the order. Thus `refl` proves the unit laws and the associative law for
variables, but not `times M x y` equal to `times M y x`. The fuel
sets the limit for a word, thus the limit depends on the source. In the
tests, a word of 256 variables is accepted and a word of 512 variables
gives `CHECK_FUEL`.

In `Tw M` the product of `pair a b` and `pair c d` is
`pair (times M a c) (times M d b)`. The second parts change their order.
Thus `act M (times (Tw M) q p) x` is `act M q (act M p x)`. `M` can be a
twist, but it must have at most 16 elements.

Pairs have eta: `pair (first p) (second p)` is `p`. Where no type is
expected, the two parts give the type of the pair, and each part must
have a finite type.

`A` and `B` in `Option A` and `Sum A B` must be known finite types of any
size. A variable is not sufficient. `none`, `some`, `inl` and `inr` need
an expected type. Without one, or with a different one, the fault is
`TYPE_MISMATCH`. A number is not an element of these types. In a table the
order is `false`, `true`, then `none` before each `some`, and each `inl`
before each `inr`. In the argument of a cell or an observation, an open
element of a type with one element is that element.

The capacity `n` in `List n A` and `Bytes n` is a number from 0 to 65535.
`A` obeys the rule for `Option A`. `nil` and `cons` need an expected type.
In `cons x l` for `List n A`, the type of `l` is `List m A`, where `m` is
one less than `n`. Lists with different capacities have different types.
In a table, `nil` is first. The first element of a list changes fastest:
the order for `List 2 Bool` starts with `nil`, `cons false nil`,
`cons true nil`, `cons false (cons false nil)`.

In a term, a string is an element of `Bytes n`. It is the `cons` chain of
its bytes. An escape is one byte: `\"` is 34, `\\` is 92, `\n` is 10, `\r`
is 13 and `\t` is 9. Thus `refl` proves this law:

```text
def greeting : Bytes 8 := "Hi\n"

law spelled : Path (Bytes 8) greeting (cons 72 (cons 105 (cons 10 nil))) := refl
```

`n` is the maximum number of bytes, so a shorter string is also accepted.
A string with more than `n` bytes gives `LIST_FULL`. Without an expected
type, `n` is the number of bytes in the string. Thus in
`first (pair "Hi" "you")` the string `"Hi"` has the type `Bytes 2`. With a
different expected type, such as `Bool` or `List 4 (Fin 300)`, the fault
is `TYPE_MISMATCH`. The checker accepts at most 256 bytes in one string.
It tests this limit first, so a longer string gives `LIMIT_SIZE` for each
expected type.

The capacity `n` in `Set n A` and `Map n K V` obeys the rule for
`List n A`. `A`, `K` and `V` obey the rule for `Option A`. Two sets or two
maps with different capacities have different types. Each of these types
has one element `over`, also when no set or map can be above the capacity.
Each result above the capacity is `over`.

`void`, `only x`, `blank` and `over` need an expected type, because they
do not give the capacity. Without one, or with a different one, the fault
is `TYPE_MISMATCH`. `union s t` has the expected type, or else the
type of `s`. `put a b m` has the expected type, or else the type of `m`.
`member x s` and `get a m` do not give an expected type to `s` and `m`.
Thus `member true (only true)` and `get a (put a b blank)` are refused. Use
a `let` to give the type:
`let s : Set 1 Bool := only true in member true s`.

`union s t` is `over` if the union has more than `n` elements.
`union over s` and `union s over` are `over`. In `Set 0 A`, `only x` is
`over`. The order of a union and equal parts do not change a set. Thus
`refl` proves the unit, associative, commutative and idempotent laws, also
for variables. To find `over`, the checker counts the different known
elements of the union. If each part is an open element, the count is 1. If
the count is larger than `n`, the union is `over`. Thus
`union (only x) (only y)` in `Set 1 A` stays open for variables `x` and
`y`.

`member x s` has the type `Option Bool`. If `s` is not `over`, it has a
result only when `s` cannot be `over`: `s` has no set variable and at most
`n` parts. Then a part that is equal to `x` gives `some true`. Known parts
that are all different from a known `x` give `some false`. In each other
case `member x s` stays open. Thus `member x (union s (only x))` is open
for a variable `s`. `member x (union (only x) s)` is refused, because
`only x` has no expected type there. When `s` cannot be `over`, an open
`member x s` with a known `x` does not keep the known parts that are
different from `x`.

`put a b m` replaces the item of a key that `m` has. A new key that makes
more than `n` keys gives `over`. `put a b over` is `over`, and in
`Map 0 K V` each `put` is `over`. The order of the keys is not a part of a
map, thus `refl` proves that two maps with the same items are equal. When
a key has a variable, the checker does not know if it is different from
another key, and it does not change the order of the two items. To find
`over`, the checker counts the keys by the rule for the elements of a set.

`get a m` has the type `Option (Option V)`. If `m` is not `over`, it has a
result only when `m` cannot be `over`: `m` has no map variable and at most
`n` keys after equal keys are merged. `get` does not go past a key when
the checker does not know if that key is different from `a`.

In a table `over` is the last element of a `Set` or a `Map`. In a set each
element of `A` is a binary digit, and the first element changes fastest.
In a map each key is a digit, and the first key changes fastest. The order
does not include a set or a map above the capacity. The order for
`Set 2 Bool` is `void`, `only false`, `only true`, the set with both, and
`over`. The order for `Map 2 Bool Unit` is `blank`,
`put false unit blank`, `put true unit blank`, the map with both, and
`over`.

Let `C(a, k)` be the number of sets of `k` elements from `a` elements. If
`A` has `a` elements, `Set n A` has 1 plus the sum of `C(a, k)` for each
`k` from 0 to the smaller of `n` and `a`. If `K` has `a` elements and `V`
has `v` elements, `Map n K V` has 1 plus the sum of `C(a, k) * v^k` for
the same `k`. The 1 is for `over`.

| Type | Number of elements |
| --- | --- |
| `Set 0 Bool` | 2 |
| `Set 1 Bool` | 4 |
| `Set 2 Bool` | 5 |
| `Set 1 (Fin 3)` | 5 |
| `Map 2 Bool Unit` | 5 |
| `Map 1 Bool Bool` | 6 |
| `Map 2 Bool Bool` | 10 |

`quot (cell {f : A := {images}}) by M` is the type of the histories of
the cells `f`. `A` must be a finite type with at most 64 elements. The
table gives one element of `M` for each element of `A`, in order. For
pairs, the second part changes first. For histories, the order is the
order of their images in `M`. A signature has at most 16 fields.

`push f x h` adds the cell `f x` after the history `h`. The image of the
result is the image of `h` multiplied by the image of `f x`. Two
histories are equal when their images are equal, so `refl` proves such a
law. `empty` is accepted only where a cell quotient is expected.

`present (cell {f : A := {images}}) by M` is the same signature as a
value of the type `Presentation`. `quot P` is its quotient. Two
signatures are equal when the monoids, the names, the types and the
tables of the fields are equal, in the same order. A variable `P` is
permitted in `quot P`, but then `push`, `empty`, `append` and `fold` are
refused, because the fields are not known. `classes (quot P)` is also
refused for a variable `P`, with `TYPE_MISMATCH`.

`quot (cocell {f : A -> B := {rows}}) by M` is the type of the behaviours
of the observations `f`. The states are the elements of `M`. `A` and `B`
must be finite types with at most 64 elements each, and `B` must not
depend on the argument. The table has one row `answer -> next` for each
state and each argument: first all rows of state 0, then all rows of
state 1. The answer is the number of an element of `B`, in order. For
behaviours, the order is the order of the first state of each class. The
next state is an element of `M`. A signature has at most 16 fields.

`unfold P s` is the behaviour of the state `s`. `P` must evaluate to a
presentation of cocells, so a variable `P` is refused. A number is not a
behaviour: write `unfold P 1`, not `1`.

`observe q {f x, g y}` asks `f x`, goes to the next state, and then asks
`g y`. The result is the last answer. The list must have 1 observation or
more, up to the depth of `M`.

Two behaviours are equal when no list of observations up to the depth of
`M` gives different answers. Thus `refl` proves that two such states are
equal. Two signatures of cocells are equal only when their tables are
equal as written: the checker does not replace a next state by an equal
one. If the state or an argument is a variable, `observe` has a result
only when all rows that remain agree.

`select x {a, b}` has one branch for each element of the type of `x`, in
the order of the tables. The checker must be able to enumerate the type
of `x`, which must have 1 to 64 elements.

The branches have the expected type, or else the type of the first
branch. They can give elements of one finite type. They can also give
types in `Type` if each branch evaluates to a known finite type, as in
`select x {Bool, Fin 3}` for the `Sigma` example. An interval, a universe
or a function type in place of a finite type gives `TYPE_MISMATCH`. If
the expected type is a `Path`, `select` is a case split, with the rules
above under "Case split".

When `x` is a variable, equal branches give that branch, and
`select x {some a, some b}` is `some (select x {a, b})`. All other
choices at a variable have no result.

A number gets its type from the place where it is:

- Where `Fin n` is expected, the number is an element. It must be less
  than `n`. Where `carrier M` is expected, it must be less than the size
  of `M`.
- Where `I` is expected, the number is an end. It must be 0 or 1.
- Where no type is expected, 0 and 1 are the ends of `I`. Each other
  number gives `NUMBER_EXPECT`.
- Where a different type is expected, the number gives `TYPE_MISMATCH`.

The type of a `law` must evaluate to a `Path` or `PathP` type. Put each
binder of a law inside the path, as in `Path (A -> A) f g`. A `def` can
also have a path type, but it does not count as a law.

`transport F r s u` is accepted in three cases:

- `r` and `s` are equal. The result is `u`.
- `F` is constant, as in `fun (i : I) => Fin 3`. The result is `u`.
- `r` is 0, each `F i` is a path type over `I`, and the filler square
  agrees with `u` and with the two ends of `F i`.

In `hcomp A u {i = 0 => t}` each tube is a function from `I` to `A`. On
its face it must start at `u`. Two tubes must agree on the part that
their faces share. Then `hcomp` is accepted in three cases:

- A face is full, as in `0 = 0 => t`. The result is its tube at 1.
- No tube moves. The result is `u`. An empty list of faces is in this
  case.
- `A` is `I`, and the lattice extension of `u` and the tubes agrees with
  `u` and with each face. The result is the extension at 1.

Thus an `hcomp` in `Fin n` needs a full face or tubes that do not move.

All other cases give `TRANSPORT_FILL` or `HCOMP_FILL`. Two examples are a
transport along a family of abstract types, and a composition over an
abstract type with a tube that moves. These codes are limits of the
checker. They are not type errors, and they do not mean that a law is
false. There is no proof that the kernel is sound and no proof of
canonicity. Both are open. They are risk K1 of the [design](DESIGN.md).

### Numbers modulo p

`mod p` is the monoid of the numbers from 0 to `p - 1`. Its product is
addition modulo `p`, so `times (mod p) x y` is a sum. `p` is a size and
can be a formula. It must be an odd prime of at most 65535. A larger `p`
gives `MOD_LIMIT`, or `SIZE_LIMIT` if it is above `2^62 - 1`. Each other `p`
that is not an odd prime gives `MOD_PRIME`.

The type of the numbers is `carrier (mod p)`. The type of the vectors of
length `n` is `carrier (power n (mod p))`. Types with different primes are
different. `box` and `cut` refuse `mod p` and its powers with `GRID_EXPECT`,
and `Tw` refuses them with `GRID_CARRIER`. `widen` refuses a number modulo
`p` with `TYPE_MISMATCH`. `Sigma`, `Set`, `Map`, `classes`, `trunc -1` and
the index of a `select` refuse `carrier (mod p)` with `BOX_PART`. In a case
split, this index gives `TYPE_MISMATCH`.

A numeral gets this type from the expected type, from `times (mod p)`, or
from the other operand of a `repeat`. It must be less than `p`. If not, the
code is `FINITE_INDEX`. `minus c` is `p - c`, and `minus 0` is 0. Two bare
numerals in a `repeat` are numbers on `grid 0`, also where a number modulo
`p` is expected. Then the code is `TYPE_MISMATCH`. Give one of them its
type with a `def`. A numeral cannot stand for a vector.

`one (mod p)` is 0 and `minus x` is the negative of `x`. `repeat a x` is
the product. A number on a grid with a number modulo `p` gives
`TYPE_MISMATCH`. On vectors, `one`, `times` and `minus` operate on each
element. The first operand of `repeat` must be a scalar. If the second
operand is a vector, `repeat` multiplies each element. The checker does not
infer a type for `table (fun (i : Fin 3) => 1)`, so this vector as an
operand of `repeat` or `residue` gives `TYPE_MISMATCH`. Give it its type
with a `def`. `table`, `nth`, `concat` and `pick` accept vectors modulo `p`.

The checker expands sums and products and reduces each coefficient modulo
`p`. When it compares two numbers, a product can have at most 8 open
factors, and a sum at most 64 parts, counted as on a grid (see
[Checks](#checks)). Above these limits the code is `POLY_LIMIT`. The checker
does not use the rule that `x` to the power `p` is `x`. Thus `refl` does not
prove that `x * x * x` is `x` modulo 3 for an open `x`.

```rumor
def Field : Type := carrier (mod 257)

def two : Field := 2

law wraps : Path Field (times (mod 257) 200 100) 43 := refl

law half : Path Field (repeat two 129) 1 := refl

law last : Path Field (minus two) 255 := refl

law squares : Path (Field -> Field -> Field) (fun (x : Field) => fun (y : Field) => repeat (times (mod 257) x y) (times (mod 257) x (minus y))) (fun (x : Field) => fun (y : Field) => times (mod 257) (repeat x x) (minus (repeat y y))) := refl
```

**Residues.** `residue p x` maps a number or a vector `x` of a `box` to the
numbers modulo `p`. The rules for `p` are those of `mod p`. The number
`n / 2^e` becomes `n` multiplied by the inverse of `2^e` modulo `p`. The
residue of a sum is the sum of the residues, and the residue of a product
is the product of the residues. The residue of `minus x` is the negative of
the residue of `x`. A vector gets the residue of each element. These rules
also apply to open numbers.

A bare numeral is a number on `grid 0`, so `residue 257 300` is 43. The
checker must be able to infer the type of each other `x`. Thus
`residue p (widen x)` gives `TYPE_MISMATCH`. An `x` that is already a
number modulo `p` gives the same code. For an open `x`, `residue p x` stays
open, and `refl` does not prove that the residues of two different
variables are equal. But `residue 257 (repeat 257 x)` is 0.

```rumor
def Field : Type := carrier (mod 257)

def Halves : Type := box (grid 1) 6

def oneHalf : Halves := 1

law half : Path Field (residue 257 oneHalf) 129 := refl

law sum : Path (Halves -> Halves -> Field) (fun (x : Halves) => fun (y : Halves) => residue 257 (times (grid 1) x y)) (fun (x : Halves) => fun (y : Halves) => times (mod 257) (residue 257 x) (residue 257 y)) := refl

law product : Path (Halves -> Halves -> Field) (fun (x : Halves) => fun (y : Halves) => residue 257 (repeat x y)) (fun (x : Halves) => fun (y : Halves) => repeat (residue 257 x) (residue 257 y)) := refl
```

**Index.** `index x` gives a number `x` modulo `p` as an element of
`Fin p`. For a closed `x` it calculates the number from 0 to `p - 1`. For
an open `x` it stays open. Two such terms are equal if the checker finds
that their numbers modulo `p` are equal. `nth t (index x)` reads a vector
of length `p`, `member (index x) s` looks in a set, and `select (index x)`
has one term for each number. The largest prime for this `select` is 61. A
larger one gives `SELECT_INDEX`.

The checker must be able to infer the type of `x`. The numerals 0 and 1 are
interval ends there and give `TYPE_MISMATCH`. Each other bare numeral gives
`NUMBER_EXPECT`. A vector, a number of a `box` and an element of a `Fin`
give `TYPE_MISMATCH`.

```rumor
def Three : Type := carrier (mod 3)

def zero : Set 1 (Fin 3) := only 0

def isZero : Three -> Option Bool := fun (x : Three) => member (index x) zero

law no : Path (Option Bool) (isZero 2) (some false) := refl

law yes : Path (Three -> Option Bool) (fun (x : Three) => isZero (times (mod 3) x (repeat 2 x))) (fun (x : Three) => some true) := refl
```

### Cut quotients

`quot (cell {f : A := t}) by (cut M m)` is a type of histories with sums
in a grid or a power `M`. An event is a cell `f` with an argument of the
type `A`. A history is a sequence of events. The term `t` is the image
function of the cell. It is a function from `A` to `box M b`, and it gives
the image of each event. The size `m` is the bound of the total.

Two histories of one type are equal if and only if their totals are equal.
The total is the sum of the images of all events, of all cells. `fold q`
is this total. Thus the order of the events has no effect, and different
events can give equal histories. In this example, "credit 3, then debit 1"
is equal to "credit 2".

```rumor
def Amount : Type := box (grid 0) 3

def Ledger : Type := quot (cell {credit : Amount := fun (x : Amount) => x, debit : Amount := fun (x : Amount) => minus x}) by (cut (grid 0) 6)

def day : Ledger := push debit 1 (push credit 3 empty)

law total : Path (box (grid 0) 6) (fold day) 2 := refl

law swap : Path Ledger day (push credit 3 (push debit 1 empty)) := refl

law short : Path Ledger day (push credit 2 empty) := refl
```

To keep the cells apart, use a power with one position for each cell. In
the next example, `push east 2 (push north 1 empty)` is not equal to
`push east 1 (push north 2 empty)`.

```rumor
def Step : Type := box (grid 0) 2

def Place : Type := box (power 2 (grid 0)) 2

def eastOf : Step -> Place := fun (x : Step) => table (fun (i : Fin 2) => select i {x, 0})

def northOf : Step -> Place := fun (x : Step) => table (fun (i : Fin 2) => select i {0, x})

def Walk : Type := quot (cell {east : Step := eastOf, north : Step := northOf}) by (cut (power 2 (grid 0)) 4)

def corner : Walk := push north 1 (push east 2 empty)

law turned : Path Walk corner (push east 2 (push north 1 empty)) := refl

law height : Path (box (grid 0) 4) (nth (fold corner) 1) 1 := refl
```

These rules apply to the type:

- `cut M m` has a meaning only after `by`, for a signature of cells. In
  another place, or after a `cocell`, `cut` with two arguments is an
  unknown name and the code is `NAME_UNKNOWN`. With another number of
  arguments the code is `FINITE_ARGS`.
- `M` must be a grid or a power of a grid. If not, the code is
  `GRID_EXPECT`. `m` is a size.
- Each cell must have an image function. If a cell has none, or has a
  table, the code is `FIELD_MAP`.
- The checker must be able to infer the type of the image function. Thus
  `fun (x : Unit) => 1` gives `TYPE_MISMATCH`. Use a definition with a
  type, such as `eastOf`.
- `A` can be a finite type of any size, a box, a cut quotient, or a data
  type that contains one of them. Each cell has its own bound `b`, which
  can be larger than `m`.
- An image function can use definitions and the name of a `let`. If it
  uses a variable of a `fun` that contains it, the code is `IMAGE_OPEN`.
- After `by`, a grid or a power without a `cut` gives `CUT_EXPECT` if the
  cell has an image function. It gives `GRID_CARRIER` if the cell has a
  table.

These terms make and use histories:

| Term | Bound of the result | Expected type |
| --- | --- | --- |
| `empty` | Each bound. | Necessary. If there is none, the code is `CELL_EXPECT`. |
| `push f x h` | The bound of `h` plus the bound `b` of `f`. | Necessary if `h` needs one. |
| `append g h` | The bound of `g` plus the bound of `h`. | Necessary if `g` or `h` needs one. If both need one, the code is `TYPE_MISMATCH`. |
| `repeat g h` | The bound of `g` multiplied by the bound of `h`. | `h` does not get it. Thus `repeat 2 empty` gives `CELL_EXPECT`. |
| `widen h` | The expected bound. The cells and `M` do not change. | Necessary. If its bound is smaller, the code is `WIDEN_SMALL`. |
| `fold h` | The result has the type `box M m`, where `m` is the bound of `h`. | `h` does not get it. |

If the bound of a result is not the expected bound, the code is
`TYPE_MISMATCH`. A bound above `2^62 - 1` gives `SIZE_LIMIT`. The two
histories of an `append` must have the same cells and the same `M`. If
not, the code is `TYPE_MISMATCH`.

In `repeat g h`, `g` is a number on `grid 0`. A number on another grid
gives `CUT_REPEAT`, and a number modulo `p` gives `TYPE_MISMATCH`.
`repeat (minus 1) h` is the inverse of `h`. The term `minus h` gives
`TYPE_MISMATCH`.

```rumor
def Amount : Type := box (grid 0) 3

def Day : Type := quot (cell {credit : Amount := fun (x : Amount) => x}) by (cut (grid 0) 3)

def Two : Type := quot (cell {credit : Amount := fun (x : Amount) => x}) by (cut (grid 0) 6)

def later : Amount -> Day -> Two := fun (x : Amount) => fun (h : Day) => push credit x h

law double : Path (Day -> Two) (fun (h : Day) => repeat 2 h) (fun (h : Day) => append h h) := refl

law undo : Path (Day -> Two) (fun (h : Day) => append h (repeat (minus 1) h)) (fun (h : Day) => empty) := refl

law wide : Path (Day -> box (grid 0) 6) (fun (h : Day) => fold (append h h)) (fun (h : Day) => times (grid 0) (fold h) (fold h)) := refl

law kept : Path (Day -> Two) (fun (h : Day) => widen h) (fun (h : Day) => append h empty) := refl
```

A cut quotient can be a part of `Product`, `Option`, `Sum` and `List`. The
checker refuses these uses:

| Use of a cut quotient | Code |
| --- | --- |
| The type of the index of a `select`. | `BOX_PART` |
| The type of a `select`. For a cut quotient `P`, the type `Option P` is permitted. | `NOT_YET` |
| The type of the ends of a path in a case split. | `NOT_YET` |
| The quotient of a `present`. | `NOT_YET` |
| A part of `Set`, `Map` or `Sigma`, or the argument of `classes` or `trunc -1`. | `BOX_PART` |
| A type in the table of a cell or a cocell. | `BOX_PART` |

The order of the cells is a part of a quotient type. The same cells in
another order give a different type, for a finite quotient and for a cut
quotient.

Some types have exactly one element because of a length 0. They are a box
over a power with a length 0, a cut quotient over such a power, a
`Product` of two such types, a type of functions to such a type, and a
type of paths in such a type. Two values of such a type are equal, also
when they are variables. `Option A`, `Sum A B` and `List n A` do not obey
this rule. For two variables of `Unit` or `Fin 1`, or of a box or a cut
quotient with the bound 0, `refl` is not accepted.

```rumor
def Nothing : Type := box (power 0 (grid 0)) 3

law same : Path (Nothing -> Nothing -> Nothing) (fun (x : Nothing) => fun (y : Nothing) => x) (fun (x : Nothing) => fun (y : Nothing) => y) := refl
```

### Size families

A `def` or a `law` can have size parameters. They stand between the name
and the `:`, as in `(n : Size)`. Each parameter has its own parentheses.
Such a declaration is a size family. A `contract` cannot have a size
parameter. `Size` is not a keyword. It has this meaning only in the head
of a size family.

A use of a size family gives a size for each parameter, before all other
arguments. A size is a decimal numeral, the name of a size parameter, or
`plus`, `mul` or `pow2` of sizes. In this example, `Row n (mul 2 m)` has
the sizes `n` and `mul 2 m`.

```rumor
def Row (n : Size) (m : Size) : Type := box (power n (grid 0)) m

def double (n : Size) (m : Size) : Row n m -> Row n (mul 2 m) := fun (x : Row n m) => times (power n (grid 0)) x x

def small : Row 4 10 -> Row 4 20 := double 4 10

def wide : Row 16 255 -> Row 16 510 := double 16 255
```

The checker checks the type and the body of a size family for each use,
with the numbers of that use. It does this one time for each different
list of numbers. Thus `Row 4 (plus 5 5)` and `Row 4 10` need one check. A
size family can use only earlier declarations, so it cannot use itself.

A `law` with size parameters is proved only at the sizes that a use
gives. It is never proved for all sizes, and it adds nothing to
`laws_discharged`. A law without size parameters that uses it adds 1, as
`swap_4` does here.

```rumor
def Row (n : Size) (m : Size) : Type := box (power n (grid 0)) m

law swap (n : Size) (m : Size) : Path (Row n m -> Row n m -> Row n (mul 2 m)) (fun (x : Row n m) => fun (y : Row n m) => times (power n (grid 0)) x y) (fun (x : Row n m) => fun (y : Row n m) => times (power n (grid 0)) y x) := refl

law swap_4 : Path (Row 4 10 -> Row 4 10 -> Row 4 20) (fun (x : Row 4 10) => fun (y : Row 4 10) => times (power 4 (grid 0)) x y) (fun (x : Row 4 10) => fun (y : Row 4 10) => times (power 4 (grid 0)) y x) := swap 4 10
```

The checker does not check a size family without a use. It only reads
the text and resolves the names. Thus it accepts this file, but the law
is false:

```rumor
law wrong (n : Size) : Path (Fin 2) 0 1 := refl
```

The answer of `check --json` shows this. `families` is the number of size
families. `families_unused` is the number of those for which the checker
accepted no use. For the file above, these two counts are 1 and
`laws_discharged` is 0. The two counts include the size families of the
imported files and those that the check loads from the store. Two size
families that differ only in names count as one.
The two counts are absent if there is no size family.

A size family can be correct at one size and false at another size. In
the next example the checker accepts `at_3`. It refuses `at_4` with
`PATH_BOUNDARY`.

```rumor
law three (n : Size) : Path (Fin 5) n 3 := refl

law at_3 : Path (Fin 5) 3 3 := three 3

law at_4 : Path (Fin 5) 4 3 := three 4
```

The diagnostic has the code and the message of the fault in the size
family. Its position is the use in FILE, here `three 4`. The JSON part
`family` gives the name of the size family, the sizes, and the line and
the column of the fault in the size family. For `at_4` it is
`"family":{"name":"three","sizes":[4],"line":1,"col":44}`. If one size
family uses another one, the part names the one with the fault. Other
diagnostics do not have this part.

For a size family from the store, `line` and `col` in the part `family` are
a place in its stored text, and not in a file. The stored text is one line.
See [Size families in the store](STORE.md#size-families).

These rules apply to the sizes:

- A use with too few sizes gives `FAMILY_ARGS`.
- A variable of a `fun` is not a size. As a size it gives `SIZE_EXPECT`.
  It hides a size parameter with the same name.
- A name after `Fin` is a size. Thus `Fin n` is permitted for a size
  parameter `n`. A name that is not a size parameter gives `SIZE_EXPECT`.
- In a term, the name of a size parameter is a number.
- A size above `2^62 - 1` gives `SIZE_LIMIT`. A numeral after `Fin` can
  be larger.
- One check does at most 1024 checks of size families at different lists
  of numbers. Above this limit the code is `FAMILY_LIMIT`.

`langc hash` accepts a size family. The [store text](STORE.md#resolved-text)
gives the hashed bytes. `add` puts a size family into the store, also if it
has no use. `add` and `update` check the body only at the sizes that a use
gives. `query` shows a size family, but does not check its body. See
[Size families in the store](STORE.md#size-families).

## Limits and codes

A file and its canonical text each have at most 1048576 bytes. A file
has at most 65536 syntax parts and a term nests at most 128 levels. Each
arrow, `fun` or `line` body, part of a `let`, tube, field type, size
parameter and pair of parentheses adds a level. A string in a term has at
most 256 bytes, and an escape is one byte. The `p` of `mod p` and of
`residue p x` is at most 65535.

The checker gives each declaration 262144 units of fuel and at most 384
nested steps. One check, with its imported files and stored items, uses at
most 640000000 units in total, at most 524288 cells, at most 8388608 bytes
for the sizes, numbers and tables of its finite types, and at most 32
files. The imports of one file bring at most 43691 names into its scope.
Fuel is a count and not a clock. One unit is about one step of the kernel,
one cell, or one step of a loop over names or digits. Each import uses
8192 units to open its file or the store, also when the check has read
that file or module before. Above the file limit the checker gives
`IMPORT_LIMIT`. Above another limit it gives `CHECK_FUEL` at the start of
the declaration or of the import. For an import from the store it points
to the module or the hash. The message is `fuel for the whole check used`
for the total and `kernel limit reached` for each other limit.

| Code | Meaning |
| --- | --- |
| `LEX_CHAR` | A byte that no token can hold here, or a number that runs into a name. |
| `LEX_STRING` | A string without an end, an unknown escape or a byte that is not printable. |
| `LEX_HASH` | A hash without exactly 64 hex digits. |
| `PARSE_EXPECT` | Another token was necessary. The message names it. |
| `PARSE_DEPTH` | A term above the depth limit. |
| `IMPORT_ORDER` | An import after a declaration. |
| `IMPORT_MISSING` | The path is absolute, the path does not name a regular file that the checker can read, or the file does not declare a selected name. For the store: there is no store, or it has no such module or hash. |
| `IMPORT_CYCLE` | A file imports itself, directly or through other files. |
| `IMPORT_AMBIGUOUS` | Two imports give one name different definitions. |
| `DOTTED_ALIAS` | The name after an `as` is the first word of a dotted item, or of a dotted name in a selection. |
| `IMPORT_LIMIT` | A check reads more than 32 files, 4096 stored definitions or 32 MiB of their text. The root file is one of the files. |
| `STORE_NAME` | `add` cannot make a module name from a file name, or two files give the same one. |
| `STORE_CONFLICT` | The store has a different definition with this module and name, or a different module and name that give the same joined text. |
| `STORE_INVALID` | DB is not a Rumor store, has a different version or is damaged. |
| `LIMIT_SIZE` | A file, canonical text, name, string or number of parts above its limit. For `add`: a resolved text above 1048576 bytes. |
| `NAME_UNKNOWN` | No local name, no earlier declaration and no built-in has this name. For a dotted name the code is `NOT_YET`. |
| `NAME_DUPLICATE` | An earlier declaration or an imported item has the same name. |
| `TYPE_MISMATCH` | A term does not have the necessary type. |
| `TYPE_EXPECT` | A type was necessary, but the term is not a type. |
| `NOT_FUNCTION` | An application of a term that is not a function. |
| `LEVEL_RANGE` | A universe level above 65535. |
| `INTERVAL_END` | A number other than 0 or 1 where an interval end is necessary. |
| `NUMBER_EXPECT` | A number other than 0 or 1 where no type is expected. |
| `FINITE_INDEX` | A number that is not less than `n` where `Fin n` is expected, or not less than the size of `M` where `carrier M` is expected. |
| `FINITE_DIGITS` | A size or an element of a finite type with more than 128 digits. A `p` of `mod p` with so many digits gives `SIZE_LIMIT`, and a numeral at `carrier (mod p)` gives `FINITE_INDEX`. |
| `FINITE_ARGS` | A built-in name with too few or too many arguments. The size names `plus`, `mul` and `pow2` are different: as a term they give `NAME_UNKNOWN`, and where a size is necessary they give `SIZE_EXPECT`. |
| `FINITE_BOUND` | A capacity that is not a size from 0 to 65535. |
| `SIZE_EXPECT` | A size was necessary: a grid exponent, a vector length, the `p` of `mod p` or `residue p x`, the bound of a box or a `cut`, a name or a formula after `Fin`, or a size of a size family. |
| `SIZE_LIMIT` | A size above `2^62 - 1`, also as the bound of a sum, a `repeat` or a history. |
| `FAMILY_ARGS` | A use of a size family that does not give a size for each size parameter. |
| `FAMILY_LIMIT` | One check needs the checks of size families at more than 1024 different lists of sizes. |
| `GRID_LIMIT` | A grid exponent above 61, also as the exponent of a `repeat`. |
| `GRID_EXPECT` | A box or a `cut` needs a known grid or a power of a grid, a power needs a known grid, `mod p` or power, or the last operand of `repeat` does not have a box type or a type of numbers modulo `p`. |
| `MOD_LIMIT` | A `p` from 65536 to `2^62 - 1` in `mod p` or `residue p x`. |
| `MOD_PRIME` | A `p` of at most 65535 that is not an odd prime, in `mod p` or `residue p x`. |
| `GRID_CARRIER` | A grid, `mod p` or power used where a table or twist is required. After `by`, a cell with an image function gives `CUT_EXPECT`. |
| `VECTOR_LIMIT` | A length above 4096, a product of lengths above 16384, or more than four nested powers. |
| `PICK_RANGE` | A `pick` that reads a position outside the vector. |
| `PICK_STEP` | A `pick` with a step that is not `1` or `minus 1`. |
| `BOX_BOUND` | A numeral above the bound of the expected scalar box. |
| `WIDEN_SMALL` | A `widen` to a coarser grid, to a bound that does not hold all the numbers, or to a smaller bound of a history. |
| `POLY_LIMIT` | In a comparison of numbers on a grid or modulo `p`, a sum has more than 64 parts, a product has more than 8 open factors, or a coefficient or constant exceeds the comparison limits. |
| `BOX_PART` | A box, a cut quotient or a type of numbers modulo `p` in a type that needs ranks, a count or a table of types. |
| `COUNT_EXPECT` | A `digits` of a type other than `Fin n` or `classes A`, or a number where the size is a formula. |
| `COUNT_LIMIT` | A `digits` of a size that is too large to write with 128 digits. |
| `LIST_FULL` | A `cons` where a list of capacity 0 is expected, or a string with more bytes than the capacity of its type. |
| `FIELD_TYPE` | A field without a finite type of at most 64 elements, unless it has an image function, or an observation without a fixed arrow between two such types. |
| `FIELD_MAP` | A field without a table or an image function, a table where `by` has a `cut`, an image function where `by` has a table, a wrong number of images or rows, or an image, answer or next state that is out of range. |
| `FIELD_LIMIT` | A signature with more than 16 fields. |
| `FIELD_DUPLICATE` | Two fields with the same name in one signature. |
| `CELL_FIELD` | A `push` of a cell that the signature does not have. |
| `CELL_EXPECT` | A history was necessary, or `empty` is in a place where no cell quotient is expected. |
| `CUT_EXPECT` | A cell with an image function, and a grid, `mod p` or a power without a `cut` after `by`. |
| `CUT_REPEAT` | A `repeat` of a history by a number on a grid that is not `grid 0`. A number modulo `p` gives `TYPE_MISMATCH`. |
| `IMAGE_OPEN` | An image function that uses a variable of a `fun` that contains it. |
| `COCELL_EXPECT` | A behaviour was necessary, or `unfold` has a presentation that is not a known signature of cocells. |
| `OBS_FIELD` | An `observe` of an observation that the signature does not have. |
| `OBS_LIMIT` | An `observe` with no observation, or with more than the depth of the monoid. |
| `SELECT_INDEX` | A `select` at a term whose type is not finite with 1 to 64 elements. |
| `SELECT_SIZE` | A `select` without exactly one branch for each element. |
| `SELECT_SCOPE` | A case split where a name bound after the index uses the index in its type or its definition. |
| `MONOID_SIZE` | A table with a size outside 1 to 16. |
| `MONOID_UNIT` | A unit that is not an element, or not a unit on both sides. |
| `MONOID_CLOSED` | A product in a table that is not an element. |
| `MONOID_TOTAL` | A table without exactly one product for each pair of elements. |
| `MONOID_ASSOC` | A table with a product that is not associative. |
| `MONOID_EXPECT` | A term that does not evaluate to a table where a table is necessary. |
| `TW_LIMIT` | A twist of a monoid with more than 16 elements. |
| `OBS_DEPTH` | A depth outside 1 to 16. |
| `LAW_TYPE` | A law or a contract whose type is not a `Path` or `PathP` type. The message tells which. |
| `CHECK_FUEL` | A declaration or an import above a limit of the checker, or a check above its total of fuel. The message tells which. |
| `PATH_FAMILY` | The family of `PathP` or `transport` is not a function from `I` to a universe. |
| `PATH_BOUNDARY` | A path does not have the stated end. The message names 0 or 1. |
| `TOPO_SPLIT` | A path claims that the review of a graph is `accepted`, but the subscribers of the topic are not connected. |
| `TOPO_DEGREE` | The same claim, but a peer has more links than its cap. |
| `TOPO_LINK` | The same claim, but the ends of an edge cannot use its link kind. |
| `FRAME_SMALL` | The same claim, but a packet does not fit in the frame of an edge. |
| `QUERY_TYPE` | A form of `query` cannot read an item of this type. See [Queries about a network](STORE.md#queries-about-a-network). |
| `PATH_EXPECT` | The first argument of `at` is not a path. |
| `REFL_EXPECT` | `refl` without an expected path, or with a family that is not constant. |
| `TRANSPORT_FILL` | A `transport` outside the fragment. |
| `FACE_DIM` | A face dimension that is not an interval variable or an end. |
| `FACE_BASE` | A tube that does not start at the base on its face. |
| `FACE_OVERLAP` | Two tubes that do not agree on the part that their faces share. |
| `HCOMP_FILL` | An `hcomp` outside the fragment. |
| `NOT_YET` | A part that this version does not have. The hint names the slice that adds it, names a type in `std` to use instead, tells you to import the item, or names uses of a cut quotient that are refused. |
| `FMT_DIFF` | `fmt --check` found a file that is not canonical. It gives the first difference. |
| `IO` | The command cannot read FILE or DB, or cannot write DB or the output. |

DB is the file of the store. The [store text](STORE.md#database) gives
more about its codes.

For a claim of the form `Path (Verdict n e) result (accepted n e)`, a
boundary error can give `TOPO_SPLIT`, `TOPO_DEGREE`, `TOPO_LINK` or
`FRAME_SMALL`. The first endpoint must give a known fault. It can come
from `review` in `std/graph.rumor`, a closed review such as `review_4_4`,
or a fault such as `split n e i` written directly. The checker names the
fault that the value already has.

The claim must use `Path` at the outside and name the `Verdict` family
directly. Reversing the endpoints, using `PathP` or putting the verdict in
a product leaves the code `PATH_BOUNDARY`. Examples are in
`test/s7/gossip/codes/refused-codes.cases`.

These parts give `NOT_YET`, and the hint names the slice:

| Slice | Parts |
| --- | --- |
| S13 | `prove`. |
| S19 | `trunc` with a level that is not -1. |

The reserved words `topology` and `peer` also give `NOT_YET`. Their hints
name no slice: use the types `Topology` and `Peer`.

A hash in a term also gives `NOT_YET`, and so does a dotted name that no
earlier declaration and no import gives. The hint names no slice. Import
the item with `import` and use its name. See
[Imports from the store](STORE.md#imports-from-the-store).

Some uses of a cut quotient also give `NOT_YET`, and the hint names no
slice. The section [Cut quotients](#cut-quotients) lists them.

The names of the coding library also need an import. S6 has these modules
in `std`:

- `coding.rumor`: `encode_2`, `recode_2`, `decode_2` and the same for 4 and
  8 rows, over the numbers modulo 257.
- `received.rumor`: the decoded part and the rest of each received row.
- `settle.rumor`: `not_yet`, `polluted` or `decoded` for 2 messages of 2
  bytes and 1 to 3 rows. `settle_4.rumor` does this for 4 messages of 1
  byte and 3 or 5 rows, with `not_yet_4`, `polluted_4` and `decoded_4`.
  `settle_bytes.rumor` has lemmas for them.
- `settle_primes.rumor`: the same outcome type for 2 messages of 2 bytes,
  from 2 or 3 rows of whole numbers. It solves the rows modulo two primes and
  calculates no fraction. `settle_bound_66_2` and `settle_bound_66_3` take
  coefficients from -66 to 66 and symbols from -33660 to 33660, with the
  primes 257 and 263. `settle_bound_725_2` and `settle_bound_725_3` take
  coefficients from -725 to 725 and symbols from -369750 to 369750, with
  the primes 257 and 4093. The code for a number above its bound is
  `BOX_BOUND`. The bounds are so small that decoded messages explain each
  row exactly. The module gives the reason in a comment, and the laws check
  it for closed rows only. If the rank is below 2, both primes can miss
  that the rows disagree. Then the outcome is `not_yet` and not `polluted`.
  For such a rank the outcome can also be `polluted` for rows that agree
  over the rationals. Then no whole number messages explain the rows.
  Do not use `settle_two`: it takes the row tests and the two looks from
  the caller, and it does not test that the primes are different.
- `settle_primes_4.rumor`: the same for 4 messages of 1 byte, from 4 rows
  of whole numbers, with `not_yet_4`, `polluted_4` and `decoded_4`.
  `settle_4_bound_8` takes coefficients from -8 to 8 and symbols from -8160
  to 8160, with the primes 257 and 263. `settle_4_bound_16` takes
  coefficients from -16 to 16 and symbols from -16320 to 16320, with the
  primes 257 and 4093. If the rank is below 4, both primes can miss that
  the rows disagree. Then the outcome is `not_yet_4` and not `polluted_4`.
  For such a rank the outcome can also be `polluted_4` for rows that agree
  over the rationals. Then no whole number messages explain the rows.
  Use the two named functions above. The helper `settle_two_4` takes both
  looks from the caller and does not check that the primes differ.
  No module settles 8 messages this way. The laws for 8 rows that were
  tried did not fit the limits of the checker. It is not proved that no
  such law fits. Rows for 5 to 7 messages were not tried.
- `decode_program.rumor`: `DProgram`, a program that gets only this
  outcome, and `drun_1`, `drun_2` and `drun_3`, which settle the received
  rows and run the program. `decode_program_4.rumor` does this for 4
  messages, with `DProgram_4`, `drun_4_3` and `drun_4_5`. A run gives the
  program no packet, but the type does not hide the rows: a program that is
  made from a packet can hold it. Do not use `drun_with` and `drun_4_with`
  for this: they take the settle function from the caller, and such a
  function can put rows into an outcome. See
  [DESIGN.md section 5.6](DESIGN.md#56-the-classical-case).
- `packet_mode.rumor`: `DPacket`, a packet of the mode `decode`.
  `packet_residue.rumor` maps an exact packet to it.
- `span_type.rumor`: `Span m` for the mode `decode`, with `learn_2`,
  `inside_2`, `sum_2` and the same for 4 and 8 columns. The type also has
  tables that are not reduced, so make each span from `nothing`. No module
  has `Span` for the mode `exact` yet. See
  [DESIGN.md section 3.5](DESIGN.md#35-network-values-as-quotients).

S7 adds the gossip model for the mode `decode`, in these modules of `std`:

- `length.rumor`: `Length`, a number of bytes from 0 to 2046.
- `draw.rumor`: `draw`, and `draws_1`, `draws_2` and `draws_4` for more
  numbers. Each one takes a seed and gives the next seed too.
- `gossip.rumor`: `Topic g k s`, a topic with `k` messages of `s` bytes, the
  function `topic`, and `width_of` and `facts` for its widths and sizes.
- `each.rumor`: `Each k`, a fold over `k` numbers, and `Fair`, the proof that
  a fold visits each number one time.
- `graph.rumor`: `Topology n e`, the builders `ring_4`, `star_4`,
  `complete_4`, `grid_2_3` and `ring_8`, the builders `edges` and `even` for
  a table of edges, `review` with its closed forms, and `loads`.
- `peers.rumor`: `Peer`, `new_peer`, `publish_2`, `publish_4`, and the
  control operations `subscribe`, `unsubscribe`, `graft` and `prune`.
- `run.rumor`: the reference run. `log_run` reviews the graph first.

The [gaps of S7](PLAN.md#gaps-of-s7) say what these modules do not have.

One of the modules of S8 is `sched.rumor`, the scheduler of
[target T1](DESIGN.md#81-t1-one-host-process). `opened` gives its first
state. `next_call` takes the reply to the last call and the state. It gives
the next call, the kind of an act or `none`, and the next state. A call is
`ready`, `send` or `receive` at one peer, or nothing, or the end. The state
holds the clock, the frames that wait and the seed of the schedule, and no
peer. `langc build` does not build this module. The IR text says
[what its test shows](IR.md#what-the-target-s8-sched-shows).

A name of a module in `std` is in scope only after an import of that module.
Without the import it gives `NAME_UNKNOWN`. Examples are `Dyadic` of
`std/packet.rumor` and `Topology` of `std/graph.rumor`.

A diagnostic of an import has one of these positions:

| Diagnostic | Position |
| --- | --- |
| `IMPORT_MISSING` for a file, `IMPORT_CYCLE`, `IMPORT_LIMIT` | The path. |
| `IMPORT_MISSING` for a name | The name in the selection. |
| `IMPORT_AMBIGUOUS` | The name in the selection, or the path if there is no selection. |
| `DOTTED_ALIAS` | The second of the two names. |
| Each fault of an import from the store | The module or the hash. |

A wrong command line gives this usage line on stderr:

```text
usage: langc --version | langc [--db DB] check --json FILE | langc fmt [--check] FILE | langc [--db DB] hash FILE | langc [--db DB] add FILE | langc [--db DB] update FILE | langc [--db DB] rename MODULE.OLD NEW | langc [--db DB] query FORM ARG | langc [--db DB] export DIR | langc [--db DB] build --memory BYTES FILE FOLDER
```

Exit 0 is success, 1 is a refusal and 2 is an IO or usage fault.
`fmt --check` needs a file argument. To format a file named `--check`
in the current directory, write `fmt ./--check`.
`check --json`, `add`, `update`, `rename`, `query` and `export` write the
diagnostic in their JSON line. Each command also writes it to stderr.
After a refusal `fmt` and `hash` write nothing to stdout.
`counts.parsed` is the number of imports and declarations read before the
end or the first refusal of the parser. A bad byte after a complete
item leaves that item in the count. `counts.typed` is the number of
accepted `def` and `law` declarations. `counts.laws_discharged` is the
number of accepted laws. A size family is in neither of these two counts.
After a refusal by the checker, they are for the declarations before the
refused one. After a refusal by the parser they are 0. All these counts
are for the root file, which is the file that the command names. They do
not include imported items. `counts.families` and
`counts.families_unused` also include the imported files and the store, see
[Size families](#size-families).

A diagnostic in an imported file has the path of that file, relative to
the folder of the root file. The JSON has it in `file`, and stderr has it
before the line number. A diagnostic in the root file has no path. A JSON
string has a control byte as `\u00XX`. On stderr, a path has a control
byte or DEL as `\u00XX` and a backslash as `\\`.
