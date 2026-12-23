# Rumor store (S4)

S4 is not complete. Three of its units are ready: the content hash of
each item (unit A), imports of files (unit B), and the database with the
command `langc add` and imports from it (unit C). The command
`langc hash` shows the hashes. The section
[Not in this version](#not-in-this-version) lists the parts that are open.

## Command

`langc [--db DB] hash FILE` runs the same checks as `langc check --json FILE`.
It then prints one line for each `def` and `law` of FILE, in file order.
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
2. The name of the item is `_`. The keyword `def` or `law` stays.
3. A bound name is `_vN`. N is the number of binders that are in scope
   at its binder, so the outermost binder is `_v0`. The binders are
   `fun`, `line`, `let` and the function type with a name.
4. A use of an earlier item is `#` and the content hash of that item.
5. A built-in name, a number and a field name stay.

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
| `law` to `def` | New | Same |
| The content hash of a used item | New | New only if the type uses that item |

A changed number or field name is a change of the body or of the type.
Leading zeros and parentheses that `langc fmt` removes do not change a
hash. Thus `Fin 02` and `Fin 2` have the same content hash.

The hash is of the text, not of its value. The checker does not unfold a
definition for the hash. In the example, `Set 2 Bool` and the name `Two`
give different resolved texts, although `Two` is `Set 2 Bool`. Two items
with the same resolved text have the same content hash.

## Imports

`import "path"` brings all definitions and laws of a file into scope.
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
scope. `import #HASH as name` brings one definition or law into scope.
The commands `check`, `hash` and `add` read the store that `--db DB`
gives. The default is `rumor.db` in the working folder. These rules
apply:

- A stored text is input, not proof. For each stored item the check
  compares the content hash, checks the text again, and then compares the
  type hash. It does the same for each item that the text uses.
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
- The counts of the check do not include stored items.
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

These rules apply:

- First, `add` rolls back a write that stopped in the middle, also when it
  refuses FILE later. Then the check comes. It can read the database, but
  it does not write it. After the check, `add` tests the module names. A
  file that the parser or the checker refuses, or a bad module name, adds
  nothing and does not make a database.
- One transaction contains all rows of one `add`. After a refusal the
  store has the same rows as before.
- A name with the same content hash is known. It gives no new row.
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
| `IO` | The command cannot read FILE or DB, cannot write DB, or DB is not a regular file | 2 |

## Not in this version

These parts of S4 are open:

- The reuse of typing results. Each check does all its work again.
- The commands `update`, `rename` and `export`, and the queries.
- Contracts. The checker gives `NOT_YET` for a `contract`.
- The tables for obligations and results.
