# Rumor syntax (S1)

A file is a list of imports and then a list of declarations. White space
has no meaning between tokens. The parser reads the whole file. It does
not load imports, resolve names or check types. For a parsed file with
content, `langc check` gives `NOT_YET`, because the kernel arrives in S2.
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
| STRING | Double quotes around printable ASCII on one line. The escapes are `\"`, `\\`, `\n`, `\r` and `\t`. |
| HASH | `#` and exactly 64 hex digits. |
| Punctuation | `(` `)` `{` `}` `,` `:` `:=` `->` `=>` `=` |
| Item keywords | `import` `as` `def` `law` `contract` |
| Term keywords | `fun` `Type` `Fin` `Path` `PathP` `I` `meet` `join` `refl` `quot` `cell` `cocell` `by` `let` `in` `line` `at` `transport` `hcomp` |
| Reserved | `topology` and `peer` (S7), `prove` (S13) |

A keyword is never a name. In a dotted name only the full word counts,
so `std.peer` is valid. A reserved word gives `NOT_YET` where the parser
finds it, with a hint that names its slice. Only a face uses `=`.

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
            | "quot", "(", signature, ")", "by", atom
            | "at", atom, atom
            | "transport", atom, atom, atom, atom
            | "hcomp", atom, atom, "{", [ face, { ",", face } ], "}" ;
signature   = ( "cell" | "cocell" ), "{", [ field, { ",", field } ], "}" ;
field       = NAME, ":", term ;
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
  number as an end. S2 accepts only 0 and 1.
- More atoms after `at`, `transport` or `hcomp` are arguments, so
  `at p i x` is `(at p i) x`.
- `Type` is level zero. At the head of an application it takes the next
  number as its level. Write `(Type 1)` to pass level one as an argument.
- The type of a `cocell` field is an arrow, as in `read : Id -> Post`.
- An import path has content. The four import forms are in
  [design section 10](DESIGN.md#10-modules-and-imports). S4 resolves
  them.

## Canonical form

`langc fmt FILE` prints the canonical form. It has these rules:

- Each import and each declaration is on one line. An empty line comes
  before each declaration that is not first.
- One space separates tokens, with none inside brackets.
- Only necessary parentheses stay. `(f x) y` becomes `f x y`. A `fun`,
  `line`, `let` or arrow keeps them as an argument, before an argument
  and to the left of an arrow.
- A face is `i = 0 => t`. An empty list of faces is `{}`.
- A number has no leading zeros. A hash is in lower case. `Type 0`
  becomes `Type`. Before a numeric argument the printer writes
  `(Type) 1`, for example. At the nesting limit it writes `Type 0 1`
  so the parentheses do not add a level.
- A comment above an item, inside it, or after it on its last line goes
  above the item. Each comment has its own line without trailing space.
  Comments after the last item go to the end of the file.

The fmt law: if `fmt` prints a file, then `fmt` prints the same bytes
from that output. The gate checks this for each valid fixture.

## Limits and codes

A file and its canonical text each have at most 1048576 bytes. A file
has at most 65536 syntax parts and a term nests at most 128 levels. Each
arrow, `fun` or `line` body, part of a `let`, tube, field type and pair
of parentheses adds a level.

| Code | Meaning |
| --- | --- |
| `LEX_CHAR` | A byte that no token can hold here, or a number that runs into a name. |
| `LEX_STRING` | A string without an end, an unknown escape or a byte that is not printable. |
| `LEX_HASH` | A hash without exactly 64 hex digits. |
| `PARSE_EXPECT` | Another token was necessary. The message names it. |
| `PARSE_DEPTH` | A term above the depth limit. |
| `IMPORT_ORDER` | An import after a declaration. |
| `LIMIT_SIZE` | A file, canonical text, name or number of parts above its limit. |
| `NOT_YET` | A part of the language that a later slice adds. The hint names the slice. |
| `FMT_DIFF` | `fmt --check` found a file that is not canonical. It gives the first difference. |
| `IO` | The file cannot be read or the output cannot be written. |

These parts give `NOT_YET`:

| Slice | Parts |
| --- | --- |
| S2 | Each parsed file with content. The position is that of its first item. |
| S7 | `topology` and `peer`. |
| S13 | `prove`. |

Exit 0 is success, 1 is a refusal and 2 is an IO or usage fault.
`fmt --check` needs a file argument. To format a file named `--check`
in the current directory, write `fmt ./--check`.
`check --json` writes the diagnostic in its JSON line. Each command also
writes it to stderr. After a refusal `fmt` writes nothing to stdout.
`counts.parsed` is the number of imports and declarations read before the
end or the first refusal of the parser. A bad byte after a complete
item leaves that item in the count. The other counts are 0 until S2.
