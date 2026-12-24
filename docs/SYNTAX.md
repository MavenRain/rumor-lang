# Rumor syntax (S3, S4, S5 strings, bounded numbers and vectors)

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
| Reserved | `topology` and `peer` (S7), `prove` (S13) |

A keyword is never a name. In a dotted name only the full word counts,
so `std.peer` is valid. A reserved word gives `NOT_YET` where the parser
finds it, with a hint that names its slice. Only a face uses `=`. S3 adds
the keywords `monoid`, `present`, `push`, `observe`, `select` and
`trunc`, and the token `-`. Only the level of `trunc` uses `-`.

The keywords `meet` and `join` are operations of the interval. A
definition cannot use the bare name `join` for the packet operation of
[design section 5.4](DESIGN.md#54-operations). A qualified name such as
`packet.join` parses as a reference. S5 decides the spelling.

## Grammar

Quotes mark literal tokens. Brackets mark an option. Braces mark zero or
more copies. A vertical bar separates choices.

```text
file        = { import }, { item }, EOF ;
import      = "import", ( STRING, [ selection ] | reference
                         | HASH, "as", NAME ) ;
selection   = "(", NAME, { ",", NAME }, ")" ;
reference   = NAME | QUALIFIED ;
item        = ( "def" | "law" | "contract" ), NAME, ":", term, ":=", term ;
term        = ( "fun" | "line" ), binder, "=>", term
            | "let", NAME, ":", term, ":=", term, "in", term
            | binder, "->", term
            | application, [ "->", term ] ;
binder      = "(", NAME, ":", term, ")" ;
application = head, { atom } ;
head        = atom | "Type", NUM | "Fin", NUM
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
cell        = NAME, ":", term, [ ":=", indices ] ;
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
- A row of a `cocell` field has an answer and the next element, as in
  `read : Id -> Post := {0 -> 1, 2 -> 0}`.
- `push c x q` adds the cell c with argument x to q. `observe q {o x}`
  asks q for its observations in order. `select x {a, b}` has one term for
  each index of the finite type of x.
- `trunc -1 A` has a level and a type. The `-` touches its digits.
- An import path has content. The four import forms are in
  [design section 10](DESIGN.md#10-modules-and-imports). The two forms
  with a path load a file. See [imports](STORE.md#imports). The forms with
  a module or a hash load items from the store. See
  [imports from the store](STORE.md#imports-from-the-store).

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
- The case split of a path on a variable of a type `Fin n`.
- The quotients of cells and of cocells.
- The built-in finite data types, such as `Option A` and `Set n A`.

The kernel evaluates two terms and then compares them. Functions and
paths have eta.

The type of a `law` or a `contract` must be a path. The checker checks the
two in the same way, and a later declaration can use them. The count
`laws_discharged` includes the laws and the contracts of FILE. The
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
| `Monoid` | The type of tables, their twists, grids and powers. Its type is `Type 1`. |
| `grid e` | The monoid of numbers `n / 2^e` for integer `n`, with addition as the product. |
| `power k M` | The monoid of vectors of length `k` over a grid or another power. |
| `box M m` | The type of elements of a grid or power with each numerator between `-m` and `m`, inclusive. |
| `carrier M` | The finite type of the elements of a table or twist. Its type is `Type`. |
| `one M` | The unit of a table or twist, or the zero of a grid or power. On a grid or power its type is `box M 0`. |
| `times M x y` | The product of `x` and `y` in a table or twist, or their sum on a grid or power. |
| `minus x` | The number or vector `-x`, with the type of `x`. |
| `widen x` | The number or vector `x` at the expected box type, which must hold each element of the type of `x`. |
| `repeat g x` | The product of the number `g` and the number or vector `x`. Its grid exponent is the sum of the two exponents. |
| `table f` | The vector with the element `f i` at each position `i`. |
| `nth x i` | The element of the vector `x` at the position `i`. |
| `concat x y` | The elements of the vector `x`, then the elements of the vector `y`. |
| `pick x s d n` | The vector of `n` elements of `x`, from the position `s` with the step `d`. |
| `Tw M` | The twist of a table or twist. Its elements are pairs of elements of `M`. |
| `act M c x` | The action of the pair `c` on `x`: `first c`, then `x`, then `second c`, multiplied in `M`. |
| `pair x y` | The pair of `x` and `y`. |
| `first p` | The first part of a pair. |
| `second p` | The second part of a pair. |
| `Presentation` | The type of the values of `present`. Its type is `Type 1`. |
| `empty` | The history with no cells. |
| `append g h` | The history `g`, then the history `h`. |
| `fold h` | The image of the history `h` in the monoid. |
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

**Grids and boxes.** The sizes `e`, `k` and `m` are decimal numerals. The
largest exponent is 61 and the largest bound is 4611686018427387903
(`2^62 - 1`). A power has length 0 to 4096. At most four powers can nest.
The product of their lengths must be at most 16384, counting each zero
as one for this limit.

In `box (grid 2) 6`, the numeral `6` means `6 / 4`. The checker tests
the numerator against the bound before reducing the fraction. Outside a
grid sum or a `repeat`, a grid numeral needs an expected scalar box type.
It cannot stand for a vector.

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
as an operand is on `grid 0` and its bound is `c`. The checker must be
able to infer the type of each other operand. If `e + f` is above 61, the
code is `GRID_LIMIT`. If `p * q` is above `2^62 - 1`, the code is `SIZE_LIMIT`.
The first operand must be a scalar. A vector there gives `TYPE_MISMATCH`.
The second operand can be a vector. Then `repeat` multiplies each element
by `g`, and the length does not change. The rules for the exponent and
the bound are the same.

The checker expands a product of sums before it compares numbers. The order
of the factors in a product has no meaning, but each factor counts as many
times as it occurs: `x * x * y` is not `x * y * y`. A product can have at
most 8 open factors. Above this limit, the code is `POLY_LIMIT`.

```rumor
def Side : Type := box (grid 0) 3

law area : Path (Side -> Side -> box (grid 0) 18) (fun (x : Side) => fun (y : Side) => repeat x (times (grid 0) x y)) (fun (x : Side) => fun (y : Side) => times (grid 0) (repeat y x) (repeat x x)) := refl
```

**Vectors.** A vector is an element of a `box` on a power. Its positions
start at 0. `table f` needs a function from `Fin n` to `box M m`, and it
gives an element of `box (power n M) m`. `nth x i` needs a vector of
length `n` and an index in `Fin n`. The index can be a variable.
`concat x y` needs two vectors with the same `M` and the same `m`. Its
length is the sum of the two lengths.

The checker compares vectors one entry at a time. If any dimension has
length zero, there are no numbers to compare. All values of that box
are equal, including entries read at a variable index. For example,
`box (power 2 (power 0 (grid 0))) 3` has one value, a vector of two empty
vectors. Its outer length is still two.

`pick x s d n` reads `n` positions of `x`: first `s`, then `s + d`, and so
on. `s` and `n` are decimal numerals. The step `d` is `1` or `minus 1`. A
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
use a case split.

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
2. The type of the index is `Fin n`, and `n` has digits. If not, the code
   is `TYPE_MISMATCH`. Thus an index of the type `classes A` is refused.
3. `n` is 1 to 64. If not, the code is `SELECT_INDEX`. Thus an index of the
   type `Fin 0` is refused.
4. There is one branch for each element. If not, the code is
   `SELECT_SIZE`.
5. The path is between elements of a finite type, of a box, or of a data
   type that contains a box, and this type does not change along the path.
   If not, the code is `TYPE_MISMATCH`.
6. No name bound after the index uses the index in its type or in its
   definition. If one does, the code is `SELECT_SCOPE`.

Because of test 6, put a `let` that uses the index into each branch. If
the type of a later argument uses the index, there is no case split.

Two box types agree only when the grid exponents, all vector lengths
and the bounds agree. There is no implicit widening. The checker accepts
boxes in `Product`, `Option`, `Sum` and `List`. A `select` can return
values of such a type. The checker does not assign ranks or compute
class counts for a box or a type containing one. This rule also applies
to a product with an empty factor or a list of capacity zero.

The index of `select`, its branches when selecting a type, the parts of
`Sigma`, `Set` and `Map`, the arguments of `classes`, `trunc -1` and
`squash`, and the types in a cell or cocell table must be free of boxes.
Grids and powers cannot serve as tables for `carrier`, `Tw`, `act` or
`by`.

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
`one` and `times`, it can also be a grid or a power. A variable of the
type `Monoid` is not sufficient.

On a grid, the checker combines equal terms, drops terms with coefficient
zero and compares the parts of a sum in any order. For a variable `x`,
`times (grid 0) x x` has one part with coefficient 2. A nonzero constant
counts as one part, and a product of open terms is also one part. Each
intermediate sum can have at most 64 parts, even when some parts cancel
later in a `repeat`. The checker stores each coefficient and the constant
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
refused, because the fields are not known.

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

## Limits and codes

A file and its canonical text each have at most 1048576 bytes. A file
has at most 65536 syntax parts and a term nests at most 128 levels. Each
arrow, `fun` or `line` body, part of a `let`, tube, field type and pair
of parentheses adds a level. A string in a term has at most 256 bytes, and
an escape is one byte.

The checker gives each declaration 65536 units of fuel and at most 384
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
| `IMPORT_LIMIT` | A check reads more than 32 files, 4096 stored definitions or 32 MiB of their text. The root file is one of the files. |
| `STORE_NAME` | `add` cannot make a module name from a file name, or two files give the same one. |
| `STORE_CONFLICT` | The store has a different definition with this module and name. |
| `STORE_INVALID` | DB is not a Rumor store, has a different version or is damaged. |
| `LIMIT_SIZE` | A file, canonical text, name, string or number of parts above its limit. For `add`: a resolved text above 1048576 bytes. |
| `NAME_UNKNOWN` | No local name, no earlier declaration and no built-in has this name. |
| `NAME_DUPLICATE` | An earlier declaration or an imported item has the same name. |
| `TYPE_MISMATCH` | A term does not have the necessary type. |
| `TYPE_EXPECT` | A type was necessary, but the term is not a type. |
| `NOT_FUNCTION` | An application of a term that is not a function. |
| `LEVEL_RANGE` | A universe level above 65535. |
| `INTERVAL_END` | A number other than 0 or 1 where an interval end is necessary. |
| `NUMBER_EXPECT` | A number other than 0 or 1 where no type is expected. |
| `FINITE_INDEX` | A number that is not less than `n` where `Fin n` is expected, or not less than the size of `M` where `carrier M` is expected. |
| `FINITE_DIGITS` | A size or an element of a finite type with more than 128 digits. |
| `FINITE_ARGS` | A built-in name with too few or too many arguments. |
| `FINITE_BOUND` | A capacity that is not a number from 0 to 65535. |
| `SIZE_EXPECT` | A grid exponent, vector length or box bound needs a decimal numeral. |
| `SIZE_LIMIT` | A size above `2^62 - 1`, also as the bound of a sum or a `repeat`. |
| `GRID_LIMIT` | A grid exponent above 61, also as the exponent of a `repeat`. |
| `GRID_EXPECT` | A box or power needs a known grid or power, or the last operand of `repeat` does not have a box type. |
| `GRID_CARRIER` | A grid or power used where a table or twist is required. |
| `VECTOR_LIMIT` | A length above 4096, a product of lengths above 16384, or more than four nested powers. |
| `PICK_RANGE` | A `pick` that reads a position outside the vector. |
| `PICK_STEP` | A `pick` with a step that is not `1` or `minus 1`. |
| `BOX_BOUND` | A numeral above the bound of the expected scalar box. |
| `WIDEN_SMALL` | A `widen` to a coarser grid, or to a bound that does not hold all the numbers. |
| `POLY_LIMIT` | A grid sum has more than 64 parts, a product has more than 8 open factors, or a coefficient or constant exceeds the comparison limits. |
| `BOX_PART` | A box in a type that needs ranks, a count or a table of types. |
| `COUNT_EXPECT` | A `digits` of a type other than `Fin n` or `classes A`, or a number where the size is a formula. |
| `COUNT_LIMIT` | A `digits` of a size that is too large to write with 128 digits. |
| `LIST_FULL` | A `cons` where a list of capacity 0 is expected, or a string with more bytes than the capacity of its type. |
| `FIELD_TYPE` | A field without a finite type of at most 64 elements, or an observation without a fixed arrow between two such types. |
| `FIELD_MAP` | A field without a table, with the wrong number of images or rows, or with an image, answer or next state that is out of range. |
| `FIELD_LIMIT` | A signature with more than 16 fields. |
| `FIELD_DUPLICATE` | Two fields with the same name in one signature. |
| `CELL_FIELD` | A `push` of a cell that the signature does not have. |
| `CELL_EXPECT` | A history was necessary, or `empty` is in a place where no cell quotient is expected. |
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
| `PATH_EXPECT` | The first argument of `at` is not a path. |
| `REFL_EXPECT` | `refl` without an expected path, or with a family that is not constant. |
| `TRANSPORT_FILL` | A `transport` outside the fragment. |
| `FACE_DIM` | A face dimension that is not an interval variable or an end. |
| `FACE_BASE` | A tube that does not start at the base on its face. |
| `FACE_OVERLAP` | Two tubes that do not agree on the part that their faces share. |
| `HCOMP_FILL` | An `hcomp` outside the fragment. |
| `NOT_YET` | A part that this version does not have. The hint names the slice that adds it, or tells you to import the item. |
| `FMT_DIFF` | `fmt --check` found a file that is not canonical. It gives the first difference. |
| `IO` | The command cannot read FILE or DB, or cannot write DB or the output. |

DB is the file of the store. The [store text](STORE.md#database) gives
more about its codes.

These parts give `NOT_YET`, and the hint names the slice:

| Slice | Parts |
| --- | --- |
| S7 | `topology` and `peer`, and the query forms `topology`, `width`, `memory` and `frames`. |
| S13 | `prove`. |
| S19 | `trunc` with a level that is not -1. |

A qualified name or a hash in a term also gives `NOT_YET`, but its hint
names no slice. Import the item with `import` and use its name. See
[Imports from the store](STORE.md#imports-from-the-store).

A name that a later slice adds is not in scope yet, so it gives
`NAME_UNKNOWN`. Examples are the base types (S5), such as `Dyadic`.

A diagnostic of an import has one of these positions:

| Diagnostic | Position |
| --- | --- |
| `IMPORT_MISSING` for a file, `IMPORT_CYCLE`, `IMPORT_LIMIT` | The path. |
| `IMPORT_MISSING` for a name | The name in the selection. |
| `IMPORT_AMBIGUOUS` | The name in the selection, or the path if there is no selection. |
| Each fault of an import from the store | The module or the hash. |

A wrong command line gives this usage line on stderr:

```text
usage: langc --version | langc [--db DB] check --json FILE | langc fmt [--check] FILE | langc [--db DB] hash FILE | langc [--db DB] add FILE | langc [--db DB] update FILE | langc [--db DB] rename MODULE.OLD NEW | langc [--db DB] query FORM ARG | langc [--db DB] export DIR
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
number of accepted laws. After a refusal by the checker, these two counts
are for the declarations before the refused one. After a refusal by the
parser they are 0. All counts are for the root file, which is the file
that the command names. They do not include imported items.

A diagnostic in an imported file has the path of that file, relative to
the folder of the root file. The JSON has it in `file`, and stderr has it
before the line number. A diagnostic in the root file has no path. A JSON
string has a control byte as `\u00XX`. On stderr, a path has a control
byte or DEL as `\u00XX` and a backslash as `\\`.
