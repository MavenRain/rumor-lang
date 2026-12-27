# Rumor store (S4)

These units of S4 are ready: the content hash of each item (A), imports of
files (B), the database with `langc add` and imports from it (C), typing
reuse in one run (D), `langc update` (E), `langc query` and `langc rename`
(F), and `langc export` (G). The command `langc hash` shows the hashes. The
section [Not in this version](#not-in-this-version) lists what is absent.

## Command

`langc [--db DB] hash FILE` runs the same checks as `langc check --json FILE`.
It then prints one line for each `def`, `law` and `contract` of FILE, in
file order.
It prints no line for an imported item.

```text
HASH TYPEHASH NAME
```

Each hash has 64 lower-case hex digits. An empty file prints nothing.

| Result | stdout | stderr | Exit |
| --- | --- | --- | --- |
| The checker accepts FILE | One line for each item | Nothing | 0 |
| The parser or the checker refuses FILE | Nothing | The diagnostic | 1 |
| The command cannot read FILE | Nothing | The `IO` diagnostic | 2 |
| The arguments are wrong | Nothing | The usage line | 2 |

## Resolved text

The hash is SHA3-256 of a prefix and a resolved text. The resolved text
of an item is the text that `langc fmt` prints for it, with these
changes:

1. It has no comments.
2. The name of the item is `_`. The keyword `def`, `law` or
   `contract` stays.
3. A bound name is `_vN`. N is the number of binders that are in scope
   at its binder, so the outermost binder is `_v0`. The binders are the
   size parameters of a [size family](SYNTAX.md#size-families), `fun`,
   `line`, `let` and the function type with a name.
4. A use of an earlier item is `#` and the content hash of that item.
5. A built-in name, a number, a string and a field name stay. A string
   keeps its quotes and its escapes.

Only a hash token is a reference to an item. A `#` in a string is a byte of
that string, also when 64 hex digits come after it. Thus a string adds no
row to `dependencies`, and `update` does not change it.

A name means the innermost binder with that name. If there is none, it
means an earlier item, and then a built-in name. The domain of a binder
is not in its scope. The type and the value of a `let` are not in the
scope of its name.

| Hash | Hashed bytes |
| --- | --- |
| Content hash | `rumor-v1`, LF, the resolved text of the item, LF |
| Type hash | `rumor-type-v1`, LF, the resolved text of its type, LF |

The prefixes are different, so an item and a type never have the same
hashed bytes.

The size parameters of a family are in the two texts. For
`def Row (n : Size) (m : Size) : TYPE := VALUE`, the resolved text of the
item is `def _ (_v0 : Size) (_v1 : Size) : TYPE := VALUE`, and the
resolved text of its type is `(_v0 : Size) (_v1 : Size) : TYPE`. Thus a new
name for a size parameter does not change a hash.

The capacity of a set or a map is a number in the text. Thus
`Set 3 (Fin 5)` and `Set 4 (Fin 5)` have different content hashes. The
value `over` is a built-in name, so it stays in the text.

## Example

```text
def Two : Type := Set 2 Bool
def Three : Type := Set 3 Bool
def both : Two := union (only false) (only true)
```

The resolved texts of these items are:

```text
def _ : Type := Set 2 Bool
def _ : Type := Set 3 Bool
def _ : #36236ab8c828a28dc7dc7f98377270759629c86edf69f43cf3113a48887eb725 := union (only false) (only true)
```

The last line uses the content hash of `Two`. `langc hash` prints:

```text
36236ab8c828a28dc7dc7f98377270759629c86edf69f43cf3113a48887eb725 5c439b23834e407be655b84e5b0b01128df2f80e84d40fba020c2f0505a6efef Two
b10749efd56fb26049125268811d07b5c57929ce1df9b8086d3d86470a101756 5c439b23834e407be655b84e5b0b01128df2f80e84d40fba020c2f0505a6efef Three
0b0a59e6cf57f17db5ddc22451004c961d2bdb3bb1c3aadf5f680ba805154209 b05d76685e251aeef9591098f910d6ae32ebd207f7d74cbe338fa8070af91784 both
```

`Two` and `Three` have the same type, `Type`, so they have the same type
hash.

## Changes and hashes

| Change | Content hash | Type hash |
| --- | --- | --- |
| The name of the item, a bound name, white space or a comment | Same | Same |
| The name of a used item, with its uses | Same | Same |
| The body | New | Same |
| The type | New | New |
| The keyword `def`, `law` or `contract` | New | Same |
| The content hash of a used item | New | New only if the type uses that item |

A changed number, string or field name is a change of the body or of the
type.
Leading zeros and parentheses that `langc fmt` removes do not change a
hash. Thus `Fin 02` and `Fin 2` have the same content hash.

The hash is of the text, not of its value. The checker does not unfold a
definition for the hash. In the example, `Set 2 Bool` and the name `Two`
give different resolved texts, although `Two` is `Set 2 Bool`. In
`Bytes 2`, the string `"Hi"` and `cons 72 (cons 105 nil)` are equal terms,
but they also give different resolved texts. Two items with the same
resolved text have the same content hash.

## Contracts

The checker checks a `contract` as it checks a `law`. The type must be a
path, and the term must prove it. The keyword is a part of the resolved
text. Thus a definition, a law and a contract with the same type and term
have three content hashes and one type hash.

A contract is also a promise to its callers. `langc update` can give it a
new term, but not a new type. A new type gives `CONTRACT_CHANGED`. See
[Update](#update).

## Imports

`import "path"` brings all definitions, laws and contracts of a file into
scope.
`import "path" (a, b)` brings only `a` and `b`. For example:

```text
import "lib/sets.rumor" (Two, both)
def copy : Two := both
```

These rules apply:

- The path is relative to the folder of the importing file. It must name
  a regular file. A leading `/` gives `IMPORT_MISSING`. Use `..` to name
  the parent folder.
- A file is read and checked once for each folder that its path gives,
  because its imports are relative to that folder. The device and the
  inode identify the file and the folder, so a second spelling of a path
  does not read the file again, but a link from a second folder does.
- The checker checks an imported file completely. A fault in an item
  that the selection leaves out also refuses the import.
- Each file has its own scope. Helpers that a selection leaves out keep
  their meaning in the imported file, but their names are not in scope
  in the importing file.
- A file gives only the items that it declares. It does not pass on the
  items that it imports.
- An imported item has the content hash that its own file gives.
- Two imports can give one name if the content hashes are equal. If they
  are different, the second import gives `IMPORT_AMBIGUOUS`. A
  declaration with an imported name gives `NAME_DUPLICATE`.
- A repeated import shares existing bindings. A whole import after a
  selection brings the remaining names into scope.
- One check reads at most 32 files. The root file is one of them.

[SYNTAX.md](SYNTAX.md#limits-and-codes) gives the codes, the limits and
the form of a diagnostic in an imported file.

### Imports from the store

`import Module` brings all current names of one module of the store into
scope. `import #HASH as name` brings one definition, law or contract into
scope.
The commands `check`, `hash` and `add` read the store that `--db DB`
gives. The default is `rumor.db` in the working folder. These rules
apply:

- A stored text is input, not proof. For each stored item the check
  compares the content hash, checks the text again, and then compares the
  type hash. It does the same for each item that the text uses. It checks
  the body of a [size family](#size-families) only at the sizes that a use
  gives.
- A stored text can use only hashes, its own bound names and the built-in
  names. It cannot use a name of the importing file.
- The check opens the store at the first import that needs it. It only
  reads, and it does not make a store. `add` reads its imports from the
  store that it writes. Before that, it rolls back a write that stopped
  in the middle. See [The journal file](#the-journal-file).
- A module without names gives nothing. This is not a fault.
- A file does not pass on the items that it imports from the store.
- The rules above for two imports of one name apply to files and to the
  store together.
- The hash can have upper-case digits.
- The counts of the check do not include stored items. Only `families` and
  `families_unused` include the stored size families.
- One check reads at most 4096 stored definitions and 32 MiB of their
  text. Above that it gives `IMPORT_LIMIT`.
- Each stored item can use the fuel of one declaration. This fuel counts in
  the total of the check, one time for each item. Each import from the
  store also uses 8192 units, as an import of a file does.

The diagnostic points to the module or the hash in the import:

| Code | Cause | Exit |
| --- | --- | --- |
| `IMPORT_MISSING` | There is no store, or it has no such module or hash | 1 |
| `STORE_INVALID` | DB is not a Rumor store, or a stored item is damaged or not correct | 1 |
| `CHECK_FUEL` | A stored item needs more than the limits of the checker, or the check needs more than its total of fuel | 1 |
| `IO` | The command cannot read DB, DB is not a regular file, or an earlier write to DB stopped in the middle | 2 |

## Database

`langc [--db DB] add FILE` checks FILE and adds the items of FILE and of
all files that it imports. The default DB is `rumor.db` in the working
folder. The command makes a new store if DB does not exist or is empty.
An SQLite database with no tables must also have a zero application ID
and a zero user version before Rumor can use it as a new store. A file of
one byte is not empty. It gives `STORE_INVALID`.

DB must be a regular file or a link to one. All other kinds of file give
`IO`. If DB is a link to an absent file, `add` makes the store at the
target of the link. `add` needs write permission on the store file, also
when the store has all the items.

Each file is one module. The module name is the file name without
`.rumor`. It must be a name or a name with dots, and not a reserved word.
It has the spelling of the given path, also on a disk that ignores case.
Two files of one `add` must have different module names.

| Table | One row for each |
| --- | --- |
| `definitions` | Content hash, with the type hash and the resolved text |
| `dependencies` | Item and item that it uses, both by content hash |
| `modules` | Module |
| `names` | Module and item name, with the current content hash |
| `history` | Hash that a name got, in order |

The columns `names.id` and `history.seq` are numbers of one store. See
[Export](#export).

These rules apply:

- First, `add` rolls back a write that stopped in the middle, also when it
  refuses FILE later. Then the check comes. It can read the database, but
  it does not write it. After the check, `add` tests the module names. A
  file that the parser or the checker refuses, or a bad module name, adds
  nothing and does not make a database.
- One transaction contains all rows of one `add`. After a refusal the
  store has the same rows as before.
- A name with the same content hash is known. It gets no new name row.
- If another program deleted the row of `definitions` of a known item, `add`
  puts that row back. If the item uses other items, its rows of
  `dependencies` must also be absent, and `add` puts them back too. If they
  are still there, `add` gives `STORE_INVALID`.
- A name with a different content hash gives `STORE_CONFLICT`. The names
  of other modules have no effect.
- `add` does not remove a name that the file no longer has.
- Two names with one content hash share one definition.

Before it adds rows, `add` checks the store ID, the version and the
schema. The definition of each table in the list above must be the one
that Rumor makes, and the store must have no trigger and no view. An
additional table is permitted. `check` and `hash` do the same test when
they open the store.

For a definition that it uses again, `add` compares the type hash, the
resolved text and the set of dependencies. For an existing name, the last
hash in its history must match the name row. The command does not scan
other definitions.

A store file that is cut in the middle is damaged. It gives
`STORE_INVALID`, and neither `check` nor `add` changes it.

### The journal file

During a write, SQLite keeps the old pages of the store in the file
`DB-journal`, in the folder of the store file. At the end of the write it
removes the journal. If the write stops in the middle, the two files stay.
The next `add` rolls back, also when it refuses FILE: it gives the old
rows back and removes the journal. Until then, `check` and `hash` give
`IO` when they open the store. They change neither file.

If `add` can write the store file but not its folder, it gives the old
rows back but cannot remove the journal. Then it gives `IO` and adds
nothing. Permit writes in the folder and run `add` again.

Do not delete `DB-journal`, and copy it together with DB. Without the
journal, a store with only a part of a write can look good.

### Result of add

The command prints one JSON line. `added` counts the items with a new
name row, and `known` counts the items that had one. After a refusal both
are 0.

```text
{"schema":"rumor-add-v1","ok":true,"counts":{"added":3,"known":0},"diagnostics":[]}
```

A diagnostic has the form that `langc check --json` uses, and stderr has
the same text. The codes of the parser and the checker stay the same.

| Code | Cause | Exit |
| --- | --- | --- |
| `STORE_NAME` | A file name gives no module name, or two files give the same one | 1 |
| `STORE_CONFLICT` | The store has another definition with this module and name | 1 |
| `STORE_INVALID` | DB is not a Rumor store, has another version, or is damaged | 1 |
| `LIMIT_SIZE` | The resolved text of one item has more than 1048576 bytes | 1 |
| `PARSE_DEPTH` | The parentheses around a resolved hash after `Fin` take the term above 128 levels | 1 |
| `IO` | The command cannot read FILE or DB, cannot write DB, or DB is not a regular file | 2 |

### Size families

`add` puts a [size family](SYNTAX.md#size-families) into the store as one
row of `definitions`. The row has the text and the two hashes that
[Resolved text](#resolved-text) gives. For example, the text of
`def F (n : Size) : Type := Fin n` is
`def _ (_v0 : Size) : Type := Fin _v0`.

**`add` does not check a size family for all sizes.** It checks the body
only at the sizes that the uses in its run give:

- `add` also stores a size family without a use. It then checks the body at
  no size.
- Thus a stored law with size parameters is not a proof for all sizes. The
  store does not show the sizes that were checked.
- The answer of `add` does not show a size family without a use.
  `check --json` counts these size families in `families_unused`.

For example, `add` stores this law, but the law is false at each size:

```text
law wrong (n : Size) : Path (Fin 2) 0 1 := refl
```

These rules apply to an import of a stored size family:

- The check compares the content hash and the type hash with the row. Then
  it checks the body at each size that a use gives, as for a size family of
  a file.
- `families` in the answer of `check --json` includes the stored size
  families that the check loads.
- If the body is wrong at the size of a use in FILE, the check gives the
  code of the fault in the body. The position is the use in FILE.
- The part `family` of this diagnostic has the name, the sizes, `line` and
  `col`. Here `line` and `col` are a place in the stored text, and not in a
  file. The stored text is one line. For `wrong 3` the part is
  `"family":{"name":"wrong","sizes":[3],"line":1,"col":42}`.
- If the fault is in a second size family that the stored text uses, `name`
  is `#` and the content hash of the second one.
- If a stored item uses a size family at a size where the body is wrong, the
  import gives `STORE_INVALID`. A damaged row gives the same code. The
  position is the import.
- The limits `CHECK_FUEL`, `FAMILY_LIMIT`, `POLY_LIMIT` and `IMPORT_LIMIT`
  keep their own codes.
- The parsed copies of stored size families count in the limit of 32 MiB for
  stored texts. Above it the code is `IMPORT_LIMIT`.

The other commands do this with a stored size family:

- `rename` changes its name.
- `export` writes it with the names `_v0`, `_v1` and so on for the size
  parameters.
- `update` accepts size families in the checked files and in the store. See
  [Size families in an update](#size-families-in-an-update).
- `query` accepts a size family as ITEM and as a row of the answer. The type
  that the form `type` gives starts with the size parameters, for example
  `(_v0 : Size) : Path (Fin 2) 0 1`. Thus the type of a stored law shows that
  the law depends on a size.
- `query` does not check the body of a size family at any size. An answer does
  not show that a law with size parameters is correct.
- The type hash of a size family includes its size parameters. Thus
  `find-by-signature` with the hash of a type without size parameters never
  finds a size family.

## Rename and queries

`langc [--db DB] rename MODULE.OLD NEW` changes the name of one item.
`langc [--db DB] query FORM ARG` reads the store and does not change it.
Neither command makes a store. The default of DB is `rumor.db`.

### Rename

`rename` first rolls back a write that stopped in the middle, as `add`
does. Then it tests NEW, and then it opens the store. These rules apply:

- NEW is a name without a module. It must not be a reserved word, and the
  module must not have an item with this name. The old name is also such an
  item.
- One transaction changes the name row and adds one row to its history. The
  definition and its hash stay, so no other item changes.
- The history belongs to the name row, not to the name. A rename adds the
  current hash again. Thus a history row that is equal to the row before it
  is a rename.
- After the rename, OLD has no history and is free. If you add a file that
  still has OLD, `add` makes a new name row for the same definition and
  counts it in `added`. NEW stays.
- The last hash in the history must match the name row.

```text
{"schema":"rumor-rename-v1","ok":true,"counts":{"renamed":1},"diagnostics":[]}
```

### Forms

ITEM is `MODULE.NAME` or `#HASH`. The digits of a hash can be upper case.
The `#` of a hash is optional.

| FORM | ARG | Rows |
| --- | --- | --- |
| `name` | `MODULE.NAME` | The item |
| `hash` | HASH | The item with its resolved text |
| `type` | ITEM | The type hash and the resolved type |
| `refs` | ITEM | The items that ITEM uses directly |
| `callers` | ITEM | The items that use ITEM directly |
| `dependents` | ITEM | The items that use ITEM, directly or through other items |
| `affected` | ITEM | The dependents that have a name, in the order of an update |
| `history` | `MODULE.NAME` | The hashes that the name row had |
| `find-by-signature` | TYPEHASH | The items with this type hash |
| `topology` | ITEM of type `Topology n e` | Each edge: its two ends, link kind, frame cap and queue cap |
| `frames` | ITEM of type `Topology n e` | The frame cap of each edge |
| `frames` | ITEM of type `Topic g k s` | One row with the sizes of a packet in bytes |
| `width` | ITEM of type `Topic g k s` | One row with the mode and two widths in bits |
| `memory` | ITEM of type `Topology n e` | The queues of each edge, and then a row for the total |

The answer is one JSON line. A row for an item has this form:

```text
{"hash":HASH,"type_hash":TYPEHASH,"kind":KIND,"names":["MODULE.NAME"]}
```

KIND is `def`, `law` or `contract`. `names` has all current names of the
definition, in the order of the module and then of the name. It can be
empty. The form `hash` adds the field `text` at the end. A row of `type` has
the fields `type_hash` and `type`. A row of `history` has the field `hash`.

The rows are in the order of the content hash, with two exceptions here and
the forms in [Queries about a network](#queries-about-a-network):

- `history` starts with the oldest hash. The order follows the column `seq`.
  If the largest sequence number (9223372036854775807) is in use, a command
  that needs another history row gives `STORE_INVALID` and rolls back.
  Reading the history and repeating an unchanged update still work.
- `affected` puts each item after all items that it uses. The first key is
  the longest path of uses from ITEM, and the second key is the hash. ITEM
  is not in the answer.

`refs`, `callers`, `dependents`, `affected` and `find-by-signature` can give
no rows.

### Queries about a network

The forms `topology`, `frames`, `width` and `memory` read a graph or a topic.
The type of ITEM is `Topology n e` of `std/graph.rumor` or `Topic g k s` of
`std/gossip.rumor`, with a number for each size. An item of another type, a
size family and a function give `QUERY_TYPE`.

The file `test/s7/query/net.rumor` has a graph of four peers and a topic with
4 messages of 1 symbol each.

```text
def ends : Edge 3 -> Arc 4 := fun (x : Edge 3) => select x {pair 0 1, pair 1 2, pair 3 2}
def wires : Edge 3 -> Wire := fun (x : Edge 3) => select x {pair memory (pair 1500 16), pair webrtc (pair 900 0), pair radio (pair 64 256)}
def net : Topology 4 3 := edges 4 3 ends wires
def news : Topic 1 4 1 := topic 1 4 1
```

These commands put the file in a new store and read the two items. Each
answer is one line:

```text
langc --db build/net.db add test/s7/query/net.rumor
langc --db build/net.db query topology net.net
{"schema":"rumor-query-v1","ok":true,"form":"topology","rows":[{"edge":0,"from":0,"to":1,"link":"memory","frame":1500,"queue":16},{"edge":1,"from":1,"to":2,"link":"webrtc","frame":900,"queue":0},{"edge":2,"from":3,"to":2,"link":"radio","frame":64,"queue":256}],"diagnostics":[]}
```

The other forms have these rows for the same store:

| Query | Rows |
| --- | --- |
| `frames net.news` | `{"coefficients":8,"symbols":2,"header":44,"packet":54}` |
| `width net.news` | `{"mode":"decode","value_bits":9,"packet_bits":16}` |
| `memory net.net` | `{"edge":0,"queues":2,"packets":16,"bytes_each":1500}`, a row of this form for each other edge, and then `{"total":"not known before S8"}` |

A row of `frames` for a graph has the fields `edge` and `frame`.

- The rows of a graph are in the order of its edges.
- `frame` and `bytes_each` are the frame cap of the edge in bytes. `queue`
  and `packets` are the queue cap in packets, for one direction of the edge.
  `queues` is 2, because each direction has its own queue.
- `coefficients`, `symbols`, `header` and `packet` are bytes. The packet has
  the three other parts in it.
- `value_bits` is the width of a number modulo 257. `packet_bits` is the
  width of such a number in a packet.
- The memory of a whole program is not known before S8. So the last row of
  `memory` has a text and not a number.

These four forms check ITEM and the items that it uses in the store. The
query then gets fresh fuel to read the value. All edges share this fuel.
Two edges can each fit alone and still give `CHECK_FUEL` together. A query
of `frames` on a topic with a packet above 2046 bytes gives `FINITE_INDEX`.
After a fault there are no rows.

A query finds `MODULE.NAME` by its row in the table `names`. If somebody
changes that row by hand to the hash of another checked item, the answer is
about the other item. These four forms do not read the history, so they do
not find such a change.

### Limits and tests of a query

An answer has at most 4096 rows and 4194304 bytes of rows. For `dependents`
and `affected`, the limit of 4096 also applies to the items that the query
finds, with or without a name. Above a limit, the query gives `QUERY_LIMIT`
and no rows. It never gives a part of an answer. If the check and the reading
of the graph succeed, 4096 edges fit the row limit of `topology` and `frames`.
The last row of `memory` gives the total, so at most 4095 edges fit. For
4096 edges `memory` gives `QUERY_LIMIT`.

Another program can write the store, so a query tests each value before it
prints it. The text of an item must have the content hash and the type hash
of its row. Each name must be a name of the language, and each hash must
have a definition. `refs` and `callers` read only direct uses and refuse an
item that uses itself. `dependents` and `affected` refuse each cycle that
they find. After such a refusal there are no rows.

For `history` and `rename`, the last hash of the history must match the
name row. The other forms do not read the history, so they do not find such
a fault.

A query does not compare the rows of `dependencies` with the texts. Only the
four forms about a network check an item again. The answer of each other form
is a report about the store. It is not evidence that an item passed the
checker.

If an earlier write stopped in the middle, a query gives `IO`, as `check`
does. `add` and `rename` can give the old rows back.

If another program sets the store to WAL mode, a query gives `IO` until a
write command such as `rename` opens the store.

### Codes of rename and query

| Code | Cause | Exit |
| --- | --- | --- |
| `STORE_MISSING` | DB does not exist or is empty | 1 |
| `STORE_UNKNOWN` | The store has no such item, or the ARG has a wrong form | 1 |
| `STORE_NAME` | NEW is not a name or is a reserved word | 1 |
| `STORE_CONFLICT` | The module has an item with the name NEW | 1 |
| `STORE_INVALID` | DB is not a Rumor store, or a value in it fails a test | 1 |
| `QUERY_LIMIT` | The answer is above a limit | 1 |
| `QUERY_TYPE` | The form cannot read an item of this type, or a part of the value is not a pair, a case or a number | 1 |
| Checker codes such as `CHECK_FUEL` and `FINITE_INDEX` | A network query cannot check the item or read its value within the limits of the checker | 1 |
| `IO` | The command cannot read DB, or `rename` cannot write it | 2 |

An unknown FORM gives the usage line and exit 2.

## Export

`langc [--db DB] export DIR` writes one source file for each module of the
store. The file of the module `lib.sets` is `DIR/lib.sets.rumor`. The
default DB is `rumor.db` in the working folder. The command only reads the
store, and it opens the store with the same tests as `check`.

DIR must be a new folder or an empty one, and its parent folder must
exist. A module without names gives an empty file.

These rules apply:

- A file has the current names of its module, in the form that `langc fmt`
  prints. A stored text has no comments, so the file has none.
- A contract is exported as `contract NAME : TYPE := BODY`, and `add` accepts
  it again as a contract.
- The items are in name order, but an item comes after the items that it
  uses. An item with the name of a built-in comes after all other items
  that use that built-in name.
- The imports come first. There is one `import` line for each module that
  gives a name. These lines are in the name order of the modules, and the
  names in each list are in name order. The order of the uses has no effect.
  Name order compares bytes, so `Gamma` comes before `beta`. For example:

  ```text
  import "m1.rumor" (Abc, zed)
  import "m2.rumor" (Gamma, beta)
  ```

- The bound names are `_v0`, `_v1` and so on. If the module uses or
  declares such a name, the prefix is `_v1_` or the next free one.
- If a used definition has names in the same module, the file uses the one
  that can come first. Usually this is the first in name order. A name that
  hides a built-in name must wait for the items that use the built-in name.
- If the module has no name of the definition, or if each of its names comes
  too late for an item, the file imports a name from the file of another
  module. All uses in the file then have the imported name. No exported file
  has an import of a hash.
- The command makes the files in sweeps over the modules, in name order. It
  makes a file when the files that are already complete have a name for each
  definition that the file must import. An imported name is the first one of
  these complete files, in module and name order, that has no other meaning
  in the module. Thus a file that is made later gives no name, also if its
  name is first in that order. If each possible name belongs to another
  import, that import takes a different name of its definition, if there is
  one.
  Thus `EXPORT_AMBIGUOUS` occurs only when no selection gives a name to each
  definition without a name in the module.
- An import in place of an own name is selected in the order of the items,
  and the command does not go back to select a different definition for it.
  If two definitions can only have the same imported name, `EXPORT_SCOPE` or
  `EXPORT_CYCLE` can thus occur when a different selection is possible.
- The command does not select a name again to stay below a limit. Thus
  `EXPORT_LIMIT` can occur when a different selection needs fewer files.
- The history is not exported. A definition without a current name is not
  exported. If an item uses it, the export is refused.

Before the command writes a file, it reads the text of each file again. It
compares each name, content hash and type hash with the store. If adding
all the exported files to a new store succeeds, the new store has the
same modules, names, hashes and texts. A store written by another
program can hold an item with the right hashes that the checker
refuses. `check` and `add` refuse such an item, but `export` does not.

The export does not run the checker. Even if each item fits its own fuel
limit, the whole file with its imports can exceed the total fuel limit.
The export does not use the rows of `dependencies` as evidence. An export
and a new `add` do not keep the columns
`names.id` and `history.seq`.

If a write fails, the command removes the files that it made. It also
removes DIR if it made DIR. If a removal fails, the message says that the
target is not clean, and `file` is still the file of the failed write. A
process that is killed can leave a part of the files.

### Result of export

The command prints one JSON line. After a failure both counts are 0.

```text
{"schema":"rumor-export-v1","ok":true,"counts":{"modules":3,"items":8},"diagnostics":[]}
```

In a diagnostic, `file` is the name of the file in DIR and `def` is the
item. Each is there only if the fault has one.

| Code | Cause | Exit |
| --- | --- | --- |
| `EXPORT_CYCLE` | Modules use definitions of each other, and no other module has a name that they can import | 1 |
| `EXPORT_UNNAMED` | An item uses a definition that has no current name | 1 |
| `EXPORT_AMBIGUOUS` | Each name of a used definition has another meaning in the module, and no selection of the imports changes that | 1 |
| `EXPORT_SCOPE` | An item hides a built-in name, no order of the items is correct, and no import that the command selects helps | 1 |
| `EXPORT_NAME` | A module name has more than 249 bytes, or two names differ only in case | 1 |
| `EXPORT_LIMIT` | A file is above a limit of the parser, or needs more than 32 files with its imports. The store has more than 65536 names or modules, or more than 256 MiB of text | 1 |
| `EXPORT_FOLDER` | DIR is a file or a folder that is not empty | 1 |
| `STORE_MISSING` | DB does not exist or is empty | 1 |
| `STORE_INVALID` | DB is not a Rumor store, has another version, or is damaged | 1 |
| `IO` | The command cannot read DB, cannot read or write DIR, or an earlier write to DB stopped in the middle | 2 |

## Update

`langc [--db DB] update FILE` checks FILE as `add` does, and then gives the
names of the checked files their new definitions. The checked files are FILE
and all files that it imports. If there is no store, or the store is empty,
`update` adds all items as `add` does.

One write transaction contains the compare, the checks and all rows:

1. An item with the hash of its name row is known. An item without a name row
   is added. Each other item is changed: its name row has an old hash, and
   the item has a new one.
2. A definition is affected if it uses an old hash, directly or not, and a
   current name reaches it. A definition without a name between an old hash
   and a definition with a name is also affected. It gets a new text and a
   check, but it is not in the output.
3. In each affected definition, the new hashes replace the old ones. Only a
   hash token changes.
4. The checker reads each new text as it reads a stored text. All checks are
   complete before the first row is written.
5. The definitions, their dependencies, the name rows and the history are
   written. The old definitions stay.

An item of a checked file is not calculated a second time. It keeps the
versions that its check used. The level of an affected definition is the
longest path of uses from a changed item, before the change. The path can go
through another changed item.

One update can move at most 4096 affected definitions and 32 MiB of their
stored text. A definition with two names counts one time. A definition
without a name also counts. The items of the checked files do not count.

Before `update` changes the text of an affected definition, it compares the
hash tokens in that text with the rows of that definition in
`dependencies`. If the two sets are not equal, `update` refuses the store
with `STORE_INVALID` and exit status 1, and the store does not change.

`update` finds callers with the rows of `dependencies`. If another program
removed a row, a caller can keep its old version, and `update` does not
report it. Before such an update, an `export` and an `add` to a new store
make the rows again. After it, the old version can have no current name, and
then `export` gives `EXPORT_UNNAMED`.

### Consequences

- A stored text names what it uses by hash and not by name. If `A.x` and
  `B.y` have one hash and `A.x` is changed, all callers of that hash get the
  new `A.x`. This is also true for a caller that was written with `B.y` or
  with `import #HASH`. `B.y` itself stays.
- `update` does not remove a name that FILE no longer has. If that item is
  affected, it moves.
- The checker does not check an unaffected definition again, unless a checked
  item uses it. Nothing is claimed about the others.
- A law with an unchanged type can become false when a definition below it
  changes. For example, `law l : Path Bool b true := refl` is false after a
  change of `b` from `true` to `false`. The type hash of `b` is the same.
  Thus each affected item is checked again. The next part gives the rule for
  an affected size family.

### Size families in an update

An affected [size family](#size-families) gets a new text and a new hash, as
each other affected definition does. `update` checks its body only at the
sizes that its users give. The users are items of the checked files, stored
items that these files import, and affected definitions. These rules apply:

- If the body is wrong at the size of a use in an affected definition, the
  code is `UPDATE_REFUSED`. The field `def` has the definition with the use,
  and not the size family.
- A size family without a use gets no check of its body, as with `add`. Thus
  a stored law with size parameters is not a proof for all sizes, also after
  an `update`. The list `affected` can have the name of such a law, but it
  does not show that the body had no check.
- An item can become a size family, and a size family can become an item
  without sizes. The number of sizes can also change. The checker must accept
  the text of each affected user with the new hashes. If it does not, the
  code is `UPDATE_REFUSED`, and `def` has the refused definition.
- A contract cannot have size parameters. If a contract becomes a `def` or a
  `law` with size parameters, the code is `CONTRACT_CHANGED`.
- Two limits are for the full run: the checked files, the stored items that
  they import and all affected definitions together. The stored texts and the
  parsed copies of size families have at most 32 MiB, or the code is
  `IMPORT_LIMIT`. The run does at most 1024 checks of size families at
  different lists of sizes, or the code is `FAMILY_LIMIT`. Above a limit the
  store does not change.

### Typing reuse

A row of the store is a claim and not evidence, because another program can
write the file. No typing result goes into the store, and none is read from
it. A result is used again only in the same run, for an item with the same
content hash and the same bytes of resolved text, after the first check of
that item succeeded. The parse, the resolution and the hash of the text
always occur. One run keeps at most 32 MiB of these texts. It checks more
items, but it does not keep their results.

If two imports give one stored definition, the run checks it one time. This
is not a reuse, and `reused` does not count it. If an affected definition
uses an item of a checked file, `update` reuses the result of that item, and
`reused` counts it.

For this reason there are no tables for obligations and results. An
obligation is a definition whose text starts with `law` or `contract`.

### Result of update

The command prints one JSON line with the schema `rumor-update-v1`. The
fields `ok`, `counts` and `diagnostics` are first, as in the line of `add`.
`counts` is for the items of the checked files, and a changed item is known,
because the store had its name row. These fields follow:

| Field | Contents |
| --- | --- |
| `added` | A list of `{"name":"M.N","hash":"H"}` |
| `changed` | A list of `{"name":"M.N","old":"H","new":"H"}` |
| `affected` | The same form as `changed`, without the names of the checked files |
| `checked` | The number of items that the checker typed in the full command: items of the checked files, stored items that they import, and affected definitions. A size family counts one time for each list of sizes at which its body is checked |
| `reused` | The number of items in the full command that got the result of an equal item |

`added` and `changed` are in the order of module and then name. `affected` is
in the order of level, old hash, module and then name. After a refusal the
lists are empty, all numbers are 0, and the five tables stay as they were.

`update` gives the codes of `add`, but not `STORE_CONFLICT`, and these:

| Code | Cause | Exit |
| --- | --- | --- |
| `CONTRACT_CHANGED` | A name has a contract, and its new definition is not a contract or has another type hash | 1 |
| `UPDATE_REFUSED` | The checker refuses an affected definition with the new hashes. The message has the code of the checker | 1 |
| `UPDATE_AMBIGUOUS` | Two changed names have one old hash and different new hashes, and an affected definition uses the old one | 1 |
| `UPDATE_LIMIT` | More than 4096 affected definitions, or more than 32 MiB of their text | 1 |
| `CHECK_FUEL` | An affected definition or the total reaches a limit of the checker | 1 |
| `IMPORT_LIMIT`, `FAMILY_LIMIT` | Also, the full run is above a limit for [size families](#size-families-in-an-update) | 1 |
| `STORE_INVALID` | Also, in the rows that the update uses: a cycle, a row without its definition, a stored text with an incorrect hash, or hashes that differ from `dependencies` | 1 |

For `CONTRACT_CHANGED`, `UPDATE_REFUSED`, `CHECK_FUEL`, `IMPORT_LIMIT` and
`FAMILY_LIMIT`, the diagnostic of an affected definition has its name in the
field `def`: `Module.name`, or `#HASH` with the old hash if it has no name.
The position is that of the first changed item that it uses, directly or not.
If more than one definition is refused, the first one in the order of level
and then old hash is in the diagnostic. `UPDATE_AMBIGUOUS` has the position of
the later one of the two changed names.

## Not in this version

- A store of typing results. Each run checks its items again. See
  [Typing reuse](#typing-reuse).
- Tables for obligations and results.
- A command that removes a name, a module or a definition.
- The memory of a whole program in the query `memory`. Its last row says
  that the total is not known before S8.
