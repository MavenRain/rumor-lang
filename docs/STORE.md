# Rumor store (S4)

S4 is not complete. Two of its units are ready: the content hash of each
item (unit A) and imports of files (unit B). The command `langc hash`
shows the hashes. The section [Not in this version](#not-in-this-version)
lists the parts that are open.

## Command

`langc hash FILE` runs the same checks as `langc check --json FILE`.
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

## Not in this version

These parts of S4 are open:

- The database, and the reuse of its typing results.
- An import from the store. `import std.gossip` and `import #HASH as name`
  parse, but the checker gives `NOT_YET` at the start of the import.
- The commands `add`, `update`, `rename` and `export`, and the queries.
- Contracts. The checker gives `NOT_YET` for a `contract`.
