# Rumor IR (S8)

The IR is the small language between a checked Rumor program and an
artifact. `langc build` lowers a program to the IR and then writes WASM. A
later backend (S14) writes RV32IM from the same IR. The checker never reads
the IR. A fault in the lowering or in a writer can give a wrong artifact,
but it can never make a false law pass. Section 10 says how tests find such
a fault.

Status: the lowering, the WASM writer and `langc build` exist, in
`src/build/`. This text is still the definition: the tests compare the code
with texts and bytes that were made by hand from it. These three parts are
C99 in files of their own, and the checker never calls them.

This text is for the mode `decode`. For the mode `exact` it says only that
packets have wider rows.

## 1. Values

Each value is a whole number from 0 to 2^32 - 1. There is no sign, no 64-bit
number, no fraction and no address. The checker refuses a modulus above
65535. The largest product is 65534 * 65534. With 65534 more, it is
4294770690, below 2^32. So one unsigned 32-bit width is enough for `decode`,
if each product and each sum is reduced at once.

## 2. Grammar

```text
program ::= object* fun* entry*
object  ::= const NAME len max { c* }  |  kind NAME len max
kind    ::= state | work | in | out
fun     ::= fun NAME ( NAME* ) ( NAME* ) { stmt* }
entry   ::= entry NAME tests ( NAME* ) { stmt* }
stmt    ::= let x = e  |  NAME[e] := e  |  if e { stmt* } else { stmt* }
         |  for x < c { stmt* }  |  call NAME
e       ::= c  |  x  |  NAME[e]  |  ( e )  |  e + e  |  e * e  |  c - e
         |  e % c  |  e == e
```

`c` is a constant, `x` a local name, `len` a number of cells (at least 1),
`max` the largest value of a cell. Each local name is new in its function or
entry. The name of a `let` is visible from the next statement to the end of
the braces around the `let`. The name of a `for` is visible only in the
braces of its loop. The first list of a `fun` names its argument objects,
the second list its result objects. All of them are `work` objects.

`*` and `%` bind first, then `+` and `-`, then `==`. Operators of one level
group from the left: `a * b % c` is `(a * b) % c`. A `const` object has
exactly len constants, each at most max. No two objects, functions or
entries have the same name. No entry has the name `memory`, because the module
exports its memory with this name. A program that breaks a rule of this section
is refused with `IR_RULE`.

## 3. Static check

Each expression has a maximum that the compiler calculates with wider
numbers. The program is refused with `IR_WIDTH` if a condition of this table
fails, or if a store has a value with a maximum above the max of its object.

| Expression | Maximum | Condition |
| --- | --- | --- |
| `c` | c | below 2^32 |
| `x` | the maximum of its `let`, or c - 1 for `for x < c` | |
| `NAME[e]` | max of the object | maximum of e is below len |
| `a + b`, `a * b` | sum, product of the two maxima | below 2^32 |
| `c - e` | c | maximum of e is at most c |
| `e % c` | the smaller of the maximum of e and c - 1 | c is at least 1 |
| `a == b` | 1 | |

The condition of `NAME[e]` is also for the index of a store. So no number can
wrap, no remainder has the divisor 0, and no read or write can leave its
object. The types of Rumor (`Fin n`, the carrier of `mod p`) give the first
maxima.

More conditions, refused with `IR_RULE`:

- A store never names a `const` or an `in` object. A loop has at least 1
  turn.
- `call` names a `fun` that is above it in the text, so there is no
  recursion, and an entry is never called from inside.
- An entry lists in `tests` each `in` object that is read in its own
  statements or in a function that it reaches by one or more calls.
- An argument object of a `fun` is named only in this `fun` and in the stores
  directly before a `call` of it. A result object is named only in this `fun`
  and in the stores directly after a `call` of it. Between such a store and
  the `call` stand only stores of the same group and their loops. Each other
  `work` object is named in one function or entry only.
- In the text of a function or an entry, a store into a `work` object stands
  before its first read. An argument object counts as written at the start of
  its function, and a result object after the `call`.

No check finds a store that misses some cells, for example a store in only
one part of an `if`. Only the tests of section 10 can find it.

A loop above 4096 turns is refused with `IR_LOOP`. The end of the last object
is at most the cap of the build, and the cap is at most 2^32. If not, the
code is `MEM_OVER`.

## 4. Meaning

A machine has one array of cells for each object. At the start a `const`
object has its cells, and each other cell is 0. 0 is a legal value of each
cell. Cells keep their content between two entries.

- Expressions have no effect, so their order has no meaning. `e % c` is the
  remainder of whole numbers. `a == b` is 1 or 0.
- Statements run from top to bottom. A store calculates its index and its
  value first, then it writes. The next statement sees the new cell.
- `let x = e` calculates e one time. A local name never changes.
- `if e` takes the `else` part if e is 0, and the first part for each other
  number. A result leaves the braces only by a store.
- `for x < c` runs its body for x = 0, 1, up to c - 1, in this order. c is a
  constant from 1 to 4096. An empty vector gives no loop and no object.
- `call` runs a function. The caller calculates all arguments first. Then it
  copies them to the argument objects, in their order. Then comes the `call`.
  Directly after it, the caller copies all result objects, in their order, to
  objects of its own. It always makes these copies.
- An entry first tests each cell of each object in its `tests` list. If a
  cell is above the max of its object, the entry returns 1 and writes
  nothing. Else it runs its body and returns 0. This test belongs to the
  meaning, because a frame can come from outside.
- The input test looks at one cell at a time. It does not find `over` = 1
  with a key cell that is not 0, more keys than the capacity, or a cell that
  is not 0 in an arm that is not taken (section 6). The build makes each start
  state from a term that the checker accepted. For other cells this text
  promises nothing.
- The host may write `in` objects and read `out` objects between two entries.
  An `out` object is valid after an entry that wrote it returned 0, until the
  next entry on the same machine. The host may also copy all `state` cells of
  a machine away and put the same bytes back later. After each other write
  from outside, this text promises nothing.

## 5. Forms: who needs them, and what they cost

The WASM column counts instructions without the operands. The RV32IM column
is for operands in registers. All counts are by hand, not measured.

| Form | Rumor forms that need it | WASM | RV32IM |
| --- | --- | --- | --- |
| `c`, `x` | all | 1 | 1 for a small constant, else 2 (`lui`, `addi`); 0 for `x` |
| `NAME[e]` | `nth`, `get`, `member`, parts of a peer | 1 load; 2 more to scale e for a cell of 2 or 4 bytes | `add`, load for a cell of 1 byte; `slli`, `add`, load for 2 or 4 bytes; 1 load for a constant index, if a register holds an address near the object |
| store | the result of each `table`, a new state, ports | the same with a store | the same with a store |
| `a + b` | `times` mod p, also for each element of a `power`; index sums from `pick` and tables; the number of a `select` | 1 | `add` |
| `a * b` | `repeat` mod p, also for each element of a `power`; row index times row length | 1 | `mul` |
| `c - e` | `minus`, `pick` with step -1 | 2 | constant, `sub` |
| `e % c` | each `times`, `repeat` and `minus`, `get`, the number of a key with a `Sum` | 2 | constant, `remu` |
| `a == b` | `is_zero`, `member x (only y)`, `select` on `Fin n` | 1 | `xor`, `sltiu` |
| `let` | `let`, an argument with one cell, the number of a `select` or of a key, an index | 1 | 0 or 1 |
| `if` | `select`, `both`, `live`, `get`, `member` | 1 and the branch at the end of the first part | `beq`, `jal` |
| `for` | `table`, each copy | 2 at the start, 7 for each turn | 1 at the start, `addi` and `bltu` for each turn |
| `call` | a kept function, for example `draws_1` | 1 | `jal`, `jalr`, and the return address in a static cell |

`e % c` is the expensive form: `remu` is slow on most machines. No form needs
a pair of registers. The IR has no division, no "less than", no shift and no
`and` or `or`: no form of the peer step needs them. The input test of an
entry is the only "greater than", and the writer makes it.

## 6. Memory

All memory is static. There is no allocation and no stack of data.

- A cell has 1 byte if its max is at most 255, 2 bytes if it is at most
  65535, else 4 bytes. Bytes are little-endian.
- Objects are in the order: `const`, `state`, `work`, `in`, `out`. Step 7 of
  section 7 gives the order in each group. The first object starts at address
  0. Each other object starts at the first multiple of its cell size that is
  not below the end of the object before it. The bytes between two objects
  are 0, and nothing reads them.
- Memory of a peer = the end of the last object. The build prints it with one
  number for each group. The cap applies to bytes. It ignores the unused
  space in the last WASM page of 64 KiB.
- The build reports the host's queue space separately. For each edge, count
  `2 * queue capacity * packet bytes` for the two directions and add the
  counts. If all edges have the same capacity and packet size, multiply the
  count for one edge by the number of edges.

From a type to cells. Each single cell, each `Vec` or `Table`, each tag, the
cells of all keys of a `Set` or a `Map`, and each `over` is its own object, in
the order of the cells. A `Product` makes no object of its own. Two objects
are never joined, also if they have the same max. The `max` is the largest
value that the type permits, also for a `const` object whose constants are
all smaller.

| Type | Cells |
| --- | --- |
| `Fin n`, `Bool`, `Count k`, carrier of `mod p` | 1 cell with max n - 1, 1, k, p - 1. `false` is 0. |
| `Unit`, `Mark`, `Columns`, `Topic` | none |
| `Product A B` | the cells of A, then of B |
| `Vec n`, `Table n w` | the elements in order; element (i, j) of a table is at i * w + j. A table of tables goes on in the same way, the outer index first. |
| `Option A`, `Sum A B` | one tag cell (`none` 0, `some` 1; `inl` 0, `inr` 1), then the cells of each arm. The cells of an arm that is not taken are 0. |
| `Set n K`, K with at most 64 elements | one cell for each key (0 or 1), then one cell for the element `over` (0 or 1) |
| `Map n K V`, K with at most 64 elements, V with one cell | one cell for each key (0 for no value, else value + 1), then one cell for `over` (0 or 1) |

The keys of a `Set` or a `Map` are in the order of the checker: a smaller
number first, `none` before `some`, `inl` before `inr`, and in a `Product` the
first part decides before the second. A key type that holds a `Set`, a `Map`
or a list is refused with `IR_FORM`. So is each `Set` and each `Map` that
needs an object and is not in this table. The set in `member x (only y)` needs
no object, so its key type can have more than 64 elements. If `over` is 1, the
cells of all keys are 0.

With 4 edges and 2 messages, the state of a peer is 18 bytes: span 8,
subscription 1, mesh 5, seed 4. The two tables that turn a seed into a
coefficient have 4093 and 4091 cells of 2 bytes, together 16368 bytes. They
are most of the memory of a peer without the hash (see section 12).

## 7. From Rumor to the IR

These rules are fixed, because the hash of an artifact depends on them.

1. The input is a program that the checker accepted. The file defines
   `ready`, `send` and `receive`. Each definition supplies the sizes and
   functions that the library needs, for example the function that learns a
   row. Its declared type must follow section 8, else the code is `IR_ENTRY`.
   The build makes `begin` itself.
2. Constants. This step is done one time, in the definitions that the entries
   reach, before step 3. A term is closed if each parameter and each local
   name in it is bound inside the term itself. Each largest closed term whose
   type is a vector or a table of numbers becomes one `const` object, whatever
   form it has. A name gives one object for all its users. Each largest closed
   term that is a single cell becomes a constant `c`. The evaluator of the
   checker calculates the cells. It is used for closed terms only. A term that
   is closed only after step 3 is calculated by the artifact.
3. Unfold. Make a list of the definitions that the entries reach. Take them
   from the list, the last one first, and put the body at each place of use.

   The list is made in this way. To place an item, go through the definitions
   that its [resolved text](STORE.md#resolved-text) names, in the reverse of
   the order in which the text first names them, and place each one that is
   not in the list yet. Then put the item at the end of the list. Place
   `receive` first, then `send`, then `ready`, each as the term that step 1
   gives. Two definitions with the same content hash, from files or from the
   store, are one definition. So the place in a file and the way of the import
   change nothing.

   Step 2 comes before this step, so a name that step 2 made a constant
   (`of_a`), or that stood inside such a constant (`rest_4096`), is not at that
   place any more: the place does not count as a place of use or for the order
   of the names, and it does not bring the definition into the list.

   A definition is kept as a `fun` if it has two or more places of use at the
   time when it is taken, counted in all entries together, and if none of its
   arguments and not its result is a function, a type, a size or a proof. The type that the definition has in its
   file or in the store decides this, with all names of types unfolded. So a
   definition with a size parameter, for example `scaled`, is never a `fun`,
   also after the size has a value. A definition whose type has no arguments is
   never a `fun`.
   - An argument, or the value of a `let`, that is a function, a type, a size
     or a proof is put into each place that names it, before the next
     definition is taken. A definition that gives a type or a proof, also with
     arguments, has no code, and a `let` inside it has none.
   - A use with fewer arguments than the type has, for example `hole 2 S`, is
     also a place of use. Its arguments that are values are calculated one
     time, as arguments of the body that gets the function. If a `let` names
     the function, this is the body of the `let`. Only the function that is
     left is put into each place that names it.
   - If a function that these two rules put into each place starts with a
     `let` at that time, this `let` is taken out first, by the rules of this
     list. So its value is calculated one time, after the arguments of the use
     and before the body that gets the function, and only the `fun` after it is
     put into each place. A name whose definition is not taken yet is not
     opened for this.
   - Each other argument, and each other value of a `let`, is calculated one
     time, directly before the body that uses it. The arguments go from left to
     right, and a `Product` goes part by part. A constant, a local name and a
     stored object are read where they are. The argument counts as what it is
     when the names in it are unfolded: a name for a part of the peer is a
     stored object. Each other single cell becomes a `let`, each other part a
     `work` object.
   - Such arguments are also: a vector operand of `times`, `repeat`, `minus`,
     `concat`, `nth` or `pick`, the operand of `first` or `second`, an operand
     of `select` with more than one cell, and the second operand of `get` and
     of `member x s`. The stores of this last operand stand first, then the
     stores that x needs, then the `let` of x from step 4. Operands that are
     single numbers stay in the expression.
   - `nth`, `pick`, `first` and `second` of a stored object are stored too:
     they only change the index or the object that is read.
   - `only y` is permitted only as the second operand of `member`, and it makes
     no object. In each other place it is refused with `IR_FORM`.
   - A `fun` has one `work` object for each part of its arguments and one for
     each part of its result. Its two lists name them in this order. Its last
     statements store the result, also if the value is already stored in a
     different object. A use of the `fun` is a form of step 4.
4. Forms. These forms store their value: `table`, `concat`, `select`, `get`,
   `member`, `none`, `some`, `inl`, `inr`, a use of a `fun`, and `times`,
   `repeat`, `minus` and `one` on a `power`. The value goes directly into the
   object that is given for it: the `work` object of step 3 for an argument or a
   `let` (never the argument object of a `fun`), a result object, or an object
   of step 5. An element of a `table` and an arm of a `select` go directly into
   the object of the whole form. In each other place the form gets a new `work`
   object for each part, also for one cell. A single cell from such a form is
   always read from its object. It never becomes a `let` of step 3.
   What an expression needs first stands directly before its statement, from
   left to right, the inner one first.
   - A copy of a stored value has one loop for each index of its type, one
     inside the other, the outer index first, also for an index with one value.
     The key cells of a `Set` or a `Map` have one loop over the whole object,
     whatever the key type is. A single cell, for example `over`, is stored at
     the index 0, without a loop. Parts are copied in their order.
   - `table (fun x => t)` with n elements becomes `for x < n` with the store of
     t into element x. A `table` in a `table` gives a loop in a loop.
   - `concat u v` copies `u` to the first cells and then `v` to the cells after
     them. By step 3 both are stored before, also if one is a `concat` itself,
     and also if an `nth` with a constant index reads the result.
   - `select` always puts its number into a new `let`, also if it is one cell or
     a local name. Then comes a chain of `if`, with the arms in their order and
     no test for the last arm. The test of arm i is `x == i`.
   - The number of a cell is the cell. The number of `Option A` is `tag + A`, of
     `Sum A B` it is `tag * a + A + B`, and of `Product A B` it is `A * b + B`.
     Here `A` and `B` are the numbers of the parts, each put in as one
     expression in braces, for example `tag + (has + val)`. a and b say how many
     values the two types have. They are written also if they are 1. Leave out
     a part without cells. If the whole value has no cells and its type has
     just one element, its number is 0. For example, `member unit s` for
     `s : Set 1 Unit` binds 0 in the `let` for the key.
   - `pair` and `index` give no code.
   - For M = `mod p`, `times M a b` is `(a + b) % p`, `repeat c a` is
     `(c * a) % p`, `minus a` is `(p - a) % p`, and `one M` is 0.
   - `times (power n M) a b` is lowered as
     `table (fun i => times M (nth a i) (nth b i))`, `repeat c a` on `power n M`
     as `table (fun i => repeat c (nth a i))`, `minus a` as
     `table (fun i => minus (nth a i))`, and `one (power n M)` as
     `table (fun i => one M)`. A power of a power gives one loop inside the
     other, the outer index first. The limit of 4096 turns is for each loop, not
     for the product.
   - `none`, `some`, `inl` and `inr` store the tag, then the cells of the arm
     that is taken, then 0 in each other cell. These 0 go part by part, each
     part with the loops of a copy. `blank`, the `Map` without items, is such a
     form too: it stores 0 in each cell of the map, because each key has no value
     and `over` is 0. These 0 go part by part, as for `none`.
   - `get x m`, `member x s` and `member x (only y)` always put the number of x
     into a new `let`, and then the number of y, also if it is a constant. In
     `get x m` and `member x s`, if the type of x holds a `Sum`, the `let` of x
     is `( number ) % v`, where v says how many values this type has. The value
     is the same, and its maximum by section 3 is below the len of the key
     cells. If `over` is 1, the result is `none`. Else a key cell of 0 gives
     `some none` for `get` and `some false` for `member`. With the key cells k,
     the cell o for `over`, and a V with n values:

   ```text
   member x s:         if o[0] { tag[0] := 0  val[0] := 0 } else { tag[0] := 1  val[0] := k[x] }
   member x (only y):  tag[0] := 1  val[0] := x == y
   get x m:            if o[0] { tag[0] := 0  has[0] := 0  val[0] := 0 }
                       else { tag[0] := 1  if k[x] { has[0] := 1  val[0] := (k[x] + (n - 1)) % n } else { has[0] := 0  val[0] := 0 } }
   ```

   Here `n - 1` is one constant.
5. For each entry except `begin`, give each part of the result its own `work`
   object. Take the `out` cells first, then the new state if the entry returns
   one. This rule also holds for a single cell and for a value that is already
   stored or did not change. The last statements copy the objects to `out`
   and `state` in the same order. So each part reads the old state.
6. The lowering removes no calculation, also if nothing reads its result.
7. Order. The `fun`s are in the order of their first `call`, entry by entry, and
   a `fun` that a different `fun` calls stands before it. The `const` and `work`
   objects are in the order in which their names first stand in the text of the
   `fun`s, with their two lists, and then of the entries. A `const` object that
   this text does not name is left out, for example a table that only the
   evaluator needs. `state`, `in`, `out` and the entries have the order of
   section 8. Names are free: no byte of an artifact depends on a name of the
   IR.

An index is the place of a cell in its object. The compiler writes it in one
form: the constant part, then `-` and the names with a negative factor, then
`+` and the names with a positive factor, each time in the order in which the
names are defined. A name with a factor m other than 1 is `x * m`. Two or more
negative names are one sum in braces `( )`. The factors of one name are added
first, and a name with the factor 0 is left out. The constant part is left out
if it is 0 and a name with a positive factor comes first. A cell or a calculated
number in an index always becomes a `let` first. Nothing else is folded.

Each statement has `let`s of its own for its indexes: one for each cell that the
indexes name, also if they name it more than one time, and one for each place
where a calculated number stands. Two cells are the same if they have the same
object and the same index. For example, `nth (nth S c) c` with a table `S` of 4
columns and `c` in the cell `T[0]` gives `let z = T[0]` and the index `z * 5`.
Each of these `let`s is a statement too: a cell inside its value, for example
`c` in `nth V (nth W c)`, belongs to this `let` and not to the statement that
the `let` is for. These `let`s, and all that they need, have this place:

- They stand directly before the statement, in the order in which the term first
  names them, from left to right. The other things that the statement needs by
  step 4 stand among them, in the same order. For example, with `b` and `c` in
  cells, `times Field (nth V c) (select b {1, 2})` gives first the `let` for `c`,
  then the `let` and the stores of the `select`, then the statement.
- For a copy with loops, they stand directly before the outermost loop of this
  copy, but inside each loop around the copy, for example the loop of a `table`.
- For the stores before a `call`, also if they are copies, they stand before the
  whole group: after all calculated arguments, and directly before the first
  store, or before the outermost loop of this store if it is a copy. They go in
  the order of the arguments and of their parts. So only stores of the group and
  their loops stand between its first store and the `call` (section 3).

### The bytes of a WASM artifact

- The sections are type, function, memory, export, code and data, in this
  order. There is no other section, and no data section without a `const`
  object. Each number has its shortest form. `i32.const` has the signed number
  with the same 32 bits.
- Type 0 has no result, type 1 has one `i32`. Both are always there. The
  functions are the `fun`s, then the entries. The memory has the same minimum
  and maximum: the smallest number of pages that holds all objects. The exports
  are `memory`, then the entries.
- Write one active data segment for each `const` object, in object order.
  Use flag 0 (implicit memory 0). Write `i32.const` with the object's address,
  then `end`, then the byte length and the little-endian cells of the object.
  Leave the padding between objects out of the segments.
- Each `let` and each `for` has its own local, in the order of the text, after
  the locals of the input test. If a function or an entry has locals, they are
  one group of `i32`. If it has none, it has 0 groups, so its code starts with
  the byte 00.
- An expression writes its left operand first. The operators are `i32.add`,
  `i32.mul`, `i32.sub`, `i32.rem_u` and `i32.eq`.
- A load or store uses natural alignment. Its encoded alignment is 0, 1 or 2
  for a cell of 1, 2 or 4 bytes. A load of 1 or 2 bytes is unsigned.
  A constant index times the cell size, plus the address of the
  object, is the `offset`, and the operand is `i32.const 0`. For each other
  index the `offset` is the address of the object, and the operand is the index,
  for 2 or 4 bytes with `i32.const 1` or `i32.const 2` and `i32.shl` after it. A
  store writes the operand, then the value.
- `let`: the value, `local.set`. `if`: the value, `if` without a result, the
  first part, `else`, the second part, `end`. `call`: `call`.
- `for`: `i32.const 0`, `local.set`, `loop` without a result, the body,
  `local.get`, `i32.const 1`, `i32.add`, `local.tee`, `i32.const c`,
  `i32.lt_u`, `br_if 0`, `end`.
- An entry starts with its input test. Each object in `tests`, in the order of
  section 6, gives a `for` over all its cells, also for one cell. The body is the
  load, `i32.const max`, `i32.gt_u`, `if`, `i32.const 1`, `return`, `end`. The
  last instruction of the entry is `i32.const 0`.

### Erased parts and refusals

Erased: types, sizes, paths, `refl`, `Fair`, `Mark`, `Columns` and `Topic`. A
definition that only saves work for the checker is not erased. Step 3 lowers it
like each other definition.

| Code | The lowering refuses |
| --- | --- |
| `IR_ORDER` | a function, a type or a size that is left after step 3. The message names the definition. |
| `IR_FORM` | a built-in form that is left after step 2 and has no rule in step 3 or step 4, for example `fold`, `unfold`, `append`, `push`, `observe`, `put`, `union`, `squash`, `residue`, or a type that needs an object and has no row in section 6, for example a large `Set` or `Map`. A definition is never refused for its name: `next` in the library is a definition, and `receive` needs it. |
| `IR_WIDTH` | a maximum or a condition of the table in section 3 fails, or a number is signed or dyadic |
| `IR_LOOP` | a loop above 4096 turns |
| `IR_ENTRY` | an entry or `net` is missing or does not have its type of section 8 |
| `IR_RULE` | a program that breaks a rule of section 2 or a condition in the list of section 3 |
| `MEM_OVER` | more memory than the cap. The message gives both numbers. |
| `IR_LIMIT` | a program that is too large for this build. The message gives the name of the cap, the number and the cap. |

`MEM_OVER` and `IR_LIMIT` are refusals of the build: the program can be correct,
but it is too large for this build. `IR_RULE` is a fault of the lowering: the
build writes no artifact. The other codes are about the program.

Two codes can fit one program. This text does not fix which of them comes first:
each of them is a right refusal. So a test of a refusal uses a program for which
only one code fits.

## 8. A peer and its host on T1

The library step reads both ends of an edge. One peer cannot do that. So an
artifact comes from three definitions that read one peer each, and `begin`. e
is the number of edges, g of generations, k of messages:

| Entry | Rumor type | In | Out | Meaning |
| --- | --- | --- | --- | --- |
| `begin` | no Rumor term | one `in` object for each `state` object, with the same len and max | | copies each `in` object to its `state` object, in the order of `state`, without a `work` object |
| `ready` | `Edge e -> Peer e g k -> Bool` | an edge | 0 or 1 | the peer has the topic and the edge is in its mesh. Changes no state. |
| `send` | `Peer e g k -> Product (Word k) (Peer e g k)` | | a row | draws coefficients, combines the span, moves the seed. It does not test `ready`. |
| `receive` | `Word k -> Peer e g k -> Product (Count k) (Peer e g k)` | a row | the rank | learns the row. It does not test `ready`. |

The command is `langc build --memory BYTES FILE FOLDER`. The memory cap is
required. FILE defines the graph `net` and the three Rumor entries.
Peers of the same type use separate instances of one `peer.wasm` file.

The table shows the types after expansion. In FILE, write `Ready e g k`,
`Send e g k` and `Receive e g k` with the same sizes, for example
`Ready 4 1 2`. These type families belong to `std/entry.rumor`.
The build checks the [content hash](STORE.md#resolved-text) of the family
before expansion. A renamed import keeps that hash. Writing out the function
type or using a separate definition that wraps the family gives `IR_ENTRY`.
The same rule holds for `net`: its type is a use of `Topology`.

The table uses [`Edge`](../std/graph.rumor), [`Peer`](../std/peers.rumor),
[`Word`](../std/span_type.rumor) and [`Count`](../std/settle.rumor).
The `Peer` parameter reads the `state` objects. Each other parameter reads an
`in` object. In a `Product` result the first part gives the `out` cells and
the second part gives the new state.

The entries have the order of this table. The `state` objects are the span, the
subscription, the key cells of the mesh, its `over`, and the two numbers of the
seed, in this order. The `in` objects are those of `begin` in the order of
`state`, then the edge, then the row of `receive`. The `out` objects are the
answer of `ready`, the row of `send` and the rank.

`begin` copies by the rule for copies in step 4 of section 7. Each of its `in`
objects has the type of its `state` object: the span has one loop for each of
its two indexes, the key cells of the mesh have one loop, and each single cell
has no loop.

- The artifact has no imports. It exports `memory` and the entries, each with no
  parameter and one result: 0, or 1 if the input test of section 4 failed. The
  column Out is not this result. It is an `out` object that the host reads after
  the result 0. On T1 all input comes from the host or from `send`, so a result 1
  means a fault of the host.
- The artifact has no name section. The build also writes the list of its objects
  (name, kind, address, len, max), so that a host can find the ports.
- A start seed inside the artifact would give one hash for each run. So the seed
  comes in through `begin`.
- The host has all other things: the graph, the schedule, loss, delay, the queues
  and the event list. The peer has no clock.
- Each edge has two queues, one for each direction. A queue is first in, first
  out. Its cap counts the frames that wait.

A frame is a way and a row. Step i of the schedule names one way, from a sender
to a receiver. The host does this, in this order:

1. Landings. It takes each frame that is due in step i out of its queue, the
   oldest first, and calls `receive` at the receiver of that frame.
2. Fate. It draws the loss and then the delay (0 to 3 steps) from the seed of the
   schedule, always, also for a closed way. This seed is not the seed of a peer.
   The fates depend only on it and on the number of the step, so a host can make
   the list of them before the run.
3. Edge test. It calls `ready` at both ends. An edge is tested only here, at
   send. If one Out cell is 0, the act is `closed` and the step ends.
4. Send. It calls `send` at the sender. This moves the seed of the sender,
   whatever comes after it.
5. Loss. If the fate is a loss, the act is `lost` and the step ends.
6. Wait. The wait is the larger of two numbers: the delay, and the steps until
   the last frame that waits on this way is due (0 if none waits). If the wait is
   0, the host calls `receive` at the receiver now, the act is `arrived` and the
   step ends.
7. Queue. If the queue of this way holds as many frames as its cap, the act is
   `full` and the frame is dropped. Else the frame goes into the queue, the act is
   `waiting`, and the frame is due in step i + wait.

Event i is the landings of step i and then its act. There are 3 places for
landings, by age: the first is for a frame that was sent 3 steps before, the
second for 2 steps, the last for 1 step. A place holds a frame and the rank of
its receiver after it, or `none` if no frame of that age is due in this step.
More than 3 frames never wait, because each step sends one frame and the longest
wait is 3 steps.

| Act | Case | Holds | Seed of the sender |
| --- | --- | --- | --- |
| `closed` | one end is not ready | nothing | stays |
| `arrived` | the wait is 0 | the frame and the rank of the receiver after it | moves |
| `lost` | the fate is a loss | the frame | moves |
| `waiting` | the wait is 1 to 3 and the queue has a place | the frame and the wait, as a `Fin 3` with the value wait - 1 | moves |
| `full` | the wait is 1 to 3 and the queue has no place | the frame | moves |

After the last step come 3 ticks, the drain. A tick counts as a step, but it has
only landings: no way, no fate, no `ready`, no `send` and no act. No frame waits
longer than 3 steps, so all queues are empty at the end, and each `waiting` in
the event list has its landing in the list.

These rules of the host do not change the artifact, because `ready`, `send` and
`receive` are separate. `send` and `receive` do not change a mesh or a
subscription, so a test at arrival would give the same list until a program
changes them during a run.

The scheduler in [`std/sched.rumor`](../std/sched.rumor) is a Rumor term for
these rules. `next_call` takes the reply to the last call and the state of the
scheduler, and gives the next call and the next state. This state holds the
clock, the frames that wait and the seed of the schedule, and no peer. A driver
does each call at the peer and gives the reply back. `langc build` has no ports
for the types of the scheduler, so it makes no module of it.

## 9. Worked example: one step of a seed

Rumor, in the library file for draws, with `A` = `mod 4093`, `B` = `mod 4091`,
`by_a` = 209, `by_b` = 219:

```text
def after : Seed -> Seed := fun (s : Seed) => pair (times A (repeat by_a (first s)) 1) (times B (repeat by_b (second s)) 1)
```

IR. A `Seed` is a pair, so it is two cells. The maxima are 209 * 4092 = 855228
and 219 * 4090 = 895710.

```text
state a 1 4092
state b 1 4090
fun after ( ) ( ) {
  a[0] := ((209 * a[0]) % 4093 + 1) % 4093
  b[0] := ((219 * b[0]) % 4091 + 1) % 4091
}
```

WASM. `a` is at address 0 and `b` at address 2. The writer puts the address into
`offset`. The operand is 0 for a constant index.

```text
(func $after
  (i32.store16 offset=0 (i32.const 0)
    (i32.rem_u (i32.add (i32.rem_u (i32.mul (i32.const 209) (i32.load16_u offset=0 (i32.const 0))) (i32.const 4093)) (i32.const 1)) (i32.const 4093)))
  (i32.store16 offset=2 (i32.const 0)
    (i32.rem_u (i32.add (i32.rem_u (i32.mul (i32.const 219) (i32.load16_u offset=2 (i32.const 0))) (i32.const 4091)) (i32.const 1)) (i32.const 4091))))
```

The value (1, 1) gives (210, 220), and (4092, 4090) gives (3885, 3873). Both
engines and the checker agree. This short form is written by hand. The lowering
does not make it. With the definitions of the library, only the `fun` `draws_1`
reaches `after`. By step 3 of section 7 the two results of `after` are two
`let`s in this `fun`. From there they come to `a` and `b` through `work`
objects, and the last of these are the objects of step 5. The two stores of the
short form do not read each other, so both forms give the same values.

## 10. Tests of an artifact

Two engines run each artifact, and they must agree: wasmtime 48.0.1 and
wasm-interp of wabt, which reports 1.0.39. wasm-interp loads one module only. For
a module with imports it stops, for example with
`error initializing module: invalid import "p0.begin"`. So the test has two
hosts:

- The merged module: the functions of the peer one time, first in the module and
  at the same addresses, then the functions of the host. The host keeps the
  `state` bytes of each peer in a bank. Before an entry it copies the bank to the
  addresses of the peer, and after it, back. It has no imports, so both engines
  run it.
- The linked host: a driver that imports the scheduler, and the entries and the
  memory of one instance of the artifact file for each peer. wasmtime runs it.

The agreement test (L14) passes only if all of these hold:

1. The artifact and the merged module have no import. The artifact has no custom
   section. Each of its functions has the same number, type, locals and code in
   both modules, and each of its data segments the same address and bytes. All
   other data and all cells of the host are above the memory of a peer.
2. The merged module gives the event list of the checker in both engines, with
   the landings of the drain.
3. The linked host gives the same list with the real artifact file.
4. The expected list is the right side of a law that the checker accepts, and a
   changed list is refused with `PATH_BOUNDARY`.
5. In both engines, for each entry and for each cell of each `in` object that it
   reads: a call with this cell at its max and the others 0 returns 0, and a call
   with this cell at max + 1, if its bytes can hold it, returns 1 and changes no
   byte. `ready` runs for each subscription and each mesh value. After one `send`
   and after one `receive`, from a state with a row in the span, the test also
   reads each `state` cell. All expected cells are right sides of laws.
6. For each `const` object, the test calculates each cell without the lowering,
   for example i % 257, and compares it with the data segment in the artifact
   file. One different cell is a failure.

Point 1 ties the run in wasm-interp to the real file. It needs no imports in both
modules, because a function number is part of a `call`. A list of events reads
only some cells of a `const` object and only some values of a mesh. Points 5 and
6 test the others.

### What the target s8-sched shows

`make s8-sched` compares the scheduler of `std/sched.rumor` with the reference
run of the library, for a ring of 4 peers with 2 messages. First it checks 88
laws in 39 files, without an engine. Then it runs the scheduler and the peer
artifact in 7 scenes with 177 calls in all:

- In the merged module, both engines must give the same states, calls and
  replies. The target writes them as 21 files of closed terms with 192 laws.
  For each call, one law checks that `next_call` and the peers of the library
  give the observed state, request and reply. One law for each scene
  is about its first state. In four scenes, one more law compares a later state
  with the reference run, and one gives the place of the scheduler there.
- The driver starts again for each observation and checks the number of calls.
  It checks that `done` is false at the start and agrees with the end request
  after each call. In `late`, call 38 first gives the end. Calls 39 and 40
  run the scheduler again to check that it stays at the end.
- 14 of the 21 files start at a later call of a scene. Each one must start at the
  last state of the file before it.
- Both engines must also give the same sum of the whole memory for each state.
  The two compares must fail with one engine in both places, and with the two
  engines changed over.
- With the linked host and the real artifact file, wasmtime must give the same
  text as the merged module for calls 1 to 28 of `slow` and 29 to 34 of `late`.
  For `late` it first runs calls 1 to 28 to reach the state at the start of
  the comparison. Each linked module must fail if any of the 4 peers is absent.
- The checker must refuse 5 wrong programs, 14 tests of 13 changed schedulers
  and 19 traces. The cases `shut` and `seed` test the same change with two laws.
  These traces come from one changed value, a wrong driver or a wrong scheduler.
  For each one the target compares the code and the name of the law.

These points are open:

- The target does not show L14. A law is about one call and not about a full
  run. No law says that the modules give the event list of the checker, so the
  points 2 and 3 above are not met.
- The linked test omits `pass`, the scenes with a closed edge and calls 35 to
  40 of `late`. It does not compare the first 28 calls of `late` individually
  or compare `work` bytes.
- The scene `late` starts at step 9 of 12. It is not a run from step 1.
- The scenes for the engines close an edge at the peers 0 and 2 only.
- In the tests where the drawn delays could put a later frame first, the queue
  must keep the frames in order. Two start seeds have laws for steps 1 to 4,
  and four have laws for steps 1 and 2 only. The laws for the other two steps
  did not fit the limits of the checker.
- No scene has a star, a grid, a ring of 8 peers or 4 messages.
- Each result of the modules depends on two test tools that are not trusted
  code. `test/s8/sched/drive.c` has the driver and the start states.
  `test/s8/sched/ports.c` takes the place of `src/build/ports.c`, because
  `langc build` has no ports for the types of the scheduler.

## 11. Limits

- The library has `ready_at` (for `ready`), `says` (for `send`) and `hears` (for
  `receive`) for one peer, a combined row for 2 and for 4 messages, the five
  acts, the landings and the drain. The bytes of an artifact depend on these
  definitions, because the order of their `let`s gives the order of the objects.
- One topic, 2 or 4 messages. The library has the drain for 4 peers only.
- A peer holds coefficients, not the symbols of the messages. To carry bytes,
  rows need more columns, and a law must say that they do not change the event
  list.
- A loop has at most 4096 turns, but a nest of loops can be long. The build can
  count the steps, because all bounds are constant.
- A build has caps of its own, for example for the number of statements, and no
  cap may cut or wrap a number: a program above one of these caps is refused with
  `IR_LIMIT`, or with `MEM_OVER` for memory.
- SHA3-256 is a definition in Rumor that is lowered like each other name. The
  library does not have this definition yet. It needs no new form of the IR and
  no rule of its own. The largest number is 12 * 1732 = 20784, and each loop has
  at most 64 turns (calculated). A count by hand, before the copy rules of
  section 7, gave 6538 bytes of `const`, at least 21504 bytes of `work`, and for
  one block at least 334848 loop turns and 231936 remainders. The copies make the
  bytes of `work` and the loop turns higher, so the build must count them again.
  The run time is not measured.
- The C code in `src/sha3.c` is only a second opinion on this definition in the
  tests. `langc build` may use it for the hashes of files, because the store uses
  it for that.
- The checker accepts one block of SHA3-256 for the empty message in two checks.
  In one check, no version that was tried fits (measured).
- The text says nothing about time, and nothing about an attacker who reads the
  memory.

Known gaps of these rules:

- No check finds a store that misses some cells (section 3).
- The input test looks at one cell at a time (section 4). So it does not find
  cells that are each in range but do not fit together.
- wasm-interp runs only the merged module. The real artifact file, linked, runs
  in wasmtime only (section 10).

## 12. Not decided

A line says so if the text above already has an answer that can still change.

- Does `call` stay? The text has it. Without it, the code of a function is there
  one time for each place of use. With the entries of section 8 and 2 messages,
  `draws_1` has two places of use. `learn_2` has one, so it is unfolded.
- Does a rule replace `NAME[e]` by `e % c` if each cell i of a `const` object is
  i % c? The two tables of 16368 bytes hold i % 257 in cell i. The build can test
  all cells, so the rule is exact. The text does not have it.
- Does the memory number include `const`? The text says yes, with a number for
  each group (section 6), because an RV32IM program must hold it too.
- Can a program reduce later, for example `(a * b + c * d) % 257`? The maximum
  permits it, and the result is the same, but it changes each hash and the counts
  of section 5. The text does not have it.
- Does a later mode need signed or 64-bit numbers? `decode` needs none, and the
  text refuses them with `IR_WIDTH`.
- Which entry gives a digest (`settle`, `ihave`), what are its ports, and what are
  the definitions for padding and for the change from lanes to `Word`? Byte
  8 * l + k of a digest has the bits 8 * k to 8 * k + 7 of lane l, the lowest
  first. A number mod 1733 is never in a port.
- Where does an RV32IM writer count the cells for local names and return
  addresses? One way is a sixth group, `frame`, that is 0 for WASM.
