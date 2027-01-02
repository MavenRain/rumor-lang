TCC ?= tcc
CFLAGS ?= -Wall -Werror
BUILD := build
LANGC := $(BUILD)/langc
SOURCES :=src/main.c src/lex.c src/parse.c src/print.c src/kernel.c src/eval.c src/path.c src/compose.c src/finite.c src/count.c src/data.c src/monoid.c src/grid.c src/vector.c src/table.c src/set.c src/sha3.c src/identity.c src/load.c src/import.c src/stored.c src/store.c src/reuse.c src/family.c src/update.c src/query.c src/export.c
HEADERS := src/syntax.h src/kernel.h src/finite.h src/sha3.h src/identity.h src/load.h src/store.h src/update.h src/query.h src/export.h src/gossip.h
BUILD_SOURCES := $(addprefix src/build/,cells.c command.c forms.c ir.c lower.c ports.c tree.c unfold.c wasm.c)
BUILD_HEADERS := $(addprefix src/build/,cells.h command.h ir.h lower.h tree.h wasm.h)

S1 := $(BUILD)/s1
S1_FORMS := $(patsubst test/s1/%.rumor,$(S1)/%.form,$(wildcard test/s1/*.rumor))
S1_FAULTS := $(patsubst test/s1/%.bad,$(S1)/%.refusal,$(wildcard test/s1/*.bad))
S1_LIMITS := $(patsubst %,$(S1)/%.refusal,depth name size arena)
STATUS := 1

# A .rumor file with a .stderr file is refused. Each other one is valid. A
# .bad file is a parser refusal. The two arena inputs are made by a rule.
S2 := $(BUILD)/s2
S2_NAMES := $(patsubst test/s2/%.rumor,%,$(wildcard test/s2/*.rumor))
S2_ERRORS := $(patsubst test/s2/%.stderr,%,$(wildcard test/s2/*.stderr))
S2_VALID := $(patsubst %,$(S2)/%.valid,$(filter-out $(S2_ERRORS),$(S2_NAMES)))
S2_REFUSED := $(patsubst %,$(S2)/%.refused,$(filter $(S2_ERRORS),$(S2_NAMES)))
S2_FAULTS := $(patsubst test/s2/%.bad,$(S2)/%.refusal,$(wildcard test/s2/*.bad))
S2_FULL := $(S2)/arena-full.valid
S2_OVER := $(S2)/arena-over.refused
# Each item has its own text, because an equal item uses no new cells.
arena_runs = for i in $$(seq $(1)); do echo "def run$$i : I := let n : Fin $$i := 0 in step 0"; done

# A .rumor file with a .fmt file has undefined names: only fmt reads it. One
# with a .stderr file is refused. A .bad file is refused by the parser.
S3 := $(BUILD)/s3
S3_FORMS := $(patsubst test/s3/%.fmt,$(S3)/%.form,$(wildcard test/s3/*.fmt))
S3_ERRORS := $(patsubst test/s3/%.stderr,%,$(wildcard test/s3/*.stderr))
S3_NAMES := $(filter-out $(patsubst $(S3)/%.form,%,$(S3_FORMS)),$(patsubst test/s3/%.rumor,%,$(wildcard test/s3/*.rumor)))
S3_VALID := $(patsubst %,$(S3)/%.valid,$(filter-out $(S3_ERRORS),$(S3_NAMES)))
S3_REFUSED := $(patsubst %,$(S3)/%.refused,$(filter $(S3_ERRORS),$(S3_NAMES)))
S3_FAULTS := $(patsubst test/s3/%.bad,$(S3)/%.refusal,$(wildcard test/s3/*.bad))

# A .hashes file has one row for each item: hash, type hash and name.
S4 := $(BUILD)/s4
# Require both files even when a previous run left a .hashed stamp.
S4_INPUTS := $(filter-out test/s4/refused.rumor,$(wildcard test/s4/*.rumor))
S4_CASES := $(sort $(basename $(S4_INPUTS) $(wildcard test/s4/*.hashes)))
S4_HASHED := $(patsubst test/s4/%,$(S4)/%.hashed,$(S4_CASES))

# The roots of the import tests. The files in lib are only imported. Each
# chain needs generated files. A root with a .stderr file is refused.
S4_ROOTS := $(patsubst test/s4/import/%.rumor,%,$(wildcard test/s4/import/*.rumor))
S4_ERRORS := $(patsubst test/s4/import/%.stderr,%,$(wildcard test/s4/import/*.stderr))
S4_VALID := $(patsubst %,$(S4)/%.valid,$(filter-out $(S4_ERRORS),$(S4_ROOTS)))
S4_REFUSED := $(patsubst %,$(S4)/%.refused,$(filter $(S4_ERRORS),$(S4_ROOTS)))
S4_LINKED := $(patsubst test/s4/import/%.hashes,$(S4)/%.linked,$(wildcard test/s4/import/*.hashes))
S4_LIB := $(wildcard test/s4/import/lib/*.rumor)
S4_FROM := $(patsubst test/s4/from/%.rumor,$(S4)/%.from,$(wildcard test/s4/from/*.rumor))
S4_MORE := $(patsubst test/s4/more/%.rumor,$(S4)/%.more,$(wildcard test/s4/more/*.rumor))
S4_CONTRACTS := $(patsubst test/s4/contract/%.rumor,$(S4)/%.contract,$(wildcard test/s4/contract/*.rumor))
S4_CHAIN := $(wildcard test/s4/import/chain-*.rumor)
S4_CHECKS := $(addprefix $(S4)/,scopes.ok replaced.ok repeated.ok relative.ok lifetime.ok store-reuse.ok stored.ok starved.ok)
S4_BROKEN := $(addprefix $(S4)/,history.broken current.broken missing.broken extra.broken)
S4_STORES := $(addprefix $(S4)/,store-grow.ok store-fresh.ok store-names.ok store-damaged.ok store-integrity.ok store-scope.ok store-forms.ok store-hot.ok store-byte.ok cut-add.ok) $(S4_BROKEN)
S4_CHANGED := $(patsubst test/s4/changed/%.sql,$(S4)/%.changed,$(wildcard test/s4/changed/*.sql))
S4_KEPT := $(patsubst test/s4/kept/%.sql,$(S4)/%.kept,$(wildcard test/s4/kept/*.sql))
S4_STORES += $(S4_CHANGED) $(S4_KEPT)

# The tests of query and rename. Each group has a .cases file. A group in
# S4_ASK_SQL has its own store, which a .sql file makes from the store graph.
# The groups in S4_ASK_FOREIGN use the cases of the group foreign. The group
# calls has no cases. Its .rows files have the rows that a rename changes.
S4_ASK_SQL := order cycle missing past full rows limit over wide text type
S4_ASK_GRAPH := graph args refused
S4_ASK_FOREIGN := version trigger byte
S4_FILLS := $(patsubst test/s4/query/%,$(S4)/ask-%,$(wildcard $(addprefix test/s4/query/*.,cases expected stderr hashes rows)))
S4_QUERIES := $(patsubst %,$(S4)/ask-%.ok,$(S4_ASK_SQL) $(S4_ASK_GRAPH) $(S4_ASK_FOREIGN) absent renamed hot undone calls edge)

# The files in want are written by hand. A .sql file changes a copy of the
# store, and the export of that copy is refused.
S4_EXPORT_NO := $(patsubst test/s4/export/refused/%.sql,$(S4)/export-%.no,$(wildcard test/s4/export/refused/*.sql))
S4_EXPORTS := $(addprefix $(S4)/,export.ok export-again.ok export-ambiguous.ok export-more.ok export-chain.ok export-wide.ok export-long-name.ok export-folder.ok export-io.ok export-unread.ok export-left.ok export-name.ok export-twice.ok export-contract.ok export-contract-used.ok export-damaged.ok export-race.ok) $(S4_EXPORT_NO)
# Each folder has the files of one store, written by hand in canonical form.
# The export must give the same files.
S4_EXPORT_SAME := $(patsubst test/s4/export/same/%,$(S4)/export-%.same,$(wildcard test/s4/export/same/*))
S4_EXPORTS += $(S4_EXPORT_SAME)
S4_STORES += $(S4_EXPORTS)

# A second checker has a small total of fuel and a small limit for one item.
# The total is above ITEM and the items of conversion-fuel, so that one item
# can still use its own limit. In units, the head costs 314, a law of burn
# 2831 and an import 8192. An equal item is not checked again, so each law has
# its own text. The third argument keeps the laws of two files different.
# The tests overlap-fuel of S2 and fuel of S5 use a third checker, with the
# normal total and the limit ITEM. The limit of build/langc is larger, and it
# accepts these two programs.
TOTAL := 69085
ITEM := 65536
ITEM_LANGC := $(BUILD)/langc-item
CHECKER := $(LANGC)
S2_ITEM := $(S2)/overlap-fuel.refused
S4_TOTALS := $(patsubst test/s4/total/%.expected,$(S4)/total-%.ok,$(wildcard test/s4/total/*.expected))
burn = for i in $$(seq $(2)); do echo "law $(1)$$i : Path Bin (combine four) plus := let n : Fin $$((i + $(3))) := 0 in refl"; done
distinct = for i in $$(seq $(1)); do echo "law s$$i : Path (Fin $$i -> Bin) (fun (z : Fin $$i) => combine four) (fun (z : Fin $$i) => plus) := refl"; done

# The string literals. As in S3, only fmt reads a .rumor file with a .fmt
# file, and one with a .stderr file is refused.
S5 := $(BUILD)/s5
S5_TERM := test/s5/strings/term
S5_FORMS := $(patsubst $(S5_TERM)/%.fmt,$(S5)/term-%.form,$(wildcard $(S5_TERM)/*.fmt))
S5_ERRORS := $(patsubst $(S5_TERM)/%.stderr,%,$(wildcard $(S5_TERM)/*.stderr))
S5_NAMES := $(filter-out $(patsubst $(S5)/term-%.form,%,$(S5_FORMS)),$(patsubst $(S5_TERM)/%.rumor,%,$(wildcard $(S5_TERM)/*.rumor)))
S5_VALID := $(patsubst %,$(S5)/term-%.valid,$(filter-out $(S5_ERRORS),$(S5_NAMES)))
S5_REFUSED := $(patsubst %,$(S5)/term-%.refused,$(filter $(S5_ERRORS),$(S5_NAMES)))
S5_ITEM := $(S5)/term-fuel.refused

# Grids, powers, boxes and the arithmetic on grids. The checker refuses each
# program that has a .stderr file and accepts the others.
S5_QUOT := test/s5/quot
S5_QUOT_ERRORS := $(patsubst $(S5_QUOT)/%.stderr,%,$(wildcard $(S5_QUOT)/*.stderr))
S5_QUOT_NAMES := $(patsubst $(S5_QUOT)/%.rumor,%,$(wildcard $(S5_QUOT)/*.rumor))
S5_QUOT_VALID := $(patsubst %,$(S5)/quot-%.valid,$(filter-out $(S5_QUOT_ERRORS),$(S5_QUOT_NAMES)))
S5_QUOT_REFUSED := $(patsubst %,$(S5)/quot-%.refused,$(filter $(S5_QUOT_ERRORS),$(S5_QUOT_NAMES)))

# Size families in files that import by path.
S5_IMPORT := test/s5/import
S5_IMPORT_VALID := $(patsubst $(S5_IMPORT)/%.rumor,$(S5)/import-%.valid,$(wildcard $(S5_IMPORT)/*.rumor))

# The laws of the module std/packet.rumor, and programs with a false law or a
# wrong size of a packet. The checker refuses each program that has a .stderr
# file and accepts the others.
S5_PACKET := test/s5/packet
S5_PACKET_ERRORS := $(patsubst $(S5_PACKET)/%.stderr,%,$(wildcard $(S5_PACKET)/*.stderr))
S5_PACKET_NAMES := $(patsubst $(S5_PACKET)/%.rumor,%,$(wildcard $(S5_PACKET)/*.rumor))
S5_PACKET_VALID := $(patsubst %,$(S5)/packet-%.valid,$(filter-out $(S5_PACKET_ERRORS),$(S5_PACKET_NAMES)))
S5_PACKET_REFUSED := $(patsubst %,$(S5)/packet-%.refused,$(filter $(S5_PACKET_ERRORS),$(S5_PACKET_NAMES)))

# Size families in the store. Each case has a .expected file, and the checker
# refuses each case that has a .stderr file. A .sql file changes the copy of
# the store that its case reads.
S5_FAMILY := test/s5/family
S5_FAMILY_ERRORS := $(patsubst $(S5_FAMILY)/%.stderr,%,$(wildcard $(S5_FAMILY)/*.stderr))
S5_FAMILY_NAMES := $(patsubst $(S5_FAMILY)/%.expected,%,$(wildcard $(S5_FAMILY)/*.expected))
S5_FAMILY_VALID := $(patsubst %,$(S5)/family-%.valid,$(filter-out $(S5_FAMILY_ERRORS),$(S5_FAMILY_NAMES)))
S5_FAMILY_REFUSED := $(patsubst %,$(S5)/family-%.refused,$(filter $(S5_FAMILY_ERRORS),$(S5_FAMILY_NAMES)))

# A failed link can leave an empty program, and an empty program has exit 0. So
# the target of a failed rule is deleted.
.DELETE_ON_ERROR:

.PHONY: build check s0 s1 s2 s3 s4 s5 s5-quot s5-packet s5-family strings-store s6-mod s6-store s6-coding s7-gossip s8-run s8-bare s8-ir-rule s8-ir-width s8-ir-text s8-wasm s8-tree s8-cells s8-ready s8-ports s8-forms s8-stored clean

build: $(LANGC)

$(LANGC): $(SOURCES) $(BUILD_SOURCES) $(HEADERS) $(BUILD_HEADERS)
	mkdir -p $(BUILD)
	$(TCC) $(CFLAGS) -o $(LANGC) $(SOURCES) $(BUILD_SOURCES) -lsqlite3

$(ITEM_LANGC): $(SOURCES) $(BUILD_SOURCES) $(HEADERS) $(BUILD_HEADERS) Makefile
	mkdir -p $(BUILD)
	$(TCC) $(CFLAGS) -DITEM_FUEL=$(ITEM) -o $@ $(SOURCES) $(BUILD_SOURCES) -lsqlite3

check: s0 s1 s2 s3 s4 s5 s6-mod s6-store s6-coding s7-gossip s8-run s8-ir-text s8-ir-rule s8-ir-width s8-wasm s8-bare s8-ready s8-cells s8-tree s8-unfold s8-forms s8-stored s8-ports s8-peer s8-command s8-peers s8-merged s8-sched

s0: $(LANGC)
	$(LANGC) --version > $(BUILD)/version.out
	cmp $(BUILD)/version.out test/s0/version.expected
	: > $(BUILD)/empty.rumor
	$(LANGC) check --json $(BUILD)/empty.rumor > $(BUILD)/empty.out
	cmp $(BUILD)/empty.out test/s0/empty.expected
	$(LANGC) check --json test/s0/one.rumor > $(BUILD)/one.out 2> $(BUILD)/one.err
	test ! -s $(BUILD)/one.err
	cmp $(BUILD)/one.out test/s0/one.expected
	! $(LANGC) check --json test/s0 > $(BUILD)/io.out 2> $(BUILD)/io.err
	cmp $(BUILD)/io.out test/s0/io.expected
	@echo "s0 gate: ok"

s1: $(S1_FORMS) $(S1_FAULTS) $(S1_LIMITS) $(S1)/edges.ok $(S1)/cli.ok
	@echo "s1 gate: ok"

$(S1):
	mkdir -p $(S1)

$(S1)/cli.ok: test/s1/cli.c test/s1/cli.expected $(LANGC) Makefile | $(S1)
	$(TCC) $(CFLAGS) -o $(S1)/cli $<
	printf 'def a:I:=0\n' > $(S1)/--check
	$(S1)/cli $(S1) > $@.out 2> $@.err
	test ! -s $@.out
	cmp $@.err test/s1/cli.expected
	touch $@

# A file that parses: the check line, the canonical text and the fmt law. The
# checker refuses each form with content at its first fault, with status 1.
$(S1)/only-comments.form: STATUS := 0
$(S1_FORMS): $(S1)/%.form: test/s1/%.rumor test/s1/%.expected test/s1/%.fmt $(LANGC) Makefile | $(S1)
	$(LANGC) --db $(S1)/none.db check --json $< > $@.json 2> $@.err; test $$? -eq $(STATUS)
	cmp $@.json test/s1/$*.expected
	$(LANGC) fmt $< > $@.once
	cmp $@.once test/s1/$*.fmt
	$(LANGC) fmt $@.once > $@.twice
	cmp $@.once $@.twice
	$(LANGC) fmt --check $@.once
	touch $@

# A refused file: the check line, and fmt prints nothing.
define refusal
$(LANGC) check --json $< > $@.json 2> $@.err; test $$? -eq 1
cmp $@.json test/s1/$*.expected
$(LANGC) fmt $< > $@.fmt 2> $@.err; test $$? -eq 1
test ! -s $@.fmt
touch $@
endef

$(S1_FAULTS): $(S1)/%.refusal: test/s1/%.bad test/s1/%.expected $(LANGC) Makefile | $(S1)
	$(refusal)

$(S1_LIMITS): $(S1)/%.refusal: $(S1)/%.input test/s1/%.expected $(LANGC) Makefile
	$(refusal)

# Large inputs, one step above each limit.
$(S1)/depth.input: Makefile | $(S1)
	{ printf 'def a : T := '; printf '%0128d' 0 | tr 0 '('; echo b; } > $@

$(S1)/name.input: Makefile | $(S1)
	{ printf 'def '; printf '%0256d' 0 | tr 0 a; echo ' : T := b'; } > $@

$(S1)/size.input: Makefile | $(S1)
	head -c 1048577 /dev/zero | tr '\0' ' ' > $@

$(S1)/arena.input: Makefile | $(S1)
	{ echo 'def a:T:=f'; yes x | head -n 40000; } > $@

# Inputs at a limit, the output limit, line ends, FMT_DIFF and IO.
$(S1)/edges.ok: $(LANGC) Makefile test/s1/fmt-diff.expected test/s1/fmt-io.expected test/s1/fmt-print.expected test/s1/items.rumor | $(S1)
	{ printf 'def a : T := '; printf '%0127d' 0 | tr 0 '('; printf b; printf '%0127d' 0 | tr 0 ')'; } > $(S1)/deep.rumor
	echo 'def a : T := b' > $(S1)/deep.want
	$(LANGC) fmt $(S1)/deep.rumor > $(S1)/deep.out
	cmp $(S1)/deep.out $(S1)/deep.want
	printf 'def a : T := b -- note \t\r\n' > $(S1)/crlf.rumor
	printf -- '-- note\ndef a : T := b\n' > $(S1)/crlf.want
	$(LANGC) fmt $(S1)/crlf.rumor > $(S1)/crlf.out
	cmp $(S1)/crlf.out $(S1)/crlf.want
	{ printf 'def a:T:="'; head -c 1048565 /dev/zero | tr '\0' x; printf '"'; } > $(S1)/print.rumor
	$(LANGC) fmt $(S1)/print.rumor > $(S1)/print.out 2> $(S1)/print.err; test $$? -eq 1
	test ! -s $(S1)/print.out
	cmp $(S1)/print.err test/s1/fmt-print.expected
	$(LANGC) fmt --check test/s1/items.rumor > $(S1)/diff.out 2> $(S1)/diff.err; test $$? -eq 1
	test ! -s $(S1)/diff.out
	cmp $(S1)/diff.err test/s1/fmt-diff.expected
	$(LANGC) fmt test/s1 > $(S1)/io.out 2> $(S1)/io.err; test $$? -eq 2
	cmp $(S1)/io.err test/s1/fmt-io.expected
	touch $@

s2: $(S2_VALID) $(S2_REFUSED) $(S2_FAULTS) $(S2_FULL) $(S2_OVER) $(S2)/format.ok $(S2)/recheck.ok
	@echo "s2 gate: ok"

$(S2):
	mkdir -p $(S2)

$(S2)/recheck.ok: test/s2/recheck.c $(SOURCES) $(HEADERS) Makefile | $(S2)
	$(TCC) $(CFLAGS) -Isrc -o $(S2)/recheck $< $(filter-out src/main.c,$(SOURCES)) -lsqlite3
	$(S2)/recheck
	touch $@

# A valid file: status 0, the check line, no stderr text and the fmt law.
# The canonical text gives the same check line.
define s2_valid
$(LANGC) check --json $< > $@.json 2> $@.err
cmp $@.json test/s2/$*.expected
test ! -s $@.err
$(LANGC) fmt $< > $@.once
$(LANGC) fmt $@.once > $@.twice
cmp $@.once $@.twice
$(LANGC) check --json $@.once > $@.again
cmp $@.again test/s2/$*.expected
touch $@
endef

$(S2_VALID): $(S2)/%.valid: test/s2/%.rumor test/s2/%.expected $(LANGC) Makefile | $(S2)
	$(s2_valid)

$(S2_FULL): $(S2)/%.valid: $(S2)/%.input test/s2/%.expected $(LANGC) Makefile
	$(s2_valid)

# A refused file: status 1, the check line and the stderr text.
define s2_refusal
$(CHECKER) check --json $< > $@.json 2> $@.err; test $$? -eq 1
cmp $@.json test/s2/$*.expected
cmp $@.err test/s2/$*.stderr
endef

# The canonical text gets the same code and message. Its positions can change.
define s2_same
$(CHECKER) fmt $< > $@.once
$(CHECKER) check --json $@.once > $@.again 2> $@.why; test $$? -eq 1
cut -d: -f1,2,5- $@.err > $@.want
cut -d: -f1,2,5- $@.why > $@.got
cmp $@.got $@.want
touch $@
endef

$(filter-out $(S2_ITEM),$(S2_REFUSED)): $(S2)/%.refused: test/s2/%.rumor test/s2/%.expected test/s2/%.stderr $(LANGC) Makefile | $(S2)
	$(s2_refusal)
	$(s2_same)

# The two tests that use the checker with the limit ITEM.
$(S2_ITEM) $(S5_ITEM): CHECKER := $(ITEM_LANGC)
$(S2_ITEM): $(S2)/%.refused: test/s2/%.rumor test/s2/%.expected test/s2/%.stderr $(ITEM_LANGC) Makefile | $(S2)
	$(s2_refusal)
	$(s2_same)

$(S2_OVER): $(S2)/%.refused: $(S2)/%.input test/s2/%.expected test/s2/%.stderr $(LANGC) Makefile
	$(s2_refusal)
	$(s2_same)

# Each run takes about 4100 cells. The file has 524288 cells, so 126 runs
# fit and run 127 does not.
$(S2)/arena-full.input: test/s2/arena.rumor Makefile | $(S2)
	{ cat $<; $(call arena_runs,126); } > $@

$(S2)/arena-over.input: test/s2/arena.rumor Makefile | $(S2)
	{ cat $<; $(call arena_runs,127); } > $@

# The parser refuses these files, so fmt prints nothing.
$(S2_FAULTS): $(S2)/%.refusal: test/s2/%.bad test/s2/%.expected test/s2/%.stderr $(LANGC) Makefile | $(S2)
	$(s2_refusal)
	$(LANGC) fmt $< > $@.fmt 2> $@.err; test $$? -eq 1
	test ! -s $@.fmt
	cmp $@.err test/s2/$*.stderr
	touch $@

# The names in format.rumor are undefined, but its canonical text is fixed.
$(S2)/format.ok: test/s2/format.rumor test/s2/format.fmt $(LANGC) Makefile | $(S2)
	$(LANGC) fmt $< > $@.once
	cmp $@.once test/s2/format.fmt
	$(LANGC) fmt $@.once > $@.twice
	cmp $@.once $@.twice
	$(LANGC) fmt --check $@.once
	touch $@

s3: $(S3_FORMS) $(S3_VALID) $(S3_REFUSED) $(S3_FAULTS)
	@echo "s3 gate: ok"

$(S3):
	mkdir -p $(S3)

$(S3_FORMS): $(S3)/%.form: test/s3/%.rumor test/s3/%.fmt $(LANGC) Makefile | $(S3)
	$(LANGC) fmt $< > $@.once
	cmp $@.once test/s3/$*.fmt
	$(LANGC) fmt $@.once > $@.twice
	cmp $@.once $@.twice
	$(LANGC) fmt --check $@.once
	touch $@

$(S3_VALID): $(S3)/%.valid: test/s3/%.rumor test/s3/%.expected $(LANGC) Makefile | $(S3)
	$(LANGC) check --json $< > $@.json 2> $@.err
	cmp $@.json test/s3/$*.expected
	test ! -s $@.err
	$(LANGC) fmt $< > $@.once
	$(LANGC) fmt $@.once > $@.twice
	cmp $@.once $@.twice
	$(LANGC) check --json $@.once > $@.again
	cmp $@.again test/s3/$*.expected
	touch $@

define s3_refusal
$(LANGC) check --json $< > $@.json 2> $@.err; test $$? -eq 1
cmp $@.json test/s3/$*.expected
cmp $@.err test/s3/$*.stderr
endef

$(S3_REFUSED): $(S3)/%.refused: test/s3/%.rumor test/s3/%.expected test/s3/%.stderr $(LANGC) Makefile | $(S3)
	$(s3_refusal)
	$(s2_same)

$(S3_FAULTS): $(S3)/%.refusal: test/s3/%.bad test/s3/%.expected test/s3/%.stderr $(LANGC) Makefile | $(S3)
	$(s3_refusal)
	$(LANGC) fmt $< > $@.fmt 2> $@.err; test $$? -eq 1
	test ! -s $@.fmt
	cmp $@.err test/s3/$*.stderr
	touch $@

s4:$(S4_HASHED) $(S4_VALID) $(S4_REFUSED) $(S4_LINKED) $(S4)/sha3.ok $(S4)/refused.ok $(S4)/stderr.ok $(S4)/bare.ok $(S4)/dotted.ok $(S4)/dotted-split.ok $(S4)/names-full.valid $(S4_CHECKS) $(S4_STORES) $(S4_MORE) $(S4_CONTRACTS) from updates $(S4_TOTALS) $(S4)/item.ok $(S4)/again.ok $(S4)/reuse.ok $(S4)/reuse-limit.ok queries $(S4)/contract-query.ok
	@echo "s4 gate: ok"

$(S4):
	mkdir -p $(S4)

$(S4_HASHED): $(S4)/%.hashed: test/s4/%.rumor test/s4/%.hashes $(LANGC) Makefile | $(S4)
	$(LANGC) hash $< > $@.out
	cmp $@.out test/s4/$*.hashes
	$(LANGC) fmt $< > $@.once
	$(LANGC) hash $@.once > $@.again
	cmp $@.again test/s4/$*.hashes
	touch $@

$(S4)/sha3.ok: test/s4/sha3.c test/s4/sha3.expected src/sha3.c src/sha3.h Makefile | $(S4)
	$(TCC) $(CFLAGS) -Isrc -o $(S4)/sha3 test/s4/sha3.c src/sha3.c
	$(S4)/sha3 > $@.out
	cmp $@.out test/s4/sha3.expected
	touch $@

# A refusal and a directory in place of a file: no text on stdout.
$(S4)/refused.ok: test/s4/refused.rumor test/s4/refused.stderr test/s1/fmt-io.expected $(LANGC) Makefile | $(S4)
	$(LANGC) hash $< > $@.out 2> $@.err; test $$? -eq 1
	test ! -s $@.out
	cmp $@.err test/s4/refused.stderr
	$(LANGC) hash test/s4 > $@.out 2> $@.err; test $$? -eq 2
	test ! -s $@.out
	cmp $@.err test/s1/fmt-io.expected
	touch $@

$(S4)/stderr: test/s4/stderr.c $(SOURCES) $(BUILD_SOURCES) $(HEADERS) $(BUILD_HEADERS) Makefile | $(S4)
	$(TCC) $(CFLAGS) -Isrc -o $@ $< $(filter-out src/main.c,$(SOURCES)) $(BUILD_SOURCES) -lsqlite3

# Names with LF, CR, TAB, DEL and a backslash. The lines come from the
# program, a refused file, an absent file, an absent root and a store in an
# absent folder. The last two have no name.
$(S4)/stderr.ok: $(S4)/stderr test/s4/stderr.expected test/s4/import/lib/wrong.rumor test/s4/import/lib/base.rumor $(LANGC) Makefile
	rm -rf $@.dir
	mkdir -p $@.dir
	cp test/s4/import/lib/wrong.rumor "$$(printf '$@.dir/a\nb\rc\td\\e.rumor')"
	printf 'import "none\\n.rumor"\n' > "$$(printf '$@.dir/f\ng\rh\ti\\j.rumor')"
	printf 'import "a\\nb\\rc\\td\\\\e.rumor"\n' > "$$(printf '$@.dir/k\n\r\t\177\\.rumor')"
	printf 'import "f\\ng\\rh\\ti\\\\j.rumor"\n' > "$$(printf '$@.dir/l\n\r\t\177\\.rumor')"
	$(S4)/stderr 2> $@.err
	$(LANGC) hash "$$(printf '$@.dir/k\n\r\t\177\\.rumor')" 2>> $@.err; test $$? -eq 1
	$(LANGC) hash "$$(printf '$@.dir/l\n\r\t\177\\.rumor')" 2>> $@.err; test $$? -eq 1
	$(LANGC) hash "$$(printf '$@.dir/m\n\r\t\177\\.rumor')" 2>> $@.err; test $$? -eq 2
	$(LANGC) --db "$$(printf '$@.dir/n\n\r\t\177\\/a.db')" add test/s4/import/lib/base.rumor 2>> $@.err > $@.json; test $$? -eq 2
	cmp $@.err test/s4/stderr.expected
	touch $@

# The chain has 33 files: the root and f2 to f33. chain-full leaves out f2.
# The other chain roots import a device, a name with a backslash and a name
# with a line feed. The files link and loop in b are hard links to those in
# a, so git cannot keep them. The files side are different.
$(S4)/chain.made: $(S4_CHAIN) test/s4/import/lib/wrong.rumor Makefile | $(S4)
	mkdir -p $(S4)/chain
	cp $(S4_CHAIN) $(S4)/chain
	ln -sf /dev/null $(S4)/chain/null.rumor
	: > '$(S4)/chain/a\b.rumor'
	cp test/s4/import/lib/wrong.rumor "$$(printf '$(S4)/chain/a\nb.rumor')"
	for i in $$(seq 2 32); do echo "import \"f$$((i + 1)).rumor\"" > $(S4)/chain/f$$i.rumor; done
	: > $(S4)/chain/f33.rumor
	mkdir -p $(S4)/chain/a $(S4)/chain/b
	echo 'def side : Fin 2 := 0' > $(S4)/chain/a/side.rumor
	echo 'def side : Fin 2 := 1' > $(S4)/chain/b/side.rumor
	printf 'import "side.rumor"\ndef u : Fin 2 := side\n' > $(S4)/chain/a/link.rumor
	echo 'import "../b/loop.rumor"' > $(S4)/chain/a/loop.rumor
	ln -f $(S4)/chain/a/link.rumor $(S4)/chain/a/loop.rumor $(S4)/chain/b
	touch $@

$(patsubst test/s4/import/%.rumor,$(S4)/%.valid,$(S4_CHAIN)) $(patsubst test/s4/import/%.rumor,$(S4)/%.refused,$(S4_CHAIN)): FOLDER := $(S4)/chain
$(S4)/%.valid $(S4)/%.refused: FOLDER := test/s4/import

$(S4_VALID): $(S4)/%.valid: test/s4/import/%.expected test/s4/import/%.rumor $(S4_LIB) $(S4)/chain.made $(LANGC) Makefile
	$(LANGC) check --json $(FOLDER)/$*.rumor > $@.json 2> $@.err
	cmp $@.json $<
	test ! -s $@.err
	touch $@

$(S4_REFUSED): $(S4)/%.refused: test/s4/import/%.expected test/s4/import/%.stderr test/s4/import/%.rumor $(S4_LIB) $(S4)/chain.made $(LANGC) Makefile
	$(LANGC) --db $(S4)/none.db check --json $(FOLDER)/$*.rumor > $@.json 2> $@.err; test $$? -eq 1
	cmp $@.json $<
	cmp $@.err test/s4/import/$*.stderr
	touch $@

# The root names-full brings 43691 names into its scope, the limit in
# docs/SYNTAX.md. A file has at most 65536 syntax parts, thus the files a and
# b have 21845 items of 3 parts each. The file c has the last item.
$(S4)/names.made: Makefile | $(S4)
	mkdir -p $(S4)/names
	seq -f 'def a%g:Type:=Bool' 1 21845 > $(S4)/names/a.rumor
	seq -f 'def b%g:Type:=Bool' 1 21845 > $(S4)/names/b.rumor
	echo 'def c:Type:=Bool' > $(S4)/names/c.rumor
	printf 'import "%s.rumor"\n' a b c > $(S4)/names/names-full.rumor
	touch $@

$(S4)/names-full.valid: test/s4/import/names-full.expected $(S4)/names.made $(LANGC) Makefile
	$(LANGC) check --json $(S4)/names/names-full.rumor > $@.json 2> $@.err
	cmp $@.json $<
	test ! -s $@.err
	touch $@

# A root path without a folder part. The cycle goes back to the root file.
$(S4)/bare.ok: test/s4/import/cycle-two.expected test/s4/import/cycle-two.stderr test/s4/import/cycle-two.rumor $(S4_LIB) $(LANGC) Makefile | $(S4)
	cd test/s4/import && $(abspath $(LANGC)) check --json cycle-two.rumor > $(abspath $@).json 2> $(abspath $@).err; test $$? -eq 1
	cmp $@.json $<
	cmp $@.err test/s4/import/cycle-two.stderr
	touch $@

# Item names with points in the store. sqlite3 calculates each hash again from
# the stored text. The files, the store and the exported files must give the
# same hashes, and the exported laws must be true. An update must find the
# users again. The modules std.packet and std can give one joined name: add,
# update and rename refuse it, and the store keeps its bytes. A query by a
# dotted name gives the same bytes as the query by the hash. A store with two
# rows for one joined name is damaged.
S4_DOTTED_HASH := 4e1e5e5b3af43bcf44ade56d873ae07a6d446744e6bcd81a0eed61f76a7b7071
S4_DOTTED := $(wildcard test/s4/dotted/*.* test/s4/dotted/*/*.rumor)
$(S4)/dotted.ok: $(S4_DOTTED) $(LANGC) Makefile | $(S4)
	rm -rf $@.dir
	mkdir -p $@.dir
	$(LANGC) --db $@.dir/a.db add test/s4/dotted/user.rumor > $@.json
	sqlite3 -bail $@.dir/a.db < test/s4/dotted/rows.sql > $@.rows
	cmp $@.rows test/s4/dotted/rows.expected
	$(LANGC) hash test/s4/dotted/user.rumor | sort > $@.plain
	$(LANGC) --db $@.dir/a.db hash test/s4/dotted/user.rumor | sort > $@.stored
	cmp $@.stored $@.plain
	$(LANGC) --db $@.dir/a.db check --json test/s4/dotted/from.rumor > $@.json
	$(LANGC) --db $@.dir/a.db query name m.packet.join > $@.json
	cmp $@.json test/s4/dotted/name.expected
	$(LANGC) --db $@.dir/a.db query refs user.packet.copy > $@.json
	cmp $@.json test/s4/dotted/refs.expected
	set -e; for form in type callers dependents affected; do \
	    $(LANGC) --db $@.dir/a.db query $$form m.packet.join > $@.dir/$$form.json; \
	    $(LANGC) --db $@.dir/a.db query $$form $(S4_DOTTED_HASH) > $@.dir/by-hash.json; \
	    cmp $@.dir/$$form.json $@.dir/by-hash.json; \
	done
	$(LANGC) --db $@.dir/a.db query hash $(S4_DOTTED_HASH) > $@.dir/hash.json
	cd $@.dir && sqlite3 -bail :memory: < "$(CURDIR)/test/s4/dotted/forms.sql" > forms.txt
	cmp $@.dir/forms.txt test/s4/dotted/forms.expected
	$(LANGC) --db $@.dir/a.db export $@.dir/a > $@.json
	$(LANGC) check --json $@.dir/a/user.rumor > $@.json
	$(LANGC) hash $@.dir/a/user.rumor | sort > $@.again
	cmp $@.again $@.plain
	$(LANGC) --db $@.dir/a.db update test/s4/dotted/next/m.rumor > $@.json
	sqlite3 -bail $@.dir/a.db < test/s4/dotted/rows.sql > $@.rows
	cmp $@.rows test/s4/dotted/rows.expected
	$(LANGC) --db $@.dir/a.db query history m.packet.join > $@.json
	sqlite3 -bail $@.dir/a.db < test/s4/dotted/history.sql > $@.rows
	cmp $@.json $@.rows
	$(LANGC) --db $@.dir/t.db add test/s4/dotted/twin.rumor > $@.json
	$(LANGC) --db $@.dir/t.db export $@.dir/t > $@.json
	$(LANGC) hash test/s4/dotted/twin.rumor | sort > $@.plain
	$(LANGC) hash $@.dir/t/twin.rumor | sort > $@.again
	cmp $@.again $@.plain
	$(LANGC) --db $@.dir/b.db add test/s4/dotted/std.packet.rumor > $@.json
	cp $@.dir/b.db $@.dir/b.copy
	$(LANGC) --db $@.dir/b.db add test/s4/dotted/std.rumor > $@.json 2> $@.err; test $$? -eq 1
	cmp $@.json test/s4/dotted/clash.expected
	cmp $@.dir/b.db $@.dir/b.copy
	$(LANGC) --db $@.dir/b.db query name std.packet.port > $@.json
	cmp $@.json test/s4/dotted/split-module.expected
	sqlite3 -bail $@.dir/b.copy "INSERT INTO names(module,name,hash) SELECT 'std','other',hash FROM names"
	$(LANGC) --db $@.dir/b.copy query name std.other > $@.json
	sqlite3 -bail $@.dir/b.copy "INSERT INTO names(module,name,hash) SELECT 'std','packet.port',hash FROM names WHERE name='port'"
	$(LANGC) --db $@.dir/b.copy query name std.packet.port > $@.json 2> $@.err; test $$? -eq 1
	cmp $@.err test/s4/dotted/damaged.stderr
	$(LANGC) --db $@.dir/e.db add test/s4/dotted/std.packet.rumor > $@.json
	$(LANGC) --db $@.dir/e.db add test/s4/dotted/plain/std.rumor > $@.json
	cp $@.dir/e.db $@.dir/e.copy
	$(LANGC) --db $@.dir/e.db update test/s4/dotted/next/std.rumor > $@.json 2> $@.err; test $$? -eq 1
	cmp $@.err test/s4/dotted/update-clash.stderr
	cmp $@.dir/e.db $@.dir/e.copy
	$(LANGC) --db $@.dir/c.db add test/s4/dotted/std.rumor > $@.json
	$(LANGC) --db $@.dir/c.db add test/s4/dotted/other/std.packet.rumor > $@.json
	$(LANGC) --db $@.dir/c.db query name std.packet.port > $@.json
	cmp $@.json test/s4/dotted/split-name.expected
	$(LANGC) --db $@.dir/c.db check --json test/s4/dotted/beside.rumor > $@.json
	cp $@.dir/c.db $@.dir/c.copy
	$(LANGC) --db $@.dir/c.db rename std.packet.plain port > $@.json 2> $@.err; test $$? -eq 1
	cmp $@.json test/s4/dotted/rename.expected
	cmp $@.dir/c.db $@.dir/c.copy
	$(LANGC) --db $@.dir/c.db rename std.packet.port spare > $@.json
	touch $@

# A joined name that can be divided at more than one point. The item packet.port
# of a.std and the item port of a.std.packet give one text, and only the last
# point shows it. The word law alone is not a name, so the query of law.v.port
# must continue at the next point.
$(S4)/dotted-split.ok: $(S4_DOTTED) $(LANGC) Makefile | $(S4)
	rm -rf $@.dir
	mkdir -p $@.dir
	cp test/s4/dotted/std.rumor $@.dir/a.std.rumor
	cp test/s4/dotted/std.packet.rumor $@.dir/a.std.packet.rumor
	cp test/s4/dotted/std.packet.rumor $@.dir/law.v.rumor
	$(LANGC) --db $@.dir/a.db add $@.dir/a.std.packet.rumor > $@.json
	cp $@.dir/a.db $@.dir/a.copy
	$(LANGC) --db $@.dir/a.db add $@.dir/a.std.rumor > $@.json 2> $@.err; test $$? -eq 1
	cmp $@.json test/s4/dotted/clash.expected
	cmp $@.dir/a.db $@.dir/a.copy
	$(LANGC) --db $@.dir/a.db add $@.dir/law.v.rumor > $@.json
	$(LANGC) --db $@.dir/a.db query type a.std.packet.port > $@.once
	$(LANGC) --db $@.dir/a.db query type law.v.port > $@.json
	cmp $@.json $@.once
	touch $@

# Each row has the items that the checker typed and those that it used again.
S4_REUSE := names files folders stored control keyword contract shadow head limit almost almost undeclared literal names
$(S4)/reuse: test/s4/reuse.c $(SOURCES) $(HEADERS) Makefile | $(S4)
	$(TCC) $(CFLAGS) -Isrc -o $@ $< $(filter-out src/main.c,$(SOURCES)) -lsqlite3

# There is room for the text of one item of limit.rumor, but not for two.
$(S4)/reuse-small: test/s4/reuse.c $(SOURCES) $(HEADERS) Makefile | $(S4)
	$(TCC) $(CFLAGS) -Isrc -DKEPT_BYTES=30 -o $@ $< $(filter-out src/main.c,$(SOURCES)) -lsqlite3

# The text of the first item of limit.rumor has 21 bytes. A limit of 21 bytes
# keeps it, and a limit of 20 bytes does not.
$(S4)/reuse-20 $(S4)/reuse-21: $(S4)/reuse-%: test/s4/reuse.c $(SOURCES) $(HEADERS) Makefile | $(S4)
	$(TCC) $(CFLAGS) -Isrc -DKEPT_BYTES=$* -o $@ $< $(filter-out src/main.c,$(SOURCES)) -lsqlite3

$(S4)/reuse-limit.ok: $(S4)/reuse-20 $(S4)/reuse-21 test/s4/reuse/limit.rumor
	cd test/s4/reuse && "$(CURDIR)/$(S4)/reuse-21" none.db limit.rumor > "$(CURDIR)/$@.kept"
	echo 'limit.rumor ok typed 3 reused 1' | cmp $@.kept -
	cd test/s4/reuse && "$(CURDIR)/$(S4)/reuse-20" none.db limit.rumor > "$(CURDIR)/$@.not"
	echo 'limit.rumor ok typed 4 reused 0' | cmp $@.not -
	touch $@

# The file item in two is a hard link to the one in one, so git cannot keep it.
$(S4)/reuse.ok: $(S4)/reuse $(S4)/reuse-small test/s4/reuse.expected $(wildcard test/s4/reuse/*.rumor test/s4/reuse/*/*.rumor) $(LANGC) Makefile
	rm -rf $@.dir
	cp -R test/s4/reuse $@.dir
	ln -f $@.dir/one/item.rumor $@.dir/two
	$(LANGC) --db $@.dir/kept.db add $@.dir/kept.rumor > $@.json
	cd $@.dir && ../reuse kept.db $(addsuffix .rumor,$(S4_REUSE)) > ../reuse.out
	cmp $(S4)/reuse.out test/s4/reuse.expected
	cd $@.dir && ../reuse-small kept.db limit.rumor > ../reuse-small.out
	echo 'limit.rumor ok typed 3 reused 1' | cmp $(S4)/reuse-small.out -
	touch $@

# Reuse of stored items. The root after gets equal items from a file before it
# reads the store, so the check can use each stored item again. Each .sql file
# damages a copy of the store. Then no command accepts the root, and the store
# stays as it is.
S4_REUSE_DAMAGE := $(patsubst test/s4/reuse-store/%.sql,%,$(wildcard test/s4/reuse-store/*.sql))
define s4_damaged
cp $@.dir/good.db $@.dir/$(1).db
sqlite3 -bail $@.dir/$(1).db < test/s4/reuse-store/$(1).sql
cp $@.dir/$(1).db $@.dir/$(1).copy
for verb in 'check --json' add update; do $(LANGC) --db $@.dir/$(1).db $$verb $@.dir/after.rumor > $@.json 2> $@.err; test $$? -eq 1 && cmp $@.err test/s4/reuse-store/invalid.stderr && cmp $@.dir/$(1).db $@.dir/$(1).copy || exit 1; done

endef

s4: $(S4)/reuse-store.ok
$(S4)/reuse-store.ok: $(S4)/reuse test/s4/reuse-store.expected $(wildcard test/s4/reuse-store/* test/s4/reuse-store/lib/*) $(LANGC) Makefile
	rm -rf $@.dir
	cp -R test/s4/reuse-store $@.dir
	$(LANGC) --db $@.dir/good.db add $@.dir/shared.rumor > $@.json
	cd $@.dir && ../reuse good.db after.rumor equal.rumor > ../reuse-store.out
	cmp $(S4)/reuse-store.out test/s4/reuse-store.expected
	$(foreach case,$(S4_REUSE_DAMAGE),$(call s4_damaged,$(case)))
	touch $@

# Count allocations of imports, updates and accepted items. The
# file store.c makes the texts and names that stored.c frees, so these files
# must use the same calls.
S4_COUNTED := $(addprefix $(S4)/,import.o stored.o store.o reuse.o update.o)
$(S4_COUNTED): $(S4)/%.o: src/%.c $(HEADERS) Makefile | $(S4)
	$(TCC) $(CFLAGS) -Dmalloc=import_malloc -Dcalloc=import_calloc -Dfree=import_free -c -o $@ $<

S4_SOURCES := $(filter-out src/main.c $(S4_COUNTED:$(S4)/%.o=src/%.c),$(SOURCES))
$(S4)/imports: test/s4/imports.c $(S4_COUNTED) $(S4_SOURCES) $(HEADERS) Makefile | $(S4)
	$(TCC) $(CFLAGS) -Isrc -o $@ $< $(S4_COUNTED) $(S4_SOURCES) -lsqlite3

$(S4)/relative.ok: | $(S4)/nested

$(S4)/nested: | $(S4)
	mkdir -p $@

$(S4_CHECKS): $(S4)/%.ok: $(S4)/imports
	$< $(S4) $*
	touch $@

# An imported item has the hash that its own file gives.
$(S4_LINKED): $(S4)/%.linked: test/s4/import/%.hashes test/s4/import/%.rumor $(S4_LIB) $(LANGC) Makefile | $(S4)
	$(LANGC) hash test/s4/import/$*.rumor > $@.out
	cmp $@.out $<
	touch $@

$(S4)/rows: test/s4/rows.c Makefile | $(S4)
	$(TCC) $(CFLAGS) -o $@ $< -lsqlite3

# Each check of the case passed, so its store and the first dump of it can go.
# A failed check ends the recipe before this line, and the files stay.
define s4_passed
rm -f $@.db $@.db-wal $@.db-shm $@.db-journal $@.before
endef

# Imports from the store. Each root gets its own copy of a store with the
# module base. A .sql file damages the copy. no-store has no copy, and the
# check must not make one.
$(S4)/from.db: test/s4/import/lib/base.rumor $(LANGC) Makefile | $(S4)
	rm -f $@
	$(LANGC) --db $@ add $< > $@.json

$(S4_FROM): $(S4)/%.from: test/s4/from/%.rumor test/s4/from/%.expected $(wildcard test/s4/from/*.sql test/s4/from/*.stderr test/s4/from/lib/*) $(S4_LIB) $(S4)/from.db $(S4)/rows $(LANGC) Makefile
	rm -f $@.db
	test $* = no-store || cp $(S4)/from.db $@.db
	test ! -e test/s4/from/$*.sql || $(S4)/rows $@.db "$$(cat test/s4/from/$*.sql)" > $@.rows
	$(LANGC) --db $@.db check --json $< > $@.json 2> $@.err; test $$? -eq $(if $(wildcard test/s4/from/$*.stderr),1,0)
	cmp $@.json test/s4/from/$*.expected
	cmp $@.err $(or $(wildcard test/s4/from/$*.stderr),/dev/null)
	test ! -e $@.db || test -e test/s4/from/$*.sql || cmp $@.db $(S4)/from.db
	test $* != no-store || test ! -e $@.db
	$(s4_passed)
	touch $@

# A stored item gives the hashes of its file. An add can use it, and a
# folder is not a store.
$(S4)/from-add.ok: test/s4/from/module.rumor test/s4/import/all.hashes test/s4/store/from.rows test/s4/store/from.expected test/s4/store/io-import.stderr $(S4)/from.db $(S4)/rows $(LANGC) Makefile
	cp $(S4)/from.db $@.db
	$(LANGC) --db $@.db hash $< > $@.hashes
	cmp $@.hashes test/s4/import/all.hashes
	$(call s4_add,$@.db,$<,from)
	$(call s4_rows,$@.db,from)
	$(LANGC) --db test/s4 check --json $< > $@.json 2> $@.err; test $$? -eq 2
	cmp $@.err test/s4/store/io-import.stderr
	$(s4_passed)
	touch $@

# An empty file and an empty database have no store. A text file is not one.
# Upper-case digits give the same hash. fmt does not take a store.
$(S4)/from-files.ok: $(wildcard test/s4/from/*) test/s1/cli.expected $(S4)/from.db $(LANGC) Makefile
	: > $@.empty
	$(LANGC) --db $@.empty check --json test/s4/from/no-store.rumor > $@.json 2> $@.err; test $$? -eq 1
	cmp $@.json test/s4/from/no-store.expected
	test ! -s $@.empty
	$(LANGC) --db README.md check --json test/s4/from/wrong-text.rumor > $@.json 2> $@.err; test $$? -eq 1
	cmp $@.json test/s4/from/wrong-text.expected
	{ head -c 8 test/s4/from/hash.rumor; head -c 72 test/s4/from/hash.rumor | tail -c 64 | tr a-f A-F; tail -c +73 test/s4/from/hash.rumor; } > $@.rumor
	! cmp -s $@.rumor test/s4/from/hash.rumor
	$(LANGC) --db $(S4)/from.db check --json $@.rumor > $@.json
	cmp $@.json test/s4/from/hash.expected
	$(LANGC) --db $(S4)/from.db fmt test/s4/from/hash.rumor > $@.json 2> $@.err; test $$? -eq 2
	head -n 1 test/s1/cli.expected | cmp - $@.err
	touch $@

# A chain of 4096 stored definitions is the longest one that a check reads.
$(S4)/from-deep.ok: test/s4/store/deep.rumor test/s4/store/deep.expected test/s4/store/limit.rumor test/s4/store/limit.expected test/s4/store/limit.stderr $(S4)/from.db $(LANGC) Makefile
	mkdir -p $@.lib
	{ echo 'def d0 : Type := Fin 2'; i=0; while test $$i -lt 4095; do echo "def d$$((i + 1)) : Type := d$$i"; i=$$((i + 1)); done; } > $@.lib/many.rumor
	cp $(S4)/from.db $@.db
	$(LANGC) --db $@.db add $@.lib/many.rumor > $@.json
	$(LANGC) --db $@.db check --json test/s4/store/deep.rumor > $@.json
	cmp $@.json test/s4/store/deep.expected
	$(LANGC) --db $@.db check --json test/s4/store/limit.rumor > $@.json 2> $@.err; test $$? -eq 1
	cmp $@.json test/s4/store/limit.expected
	cmp $@.err test/s4/store/limit.stderr
	$(s4_passed)
	touch $@

# A store with three modules. It gets its name after the last add, so a
# failed add leaves no part of it for the next run.
$(S4)/more.db: $(wildcard test/s4/more/lib/*.rumor) $(LANGC) Makefile | $(S4)
	rm -f $@ $@.new
	$(LANGC) --db $@.new add test/s4/more/lib/forms.rumor > $@.json
	$(LANGC) --db $@.new add test/s4/more/lib/left.rumor > $@.json
	$(LANGC) --db $@.new add test/s4/more/lib/right.rumor > $@.json
	mv $@.new $@

# Each root gets its own copy of that store. A .sql file changes the copy, and
# the root cut gets only the first half of it. A check leaves it as it is.
$(S4_MORE): $(S4)/%.more: test/s4/more/%.rumor test/s4/more/%.expected $(wildcard test/s4/more/*.sql test/s4/more/*.stderr) $(S4)/more.db $(S4)/rows $(LANGC) Makefile
	$(if $(filter cut,$*),head -c $$(($$(wc -c < $(S4)/more.db) / 2)) $(S4)/more.db,cat $(S4)/more.db) > $@.db
	test ! -e test/s4/more/$*.sql || $(S4)/rows $@.db "$$(cat test/s4/more/$*.sql)" > $@.rows
	cp $@.db $@.copy
	$(LANGC) --db $@.db check --json $< > $@.json 2> $@.err; test $$? -eq $(if $(wildcard test/s4/more/$*.stderr),1,0)
	cmp $@.json test/s4/more/$*.expected
	cmp $@.err $(or $(wildcard test/s4/more/$*.stderr),/dev/null)
	cmp $@.db $@.copy
	$(s4_passed)
	touch $@

# A query shows the kind of a contract.
$(S4)/contract-query.ok: test/s4/contract/lib/kept.query $(S4)/contract.db $(LANGC) Makefile
	$(LANGC) --db $(S4)/contract.db query name promise.kept > $@.json 2> $@.err
	cmp $@.json test/s4/contract/lib/kept.query
	cmp $@.err /dev/null
	touch $@

# A store with one module. The module has a def, a contract and a law.
$(S4)/contract.db: test/s4/contract/lib/promise.rumor test/s4/contract/lib/promise.expected test/s4/contract/lib/promise.rows $(S4)/rows $(LANGC) Makefile | $(S4)
	rm -f $@ $@.new
	$(LANGC) --db $@.new add $< > $@.json
	cmp $@.json test/s4/contract/lib/promise.expected
	$(S4)/rows $@.new > $@.rows
	cmp $@.rows test/s4/contract/lib/promise.rows
	mv $@.new $@

# Contracts. Each root gets its own copy of that store, and a .sql file adds a
# row to the copy. A root with a .stderr file is refused. Each root is
# canonical, so fmt prints the same bytes.
$(S4_CONTRACTS): $(S4)/%.contract: test/s4/contract/%.rumor test/s4/contract/%.expected $(wildcard test/s4/contract/*.sql test/s4/contract/*.stderr) $(S4)/contract.db $(S4)/rows $(LANGC) Makefile
	cp $(S4)/contract.db $@.db
	test ! -e test/s4/contract/$*.sql || $(S4)/rows $@.db "$$(cat test/s4/contract/$*.sql)" > $@.rows
	$(LANGC) --db $@.db check --json $< > $@.json 2> $@.err; test $$? -eq $(if $(wildcard test/s4/contract/$*.stderr),1,0)
	cmp $@.json test/s4/contract/$*.expected
	cmp $@.err $(or $(wildcard test/s4/contract/$*.stderr),/dev/null)
	$(LANGC) fmt $< > $@.once
	cmp $@.once $<
	$(s4_passed)
	touch $@

.PHONY: from
from:$(S4_FROM) $(S4)/from-add.ok $(S4)/from-files.ok $(S4)/from-deep.ok

# The arguments are the store, the file, the expected result and, for a
# refusal, the status.
define s4_add
$(LANGC) --db $(1) add $(2) > $@.json 2> $@.err
cmp $@.json test/s4/store/$(3).expected
test ! -s $@.err
endef

define s4_no_add
$(LANGC) --db $(1) add $(2) > $@.json 2> $@.err; test $$? -eq $(4)
cmp $@.json test/s4/store/$(3).expected
cmp $@.err test/s4/store/$(3).stderr
endef

define s4_rows
$(S4)/rows $(1) > $@.rows
cmp $@.rows test/s4/store/$(2).rows
endef

$(S4_STORES): $(LANGC) $(S4)/rows $(S4_LIB) $(wildcard test/s4/store/* test/s4/import/*.rumor test/s4/more/lib/*.rumor) Makefile

# The hash of each form of a term and of a type, and the rows of its names.
$(S4)/store-forms.ok:
	rm -f $@.db
	$(call s4_add,$@.db,test/s4/more/lib/forms.rumor,forms)
	$(call s4_rows,$@.db,forms)
	$(s4_passed)
	touch $@

# An add to a store that is cut in the middle leaves the file as it is.
$(S4)/cut-add.ok: $(S4)/more.db
	head -c $$(($$(wc -c < $(S4)/more.db) / 2)) $(S4)/more.db > $@.db
	cp $@.db $@.copy
	$(call s4_no_add,$@.db,test/s4/more/lib/forms.rumor,invalid,1)
	cmp $@.db $@.copy
	$(s4_passed)
	touch $@

# A declaration can hide a built-in only for the items that follow it.
$(S4)/store-scope.ok:
	rm -f $@.db
	$(call s4_add,$@.db,test/s4/store/scope.rumor,first)
	$(call s4_rows,$@.db,scope)
	$(s4_passed)
	touch $@

# A store that grows. A conflict comes after new items, and leaves no row.
$(S4)/store-grow.ok:
	rm -f $@.db
	$(call s4_add,$@.db,test/s4/import/lib/base.rumor,first)
	$(call s4_add,$@.db,test/s4/import/all.rumor,grown)
	$(call s4_rows,$@.db,all)
	$(call s4_add,$@.db,test/s4/import/all.rumor,again)
	$(call s4_no_add,$@.db,test/s4/store/base.rumor,conflict,1)
	$(call s4_no_add,$@.db,test/s4/store/uses.rumor,conflict-inner,1)
	$(call s4_rows,$@.db,all)
	$(call s4_add,$@.db,test/s4/import/equal.rumor,equal)
	$(S4)/rows $@.db > $@.rows
	tail -n 1 $@.rows | cmp - test/s4/store/equal.rows
	$(s4_passed)
	touch $@

# One add gives the same rows as many. The default store is rumor.db.
$(S4)/store-fresh.ok:
	mkdir -p $@.dir
	rm -f $@.dir/rumor.db
	cd $@.dir && "$(CURDIR)/$(LANGC)" add "$(CURDIR)/test/s4/import/all.rumor" > ../$(@F).json
	cmp $@.json test/s4/store/fresh.expected
	$(call s4_rows,$@.dir/rumor.db,all)
	: > $@.dir/empty.rumor
	rm -f $@.db
	$(call s4_add,$@.db,$@.dir/empty.rumor,empty)
	$(call s4_rows,$@.db,empty)
	$(s4_passed)
	touch $@

# These refusals come before the store is opened, so it does not exist. The
# last two paths of a store have a meaning in SQLite, but not here.
$(S4)/store-names.ok:
	mkdir -p $@.dir
	rm -f $@.db $@.dir/:memory:
	cp test/s4/import/lib/base.rumor '$@.dir/base two.rumor'
	cp test/s4/import/lib/base.rumor $@.dir/base.notes
	$(call s4_no_add,$@.db,test/s4/import/select.rumor,reserved,1)
	$(call s4_no_add,$@.db,'$@.dir/base two.rumor',reserved,1)
	$(call s4_no_add,$@.db,$@.dir/base.notes,reserved,1)
	$(call s4_no_add,$@.db,test/s4/store/twin.rumor,twin,1)
	$(call s4_no_add,$@.db,test/s4/import/private.rumor,unchecked,1)
	test ! -e $@.db
	$(call s4_no_add,'',test/s4/import/lib/base.rumor,io,2)
	cd $@.dir && "$(CURDIR)/$(LANGC)" --db :memory: add "$(CURDIR)/test/s4/import/lib/base.rumor" > ../$(@F).json
	cmp $@.json test/s4/store/first.expected
	test -s $@.dir/:memory:
	touch $@

# Each case starts with a full store. A failed add of a known file must
# leave it unchanged.
$(S4)/history.broken: DAMAGE := DELETE FROM history
$(S4)/current.broken: DAMAGE := UPDATE history SET hash=(SELECT min(hash) FROM definitions)
$(S4)/missing.broken: DAMAGE := DELETE FROM dependencies
$(S4)/extra.broken: DAMAGE := INSERT INTO dependencies SELECT min(hash),min(hash) FROM definitions

$(S4_BROKEN):
	rm -f $@.db
	$(call s4_add,$@.db,test/s4/import/all.rumor,fresh)
	$(S4)/rows $@.db "$(DAMAGE)"
	cp $@.db $@.copy
	$(call s4_no_add,$@.db,test/s4/import/all.rumor,invalid,1)
	cmp $@.db $@.copy
	$(s4_passed)
	touch $@

# Another program changed the schema of a store. An add, a check and a hash
# refuse the store and leave it as it is. The module same has a new name for
# a stored definition, so a lost name row causes no other fault.
$(S4_CHANGED): $(S4)/%.changed: test/s4/changed/%.sql $(wildcard test/s4/from/wrong-text.*) $(S4)/from.db
	cp $(S4)/from.db $@.db
	$(S4)/rows $@.db "$$(cat $<)"
	cp $@.db $@.copy
	$(call s4_no_add,$@.db,test/s4/store/same.rumor,invalid,1)
	$(LANGC) --db $@.db check --json test/s4/from/wrong-text.rumor > $@.json 2> $@.err; test $$? -eq 1
	cmp $@.json test/s4/from/wrong-text.expected
	cmp $@.err test/s4/from/wrong-text.stderr
	$(LANGC) --db $@.db hash test/s4/from/wrong-text.rumor > $@.hashes 2> $@.err; test $$? -eq 1
	test ! -s $@.hashes
	cmp $@.err test/s4/from/wrong-text.stderr
	cmp $@.db $@.copy
	$(s4_passed)
	touch $@

# Another table is permitted. A table of the store that another program made
# again, with the same text, is permitted too.
$(S4_KEPT): $(S4)/%.kept: test/s4/kept/%.sql $(wildcard test/s4/from/hash.*) $(S4)/from.db
	cp $(S4)/from.db $@.db
	$(S4)/rows $@.db "$$(cat $<)"
	$(LANGC) --db $@.db check --json test/s4/from/hash.rumor > $@.json
	cmp $@.json test/s4/from/hash.expected
	$(call s4_add,$@.db,test/s4/import/all.rumor,grown)
	$(call s4_rows,$@.db,all)
	$(s4_passed)
	touch $@

# A write that stopped in the middle. Without its journal the copy has rows of
# that write. With the journal SQLite gives the old rows back, so the journal
# is hot. The query counts the names and the history rows of that write.
S4_HALF := SELECT (SELECT count(*) FROM names WHERE module='ghost')||' '||(SELECT count(*) FROM history JOIN names USING(id) WHERE history.hash<>names.hash)

$(S4)/hot.db: test/s4/store/hot.sql $(S4)/from.db Makefile
	rm -f $@ $@-journal $(S4)/hot.live $(S4)/hot.back $(S4)/hot.back-journal
	cp $(S4)/from.db $(S4)/hot.live
	sqlite3 -bail -cmd ".cd $(S4)" < $<
	cp $@ $(S4)/hot.half
	test "$$(sqlite3 $(S4)/hot.half "$(S4_HALF)")" != '0 0'
	cp $@ $(S4)/hot.back
	cp $@-journal $(S4)/hot.back-journal
	test "$$(sqlite3 $(S4)/hot.back "$(S4_HALF)")" = '0 0'
	test ! -e $(S4)/hot.back-journal

# A check and a hash do not write, so they refuse that store and leave the two
# files as they are. An add rolls back before it reads its imports.
$(S4)/store-hot.ok: $(S4)/hot.db $(S4)/imports $(wildcard test/s4/from/hash.* test/s4/from/wrong-text.*)
	$(S4)/imports $(S4) hot-reader
	cp $(S4)/hot.db $@.db
	cp $(S4)/hot.db-journal $@.db-journal
	$(LANGC) --db $@.db check --json test/s4/from/wrong-text.rumor > $@.json 2> $@.err; test $$? -eq 2
	cmp $@.json test/s4/store/hot-import.expected
	cmp $@.err test/s4/store/hot-import.stderr
	$(LANGC) --db $@.db hash test/s4/from/wrong-text.rumor > $@.hashes 2> $@.err; test $$? -eq 2
	test ! -s $@.hashes
	cmp $@.err test/s4/store/hot-import.stderr
	cmp $@.db $(S4)/hot.db
	cmp $@.db-journal $(S4)/hot.db-journal
	$(call s4_add,$@.db,test/s4/from/hash.rumor,hot-add)
	test ! -e $@.db-journal
	test "$$(sqlite3 $@.db 'PRAGMA integrity_check')" = ok
	test "$$(sqlite3 $@.db "$(S4_HALF)")" = '0 0'
	$(LANGC) --db $@.db check --json test/s4/from/hash.rumor > $@.json
	cmp $@.json test/s4/from/hash.expected
	$(s4_passed)
	touch $@

# The fixtures of query and rename have marks for hashes, rows and faults. The
# target query-stores makes all inputs of these tests, and does not need the
# two commands.
.PHONY: queries query-stores
queries: query-stores $(S4_QUERIES)
query-stores: $(S4_FILLS) $(patsubst %,$(S4)/ask-%.db,graph $(S4_ASK_SQL) $(S4_ASK_FOREIGN)) $(S4)/ask-graph.same $(S4)/ask-wide.same $(S4)/ask-calls.same $(S4)/hot.db

$(S4_FILLS): $(S4)/ask-%: test/s4/query/% test/s4/query/marks.sql test/s4/query/users.sql test/s4/query/many.sql test/s1/cli.expected Makefile | $(S4)
	sqlite3 -bail :memory: '.read test/s4/query/marks.sql' "INSERT INTO source VALUES(CAST(readfile('$<') AS TEXT))" 'INSERT INTO result SELECT text FROM filled' 'SELECT text FROM result' > $@.new
	mv $@.new $@

$(S4)/ask-graph.db: test/s4/query/graph.flow.rumor $(LANGC) Makefile | $(S4)
	rm -f $@.new
	$(LANGC) --db $@.new add $< > $@.json
	mv $@.new $@

# The rows of the store and the output of hash have the hashes of the texts
# that were written by hand.
$(S4)/ask-graph.same: $(S4)/ask-graph.db $(S4)/ask-graph.hashes
	sqlite3 $< "SELECT names.hash||' '||type_hash||' '||name FROM names JOIN definitions USING(hash) ORDER BY id" | cmp - $(S4)/ask-graph.hashes
	$(LANGC) hash test/s4/query/graph.flow.rumor | cmp - $(S4)/ask-graph.hashes
	test "$$(sqlite3 $< "SELECT count(*) FROM definitions WHERE hash=lower(hex(sha3('rumor-v1'||char(10)||text,256)))")" = 6
	touch $@

$(patsubst %,$(S4)/ask-%.db,$(S4_ASK_SQL)): $(S4)/ask-%.db: test/s4/query/%.sql test/s4/query/users.sql test/s4/query/many.sql test/s4/query/limit.sql $(S4)/ask-graph.db Makefile
	cp $(S4)/ask-graph.db $@.new
	sqlite3 -bail $@.new < $<
	mv $@.new $@

# The first answer has 47 bytes less than 4 MiB. The names of far have 4194000
# bytes in it, so the rows of far and both have 70 bytes more than 4 MiB.
$(S4)/ask-wide.same: $(S4)/ask-wide.expected $(S4)/ask-wide.db
	test $$(head -n 1 $< | wc -c) -eq 4194257
	test "$$(sqlite3 $(S4)/ask-wide.db "SELECT sum(length(module)+length(name)+4)-1 FROM names WHERE hash=(SELECT hash FROM names WHERE name='far')")" = 4194000
	touch $@

# A store in which lone has no callers and used has 64.
$(S4)/ask-calls.db: test/s4/query/calls.rumor test/s4/query/calls.add $(LANGC) Makefile | $(S4)
	mkdir -p $@.dir
	{ cat $<; for i in $$(seq 64); do echo "def c$$i : Fin $$i -> Bool := fun (x : Fin $$i) => used"; done; } > $@.dir/calls.rumor
	rm -f $@.new
	$(LANGC) --db $@.new add $@.dir/calls.rumor > $@.json
	cmp $@.json test/s4/query/calls.add
	test "$$(sqlite3 $@.new 'SELECT count(*) FROM dependencies')" = 64
	mv $@.new $@

# The rows that differ between that store and a changed copy: one name row
# before, and one name row and one history row after. The arguments are the
# copy and the old name.
define s4_moved
sqlite3 $< .dump | LC_ALL=C sort > $@.before
sqlite3 $(1) .dump | LC_ALL=C sort > $@.after
LC_ALL=C comm -3 $@.before $@.after > $@.moved
cmp $@.moved $(S4)/ask-calls.$(2).rows
endef

define s4_moved_by_sql
cp $< $@.db
sqlite3 -bail $@.db "UPDATE names SET name='fresh' WHERE name='$(1)'" "INSERT INTO history(id,hash) SELECT id,hash FROM names WHERE name='fresh'"
$(call s4_moved,$@.db,$(1))
endef

define s4_moved_by_rename
cp $< $@.db
$(LANGC) --db $@.db rename calls.$(1) fresh > $@.json 2> $@.err
cmp $@.json test/s4/query/rename.json
test ! -s $@.err
$(call s4_moved,$@.db,$(1))
endef

# The .rows files agree with a rename that SQL makes.
$(S4)/ask-calls.same: $(S4)/ask-calls.db $(S4)/ask-calls.lone.rows $(S4)/ask-calls.used.rows
	$(call s4_moved_by_sql,lone)
	$(call s4_moved_by_sql,used)
	$(s4_passed)
	touch $@

$(S4)/ask-version.db: $(S4)/ask-graph.db Makefile
	cp $< $@.new
	sqlite3 -bail $@.new 'PRAGMA user_version=99'
	mv $@.new $@

$(S4)/ask-trigger.db: $(S4)/ask-graph.db test/s4/changed/trigger.sql Makefile
	cp $< $@.new
	sqlite3 -bail $@.new < test/s4/changed/trigger.sql
	mv $@.new $@

$(S4)/ask-byte.db: Makefile | $(S4)
	printf x > $@

# Each line of a .cases file has the exit status and the words of one call. The
# arguments are the store and the group. A list shows each call that ends with
# a wrong status.
define s4_ask
rm -f $@.wrong; : > $@.out; : > $@.err
while read -r want words; do $(LANGC) --db $(1) $$words >> $@.out 2>> $@.err; test $$? -eq $$want || echo "$(2): $$want $$words" >> $@.wrong; done < $(S4)/ask-$(2).cases
test ! -e $@.wrong || { cat $@.wrong; exit 1; }
cmp $@.out $(S4)/ask-$(2).expected
cmp $@.err $(if $(wildcard test/s4/query/$(2).stderr),$(S4)/ask-$(2).stderr,/dev/null)
endef

# The calls leave the store as it is, and leave no journal.
define s4_asked
cp $(1) $@.db
$(call s4_ask,$@.db,$(2))
cmp $@.db $(1)
test ! -e $@.db-journal
$(s4_passed)
touch $@
endef

$(S4_QUERIES): $(S4_FILLS) $(LANGC) Makefile

$(patsubst %,$(S4)/ask-%.ok,$(S4_ASK_SQL)): $(S4)/ask-%.ok: $(S4)/ask-%.db
	$(call s4_asked,$<,$*)

$(S4)/ask-full.ok: test/s4/query/calls.rumor

$(patsubst %,$(S4)/ask-%.ok,$(S4_ASK_GRAPH)): $(S4)/ask-%.ok: $(S4)/ask-graph.db
	$(call s4_asked,$<,$*)

$(patsubst %,$(S4)/ask-%.ok,$(S4_ASK_FOREIGN)): $(S4)/ask-%.ok: $(S4)/ask-%.db
	$(call s4_asked,$<,foreign)

# No store, and an empty file. The two commands do not make a store.
$(S4)/ask-absent.ok:
	rm -f $@.db
	$(call s4_ask,$@.db,absent)
	test ! -e $@.db
	: > $@.empty
	$(call s4_ask,$@.empty,absent)
	test ! -s $@.empty
	touch $@

# The rows of an answer can have 4194304 bytes. In a copy of the store wide,
# far gets this size, and then one byte more. The copy has 26 MB, so the test
# removes it.
$(S4)/ask-edge.ok: $(S4)/ask-wide.db test/s4/query/edge.sql
	cp $< $@.db
	sqlite3 -bail $@.db < test/s4/query/edge.sql > $@.row
	test $$(wc -c < $@.row) -eq 4194305
	{ printf '%s' '{"schema":"rumor-query-v1","ok":true,"form":"name","rows":['; tr -d '\n' < $@.row; echo '],"diagnostics":[]}'; } > $@.want
	$(LANGC) --db $@.db query name graph.flow.far > $@.json 2> $@.err
	cmp $@.json $@.want
	test ! -s $@.err
	sqlite3 -bail $@.db "UPDATE names SET name=name||'0' WHERE id=(SELECT max(id) FROM names)"
	$(call s4_ask,$@.db,edge)
	rm $@.db
	touch $@

# A good rename, and an add of the file that still has the old name.
$(S4)/ask-renamed.ok: $(S4)/ask-graph.db test/s4/query/rename.json test/s4/query/again.add test/s4/query/graph.flow.rumor
	cp $< $@.db
	$(LANGC) --db $@.db rename graph.flow.two second > $@.json 2> $@.err
	cmp $@.json test/s4/query/rename.json
	test ! -s $@.err
	cp $@.db $@.copy
	$(call s4_ask,$@.db,renamed)
	cmp $@.db $@.copy
	$(LANGC) --db $@.db add test/s4/query/graph.flow.rumor > $@.json
	cmp $@.json test/s4/query/again.add
	cp $@.db $@.copy
	$(call s4_ask,$@.db,again)
	cmp $@.db $@.copy
	$(s4_passed)
	touch $@

# A query does not write, so it refuses a store with a hot journal. A rename
# rolls back first, as an add does.
$(S4)/ask-hot.ok: $(S4)/hot.db test/s4/query/rename.json
	cp $(S4)/hot.db $@.db
	cp $(S4)/hot.db-journal $@.db-journal
	$(call s4_ask,$@.db,hot)
	cmp $@.db $(S4)/hot.db
	cmp $@.db-journal $(S4)/hot.db-journal
	$(LANGC) --db $@.db rename base.two deux > $@.json
	cmp $@.json test/s4/query/rename.json
	test ! -e $@.db-journal
	test "$$(sqlite3 $@.db "$(S4_HALF)")" = '0 0'
	test "$$(sqlite3 $@.db "SELECT count(*) FROM names WHERE module='base' AND name='deux'")" = 1
	$(s4_passed)
	touch $@

# A refused rename also rolls back that write. The store then has the rows from
# before the write, and no others.
$(S4)/ask-undone.ok: $(S4)/hot.db
	cp $(S4)/hot.db $@.db
	cp $(S4)/hot.db-journal $@.db-journal
	$(call s4_ask,$@.db,undone)
	test ! -e $@.db-journal
	sqlite3 $(S4)/hot.live .dump > $@.want
	sqlite3 $@.db .dump | cmp - $@.want
	$(s4_passed)
	touch $@

# A rename changes no row of a caller. An item without callers is not special.
$(S4)/ask-calls.ok: $(S4)/ask-calls.db test/s4/query/rename.json
	$(call s4_moved_by_rename,lone)
	$(call s4_moved_by_rename,used)
	$(s4_passed)
	touch $@

# The updates. A case is a folder with the old files, the new file and want.sql,
# which has the expected rows and the expected answer. Some cases have a change
# by another program in damage.sql. A .store target makes the store before the
# update and compares all rows of the five tables. An .ok target runs the
# update on a copy of that store.
.PHONY: updates
S4_UPDATE := $(S4)/update
S4_UPDATE_CASES := $(patsubst test/s4/update/%/want.sql,%,$(wildcard test/s4/update/*/*/want.sql))
S4_UPDATE_STORES := $(patsubst %,$(S4_UPDATE)/%.store,$(S4_UPDATE_CASES))
S4_UPDATE_OK := $(patsubst %,$(S4_UPDATE)/%.ok,$(S4_UPDATE_CASES))
S4_UPDATE_FILES := $(wildcard $(addprefix test/s4/update/,*.sql */*.sql */new/* */*/*.sql */*/old/* */*/new/*))
S4_UPDATE_ASKED := $(patsubst %,$(S4_UPDATE)/%.asked,$(filter good/%,$(S4_UPDATE_CASES)))

updates: $(S4_UPDATE_OK) $(patsubst %,$(S4_UPDATE)/%.ok,none empty stopped after limit over again refused) $(S4_UPDATE_ASKED)

$(S4_UPDATE)/refused.ok: $(S4_UPDATE)/bad/type.store $(S4)/imports test/s4/update/bad/type/new/base.rumor Makefile
	mkdir -p $@.dir
	cp $<.db $@.dir/old.db
	cp test/s4/update/bad/type/new/base.rumor $@.dir/base.rumor
	$(S4)/imports $@.dir refused-update
	cmp $<.db $@.dir/old.db
	touch $@

$(S4_UPDATE)/again.ok: $(S4_UPDATE)/good/stable.store test/s4/updates.c $(SOURCES) $(HEADERS) Makefile
	$(TCC) $(CFLAGS) -Isrc -o $@.run test/s4/updates.c $(filter-out src/main.c,$(SOURCES)) -lsqlite3
	cp $<.db $@.db
	$@.run $@.db
	$(s4_passed)
	touch $@

# The argument is the folder of the case. The new file must have the hashes
# that want.sql gives.
define s4_want
rm -f $@.db $@.want
cat test/s4/update/tables.sql $(1)/want.sql | sqlite3 -bail $@.want
$(LANGC) hash $(1)/new/base.rumor > $@.hashes
sqlite3 -bail $@.want "SELECT hash||' '||type_hash||' '||name FROM file JOIN made USING(key) ORDER BY line" | cmp $@.hashes -
endef

# The argument is 0 for the rows before the update and 1 for those after it.
define s4_state
sqlite3 -bail $@.db < test/s4/update/state.sql > $@.got
sqlite3 -bail $@.want "SELECT line FROM dump WHERE p=$(1) ORDER BY part,place,at" > $@.rows
cmp $@.got $@.rows
endef

# The arguments are the folder of the case, the round and the status.
define s4_update
$(LANGC) --db $@.db update $(1)/new/base.rumor > $@.json 2> $@.err; test $$? -eq $(3)
sqlite3 -bail $@.want "INSERT INTO answer VALUES($(2),CAST(readfile('$@.json') AS TEXT),CAST(readfile('$@.err') AS TEXT))"
sqlite3 -bail $@.want < test/s4/update/judge.sql > $@.wrong
cat $@.wrong
test ! -s $@.wrong
endef

# The old files are added in the order of their names. An accepted case
# compares the rows after the damage, and a refused case before it.
$(S4_UPDATE_STORES): $(S4_UPDATE)/%.store: $(S4_UPDATE_FILES) $(LANGC) Makefile
	mkdir -p $(@D)
	$(call s4_want,test/s4/update/$*)
	$(foreach file,$(sort $(wildcard test/s4/update/$*/old/*.rumor)),$(LANGC) --db $@.db add $(file) > $@.json &&) true
	$(if $(filter bad/%,$*),$(call s4_state,0))
	$(if $(wildcard test/s4/update/$*/damage.sql),sqlite3 -bail $@.db < test/s4/update/$*/damage.sql)
	$(if $(filter good/%,$*),$(call s4_state,0))
	touch $@

# The second run of the same update changes nothing.
$(filter $(S4_UPDATE)/good/%,$(S4_UPDATE_OK)): $(S4_UPDATE)/%.ok: $(S4_UPDATE)/%.store
	cp $<.db $@.db
	cp $<.want $@.want
	$(call s4_update,test/s4/update/$*,1,0)
	$(call s4_state,1)
	sqlite3 $@.db .dump > $@.before
	$(call s4_update,test/s4/update/$*,2,0)
	sqlite3 $@.db .dump | cmp $@.before -
	$(if $(filter good/level,$*),,$(s4_passed))
	touch $@

# A refusal leaves the five tables as they were.
$(filter $(S4_UPDATE)/bad/%,$(S4_UPDATE_OK)): $(S4_UPDATE)/%.ok: $(S4_UPDATE)/%.store
	cp $<.db $@.db
	cp $<.want $@.want
	sqlite3 $@.db .dump > $@.before
	$(call s4_update,test/s4/update/$*,1,1)
	sqlite3 $@.db .dump | cmp $@.before -
	$(s4_passed)
	touch $@

# Without a store, and with an empty file in its place, update makes the store
# that add makes.
$(patsubst %,$(S4_UPDATE)/%.store,none empty): $(S4_UPDATE)/%.store: $(S4_UPDATE_FILES) $(LANGC) Makefile
	mkdir -p $(@D)
	$(call s4_want,test/s4/update/first)
	$(if $(filter empty,$*),: > $@.db)
	$(LANGC) --db $@.db add test/s4/update/first/new/base.rumor > $@.json
	$(call s4_state,1)
	touch $@

$(patsubst %,$(S4_UPDATE)/%.ok,none empty): $(S4_UPDATE)/%.ok: $(S4_UPDATE)/%.store
	rm -f $@.db
	cp $<.want $@.want
	$(if $(filter empty,$*),: > $@.db)
	$(call s4_update,test/s4/update/first,1,0)
	$(call s4_state,1)
	$(s4_passed)
	touch $@

# The store of the stopped write above. An update rolls that write back first.
# hot.sql made many equal history rows, and the comparison needs one of each.
S4_ONCE := DELETE FROM history WHERE seq NOT IN (SELECT min(seq) FROM history GROUP BY id,hash)

$(S4_UPDATE)/stopped.store: $(S4)/hot.db $(S4_UPDATE_FILES) $(LANGC) Makefile
	mkdir -p $(@D)
	$(call s4_want,test/s4/update/stopped)
	cp $(S4)/hot.back $@.db
	sqlite3 -bail $@.db "$(S4_ONCE)"
	$(call s4_state,0)
	touch $@

$(S4_UPDATE)/stopped.ok: $(S4_UPDATE)/stopped.store
	cp $(S4)/hot.db $@.db
	cp $(S4)/hot.db-journal $@.db-journal
	cp $<.want $@.want
	$(call s4_update,test/s4/update/stopped,1,0)
	test ! -e $@.db-journal
	test "$$(sqlite3 $@.db 'PRAGMA integrity_check')" = ok
	sqlite3 -bail $@.db "$(S4_ONCE)"
	$(call s4_state,1)
	$(s4_passed)
	touch $@

# An update can affect 4096 definitions, and not 4097. limit.sql adds that
# number of users of base.b to a store. The arguments are the store, the folder
# of its base file and the number. With the new base file, the same SQL gives
# the names and the definitions that the update must make.
S4_UPDATE_BASE := test/s4/update/bad/between
S4_UPDATE_ROWS := SELECT 'name',module,name,hash FROM names UNION ALL SELECT 'definition',hash,type_hash,text FROM definitions WHERE hash IN (SELECT hash FROM names) UNION ALL SELECT 'dependency',owner,dep,'' FROM dependencies WHERE owner IN (SELECT hash FROM names) ORDER BY 1,2,3,4
define s4_users
rm -f $(1)
$(LANGC) --db $(1) add $(S4_UPDATE_BASE)/$(2)/base.rumor > $@.json
{ echo 'CREATE TEMP TABLE size AS SELECT $(3) AS n;'; cat test/s4/update/limit.sql; } | sqlite3 -bail $(1)
endef

$(S4_UPDATE)/limit.ok: $(S4_UPDATE_FILES) $(LANGC) Makefile
	mkdir -p $(@D)
	$(call s4_users,$@.db,old,4096)
	$(call s4_users,$@.want,new,4096)
	$(LANGC) --db $@.db update $(S4_UPDATE_BASE)/new/base.rumor > $@.json
	sqlite3 -bail $@.want "$(S4_UPDATE_ROWS)" > $@.rows
	sqlite3 -bail $@.db "$(S4_UPDATE_ROWS)" | cmp - $@.rows
	sqlite3 -bail $@.db "SELECT count(*), json_array_length(CAST(readfile('$@.json') AS TEXT),'\$$.affected') FROM history" > $@.got
	echo '8194|4096' | cmp $@.got -
	rm -f $@.want
	$(s4_passed)
	touch $@

$(S4_UPDATE)/over.ok: $(S4_UPDATE_FILES) $(LANGC) Makefile
	mkdir -p $(@D)
	$(call s4_users,$@.db,old,4097)
	sqlite3 $@.db .dump > $@.before
	$(LANGC) --db $@.db update $(S4_UPDATE_BASE)/new/base.rumor > $@.json 2> $@.err; test $$? -eq 1
	case "$$(cat $@.err)" in 'langc: UPDATE_LIMIT: '*) ;; *) cat $@.err; exit 1;; esac
	sqlite3 $@.db .dump | cmp $@.before -
	$(s4_passed)
	touch $@

# The names in affected are the names that query affected gives before the
# update for the changed items, without the names of the checked files.
S4_ASKED_FORM := affected

$(S4_UPDATE_ASKED): $(S4_UPDATE)/%.asked: $(S4_UPDATE)/%.ok test/s4/update/asked.sql
	cp $(S4_UPDATE)/$*.store.db $@.db
	cp $<.want $@.want
	sqlite3 -bail $@.want "SELECT json_extract(value,'\$$.name') FROM answer, json_each(doc,'\$$.changed') WHERE round=1" > $@.items
	: > $@.reply
	while read -r item; do $(LANGC) --db $@.db query $(S4_ASKED_FORM) $$item >> $@.reply || exit 1; done < $@.items
	sqlite3 -bail $@.want "SELECT 'base.'||name FROM file ORDER BY line" > $@.skip
	sqlite3 -bail $@.want "CREATE TABLE asked AS SELECT CAST(readfile('$@.reply') AS TEXT) AS reply, char(10)||CAST(readfile('$@.skip') AS TEXT) AS skip"
	sqlite3 -bail $@.want < test/s4/update/asked.sql > $@.wrong
	cat $@.wrong
	test ! -s $@.wrong
	cmp $@.db $(S4_UPDATE)/$*.store.db
	$(s4_passed)
	touch $@

# After the update of the case level: a new name for an affected item, three
# queries, and an export. The exported files make a new store with the same
# modules, names and hashes.
S4_AFTER_DB := $(S4_UPDATE)/good/level.ok.db
S4_AFTER_ROWS := SELECT 'module '||module FROM modules UNION ALL SELECT 'name '||module||'.'||name||' '||hash FROM names ORDER BY 1

$(S4_UPDATE)/after.ok: $(S4_UPDATE)/good/level.ok test/s4/update/after.sql test/s4/query/rename.json
	rm -rf $@.dir $@.again
	cp $(S4_AFTER_DB) $@.db
	cp $<.want $@.want
	$(LANGC) --db $@.db rename caller.z fresh > $@.json
	cmp $@.json test/s4/query/rename.json
	{ $(LANGC) --db $@.db query name caller.fresh && $(LANGC) --db $@.db query history caller.fresh && $(LANGC) --db $@.db query affected base.x; } > $@.got
	sqlite3 -bail $@.want < test/s4/update/after.sql > $@.answers
	cmp $@.got $@.answers
	$(LANGC) --db $@.db export $@.dir > $@.json
	for file in $@.dir/*.rumor; do $(LANGC) --db $@.again add $$file > $@.json || exit 1; done
	sqlite3 -bail $@.want "SELECT replace(line,'name caller.z ','name caller.fresh ') FROM dump WHERE p=1 AND part IN (1,4) ORDER BY 1" > $@.rows
	sqlite3 -bail $@.db "$(S4_AFTER_ROWS)" | cmp - $@.rows
	sqlite3 -bail $@.again "$(S4_AFTER_ROWS)" | cmp - $@.rows
	$(s4_passed)
	touch $@

# SQLite takes a file of one byte for an empty database. It is not a store,
# and no command changes it.
$(S4)/store-byte.ok: $(wildcard test/s4/from/wrong-text.*)
	printf x > $@.db
	$(LANGC) --db $@.db check --json test/s4/from/wrong-text.rumor > $@.json 2> $@.err; test $$? -eq 1
	cmp $@.json test/s4/from/wrong-text.expected
	cmp $@.err test/s4/from/wrong-text.stderr
	$(LANGC) --db $@.db hash test/s4/from/wrong-text.rumor > $@.hashes 2> $@.err; test $$? -eq 1
	test ! -s $@.hashes
	cmp $@.err test/s4/from/wrong-text.stderr
	$(call s4_no_add,$@.db,test/s4/store/same.rumor,invalid,1)
	printf x | cmp - $@.db
	$(s4_passed)
	touch $@

# A database with a version but no tables still belongs to its owner.
# Check the schema even for an empty module that needs no history row.
$(S4)/store-integrity.ok:
	rm -f $@.version $@.db
	$(S4)/rows $@.version 'PRAGMA user_version=99'
	cp $@.version $@.copy
	$(call s4_no_add,$@.version,test/s4/import/all.rumor,invalid,1)
	cmp $@.version $@.copy
	mkdir -p $@.dir
	: > $@.dir/empty.rumor
	$(call s4_add,$@.db,test/s4/import/all.rumor,fresh)
	$(S4)/rows $@.db 'DROP TABLE history'
	cp $@.db $@.copy
	$(call s4_no_add,$@.db,$@.dir/empty.rumor,invalid,1)
	cmp $@.db $@.copy
	$(S4)/rows $@.db 'CREATE TABLE history(id INTEGER,hash TEXT)'
	cp $@.db $@.copy
	$(call s4_no_add,$@.db,$@.dir/empty.rumor,invalid,1)
	cmp $@.db $@.copy
	$(s4_passed)
	touch $@

# A text file, the database of another program, a later version, another
# application id, a type hash and a text that are not those of the hash, a
# store without write permission, and a folder.
$(S4)/store-damaged.ok:
	rm -f $@.db $@.other $@.later $@.foreign $@.typed $@.fixed
	echo 'this is not a database' > $@.text
	cp $@.text $@.copy
	$(call s4_no_add,$@.text,test/s4/import/all.rumor,invalid,1)
	cmp $@.text $@.copy
	$(S4)/rows $@.other 'CREATE TABLE notes(note TEXT)'
	cp $@.other $@.copy
	$(call s4_no_add,$@.other,test/s4/import/all.rumor,invalid,1)
	cmp $@.other $@.copy
	$(call s4_add,$@.db,test/s4/import/lib/base.rumor,first)
	cp $@.db $@.later
	$(S4)/rows $@.later 'PRAGMA user_version=99'
	$(call s4_no_add,$@.later,test/s4/import/all.rumor,invalid,1)
	cp $@.db $@.foreign
	$(S4)/rows $@.foreign 'PRAGMA application_id=7'
	$(call s4_no_add,$@.foreign,test/s4/import/all.rumor,invalid,1)
	cp $@.db $@.typed
	$(S4)/rows $@.typed 'UPDATE definitions SET type_hash=hash'
	$(call s4_no_add,$@.typed,test/s4/import/all.rumor,invalid,1)
	cp $@.db $@.fixed
	chmod 444 $@.fixed
	# Even a privileged writer cannot create a journal over a directory.
	mkdir -p $@.fixed-journal
	$(call s4_no_add,$@.fixed,test/s4/import/all.rumor,io,2)
	cmp $@.fixed $@.db
	$(S4)/rows $@.db "UPDATE definitions SET text='def _ : Type := Fin 9' WHERE text LIKE '%Fin 2%'"
	cp $@.db $@.copy
	$(call s4_no_add,$@.db,test/s4/import/all.rumor,invalid,1)
	cmp $@.db $@.copy
	$(call s4_no_add,test/s4,test/s4/import/all.rumor,io,2)
	$(s4_passed)
	touch $@

$(S4)/small: $(SOURCES) $(BUILD_SOURCES) $(HEADERS) $(BUILD_HEADERS) Makefile | $(S4)
	$(TCC) $(CFLAGS) -DTOTAL_FUEL=$(TOTAL) -DITEM_FUEL=$(ITEM) -o $@ $(SOURCES) $(BUILD_SOURCES) -lsqlite3

# 24 laws fit in the total and 25 do not. The files half and together have 12
# laws each and fit alone, but together imports half.
$(S4)/total.made: test/s4/total/head.rumor Makefile | $(S4)
	mkdir -p $(S4)/total/lib
	{ cat $<; $(call burn,burn,24,0); } > $(S4)/total/alone.rumor
	{ cat $<; $(call burn,burn,25,0); } > $(S4)/total/over.rumor
	cp $(S4)/total/over.rumor $(S4)/total/lib/over.rumor
	echo 'import "lib/over.rumor"' > $(S4)/total/import.rumor
	{ cat $<; $(call burn,half,12,0); } > $(S4)/total/half.rumor
	{ echo 'import "half.rumor" (half1)'; cat $<; $(call burn,root,12,12); } > $(S4)/total/together.rumor
	echo 'import few' > $(S4)/total/stored.rumor
	echo 'import many' > $(S4)/total/stored-over.rumor
	printf 'import few\nimport rest\n' > $(S4)/total/stored-together.rumor
	for i in $$(seq 8); do echo 'import tiny'; done > $(S4)/total/opens.rumor
	for i in $$(seq 9); do echo 'import tiny'; done > $(S4)/total/opens-over.rumor
	touch $@

# The same for stored items. Equal laws are one stored item, so each law here
# is different too. The module many does not fit. The modules few and rest fit
# alone, but not together. Eight imports of the module tiny fit and nine do
# not.
$(S4)/total.db: test/s4/total/head.rumor $(LANGC) Makefile | $(S4)
	rm -f $@ $@.new
	mkdir -p $@.lib
	{ cat $<; $(call distinct,1 25); } > $@.lib/many.rumor
	{ cat $<; $(call distinct,1 12); } > $@.lib/few.rumor
	{ cat $<; $(call distinct,13 25); } > $@.lib/rest.rumor
	echo 'def tiny : Bool := true' > $@.lib/tiny.rumor
	for i in many few rest tiny; do $(LANGC) --db $@.new add $@.lib/$$i.rumor > $@.json || exit 1; done
	mv $@.new $@

# A case with a .stderr file is refused, thus its status is 1. The status of
# each other case is 0 and it has no text on stderr.
$(S4_TOTALS): $(S4)/total-%.ok: test/s4/total/%.expected $(wildcard test/s4/total/*.stderr) $(S4)/total.made $(S4)/total.db $(S4)/small
	$(S4)/small --db $(S4)/total.db check --json $(S4)/total/$*.rumor > $@.json 2> $@.err; test $$? -eq $(words $(wildcard test/s4/total/$*.stderr))
	cmp $@.json $<
	cat /dev/null $(wildcard test/s4/total/$*.stderr) | cmp $@.err -
	touch $@

# One item above its own limit keeps the message of that limit.
$(S4)/item.ok: test/s2/conversion-fuel.rumor test/s2/conversion-fuel.expected test/s2/conversion-fuel.stderr $(S4)/small
	$(S4)/small check --json $< > $@.json 2> $@.err; test $$? -eq 1
	cmp $@.json test/s2/conversion-fuel.expected
	cmp $@.err test/s2/conversion-fuel.stderr
	touch $@

# Each check in one process starts with the full total.
$(S4)/imports-small: test/s4/imports.c $(S4_COUNTED) $(S4_SOURCES) $(HEADERS) Makefile | $(S4)
	$(TCC) $(CFLAGS) -Isrc -DTOTAL_FUEL=$(TOTAL) -DITEM_FUEL=$(ITEM) -o $@ $< $(S4_COUNTED) $(S4_SOURCES) -lsqlite3

$(S4)/again.ok: $(S4)/imports-small $(S4)/total.made
	$< $(S4) again
	touch $@

.PHONY: exports
exports: $(S4_EXPORTS)

# The arguments are the store and the files in the order of the adds.
define s4_add_all
for i in $(2); do $(LANGC) --db $(1) add $$i > $@.json || exit 1; done
endef

# The current names of a store with all that they mean, and its modules.
S4_MEANING := SELECT module,'','','','' FROM modules UNION ALL SELECT n.module,n.name,d.hash,d.type_hash,d.text FROM names n JOIN definitions d ON d.hash=n.hash ORDER BY 1,2

$(S4)/export.db: $(wildcard test/s4/export/*.rumor) $(LANGC) Makefile | $(S4)
	rm -f $@ $@.new
	$(call s4_add_all,$@.new,$(patsubst %,test/s4/export/%.rumor,base lib.scope left loop right user void))
	mv $@.new $@

# An export gives the files that were written by hand, in canonical form, and
# leaves the store as it is.
$(S4)/export.ok: test/s4/export/all.expected $(wildcard test/s4/export/want/*) $(S4)/export.db
	rm -rf $@.dir
	cp $(S4)/export.db $@.db
	$(LANGC) --db $@.db export $@.dir > $@.json 2> $@.err
	cmp $@.json test/s4/export/all.expected
	test ! -s $@.err
	cmp $@.db $(S4)/export.db
	diff -r $@.dir test/s4/export/want
	for i in $@.dir/*.rumor; do $(LANGC) fmt --check $$i || exit 1; done
	$(s4_passed)
	touch $@

# The exported files give the same modules, names, hashes and texts in a new
# store, in each order. The order of the adds does not change an export.
$(S4)/export-again.ok: $(S4)/export.ok
	rm -rf $@.a $@.b $@.c $@.dir $@.twice
	$(call s4_add_all,$@.a,$(patsubst %,$(S4)/export.ok.dir/%.rumor,void right loop left base user lib.scope))
	$(call s4_add_all,$@.b,$(patsubst %,$(S4)/export.ok.dir/%.rumor,user lib.scope base void left right loop))
	/usr/bin/sqlite3 -readonly $(S4)/export.db "$(S4_MEANING)" > $@.rows
	test -s $@.rows
	/usr/bin/sqlite3 -readonly $@.a "$(S4_MEANING)" | cmp - $@.rows
	/usr/bin/sqlite3 -readonly $@.b "$(S4_MEANING)" | cmp - $@.rows
	$(call s4_add_all,$@.c,$(patsubst %,test/s4/export/%.rumor,loop void user right left lib.scope base))
	$(LANGC) --db $@.c export $@.dir > $@.json
	diff -r $@.dir test/s4/export/want
	$(LANGC) --db $@.a export $@.twice > $@.json
	diff -r $@.twice test/s4/export/want
	touch $@

# The arguments are the store and the start of the names of the expected
# files. A refused export writes nothing.
define s4_no_export
rm -rf $@.dir
cp $(1) $@.copy
$(LANGC) --db $(1) export $@.dir > $@.json 2> $@.err; test $$? -eq 1
cmp $@.json $(2).expected
cmp $@.err $(2).stderr
test ! -e $@.dir
cmp $(1) $@.copy
endef

$(S4_EXPORT_NO): $(S4)/export-%.no: test/s4/export/refused/%.sql $(wildcard test/s4/export/refused/*) $(S4)/export.db $(S4)/rows
	cp $(S4)/export.db $@.db
	$(S4)/rows $@.db "$$(cat test/s4/export/refused/$*.sql)" > $@.rows
	$(call s4_no_export,$@.db,test/s4/export/refused/$*)
	$(s4_passed)
	touch $@

# Two adds to one module use two definitions with one name.
$(S4)/export-ambiguous.ok: $(wildcard test/s4/export/ambiguous.* test/s4/export/*/user.rumor test/s4/export/*.rumor)
	rm -f $@.db
	$(call s4_add_all,$@.db,test/s4/export/first/user.rumor test/s4/export/second/user.rumor)
	$(call s4_no_export,$@.db,test/s4/export/ambiguous)
	touch $@

# wait: the first file with a name of the definition cannot give that name.
# twice: one definition has two names, and one of them hides a built-in name.
# hidden: the only own name comes too late, so the file imports another one.
# shared: the first import must leave its name to the second one.
# ring: three modules use names of each other, but one has a name elsewhere.
# marks: a definition has no name to import, before and after another import
# takes a different name. Its own name comes when two imports are there.
# The shell of SQLite makes each content hash of the new store again, from the
# prefix, LF and the text, which ends with LF.
$(S4_EXPORT_SAME): $(S4)/export-%.same: $(wildcard test/s4/export/same/*/*.rumor) $(LANGC) Makefile | $(S4)
	rm -rf $@.db $@.dir $@.again
	$(call s4_add_all,$@.db,$(wildcard test/s4/export/same/$*/*.rumor))
	$(LANGC) --db $@.db export $@.dir > $@.json 2> $@.err
	diff -r $@.dir test/s4/export/same/$*
	for i in $@.dir/*.rumor; do $(LANGC) fmt --check $$i || exit 1; done
	$(call s4_add_all,$@.again,$@.dir/*.rumor)
	/usr/bin/sqlite3 -readonly $@.db "$(S4_MEANING)" > $@.rows
	test -s $@.rows
	/usr/bin/sqlite3 -readonly $@.again "$(S4_MEANING)" | cmp - $@.rows
	/usr/bin/sqlite3 -readonly $@.again "SELECT hash,text FROM definitions WHERE hash<>lower(hex(sha3('rumor-v1'||char(10)||text,256)))" > $@.bad
	test ! -s $@.bad
	$(s4_passed)
	touch $@

# A damaged text is found when the store is read, before the cycle of modules.
$(S4)/export-damaged.ok: test/s4/export/refused/cycle.sql $(S4)/export.db $(S4)/rows
	rm -rf $@.dir
	cp $(S4)/export.db $@.db
	$(S4)/rows $@.db "$$(cat $<)" > $@.rows
	$(S4)/rows $@.db "UPDATE definitions SET text=replace(text,':= 1',':= 0') WHERE text LIKE 'def _ : Fin 2 := 1%'" > $@.rows
	$(LANGC) --db $@.db export $@.dir > $@.json 2> $@.err; test $$? -eq 1
	case "$$(cat $@.err)" in "langc: STORE_INVALID: user.rumor:"*) ;; *) exit 1;; esac
	test ! -e $@.dir
	$(s4_passed)
	touch $@

# Laws, two names in one import, imports from two files, the third prefix, and
# a module that waits for one with a later name.
$(S4)/export-more.ok: $(wildcard test/s4/export/more/*.* test/s4/export/more/want/*) $(LANGC) Makefile | $(S4)
	rm -rf $@.db $@.dir $@.again
	$(call s4_add_all,$@.db,$(patsubst %,test/s4/export/more/%.rumor,alpha zeta beta))
	$(LANGC) --db $@.db export $@.dir > $@.json
	cmp $@.json test/s4/export/more/all.expected
	diff -r $@.dir test/s4/export/more/want
	for i in $@.dir/*.rumor; do $(LANGC) fmt --check $$i || exit 1; done
	$(call s4_add_all,$@.again,$(patsubst %,$@.dir/%.rumor,beta alpha zeta))
	/usr/bin/sqlite3 -readonly $@.db "$(S4_MEANING)" > $@.rows
	test -s $@.rows
	/usr/bin/sqlite3 -readonly $@.again "$(S4_MEANING)" | cmp - $@.rows
	touch $@

# The arguments are the folder of the case and its files in the order of the
# adds. The exported files give the same rows in a new store.
define s4_export_case
rm -rf $@.db $@.dir $@.again
$(call s4_add_all,$@.db,$(patsubst %,$(1)/%.rumor,$(2)))
$(LANGC) --db $@.db export $@.dir > $@.json
cmp $@.json $(1)/all.expected
diff -r $@.dir $(1)/want
for i in $@.dir/*.rumor; do $(LANGC) fmt --check $$i || exit 1; done
$(call s4_add_all,$@.again,$(patsubst %,$@.dir/%.rumor,$(2)))
/usr/bin/sqlite3 -readonly $@.db "$(S4_MEANING)" > $@.rows
test -s $@.rows
/usr/bin/sqlite3 -readonly $@.again "$(S4_MEANING)" | cmp - $@.rows
endef

# A contract stays a contract. The first case has only one contract.
$(S4)/export-contract.ok: $(wildcard test/s4/export/contract/one/*.* test/s4/export/contract/one/want/*) $(LANGC) Makefile | $(S4)
	$(call s4_export_case,test/s4/export/contract/one,least)
	$(s4_passed)
	touch $@

# Here a contract uses a def of another file, and a law uses the contract.
$(S4)/export-contract-used.ok: $(wildcard test/s4/export/contract/used/*.* test/s4/export/contract/used/want/*) $(LANGC) Makefile | $(S4)
	$(call s4_export_case,test/s4/export/contract/used,base pact)
	$(s4_passed)
	touch $@

# Each of 33 modules uses the next one, so each sweep makes one of them and the
# first one needs 33 files. Without it the export is accepted, and its
# definition, which then has no name, is not in a file.
$(S4)/export-chain.ok: $(wildcard test/s4/export/chain/*) $(LANGC) $(S4)/rows Makefile | $(S4)
	rm -rf $@.db $@.dir
	echo 'def z33 : Type := Fin 2' > $(S4)/export_chain.rumor
	for i in $$(seq 32 -1 1); do printf 'def z%02d : Type := z%02d\n' $$i $$((i + 1)); done >> $(S4)/export_chain.rumor
	$(call s4_add_all,$@.db,$(S4)/export_chain.rumor)
	$(S4)/rows $@.db "INSERT INTO modules(module) SELECT 'm'||name FROM names; UPDATE names SET module='m'||name" > $@.rows
	$(call s4_no_export,$@.db,test/s4/export/chain/above)
	$(S4)/rows $@.db "DELETE FROM names WHERE name='z01'; DELETE FROM modules WHERE module='mz01'" > $@.rows
	$(LANGC) --db $@.db export $@.dir > $@.json
	cmp $@.json test/s4/export/chain/limit.expected
	cmp $@.dir/mz02.rumor test/s4/export/chain/mz02.rumor
	cmp $@.dir/mz33.rumor test/s4/export/chain/mz33.rumor
	$(LANGC) check --json $@.dir/mz02.rumor > $@.json
	$(s4_passed)
	touch $@

$(S4)/export_wide.rumor: Makefile | $(S4)
	echo 'def z : Type := Fin 2' > $@.new
	for i in $$(seq 600); do echo "def a$$i : Type := z -> z -> z -> z -> z -> z -> z -> z -> z -> z"; done >> $@.new
	mv $@.new $@

# One file uses a name of 201 bytes 6000 times.
$(S4)/export-wide.ok: $(wildcard test/s4/export/wide.*) $(S4)/export_wide.rumor $(LANGC) $(S4)/rows
	rm -f $@.db
	$(call s4_add_all,$@.db,$(S4)/export_wide.rumor)
	$(S4)/rows $@.db "UPDATE names SET name='n'||hex(zeroblob(100)) WHERE name='z'" > $@.rows
	$(call s4_no_export,$@.db,test/s4/export/wide)
	$(s4_passed)
	touch $@

# A module name of 250 bytes is refused, and one of 249 bytes is accepted. The
# expected files have %s for the name.
$(S4)/export-long-name.ok: $(wildcard test/s4/export/long-name.*) $(S4)/export.db $(S4)/rows
	cp $(S4)/export.db $@.db
	$(S4)/rows $@.db "UPDATE modules SET module='v'||printf('%0249d',0) WHERE module='void'" > $@.rows
	for i in expected stderr; do printf "$$(cat test/s4/export/long-name.$$i)\n" "$$(printf 'v%0249d' 0)" > $@.want.$$i || exit 1; done
	$(call s4_no_export,$@.db,$@.want)
	$(S4)/rows $@.db "UPDATE modules SET module=substr(module,1,249) WHERE length(module)=250" > $@.rows
	$(LANGC) --db $@.db export $@.dir > $@.json
	cmp $@.json test/s4/export/all.expected
	test -f "$@.dir/$$(printf 'v%0248d' 0).rumor"
	$(s4_passed)
	touch $@

# An item name of 255 bytes is accepted by the add and by the export. The add
# refuses one more byte.
$(S4)/export-name.ok: test/s4/export/name.expected $(LANGC) Makefile | $(S4)
	rm -rf $@.db $@.none $@.dir
	printf 'def n%0254d : Bool := true\n\nlaw same : Path Bool n%0254d true := refl\n' 0 0 > $(S4)/export_name.rumor
	printf 'def n%0255d : Bool := true\n' 0 > $(S4)/export_name_long.rumor
	$(call s4_add_all,$@.db,$(S4)/export_name.rumor)
	$(LANGC) --db $@.db export $@.dir > $@.json
	cmp $@.json $<
	cmp $@.dir/export_name.rumor $(S4)/export_name.rumor
	$(LANGC) --db $@.none add $(S4)/export_name_long.rumor > $@.json 2> $@.err; test $$? -eq 1
	case "$$(cat $@.err)" in "langc: LIMIT_SIZE: "*) ;; *) exit 1;; esac
	$(s4_passed)
	touch $@

# One process makes five exports. The third one is refused.
$(S4)/exports: test/s4/exports.c $(SOURCES) $(HEADERS) Makefile | $(S4)
	$(TCC) $(CFLAGS) -Isrc -o $@ $< $(filter-out src/main.c,$(SOURCES)) -lsqlite3

$(S4)/export-twice.ok: $(S4)/exports $(S4)/export-more.ok $(S4)/export-ambiguous.ok $(S4)/export.db $(wildcard test/s4/export/want/*)
	rm -rf $@.first $@.second $@.no $@.other $@.last
	$< $(S4)
	for i in first second last; do diff -r $@.$$i test/s4/export/more/want || exit 1; done
	diff -r $@.other test/s4/export/want
	test ! -e $@.no
	touch $@

# An empty folder is accepted. The new files, a folder with one hidden file and
# a plain file are refused, and they do not change.
$(S4)/export-folder.ok: $(wildcard test/s4/export/folder.* test/s4/export/want/*) $(S4)/export.db
	rm -rf $@.dir $@.full $@.plain
	mkdir $@.dir $@.full
	$(LANGC) --db $(S4)/export.db export $@.dir > $@.json
	cmp $@.json test/s4/export/all.expected
	echo kept > $@.full/.note
	echo kept > $@.plain
	for i in $@.dir $@.full $@.plain; do $(LANGC) --db $(S4)/export.db export $$i > $@.json 2> $@.err; test $$? -eq 1 || exit 1; cmp $@.json test/s4/export/folder.expected || exit 1; cmp $@.err test/s4/export/folder.stderr || exit 1; done
	diff -r $@.dir test/s4/export/want
	test "$$(ls -A $@.full)" = .note
	test "$$(cat $@.full/.note)" = kept
	test "$$(cat $@.plain)" = kept
	rm -rf $@.link
	mkdir $@.link
	ln -s absent $@.link/void.rumor
	$(LANGC) --db $(S4)/export.db export $@.link > $@.json 2> $@.err; test $$? -eq 1
	cmp $@.json test/s4/export/folder.expected
	test "$$(ls -A $@.link)" = void.rumor
	test -L $@.link/void.rumor
	touch $@

# The second file is larger than the limit of the shell. The export removes
# both files, and the folder if it made it. A folder without a parent folder
# is not made. An export without a store makes no store and no folder.
$(S4)/export-io.ok: $(wildcard test/s4/export/io.* test/s4/export/no-parent.*) test/s4/export/base.rumor $(S4)/export_wide.rumor $(LANGC)
	rm -rf $@.db $@.dir $@.kept $@.none $@.absent
	mkdir $@.kept
	$(call s4_add_all,$@.db,test/s4/export/base.rumor $(S4)/export_wide.rumor)
	$(LANGC) --db $@.absent export $@.dir > $@.json 2> $@.err; test $$? -eq 1
	case "$$(cat $@.err)" in "langc: STORE_MISSING: "*) ;; *) exit 1;; esac
	test ! -e $@.absent
	test ! -e $@.dir
	for i in $@.dir $@.kept; do (trap '' XFSZ; ulimit -f 2; $(LANGC) --db $@.db export $$i > $@.json 2> $@.err); test $$? -eq 2 || exit 1; cmp $@.json test/s4/export/io.expected || exit 1; cmp $@.err test/s4/export/io.stderr || exit 1; done
	test ! -e $@.dir
	test -d $@.kept
	test -z "$$(ls -A $@.kept)"
	$(LANGC) --db $@.db export $@.none/dir > $@.json 2> $@.err; test $$? -eq 2
	cmp $@.json test/s4/export/no-parent.expected
	cmp $@.err test/s4/export/no-parent.stderr
	test ! -e $@.none
	touch $@

# In this langc the calls of the export to the file system can fail.
$(S4)/langc-faults: test/s4/export-faults.c $(SOURCES) $(BUILD_SOURCES) $(HEADERS) $(BUILD_HEADERS) Makefile | $(S4)
	$(TCC) $(CFLAGS) -Isrc -o $@ $< $(filter-out src/export.c,$(SOURCES)) $(BUILD_SOURCES) -lsqlite3

# A folder that cannot be read to its end is not an empty folder.
$(S4)/export-unread.ok: $(S4)/langc-faults $(S4)/export-io.ok $(wildcard test/s4/export/no-parent.*)
	rm -rf $@.dir
	mkdir $@.dir
	FAULT=readdir $< --db $(S4)/export-io.ok.db export $@.dir > $@.json 2> $@.err; test $$? -eq 2
	cmp $@.json test/s4/export/no-parent.expected
	cmp $@.err test/s4/export/no-parent.stderr
	test -z "$$(ls -A $@.dir)"
	touch $@

$(S4)/langc-race: test/s4/export-race.c $(SOURCES) $(BUILD_SOURCES) $(HEADERS) $(BUILD_HEADERS) Makefile | $(S4)
	$(TCC) $(CFLAGS) -Isrc -o $@ $< $(filter-out src/export.c,$(SOURCES)) $(BUILD_SOURCES) -lsqlite3

# Another program makes the first file after the export made the folder. That
# file stays as it was.
$(S4)/export-race.ok: $(S4)/langc-race $(S4)/export.db
	rm -rf $@.dir
	$< --db $(S4)/export.db export $@.dir > $@.json 2> $@.err; test $$? -eq 2
	case "$$(cat $@.err)" in "langc: IO: base.rumor:"*) ;; *) exit 1;; esac
	test "$$(ls -A $@.dir)" = base.rumor
	test "$$(cat $@.dir/base.rumor)" = other
	touch $@

# The second file is above the limit of the shell again. The arguments are the
# target and the file that stays. Without a file, the target stays.
define s4_export_left
	(trap '' XFSZ; ulimit -f 2; FAULT=$(1)$(addprefix /,$(2)) $(S4)/langc-faults --db $(S4)/export-io.ok.db export $(1) > $@.json 2> $@.err); test $$? -eq 2
	cmp $@.json test/s4/export/not-clean.expected
	cmp $@.err test/s4/export/not-clean.stderr
	test -d $(1)
	test "$$(ls -A $(1))" = "$(2)"
endef

# The answer says that the target is not clean, and it still gives the file of
# the first fault. The export did not make the first two folders.
$(S4)/export-left.ok: $(S4)/langc-faults $(S4)/export-io.ok $(wildcard test/s4/export/not-clean.*)
	rm -rf $@.saved $@.partial $@.dir
	mkdir $@.saved $@.partial
	$(call s4_export_left,$@.saved,base.rumor)
	$(call s4_export_left,$@.partial,export_wide.rumor)
	$(call s4_export_left,$@.dir,)
	touch $@

s5: $(S5_FORMS) $(S5_VALID) $(S5_REFUSED) strings-store s5-quot s5-packet s5-family
	@echo "s5 gate: ok"

# The monoid mod p. Each line of refused.cases has a program and the exact error
# with its code, position and hint. Each line of accepted.cases has the number
# of laws and a program. In a program, \n is a new line.
S6 := $(BUILD)/s6
S6_MOD := test/s6/mod

# A program with a .stderr file is refused, and each other program is accepted.
S6_ERRORS := $(patsubst $(S6_MOD)/%.stderr,%,$(wildcard $(S6_MOD)/*.stderr))
S6_NAMES := $(patsubst $(S6_MOD)/%.rumor,%,$(wildcard $(S6_MOD)/*.rumor))
S6_VALID := $(patsubst %,$(S6)/mod-%.valid,$(filter-out $(S6_ERRORS),$(S6_NAMES)))
S6_REFUSED := $(patsubst %,$(S6)/mod-%.refused,$(S6_ERRORS))

$(S6):
	mkdir -p $@

s6-mod: $(S6)/mod-cases.ok $(S6_VALID) $(S6_REFUSED)
	@echo "s6 mod: ok"

# cases.expected has one line for each group: the group and its number of cases.
# Thus a removed case and an extra case are found.
$(S6)/mod-cases.ok: $(S6_MOD)/cases.expected $(S6)/mod-accepted.ok $(S6)/mod-refused.ok Makefile
	@for g in accepted refused; do echo "$$g $$(cat $(S6)/mod-$$g.ok)"; done > $@.groups
	@diff $< $@.groups || { echo "wrong: the number of cases is not the number in cases.expected"; exit 1; }
	@touch $@

$(S6_VALID): $(S6)/mod-%.valid: $(S6_MOD)/%.rumor $(S6_MOD)/%.expected $(LANGC) Makefile | $(S6)
	$(LANGC) check --json $< > $@.json 2> $@.err
	cmp $@.json $(basename $<).expected
	test ! -s $@.err
	$(LANGC) fmt $< > $@.once
	$(LANGC) fmt $@.once > $@.twice
	cmp $@.once $@.twice
	$(LANGC) check --json $@.once > $@.again
	cmp $@.again $(basename $<).expected
	touch $@

$(S6_REFUSED): $(S6)/mod-%.refused: $(S6_MOD)/%.rumor $(S6_MOD)/%.expected $(S6_MOD)/%.stderr $(LANGC) Makefile | $(S6)
	$(CHECKER) check --json $< > $@.json 2> $@.err; test $$? -eq 1
	cmp $@.json $(basename $<).expected
	cmp $@.err $(basename $<).stderr
	$(s2_same)

$(S6)/mod-refused.ok: $(S6_MOD)/refused.cases $(LANGC) Makefile | $(S6)
	@all=0; bad=0; while IFS='|' read -r program want || test -n "$$program$$want"; do \
		all=$$((all + 1)); \
		printf '%b\n' "$$program" > $@.rumor; \
		printf '%s\n' "$$want" > $@.want; \
		$(LANGC) check --json $@.rumor > $@.json 2> $@.err; \
		if test $$? -ne 1 || ! cmp -s $@.err $@.want; then \
			bad=$$((bad + 1)); echo "wrong: $$program"; cut -c 1-60 $@.err; \
		fi; \
	done < $<; \
	echo "s6 mod refused: $$all cases, $$bad wrong"; \
	test $$all -gt 0 && test $$bad -eq 0 && echo $$all > $@

$(S6)/mod-accepted.ok: $(S6_MOD)/accepted.cases $(LANGC) Makefile | $(S6)
	@all=0; bad=0; while IFS='|' read -r laws program || test -n "$$laws$$program"; do \
		all=$$((all + 1)); \
		case "$$laws" in ''|*[!0-9]*) echo "wrong: $< line $$all needs a decimal law count"; exit 1;; esac; \
		printf '%b\n' "$$program" > $@.rumor; \
		$(LANGC) check --json $@.rumor > $@.json 2> $@.err; \
		if test $$? -ne 0 || test -s $@.err || ! grep -Fq "\"laws_discharged\":$$laws," $@.json; then \
			bad=$$((bad + 1)); echo "wrong: $$program"; cut -c 1-60 $@.err; \
		fi; \
	done < $<; \
	echo "s6 mod accepted: $$all cases, $$bad wrong"; \
	test $$all -gt 0 && test $$bad -eq 0 && echo $$all > $@

# Numbers modulo p in the store. The rules use s4_add_all, s4_want, s4_state and
# s4_update. The .sql files have the hashed bytes, so the expected rows do not
# come from langc.
S6_STORE := $(S6)/store
S6_STORE_IN := test/s6/store
S6_STORE_SAME := $(S6_STORE_IN)/same/base.rumor $(S6_STORE_IN)/same/user.rumor
S6_STORE_RENAMED := $(S6_STORE_IN)/renamed/base.rumor $(S6_STORE_IN)/renamed/user.rumor
S6_STORE_OLD := $(S6_STORE_IN)/update/old/base.rumor $(S6_STORE_IN)/update/old/caller.rumor
S6_STORE_STATE := test/s4/update/tables.sql test/s4/update/state.sql
S6_STORE_UPDATE := $(S6_STORE_OLD) $(S6_STORE_STATE) test/s4/update/judge.sql

s6-store: $(patsubst %,$(S6_STORE)/%.ok,same query rename update update-false)
	@echo "s6 store: ok"

$(S6_STORE):
	mkdir -p $@

# The files that the store exports to $@.dir. The argument is the folder with the
# files that were written by hand. A new check accepts the three laws again.
define s6_exported
diff -r $@.dir $(1)
for i in $@.dir/*.rumor; do $(LANGC) fmt --check $$i || exit 1; done
$(LANGC) check --json $@.dir/user.rumor > $@.json 2> $@.err
test ! -s $@.err
grep -q '"laws_discharged":3,' $@.json
endef

# The five tables after the adds, and after an export to a new store.
$(S6_STORE)/same.ok: $(S6_STORE_IN)/same.sql $(S6_STORE_IN)/same.expected $(S6_STORE_SAME) $(S6_STORE_IN)/same $(S6_STORE_STATE) $(LANGC) Makefile | $(S6_STORE)
	rm -rf $@.db $@.dir $@.again $@.want
	cat test/s4/update/tables.sql $(S6_STORE_IN)/same.sql | sqlite3 -bail $@.want
	$(call s4_add_all,$@.db,$(S6_STORE_SAME))
	$(call s4_state,0)
	$(LANGC) --db $@.db export $@.dir > $@.json 2> $@.err
	cmp $@.json $(S6_STORE_IN)/same.expected
	test ! -s $@.err
	$(call s6_exported,$(S6_STORE_IN)/same)
	$(call s4_add_all,$@.again,$(patsubst %,$@.dir/%.rumor,base user))
	sqlite3 -bail $@.again < test/s4/update/state.sql | cmp - $@.rows
	$(s4_passed)
	touch $@

# The type and the value of an item, and the uses of it.
$(S6_STORE)/query.ok: $(S6_STORE_IN)/same.sql $(S6_STORE_IN)/query.sql $(S6_STORE_SAME) test/s4/update/tables.sql $(LANGC) Makefile | $(S6_STORE)
	rm -f $@.db $@.want $@.got
	cat test/s4/update/tables.sql $(S6_STORE_IN)/same.sql $(S6_STORE_IN)/query.sql | sqlite3 -bail $@.want
	$(call s4_add_all,$@.db,$(S6_STORE_SAME))
	sqlite3 -bail $@.want 'SELECT line FROM question' > $@.asked
	sqlite3 -bail $@.want 'SELECT line FROM reply' > $@.rows
	test -s $@.asked
	bad=0; while read -r form item; do $(LANGC) --db $@.db query $$form $$item >> $@.got || bad=1; done < $@.asked; test $$bad -eq 0
	cmp $@.got $@.rows
	$(s4_passed)
	touch $@

# The item with residue gets a new name. Each use of it has the new name.
$(S6_STORE)/rename.ok: $(S6_STORE_SAME) $(S6_STORE_RENAMED) $(S6_STORE_IN)/renamed $(LANGC) Makefile | $(S6_STORE)
	rm -rf $@.db $@.dir
	$(call s4_add_all,$@.db,$(S6_STORE_SAME))
	$(LANGC) --db $@.db rename base.low lower > $@.json 2> $@.err
	test ! -s $@.err
	$(LANGC) --db $@.db export $@.dir > $@.json
	$(call s6_exported,$(S6_STORE_IN)/renamed)
	$(s4_passed)
	touch $@

# The update changes the modulus of a stored law that stays true. The second run
# changes nothing.
$(S6_STORE)/update.ok: $(S6_STORE_UPDATE) $(S6_STORE_IN)/update/want.sql $(S6_STORE_IN)/update/new/base.rumor $(LANGC) Makefile | $(S6_STORE)
	$(call s4_want,$(S6_STORE_IN)/update)
	$(call s4_add_all,$@.db,$(S6_STORE_OLD))
	$(call s4_state,0)
	$(call s4_update,$(S6_STORE_IN)/update,1,0)
	$(call s4_state,1)
	$(call s4_update,$(S6_STORE_IN)/update,2,0)
	$(call s4_state,1)
	$(s4_passed)
	touch $@

# With another modulus the same law is false. The refused update leaves each row
# of the store.
$(S6_STORE)/update-false.ok: $(S6_STORE_UPDATE) $(S6_STORE_IN)/update-false/want.sql $(S6_STORE_IN)/update-false/new/base.rumor $(LANGC) Makefile | $(S6_STORE)
	$(call s4_want,$(S6_STORE_IN)/update-false)
	$(call s4_add_all,$@.db,$(S6_STORE_OLD))
	$(call s4_state,0)
	$(call s4_update,$(S6_STORE_IN)/update-false,1,1)
	$(call s4_state,0)
	$(s4_passed)
	touch $@

# The laws of the coding modules in std/. laws.expected has one line for each
# program: the name and the exact number of laws. Each program is one target.
S6_CODING := $(S6)/coding
S6_CODING_IN := test/s6/coding
S6_CODING_FILES := $(wildcard $(S6_CODING_IN)/*.rumor)
S6_CODING_LAWS := $(patsubst $(S6_CODING_IN)/%.rumor,$(S6_CODING)/%.laws,$(S6_CODING_FILES))

s6-coding: $(S6_CODING)/laws.ok $(S6_CODING)/refused.ok
	@echo "s6 coding: ok"

$(S6_CODING):
	mkdir -p $@

# The folders are prerequisites, so a removed import starts this rule again.
$(S6_CODING_LAWS): $(S6_CODING)/%.laws: $(S6_CODING_IN)/%.rumor $(S6_CODING_IN) $(S6_CODING_FILES) $(wildcard std/*.rumor) std $(LANGC) Makefile | $(S6_CODING)
	@$(LANGC) check --json $< > $@.json 2> $@.err || { echo "wrong: $<"; cut -c 1-200 $@.err; exit 1; }
	test ! -s $@.err
	grep -q '"ok":true,' $@.json
	sed -n 's/.*"laws_discharged":\([0-9][0-9]*\),.*/\1/p' $@.json > $@.count
	test -s $@.count
	mv $@.count $@

# The folder is a prerequisite, so a removed program starts this rule again.
$(S6_CODING)/laws.ok: $(S6_CODING_IN)/laws.expected $(S6_CODING_IN) $(S6_CODING_LAWS) Makefile | $(S6_CODING)
	@printf '%s\n' $(notdir $(S6_CODING_FILES)) | LC_ALL=C sort > $@.files
	@cut -d ' ' -f 1 $< | LC_ALL=C sort > $@.names
	@diff $@.files $@.names || { echo "wrong: laws.expected needs one line for each program"; exit 1; }
	@all=0; laws=0; bad=0; while read -r file want || test -n "$$file"; do \
		all=$$((all + 1)); \
		got=$$(cat $(S6_CODING)/$${file%.rumor}.laws); \
		laws=$$((laws + got)); \
		if test "$$got" != "$$want"; then \
			bad=$$((bad + 1)); echo "wrong: $$file has $$got laws and not $$want"; \
		fi; \
	done < $<; \
	echo "s6 coding laws: $$all files, $$laws laws, $$bad wrong"; \
	test $$all -gt 0 && test $$bad -eq 0
	touch $@

# Programs with a false law. Each line of refused-GROUP.cases has a name, the
# exact error and a program. In a program, \n is a new line and \\ is a backslash.
# The program is written in build/s6/coding, and its imports start there. No name
# and no program is there two times in one file.
S6_CODING_GROUPS := $(sort $(patsubst $(S6_CODING_IN)/refused-%.cases,%,$(wildcard $(S6_CODING_IN)/refused-*.cases)))
S6_CODING_REFUSED := $(patsubst %,$(S6_CODING)/refused-%.ok,$(S6_CODING_GROUPS))

$(S6_CODING_REFUSED): $(S6_CODING)/refused-%.ok: $(S6_CODING_IN)/refused-%.cases $(S6_CODING_IN) $(S6_CODING_FILES) $(wildcard std/*.rumor) std $(LANGC) Makefile | $(S6_CODING)
	@for f in 1 3-; do cut -d '|' -f $$f $< | LC_ALL=C sort | uniq -d; done > $@.twice
	@test ! -s $@.twice || { echo "wrong: $< has a name or a program two times"; cut -c 1-200 $@.twice; exit 1; }
	@all=0; bad=0; while IFS= read -r row || test -n "$$row"; do \
		name=$${row%%|*}; row=$${row#*|}; want=$${row%%|*}; program=$${row#*|}; \
		all=$$((all + 1)); \
		case "$$name" in *[![:space:]]*) ;; *) echo "wrong: $< line $$all needs a name"; exit 1;; esac; \
		if test -z "$$want" || test -z "$$program" || test "$$row" = "$$program"; then \
			echo "wrong: $< line $$all needs an error and a program"; exit 1; \
		fi; \
		printf '%b\n' "$$program" > $@.rumor; \
		printf '%s\n' "$$want" > $@.want; \
		$(LANGC) check --json $@.rumor > $@.json 2> $@.err; \
		if test $$? -ne 1 || ! cmp -s $@.err $@.want; then \
			bad=$$((bad + 1)); echo "wrong: $* $$name"; cut -c 1-200 $@.err; \
		fi; \
	done < $<; \
	if test $$all -eq 0 || test $$bad -ne 0; then \
		echo "s6 coding refused $*: $$all cases, $$bad wrong"; exit 1; \
	fi; \
	echo $$all > $@

# refused.expected has one line for each group: the group and its number of cases.
# The groups come from the folder, in the order of their names.
$(S6_CODING)/refused.ok: $(S6_CODING_IN)/refused.expected $(S6_CODING_IN) $(S6_CODING_REFUSED) Makefile
	@for g in $(S6_CODING_GROUPS); do echo "$$g $$(cat $(S6_CODING)/refused-$$g.ok)"; done > $@.groups
	@diff $< $@.groups || { echo "wrong: the number of refused cases is not the number in refused.expected"; exit 1; }
	@all=0; for n in $$(cat $(S6_CODING_REFUSED)); do all=$$((all + n)); done; \
	echo "s6 coding refused: $$all cases, 0 wrong"; echo $$all > $@

# The gossip model: laws, refused programs, the hashes in src/gossip.h, and the
# queries about a network. Each law file, each file of refused programs and each
# query group is one target, so that make -j can share them.
S7 := $(BUILD)/s7
S7_STD := $(wildcard std/*.rumor) std
S7_HEADER := src/gossip.h
S7_GOSSIP := $(S7)/gossip
S7_GOSSIP_IN := test/s7/gossip
# Track the directories too. A removed file drops out of a wildcard.
S7_GOSSIP_DIRS := $(S7_GOSSIP_IN) $(S7_GOSSIP_IN)/codes
S7_GOSSIP_FILES := $(wildcard $(addsuffix /*.rumor,$(S7_GOSSIP_DIRS)))
S7_GOSSIP_LAWS := $(patsubst $(S7_GOSSIP_IN)/%.rumor,$(S7_GOSSIP)/%.laws,$(S7_GOSSIP_FILES))
S7_GOSSIP_CASES := $(wildcard $(addsuffix /refused-*.cases,$(S7_GOSSIP_DIRS)))
S7_GOSSIP_REFUSED := $(patsubst $(S7_GOSSIP_IN)/%.cases,$(S7_GOSSIP)/%.refused,$(S7_GOSSIP_CASES))
S7_UPDATE := $(S7_GOSSIP_IN)/codes/update
S7_QUERY := $(S7)/query
S7_QUERY_IN := test/s7/query
S7_QUERY_PLAIN := net edge late heavy long
S7_QUERY_SQL := lone damaged other wrong
S7_QUERY_OK := $(patsubst %,$(S7_QUERY)/%.ok,$(S7_QUERY_PLAIN) $(S7_QUERY_SQL))

s7-gossip: $(S7_GOSSIP)/laws.ok $(S7_GOSSIP)/refused.ok $(S7_GOSSIP)/update.ok $(S7)/hashes.ok $(S7_QUERY_OK) $(S7_QUERY)/many.ok
	@echo "s7 gossip: ok"

$(S7) $(S7_QUERY):
	mkdir -p $@

$(S7_GOSSIP):
	mkdir -p $@/codes

# Each constant of src/gossip.h is the hash of its item in the standard files.
# The last search takes each line with a name such as X_HASH and each line with
# 64 hex digits. So a constant that this rule does not name is a difference too.
$(S7)/hashes.ok: $(S7_HEADER) $(S7_STD) $(LANGC) Makefile | $(S7)
	$(LANGC) hash std/graph.rumor > $@.graph
	sed -n 's/^\([0-9a-f]*\) [0-9a-f]* Verdict$$/#define VERDICT_HASH "\1"/p' $@.graph > $@.want
	sed -n 's/^\([0-9a-f]*\) [0-9a-f]* Topology$$/#define TOPOLOGY_HASH "\1"/p' $@.graph >> $@.want
	sed -n 's/^\([0-9a-f]*\) [0-9a-f]* loads$$/#define LOADS_HASH "\1"/p' $@.graph >> $@.want
	$(LANGC) hash std/gossip.rumor > $@.gossip
	sed -n 's/^\([0-9a-f]*\) [0-9a-f]* Topic$$/#define TOPIC_HASH "\1"/p' $@.gossip >> $@.want
	sed -n 's/^\([0-9a-f]*\) [0-9a-f]* width_of$$/#define WIDTH_HASH "\1"/p' $@.gossip >> $@.want
	sed -n 's/^\([0-9a-f]*\) [0-9a-f]* facts$$/#define FACTS_HASH "\1"/p' $@.gossip >> $@.want
	grep -e '_HASH' -e '[0-9A-Fa-f]\{64\}' $(S7_HEADER) > $@.got
	cmp $@.want $@.got
	touch $@

# The folders are prerequisites, so a removed import starts this rule again.
$(S7_GOSSIP_LAWS): $(S7_GOSSIP)/%.laws: $(S7_GOSSIP_IN)/%.rumor $(S7_GOSSIP_DIRS) $(S7_GOSSIP_FILES) $(S7_STD) $(LANGC) Makefile | $(S7_GOSSIP)
	@$(LANGC) check --json $< > $@.json 2> $@.err || { echo "wrong: $<"; cut -c 1-200 $@.err; exit 1; }
	test ! -s $@.err
	grep -q '"ok":true,' $@.json
	sed -n 's/.*"laws_discharged":\([0-9][0-9]*\),.*/\1/p' $@.json > $@.count
	test -s $@.count
	mv $@.count $@

# The form of the .cases files is the one of test/s6/coding. Each program is
# written in build/s7/gossip, and its imports start there.
$(S7_GOSSIP_REFUSED): $(S7_GOSSIP)/%.refused: $(S7_GOSSIP_IN)/%.cases $(S7_GOSSIP_DIRS) $(S7_GOSSIP_FILES) $(S7_STD) $(LANGC) Makefile | $(S7_GOSSIP)
	@for f in 1 3-; do cut -d '|' -f $$f $< | LC_ALL=C sort | uniq -d; done > $@.twice
	@test ! -s $@.twice || { echo "wrong: $< has a name or a program two times"; cut -c 1-200 $@.twice; exit 1; }
	@all=0; bad=0; while IFS= read -r row || test -n "$$row"; do \
		name=$${row%%|*}; row=$${row#*|}; want=$${row%%|*}; program=$${row#*|}; \
		all=$$((all + 1)); \
		case "$$name" in *[![:space:]]*) ;; *) echo "wrong: $< line $$all needs a name"; exit 1;; esac; \
		if test -z "$$want" || test -z "$$program" || test "$$row" = "$$program"; then \
			echo "wrong: $< line $$all needs an error and a program"; exit 1; \
		fi; \
		printf '%b\n' "$$program" > $(S7_GOSSIP)/$(notdir $*).rumor; \
		printf '%s\n' "$$want" > $@.want; \
		$(LANGC) check --json $(S7_GOSSIP)/$(notdir $*).rumor > $@.json 2> $@.err; \
		if test $$? -ne 1 || ! cmp -s $@.err $@.want; then \
			bad=$$((bad + 1)); echo "wrong: $* $$name"; cut -c 1-200 $@.err; \
		fi; \
	done < $<; \
	if test $$all -eq 0 || test $$bad -ne 0; then \
		echo "s7 $*: $$all cases, $$bad wrong"; exit 1; \
	fi; \
	echo $$all > $@

# laws.expected and refused.expected have one line for each file: the name in
# test/s7/gossip and the exact number of its laws or of its refused programs.
# The arguments are the names, the ending of the results and the word to print.
define s7_counts
@printf '%s\n' $(1) | LC_ALL=C sort > $@.files
@cut -d ' ' -f 1 $< | LC_ALL=C sort > $@.names
@diff $@.files $@.names || { echo "wrong: $< needs one line for each file"; exit 1; }
@all=0; sum=0; bad=0; while read -r file want || test -n "$$file"; do \
	all=$$((all + 1)); \
	got=$$(cat $(S7_GOSSIP)/$${file%.*}.$(2)); \
	sum=$$((sum + got)); \
	if test "$$got" != "$$want"; then \
		bad=$$((bad + 1)); echo "wrong: $$file has $$got $(3) and not $$want"; \
	fi; \
done < $<; \
echo "s7 gossip: $$all files, $$sum $(3), $$bad wrong"; \
test $$all -gt 0 && test $$bad -eq 0
touch $@
endef

$(S7_GOSSIP)/laws.ok: $(S7_GOSSIP_IN)/laws.expected $(S7_GOSSIP_DIRS) $(S7_GOSSIP_LAWS) Makefile
	$(call s7_counts,$(patsubst $(S7_GOSSIP_IN)/%,%,$(S7_GOSSIP_FILES)),laws,laws)

$(S7_GOSSIP)/refused.ok: $(S7_GOSSIP_IN)/refused.expected $(S7_GOSSIP_DIRS) $(S7_GOSSIP_REFUSED) Makefile
	$(call s7_counts,$(patsubst $(S7_GOSSIP_IN)/%,%,$(S7_GOSSIP_CASES)),refused,refused programs)

# An update that makes a graph law of another module false. The error names the
# fault of the graph, and the store stays as it is.
$(S7_GOSSIP)/update.ok: $(S7_UPDATE)/user.rumor $(S7_UPDATE)/m.rumor $(S7_UPDATE)/next/m.rumor $(S7_UPDATE)/refused.stderr $(S7_STD) $(LANGC) Makefile | $(S7_GOSSIP)
	rm -f $@.db $@.copy
	$(LANGC) --db $@.db add $(S7_UPDATE)/user.rumor > $@.json 2> $@.err
	test ! -s $@.err
	cp $@.db $@.copy
	$(LANGC) --db $@.db update $(S7_UPDATE)/next/m.rumor > $@.json 2> $@.err; test $$? -eq 1
	cmp $@.err $(S7_UPDATE)/refused.stderr
	cmp $@.db $@.copy
	rm -f $@.copy
	$(s4_passed)
	touch $@

# A group in S7_QUERY_SQL has the store edge, and its .sql file changes it.
$(patsubst %,$(S7_QUERY)/%.db,$(S7_QUERY_PLAIN)): $(S7_QUERY)/%.db: $(S7_QUERY_IN)/%.rumor $(S7_STD) $(LANGC) Makefile | $(S7_QUERY)
	rm -f $@.new
	$(LANGC) --db $@.new add $< > $@.json 2> $@.err
	test ! -s $@.err
	mv $@.new $@

$(patsubst %,$(S7_QUERY)/%.db,$(S7_QUERY_SQL)): $(S7_QUERY)/%.db: $(S7_QUERY)/edge.db $(S7_QUERY_IN)/%.sql
	cp $< $@.new
	sqlite3 -bail $@.new < $(S7_QUERY_IN)/$*.sql
	mv $@.new $@

# Each line of a .cases file has the exit status, the form and the item of one
# query. The queries leave the store as it is, and leave no journal.
define s7_ask
rm -f $@.wrong; : > $@.out; : > $@.err
cp $(1) $@.db
while read -r want form item || test -n "$$want"; do \
	$(LANGC) --db $@.db query "$$form" "$$item" >> $@.out 2>> $@.err; \
	test $$? -eq "$$want" || echo "$(2): $$want $$form $$item" >> $@.wrong; \
done < $(S7_QUERY_IN)/$(2).cases
test ! -e $@.wrong || { cat $@.wrong; exit 1; }
test -s $@.out
cmp $@.db $(1)
test ! -e $@.db-journal
endef

$(S7_QUERY_OK): $(S7_QUERY)/%.ok: $(S7_QUERY)/%.db $(S7_QUERY_IN)/%.cases $(S7_QUERY_IN)/%.expected $(S7_QUERY_IN)/%.stderr $(LANGC) Makefile
	$(call s7_ask,$<,$*)
	cmp $@.out $(S7_QUERY_IN)/$*.expected
	cmp $@.err $(S7_QUERY_IN)/$*.stderr
	$(s4_passed)
	touch $@

# Fill all 4096 rows of each answer. Memory uses one row for the total.
$(S7_QUERY)/many.ok: $(S7_QUERY)/edge.db $(S7_QUERY_IN)/many.cases $(S7_QUERY_IN)/many.expected.sql $(LANGC) Makefile
	$(call s7_ask,$<,many)
	test ! -s $@.err
	sqlite3 -bail :memory: '.read $(S7_QUERY_IN)/many.expected.sql' > $@.want
	cmp $@.out $@.want
	$(s4_passed)
	touch $@

# The runs with loss: laws and refused programs, in the form of s7-gossip. The
# scenes use the scene of S7.
S8_RUN := $(BUILD)/s8/run
S8_RUN_IN := test/s8/run
S8_RUN_FILES := $(wildcard $(S8_RUN_IN)/*.rumor)
S8_RUN_LAWS := $(patsubst $(S8_RUN_IN)/%.rumor,$(S8_RUN)/%.laws,$(S8_RUN_FILES))
S8_RUN_CASES := $(wildcard $(S8_RUN_IN)/refused-*.cases)
S8_RUN_REFUSED := $(patsubst $(S8_RUN_IN)/%.cases,$(S8_RUN)/%.refused,$(S8_RUN_CASES))
S8_RUN_USES := $(S8_RUN_IN) $(S8_RUN_FILES) $(S7_GOSSIP_IN)/run_scene.rumor $(S7_STD)

s8-run: $(S8_RUN)/laws.ok $(S8_RUN)/refused.ok
	@echo "s8 run: ok"

$(S8_RUN):
	mkdir -p $@

$(S8_RUN_LAWS): $(S8_RUN)/%.laws: $(S8_RUN_IN)/%.rumor $(S8_RUN_USES) $(LANGC) Makefile | $(S8_RUN)
	@$(LANGC) check --json $< > $@.json 2> $@.err || { echo "wrong: $<"; cut -c 1-200 $@.err; exit 1; }
	@test ! -s $@.err
	@grep -q '"ok":true,' $@.json
	@sed -n 's/.*"laws_discharged":\([0-9][0-9]*\),.*/\1/p' $@.json > $@.count
	@test -s $@.count
	@mv $@.count $@

# Each program is written in build/s8/run, and its imports start there.
$(S8_RUN_REFUSED): $(S8_RUN)/%.refused: $(S8_RUN_IN)/%.cases $(S8_RUN_USES) $(LANGC) Makefile | $(S8_RUN)
	@for f in 1 3-; do cut -d '|' -f $$f $< | LC_ALL=C sort | uniq -d; done > $@.twice
	@test ! -s $@.twice || { echo "wrong: $< has a name or a program two times"; cut -c 1-200 $@.twice; exit 1; }
	@all=0; bad=0; while IFS= read -r row || test -n "$$row"; do \
		name=$${row%%|*}; row=$${row#*|}; want=$${row%%|*}; program=$${row#*|}; \
		all=$$((all + 1)); \
		case "$$name" in *[![:space:]]*) ;; *) echo "wrong: $< line $$all needs a name"; exit 1;; esac; \
		if test -z "$$want" || test -z "$$program" || test "$$row" = "$$program"; then \
			echo "wrong: $< line $$all needs an error and a program"; exit 1; \
		fi; \
		printf '%b\n' "$$program" > $(S8_RUN)/$*.rumor; \
		printf '%s\n' "$$want" > $@.want; \
		$(LANGC) check --json $(S8_RUN)/$*.rumor > $@.json 2> $@.err; \
		if test $$? -ne 1 || ! cmp -s $@.err $@.want; then \
			bad=$$((bad + 1)); echo "wrong: $* $$name"; cut -c 1-200 $@.err; \
		fi; \
	done < $<; \
	if test $$all -eq 0 || test $$bad -ne 0; then \
		echo "s8 $*: $$all cases, $$bad wrong"; exit 1; \
	fi; \
	echo $$all > $@

# The form of laws.expected and refused.expected is the one of s7-gossip. The
# arguments are the names, the ending of the results and the word to print.
define s8_counts
@printf '%s\n' $(1) | LC_ALL=C sort > $@.files
@cut -d ' ' -f 1 $< | LC_ALL=C sort > $@.names
@diff $@.files $@.names || { echo "wrong: $< needs one line for each file"; exit 1; }
@all=0; sum=0; bad=0; while read -r file want || test -n "$$file"; do \
	all=$$((all + 1)); \
	got=$$(cat $(S8_RUN)/$${file%.*}.$(2)); \
	sum=$$((sum + got)); \
	if test "$$got" != "$$want"; then \
		bad=$$((bad + 1)); echo "wrong: $$file has $$got $(3) and not $$want"; \
	fi; \
done < $<; \
echo "s8 run: $$all files, $$sum $(3), $$bad wrong"; \
test $$all -gt 0 && test $$bad -eq 0
@touch $@
endef

$(S8_RUN)/laws.ok: $(S8_RUN_IN)/laws.expected $(S8_RUN_IN) $(S8_RUN_LAWS) Makefile
	$(call s8_counts,$(notdir $(S8_RUN_FILES)),laws,laws)

$(S8_RUN)/refused.ok: $(S8_RUN_IN)/refused.expected $(S8_RUN_IN) $(S8_RUN_REFUSED) Makefile
	$(call s8_counts,$(notdir $(S8_RUN_CASES)),refused,refused programs)

# The scheduler of std/sched.rumor: laws, refused programs and wrong cells, in
# the form of s8-run. The scenes use the files of s8-run.
S8_SCHED := $(BUILD)/s8/sched
S8_SCHED_IN := test/s8/sched
S8_SCHED_FILES := $(wildcard $(S8_SCHED_IN)/*.rumor)
S8_SCHED_LAWS := $(patsubst $(S8_SCHED_IN)/%.rumor,$(S8_SCHED)/%.laws,$(S8_SCHED_FILES))
S8_SCHED_CASES := $(wildcard $(S8_SCHED_IN)/refused-*.cases)
S8_SCHED_REFUSED := $(patsubst $(S8_SCHED_IN)/%.cases,$(S8_SCHED)/%.refused,$(S8_SCHED_CASES))
S8_SCHED_CELLS := $(wildcard $(S8_SCHED_IN)/wrong-*.cases)
S8_SCHED_WRONG := $(patsubst $(S8_SCHED_IN)/%.cases,$(S8_SCHED)/%.wrong,$(S8_SCHED_CELLS))
S8_SCHED_USES := $(S8_SCHED_IN) $(S8_SCHED_FILES) $(S8_RUN_USES)

.PHONY: s8-sched
s8-sched: $(S8_SCHED)/laws.ok $(S8_SCHED)/refused.ok $(S8_SCHED)/wrong.ok
	@echo "s8 sched: ok"

$(S8_SCHED):
	mkdir -p $@

$(S8_SCHED_LAWS): $(S8_SCHED)/%.laws: $(S8_SCHED_IN)/%.rumor $(S8_SCHED_USES) $(LANGC) Makefile | $(S8_SCHED)
	@$(LANGC) check --json $< > $@.json 2> $@.err || { echo "wrong: $<"; cut -c 1-200 $@.err; exit 1; }
	@test ! -s $@.err
	@grep -q '"ok":true,' $@.json
	@sed -n 's/.*"laws_discharged":\([0-9][0-9]*\),.*/\1/p' $@.json > $@.count
	@test -s $@.count
	@mv $@.count $@

# The code of the first error and the name of its law.
S8_SCHED_SEEN := sed -n 's/.*"diagnostics":\[{"code":"\([A-Z_]*\)","def":"\([A-Za-z0-9_]*\)".*/\1 \2/p'

# Each program is written in build/s8/sched, and its imports start there. A row
# has a name, the law that must refuse, the error and the program.
$(S8_SCHED_REFUSED): $(S8_SCHED)/%.refused: $(S8_SCHED_IN)/%.cases $(S8_SCHED_USES) $(LANGC) Makefile | $(S8_SCHED)
	@for f in 1 4-; do cut -d '|' -f $$f $< | LC_ALL=C sort | uniq -d; done > $@.twice
	@test ! -s $@.twice || { echo "wrong: $< has a name or a program two times"; cut -c 1-200 $@.twice; exit 1; }
	@all=0; bad=0; while IFS= read -r row || test -n "$$row"; do \
		name=$${row%%|*}; row=$${row#*|}; law=$${row%%|*}; row=$${row#*|}; \
		want=$${row%%|*}; program=$${row#*|}; \
		all=$$((all + 1)); \
		case "$$name" in *[![:space:]]*) ;; *) echo "wrong: $< line $$all needs a name"; exit 1;; esac; \
		if test -z "$$law" || test -z "$$want" || test -z "$$program" || test "$$row" = "$$program"; then \
			echo "wrong: $< line $$all needs a law, an error and a program"; exit 1; \
		fi; \
		printf '%b\n' "$$program" > $(S8_SCHED)/$*.rumor; \
		printf '%s\n' "$$want" > $@.want; \
		$(LANGC) check --json $(S8_SCHED)/$*.rumor > $@.json 2> $@.err; \
		if test $$? -ne 1 || ! cmp -s $@.err $@.want \
		|| test "$$($(S8_SCHED_SEEN) $@.json | cut -d ' ' -f 2)" != "$$law"; then \
			bad=$$((bad + 1)); echo "wrong: $* $$name"; cut -c 1-200 $@.err; $(S8_SCHED_SEEN) $@.json; \
		fi; \
	done < $<; \
	if test $$all -eq 0 || test $$bad -ne 0; then \
		echo "s8 $*: $$all cases, $$bad wrong"; exit 1; \
	fi; \
	echo $$all > $@

# The arguments are a nonempty text that occurs once, its replacement
# (possibly empty) and the file.
S8_SCHED_PUT := $(S8_SCHED)/fixture change

$(S8_SCHED)/fixture: $(S8_SCHED_IN)/fixture.c Makefile | $(S8_SCHED)
	$(TCC) $(CFLAGS) -o $@ $<

# Old directories can survive a rename. Only the current cases count.
$(S8_SCHED)/names.ok: $(S8_SCHED_IN)/wrong-cell.cases $(S8_SCHED_IN)/trace-cell.cases $(S8_SCHED)/fixture
	$(S8_SCHED)/fixture cells $< $(S8_SCHED_IN)/trace-cell.cases
	touch $@

# A wrong cell is std/sched.rumor with one text changed. A row has a name, the
# old text, the new text, a file of laws, and the code and the law that must
# refuse it. The file must have laws and pass with the good cell. Each row has
# its own copy of the files, so the imports find the wrong cell.
$(S8_SCHED_WRONG): $(S8_SCHED)/%.wrong: $(S8_SCHED_IN)/%.cases $(S8_SCHED)/fixture $(S8_SCHED)/laws.ok $(S8_SCHED_USES) $(LANGC) Makefile
	@for f in 1 2-4; do cut -d '|' -f $$f $< | LC_ALL=C sort | uniq -d; done > $@.twice
	@test ! -s $@.twice || { echo "wrong: $< has a name or a cell two times"; cut -c 1-200 $@.twice; exit 1; }
	@all=0; bad=0; while IFS= read -r row || test -n "$$row"; do \
		all=$$((all + 1)); \
		set -f; IFS='|'; set -- $$row; unset IFS; set +f; \
		test $$# -eq 6 || { echo "wrong: $< line $$all needs 6 parts"; exit 1; }; \
		name=$$1; file=$$4; at=$(S8_SCHED)/$*/$$name; \
		case "$$name" in ''|*[!a-z0-9_]*) echo "wrong: $< line $$all needs a name"; exit 1;; esac; \
		laws=$$(cat $(S8_SCHED)/$${file%.*}.laws) && test "$$laws" -gt 0 \
		|| { echo "wrong: $* $$name needs a file with laws"; exit 1; }; \
		rm -rf $$at; \
		mkdir -p $$at/std $$at/$(S8_SCHED_IN) $$at/$(S8_RUN_IN) $$at/$(S7_GOSSIP_IN) \
		&& cp std/*.rumor $$at/std \
		&& cp $(S8_SCHED_FILES) $$at/$(S8_SCHED_IN) \
		&& cp $(S8_RUN_FILES) $$at/$(S8_RUN_IN) \
		&& cp $(S7_GOSSIP_IN)/run_scene.rumor $$at/$(S7_GOSSIP_IN) || exit 1; \
		$(S8_SCHED_PUT) "$$2" "$$3" std/sched.rumor > $$at/std/sched.rumor \
		|| { echo "wrong: $* $$name does not have its old text one time"; exit 1; }; \
		$(LANGC) check --json $$at/$(S8_SCHED_IN)/$$file > $@.json 2> $@.err; \
		if test $$? -ne 1 || test "$$($(S8_SCHED_SEEN) $@.json)" != "$$5 $$6"; then \
			bad=$$((bad + 1)); echo "wrong: $* $$name"; cut -c 1-200 $@.err; $(S8_SCHED_SEEN) $@.json; \
		fi; \
	done < $<; \
	if test $$all -eq 0 || test $$bad -ne 0; then \
		echo "s8 $*: $$all cells, $$bad wrong"; exit 1; \
	fi; \
	echo $$all > $@

# As s8_counts, for the folder of s8-sched.
define s8_sched_counts
@printf '%s\n' $(1) | LC_ALL=C sort > $@.files
@cut -d ' ' -f 1 $< | LC_ALL=C sort > $@.names
@diff $@.files $@.names || { echo "wrong: $< needs one line for each file"; exit 1; }
@all=0; sum=0; bad=0; while read -r file want || test -n "$$file"; do \
	all=$$((all + 1)); \
	got=$$(cat $(S8_SCHED)/$${file%.*}.$(2)); \
	sum=$$((sum + got)); \
	if test "$$got" != "$$want"; then \
		bad=$$((bad + 1)); echo "wrong: $$file has $$got $(3) and not $$want"; \
	fi; \
done < $<; \
echo "s8 sched: $$all files, $$sum $(3), $$bad wrong"; \
test $$all -gt 0 && test $$bad -eq 0
@touch $@
endef

$(S8_SCHED)/laws.ok: $(S8_SCHED_IN)/laws.expected $(S8_SCHED_IN) $(S8_SCHED_LAWS) Makefile
	$(call s8_sched_counts,$(notdir $(S8_SCHED_FILES)),laws,laws)

$(S8_SCHED)/refused.ok: $(S8_SCHED_IN)/refused.expected $(S8_SCHED_IN) $(S8_SCHED_REFUSED) Makefile
	$(call s8_sched_counts,$(notdir $(S8_SCHED_CASES)),refused,refused programs)

$(S8_SCHED)/wrong.ok: $(S8_SCHED_IN)/wrong.expected $(S8_SCHED_IN) $(S8_SCHED_WRONG) Makefile
	$(call s8_sched_counts,$(notdir $(S8_SCHED_CELLS)),wrong,wrong cells)

# The checker in build/s8/bare has no file of src/build. The file none.c takes
# the place of the command. An old file that calls or includes a new one does
# not link or compile there. The rule of apart.ok looks for the words of TinyCC
# in the two refusals, so TCC must be TinyCC for this target.
S8_BUILD := $(BUILD)/s8/build
S8_BUILD_IN := test/s8/build
S8_BARE := $(BUILD)/s8/bare
S8_BARE_SRC := $(S8_BARE)/src
S8_BARE_REST := $(patsubst src/%,$(S8_BARE_SRC)/%,$(filter-out src/kernel.c,$(SOURCES))) $(S8_BARE_SRC)/none.c
S8_BARE_LAWS := $(patsubst $(S8_RUN_IN)/%.rumor,$(S8_BARE)/%.same,$(S8_RUN_FILES))
S8_BARE_CASES := $(patsubst $(S8_RUN_IN)/%.cases,$(S8_BARE)/%.same,$(S8_RUN_CASES))

s8-bare: $(S8_BARE)/apart.ok $(S8_BARE_LAWS) $(S8_BARE_CASES)
	@echo "s8 bare: ok, $(words $(S8_BARE_LAWS) $(S8_BARE_CASES)) files"

$(S8_BARE)/langc: $(SOURCES) $(HEADERS) $(S8_BUILD_IN)/none.c $(S8_BUILD_IN)/bare.h
	rm -rf $(S8_BARE_SRC)
	mkdir -p $(S8_BARE_SRC)/build
	cp $(SOURCES) $(HEADERS) $(S8_BUILD_IN)/none.c $(S8_BARE_SRC)
	cp $(S8_BUILD_IN)/bare.h $(S8_BARE_SRC)/build/command.h
	$(TCC) $(CFLAGS) -o $@ $(S8_BARE_SRC)/kernel.c $(S8_BARE_REST) -lsqlite3

$(S8_BARE)/apart.ok: $(S8_BARE)/langc Makefile
	{ cat $(S8_BARE_SRC)/kernel.c; printf 'int lower(void);\nint reach(void);\nint reach(void) { return lower(); }\n'; } > $(S8_BARE)/calls.c
	{ printf '#include "build/ir.h"\n'; cat $(S8_BARE_SRC)/kernel.c; } > $(S8_BARE)/includes.c
	! $(TCC) $(CFLAGS) -I$(S8_BARE_SRC) -o $(S8_BARE)/control $(S8_BARE)/calls.c $(S8_BARE_REST) -lsqlite3 2> $@.calls
	grep -q "unresolved reference to '_*lower'" $@.calls
	! $(TCC) $(CFLAGS) -I$(S8_BARE_SRC) -o $(S8_BARE)/control $(S8_BARE)/includes.c $(S8_BARE_REST) -lsqlite3 2> $@.includes
	grep -q "include file 'build/ir.h' not found" $@.includes
	touch $@

# Both checkers give the same stdout, stderr and exit code.
define s8_same
{ $(LANGC) check --json $(1) > $@.json 2> $@.err; echo $$? >> $@.json; \
$(S8_BARE)/langc check --json $(1) > $@.bare.json 2> $@.bare.err; echo $$? >> $@.bare.json; \
cmp $@.json $@.bare.json && cmp $@.err $@.bare.err; }
endef

$(S8_BARE_LAWS): $(S8_BARE)/%.same: $(S8_RUN_IN)/%.rumor $(S8_RUN_USES) $(LANGC) $(S8_BARE)/langc
	@$(call s8_same,$<)
	@touch $@

# Each program is written in build/s8/bare, and its imports start there.
$(S8_BARE_CASES): $(S8_BARE)/%.same: $(S8_RUN_IN)/%.cases $(S8_RUN_USES) $(LANGC) $(S8_BARE)/langc
	@all=0; while IFS= read -r row || test -n "$$row"; do \
		row=$${row#*|}; all=$$((all + 1)); \
		printf '%b\n' "$${row#*|}" > $@.rumor; \
		$(call s8_same,$@.rumor) || exit 1; \
	done < $<; \
	test $$all -gt 0
	@touch $@

$(S8_BUILD):
	mkdir -p $@

$(S8_BUILD)/ir_cases: $(S8_BUILD_IN)/ir_cases.c $(S8_BUILD_IN)/ir_read.c $(S8_BUILD_IN)/ir_read.h src/build/ir.c src/build/ir.h src/syntax.h src/sha3.h | $(S8_BUILD)
	$(TCC) $(CFLAGS) -Isrc -o $@ $(S8_BUILD_IN)/ir_cases.c $(S8_BUILD_IN)/ir_read.c src/build/ir.c

s8-ir-rule: $(S8_BUILD)/ir_cases
	$< rows $(S8_BUILD_IN)/refused-rule.cases $(S8_BUILD_IN)/accepted-rule.cases
	$< text $(S8_BUILD_IN)/ready.ir
	@echo "s8 ir-rule: ok"

$(S8_BUILD)/ir_caps: $(S8_BUILD_IN)/ir_caps.c $(S8_BUILD_IN)/ir_read.c $(S8_BUILD_IN)/ir_read.h src/build/ir.c src/build/ir.h src/syntax.h src/sha3.h | $(S8_BUILD)
	$(TCC) $(CFLAGS) -Isrc -o $@ $(S8_BUILD_IN)/ir_caps.c $(S8_BUILD_IN)/ir_read.c src/build/ir.c

s8-ir-width: $(S8_BUILD)/ir_cases $(S8_BUILD)/ir_caps
	$< rows $(S8_BUILD_IN)/refused-width.cases $(S8_BUILD_IN)/accepted-width.cases
	$(S8_BUILD)/ir_caps $(S8_BUILD_IN)/ready.ir
	@echo "s8 ir-width: ok"

$(S8_BUILD)/ir_again: $(S8_BUILD_IN)/ir_again.c $(S8_BUILD_IN)/ir_read.c $(S8_BUILD_IN)/ir_read.h src/build/ir.c src/build/ir_text.c src/build/ir.h src/syntax.h src/sha3.h | $(S8_BUILD)
	$(TCC) $(CFLAGS) -Isrc -o $@ $(S8_BUILD_IN)/ir_again.c $(S8_BUILD_IN)/ir_read.c src/build/ir.c src/build/ir_text.c

# Each of these files is in the form of the printer.
S8_TEXTS := ready after print peer

$(S8_TEXTS:%=$(S8_BUILD)/%.text): $(S8_BUILD)/%.text: $(S8_BUILD_IN)/%.ir $(S8_BUILD)/ir_again
	$(S8_BUILD)/ir_again $< > $@.new
	cmp $@.new $<
	mv $@.new $@

s8-ir-text: $(S8_TEXTS:%=$(S8_BUILD)/%.text)
	@echo "s8 ir-text: ok"

# Two programs that are the same but for the names that the lowering selects.
$(S8_BUILD)/ir_same: $(S8_BUILD_IN)/ir_same.c $(S8_BUILD_IN)/ir_read.c $(S8_BUILD_IN)/ir_read.h src/build/ir.c src/build/ir_text.c src/build/ir.h src/syntax.h src/sha3.h | $(S8_BUILD)
	$(TCC) $(CFLAGS) -Isrc -o $@ $(S8_BUILD_IN)/ir_same.c $(S8_BUILD_IN)/ir_read.c src/build/ir.c src/build/ir_text.c

# The controls: other names are the same program. One other number, two exchanged
# statements or another port are a different one.
S8_OTHERS := same-number same-exchanged same-port
S8_COMPARED := $(patsubst %,$(S8_BUILD)/%.ok,same-names same-reserved $(S8_OTHERS))
$(S8_BUILD)/same-reserved.ok: $(S8_BUILD_IN)/same-reserved.ir $(S8_BUILD)/ir_same
	$(S8_BUILD)/ir_same $< > $@.new
	cmp $< $@.new
	mv $@.new $@

$(patsubst %,$(S8_BUILD)/%.names,same same-names $(S8_OTHERS)): $(S8_BUILD)/%.names: $(S8_BUILD_IN)/%.ir $(S8_BUILD)/ir_same
	$(S8_BUILD)/ir_same $< > $@.new
	mv $@.new $@

$(S8_BUILD)/same-names.ok: $(S8_BUILD)/same.names $(S8_BUILD)/same-names.names
	cmp $^
	touch $@

$(S8_OTHERS:%=$(S8_BUILD)/%.ok): $(S8_BUILD)/%.ok: $(S8_BUILD)/same.names $(S8_BUILD)/%.names
	cmp -s $^; test $$? -eq 1
	touch $@

# The two engines of the tests.
WASMTIME ?= wasmtime
WASM_INTERP ?= wasm-interp

$(S8_BUILD)/artifact: $(S8_BUILD_IN)/artifact.c $(S8_BUILD_IN)/ir_read.c $(S8_BUILD_IN)/ir_read.h src/build/ir.c src/build/wasm.c src/build/ir.h src/build/wasm.h src/syntax.h src/sha3.h | $(S8_BUILD)
	$(TCC) $(CFLAGS) -Isrc -o $@ $(S8_BUILD_IN)/artifact.c $(S8_BUILD_IN)/ir_read.c src/build/ir.c src/build/wasm.c

$(S8_BUILD)/merge $(S8_BUILD)/engines: $(S8_BUILD)/%: $(S8_BUILD_IN)/%.c | $(S8_BUILD)
	$(TCC) $(CFLAGS) -o $@ $<

# S8_HEX: the bytes of the artifact are compared with a file made by hand.
# S8_CALLS: the artifact runs in both engines.
# S8_CAPS: a program at one cap runs in both engines.
S8_HEX := all bounds empty one page1 page2 ready wide
S8_CALLS := all bounds one ready straight
S8_CAPS := cap-bodies cap-bytes cap-locals cap-nest

$(patsubst %,$(S8_BUILD)/%.wasm,$(sort $(S8_HEX) $(S8_CALLS))): $(S8_BUILD)/%.wasm: $(S8_BUILD_IN)/%.ir $(S8_BUILD)/artifact
	$(S8_BUILD)/artifact write $< $@.new
	mv $@.new $@

$(S8_BUILD)/wasm_caps: $(S8_BUILD_IN)/wasm_caps.c src/build/ir.c src/build/wasm.c src/build/ir.h src/build/wasm.h src/syntax.h src/sha3.h | $(S8_BUILD)
	$(TCC) $(CFLAGS) -Isrc -o $@ $(S8_BUILD_IN)/wasm_caps.c src/build/ir.c src/build/wasm.c

$(S8_CAPS:%=$(S8_BUILD)/%.wasm): $(S8_BUILD)/cap-%.wasm: $(S8_BUILD)/wasm_caps
	$(S8_BUILD)/wasm_caps $* $@.new
	mv $@.new $@

$(S8_BUILD)/wasm_caps.refused: $(S8_BUILD)/wasm_caps
	$(S8_BUILD)/wasm_caps refused
	touch $@

$(S8_HEX:%=$(S8_BUILD)/%.bytes): $(S8_BUILD)/%.bytes: $(S8_BUILD_IN)/%.hex $(S8_BUILD)/%.wasm
	$(S8_BUILD)/artifact bytes $< $@.new
	cmp $@.new $(S8_BUILD)/$*.wasm
	mv $@.new $@

$(patsubst %,$(S8_BUILD)/%.merged,$(S8_CALLS) $(S8_CAPS)): $(S8_BUILD)/%.merged: $(S8_BUILD)/%.wasm $(S8_BUILD_IN)/%.calls $(S8_BUILD)/merge $(S8_BUILD)/engines
	$(S8_BUILD)/merge $< $(S8_BUILD_IN)/$*.calls $@.new
	$(S8_BUILD)/engines $@.new $(S8_BUILD_IN)/$*.calls "$(WASMTIME)" "$(WASM_INTERP)"
	mv $@.new $@

# The control: with one wrong number in the file, both engines must be wrong.
$(S8_BUILD)/control.out: $(S8_BUILD)/ready.merged $(S8_BUILD_IN)/control.calls $(S8_BUILD_IN)/control.expected $(S8_BUILD)/engines
	! $(S8_BUILD)/engines $(S8_BUILD)/ready.merged $(S8_BUILD_IN)/control.calls "$(WASMTIME)" "$(WASM_INTERP)" > $@.new
	tail -n 1 $@.new | cmp - $(S8_BUILD_IN)/control.expected
	mv $@.new $@

# The reader needs one want line for each test, with at most 17 results.
$(S8_BUILD)/engine_control: $(S8_BUILD_IN)/engine_control.c $(S8_BUILD_IN)/engines.c | $(S8_BUILD)
	$(TCC) $(CFLAGS) -o $@ $<

S8_WANTS := $(patsubst %,$(S8_BUILD)/want-%.control,17 18 missing before twice next bad test indent spaces)
$(S8_WANTS): EXIT := 2
$(S8_WANTS): WHY := engines: expected a test and one want line with numbers
$(S8_BUILD)/want-17.control $(S8_BUILD)/want-spaces.control: EXIT := 0
$(S8_BUILD)/want-17.control $(S8_BUILD)/want-spaces.control: WHY := : 1 tests in 2 engines, 0 wrong
$(S8_BUILD)/want-18.control: WHY := engines: more than 17 numbers
$(S8_WANTS): $(S8_BUILD)/want-%.control: $(S8_BUILD_IN)/want_%.calls $(S8_BUILD)/engine_control
	$(S8_BUILD)/engine_control $< $(EXIT) > $@.out 2> $@.err
	cat $@.out $@.err | grep -q '$(WHY)'
	touch $@

S8_BAD_SECTIONS := $(patsubst %,$(S8_BUILD)/merge-%.control,short count export)
$(S8_BAD_SECTIONS): CALLS := $(S8_BUILD_IN)/merged_end_at.calls
$(S8_BAD_SECTIONS): WHY := a number in the artifact
$(S8_BUILD)/merge-export.control: CALLS := $(S8_BUILD_IN)/one.calls
$(S8_BUILD)/merge-export.control: WHY := a section of the artifact
$(S8_BAD_SECTIONS): $(S8_BUILD)/merge-%.control: $(S8_BUILD_IN)/merge_%.hex $(S8_BUILD_IN)/merged_end_at.calls $(S8_BUILD_IN)/one.calls $(S8_BUILD)/artifact $(S8_BUILD)/merge
	$(S8_BUILD)/artifact bytes $< $@.wasm
	! $(S8_BUILD)/merge $@.wasm $(CALLS) $@.new 2> $@.err
	echo "merge: $(WHY)" | cmp - $@.err
	touch $@

s8-wasm: $(S8_HEX:%=$(S8_BUILD)/%.bytes) $(patsubst %,$(S8_BUILD)/%.merged,$(S8_CALLS) $(S8_CAPS)) $(S8_BUILD)/wasm_caps.refused $(S8_BUILD)/control.out $(S8_WANTS) $(S8_BAD_SECTIONS)
	"$(WASMTIME)" --version > $(S8_BUILD)/wasmtime.version
	test "$$(cut -d ' ' -f 1,2 $(S8_BUILD)/wasmtime.version)" = "wasmtime 48.0.1"
	"$(WASM_INTERP)" --version > $(S8_BUILD)/wasm-interp.version
	test "$$(cat $(S8_BUILD)/wasm-interp.version)" = 1.0.39
	@echo "s8 wasm: ok"

# The tree of an item at fixed sizes, before and after the unfolding, and the
# list of its definitions. Each expected text was made by hand.
S8_TREE_C := $(filter-out src/main.c,$(SOURCES)) src/build/ir.c src/build/cells.c src/build/tree.c src/build/unfold.c
S8_TREES := quiet.before zeros.before ready.before ready.after ready.list

$(S8_BUILD)/tree_show: $(S8_BUILD_IN)/tree_show.c $(S8_TREE_C) $(HEADERS) src/build/cells.h src/build/tree.h src/build/ir.h | $(S8_BUILD)
	$(TCC) $(CFLAGS) -Isrc -o $@ $(S8_BUILD_IN)/tree_show.c $(S8_TREE_C) -lsqlite3

$(S8_BUILD)/tree-quiet.%: S8_TREE_OF := $(S8_BUILD_IN)/tree.rumor quiet 2
$(S8_BUILD)/tree-zeros.%: S8_TREE_OF := std/coding.rumor zeros 2
$(S8_BUILD)/tree-ready.%: S8_TREE_OF := std/lossy.rumor ready_at 4 1 2

$(S8_TREES:%=$(S8_BUILD)/tree-%): $(S8_BUILD)/tree-%: $(S8_BUILD_IN)/tree-% $(S8_BUILD)/tree_show $(S8_BUILD_IN)/tree.rumor $(S7_STD)
	$(S8_BUILD)/tree_show $(subst .,,$(suffix $@)) $(S8_TREE_OF) > $@.new
	cmp $@.new $<
	mv $@.new $@

s8-tree: $(S8_TREES:%=$(S8_BUILD)/tree-%)
	@echo "s8 tree: ok"

# The cells of types, compared with a file made by hand, and the types of the
# entries of a peer in std/entry.rumor.
S8_CELLS_C := $(filter-out src/main.c,$(SOURCES)) src/build/ir.c src/build/cells.c

$(S8_BUILD)/cells_show: $(S8_BUILD_IN)/cells_show.c $(S8_CELLS_C) $(HEADERS) src/build/cells.h src/build/ir.h | $(S8_BUILD)
	$(TCC) $(CFLAGS) -Isrc -o $@ $(S8_BUILD_IN)/cells_show.c $(S8_CELLS_C) -lsqlite3

$(S8_BUILD)/cells.out: $(S8_BUILD_IN)/cells.expected $(S8_BUILD)/cells_show $(S8_BUILD_IN)/cells.rumor $(S7_STD)
	$(S8_BUILD)/cells_show $(S8_BUILD_IN)/cells.rumor > $@.new
	cmp $@.new $<
	mv $@.new $@

# Each file refused-entry-*.rumor has one wrong definition.
$(S8_BUILD)/entry.ok: $(S8_BUILD_IN)/entry.rumor $(wildcard $(S8_BUILD_IN)/refused-entry-*.rumor) std/entry.rumor $(S7_STD) $(LANGC) | $(S8_BUILD)
	$(LANGC) check --json $< > $@.json
	for file in $(filter $(S8_BUILD_IN)/refused-entry-%,$^); do \
		! $(LANGC) check --json $$file > $@.json 2> $@.err || exit 1; \
		cat $@.json $@.err | grep -q '"TYPE_MISMATCH"' || exit 1; \
	done
	touch $@

s8-cells: $(S8_BUILD)/cells.out $(S8_BUILD)/entry.ok
	@echo "s8 cells: ok"

# Each constant of src/build/ports.c is the hash of its item in std/entry.rumor.
S8_PORTS := src/build/ports.c
S8_LOWER_C := $(filter-out src/main.c,$(SOURCES)) $(BUILD_SOURCES) src/build/ir_text.c
S8_LOWER_H := $(BUILD_HEADERS)

$(S8_BUILD)/hashes.ok: $(S8_PORTS) std/entry.rumor $(S7_STD) $(LANGC) Makefile | $(S8_BUILD)
	$(LANGC) hash std/entry.rumor > $@.entry
	sed -n 's/^\([0-9a-f]*\) [0-9a-f]* Ready$$/#define READY_HASH "\1"/p' $@.entry > $@.want
	sed -n 's/^\([0-9a-f]*\) [0-9a-f]* Send$$/#define SEND_HASH "\1"/p' $@.entry >> $@.want
	sed -n 's/^\([0-9a-f]*\) [0-9a-f]* Receive$$/#define RECEIVE_HASH "\1"/p' $@.entry >> $@.want
	grep -e 'define [A-Z]*_HASH' -e '[0-9A-Fa-f]\{64\}' $(S8_PORTS) > $@.got
	cmp $@.want $@.got
	touch $@

$(S8_BUILD)/show: $(S8_BUILD_IN)/show.c $(S8_LOWER_C) $(HEADERS) $(S8_LOWER_H) | $(S8_BUILD)
	$(TCC) $(CFLAGS) -Isrc -o $@ $(S8_BUILD_IN)/show.c $(S8_LOWER_C) -lsqlite3

# The IR of the entry `ready`, compared with the text made by hand.
$(S8_BUILD)/ready.shown: $(S8_BUILD_IN)/ready.ir $(S8_BUILD)/show $(S8_BUILD_IN)/entry.rumor std/entry.rumor $(S7_STD)
	$(S8_BUILD)/show text $(S8_BUILD_IN)/entry.rumor 65536 > $@.new
	cmp $@.new $<
	mv $@.new $@

# entry-*: `ready` does not have the type Ready. fault-*: the checker refuses
# the file itself or its import, and the place of the fault is printed.
S8_NO_ENTRY := $(patsubst %,$(S8_BUILD)/%.refused,entry-other entry-builtin entry-sizes entry-written fault-own fault-import)
$(S8_NO_ENTRY): $(S8_BUILD)/%.refused: $(S8_BUILD_IN)/%.rumor $(S8_BUILD_IN)/%.expected $(S8_BUILD_IN)/fault-own.rumor $(S8_BUILD)/show
	$(S8_BUILD)/show text $< 65536 > $@.out 2> $@.new; test $$? -eq 1
	cmp $@.new $(S8_BUILD_IN)/$*.expected
	mv $@.new $@

# The answers of `ready` for each subscription, edge and mesh, and for a mesh that
# is `over`: 656 calls in both engines. The wanted numbers are the right sides of
# the laws in ready_all.rumor, and 108 of them are 1.
$(S8_BUILD)/ready_all: $(S8_BUILD_IN)/ready_all.c | $(S8_BUILD)
	$(TCC) $(CFLAGS) -o $@ $<

$(S8_BUILD)/ready_all.calls: $(S8_BUILD_IN)/ready_all.rumor $(S8_BUILD)/ready_all $(LANGC) $(S7_STD)
	$(LANGC) check --json $< > $@.json
	$(S8_BUILD)/ready_all $< > $@.new
	test "$$(grep -c '^want 0 1$$' $@.new)" = 108
	mv $@.new $@

$(S8_BUILD)/ready_all.wasm: $(S8_BUILD_IN)/entry.rumor $(S8_BUILD)/show $(S8_BUILD)/ready.bytes $(S7_STD) std/entry.rumor
	$(S8_BUILD)/show wasm $< 65536 $@.new
	cmp $@.new $(S8_BUILD)/ready.bytes
	mv $@.new $@

$(S8_BUILD)/ready_all.merged: $(S8_BUILD)/ready_all.wasm $(S8_BUILD)/ready_all.calls $(S8_BUILD)/merge $(S8_BUILD)/engines
	$(S8_BUILD)/merge $< $(S8_BUILD)/ready_all.calls $@.new
	$(S8_BUILD)/engines $@.new $(S8_BUILD)/ready_all.calls "$(WASMTIME)" "$(WASM_INTERP)"
	mv $@.new $@

# The control: one law gets one wrong answer. The checker must refuse the file,
# and both engines must be wrong for the number that comes from this answer.
$(S8_BUILD)/ready_all.control: $(S8_BUILD)/ready_all.merged $(S8_BUILD_IN)/ready_all.rumor $(S8_BUILD)/ready_all $(S8_BUILD)/engines $(LANGC) $(S7_STD)
	sed 's/^  (c (q (r i/  (c (q (r o/' $(S8_BUILD_IN)/ready_all.rumor > $@.rumor
	test "$$(diff $@.rumor $(S8_BUILD_IN)/ready_all.rumor | grep -c '^<')" = 1
	$(LANGC) check --json $@.rumor > $@.json 2> $@.err; test $$? -eq 1
	cat $@.json $@.err | grep -q '"PATH_BOUNDARY"'
	$(S8_BUILD)/ready_all $@.rumor > $@.all
	sed -n '/^test sub_1_edge_0_mesh_54$$/,/^want/p' $@.all > $@.calls
	! $(S8_BUILD)/engines $(S8_BUILD)/ready_all.merged $@.calls "$(WASMTIME)" "$(WASM_INTERP)" > $@.out
	tail -n 1 $@.out | grep -q ': 1 tests in 2 engines, 2 wrong$$'
	touch $@

# Numbers in a body. The law in literal.rumor gives the wanted answers.
$(S8_BUILD)/literal.wasm: $(S8_BUILD_IN)/literal.rumor $(S8_BUILD)/show $(LANGC) $(S7_STD) std/entry.rumor
	$(LANGC) check --json $< > $@.json
	$(S8_BUILD)/show wasm $< 65536 $@.new
	mv $@.new $@

$(S8_BUILD)/literal.merged: $(S8_BUILD)/literal.wasm $(S8_BUILD_IN)/literal.calls $(S8_BUILD)/merge $(S8_BUILD)/engines
	$(S8_BUILD)/merge $< $(S8_BUILD_IN)/literal.calls $@.new
	$(S8_BUILD)/engines $@.new $(S8_BUILD_IN)/literal.calls "$(WASMTIME)" "$(WASM_INTERP)"
	mv $@.new $@

$(S8_BUILD)/lower_caps: $(S8_BUILD_IN)/lower_caps.c $(S8_LOWER_C) $(HEADERS) $(S8_LOWER_H) | $(S8_BUILD)
	$(TCC) $(CFLAGS) -Isrc -o $@ $< $(filter-out src/build/lower.c,$(S8_LOWER_C)) -lsqlite3

$(S8_BUILD)/lower_caps.ok: $(S8_BUILD)/lower_caps $(S8_BUILD_IN)/forms-pair.rumor $(S8_BUILD_IN)/literal.rumor $(S8_BUILD_IN)/unfold-fun.rumor std/entry.rumor $(S7_STD)
	$< allocation $(S8_BUILD_IN)/literal.rumor
	$< draft $(S8_BUILD_IN)/unfold-fun.rumor
	$< final $(S8_BUILD_IN)/literal.rumor
	$< final $(S8_BUILD_IN)/forms-pair.rumor
	touch $@

s8-ready: $(S8_BUILD)/hashes.ok $(S8_BUILD)/ready.shown $(S8_NO_ENTRY) $(S8_BUILD)/ready_all.merged $(S8_BUILD)/ready_all.control $(S8_BUILD)/literal.merged $(S8_BUILD)/lower_caps.ok
	@echo "s8 ready: ok"

# The ports of all entries and the entry `begin`. The text was made by hand.
$(S8_BUILD)/begin.shown: $(S8_BUILD_IN)/begin.ir $(S8_BUILD)/show $(S8_BUILD_IN)/entry.rumor std/entry.rumor $(S7_STD)
	$(S8_BUILD)/show entries begin text $(S8_BUILD_IN)/entry.rumor 65536 > $@.new
	cmp $@.new $<
	mv $@.new $@

# port-NAME-*: the checker accepts the file, but the entry NAME is missing or does
# not have its type, or its sizes are not those of `ready`.
S8_NO_PORT := $(patsubst $(S8_BUILD_IN)/%.rumor,$(S8_BUILD)/%.refused,$(wildcard $(S8_BUILD_IN)/port-*.rumor))
$(S8_NO_PORT): $(S8_BUILD)/%.refused: $(S8_BUILD_IN)/%.rumor $(S8_BUILD)/show $(LANGC) std/entry.rumor $(S7_STD)
	$(LANGC) check --json $< > $@.json
	printf '%s ' $* > $@.new
	$(S8_BUILD)/show entries ready,$(word 2,$(subst -, ,$*)) text $< 65536 > $@.out 2>> $@.new; test $$? -eq 1
	grep '^$* ' $(S8_BUILD_IN)/ports.expected | cmp $@.new -
	mv $@.new $@

$(S8_BUILD)/ports.refused: $(S8_BUILD_IN)/ports.expected $(S8_NO_PORT)
	cat $(sort $(S8_NO_PORT)) | cmp - $<
	touch $@

# Each cell of `begin` in both engines, and each cell one above its max.
$(S8_BUILD)/begin.wasm: $(S8_BUILD_IN)/entry.rumor $(S8_BUILD)/show $(S7_STD) std/entry.rumor
	$(S8_BUILD)/show entries begin wasm $< 65536 $@.new
	mv $@.new $@

$(S8_BUILD)/begin.merged: $(S8_BUILD)/begin.wasm $(S8_BUILD_IN)/begin.calls $(S8_BUILD)/merge $(S8_BUILD)/engines
	$(S8_BUILD)/merge $< $(S8_BUILD_IN)/begin.calls $@.new
	$(S8_BUILD)/engines $@.new $(S8_BUILD_IN)/begin.calls "$(WASMTIME)" "$(WASM_INTERP)"
	mv $@.new $@

s8-ports: $(S8_BUILD)/hashes.ok $(S8_BUILD)/begin.shown $(S8_BUILD)/begin.merged $(S8_BUILD)/renamed.shown $(S8_BUILD)/ports.refused
	@echo "s8 ports: ok, $(words $(S8_NO_PORT)) refused files"

# The full text of `receive`, made by hand. Both programs are printed with new
# names for const, work, functions and locals, so only these names can differ.
$(S8_BUILD)/receive.shown: $(S8_BUILD_IN)/receive.ir $(S8_BUILD)/show $(S8_BUILD)/ir_same $(S8_BUILD_IN)/entry.rumor std/entry.rumor $(S7_STD)
	$(S8_BUILD)/show entries ready,receive text $(S8_BUILD_IN)/entry.rumor 65536 > $@.ir
	$(S8_BUILD)/ir_same $@.ir > $@.new
	$(S8_BUILD)/ir_same $< > $@.names
	cmp $@.new $@.names
	mv $@.new $@

# The same for the full text of the three entries `ready`, `send` and `receive`.
$(S8_BUILD)/peer.shown: $(S8_BUILD_IN)/peer.ir $(S8_BUILD)/show $(S8_BUILD)/ir_same $(S8_BUILD_IN)/entry.rumor std/entry.rumor $(S7_STD)
	$(S8_BUILD)/show entries ready,send,receive text $(S8_BUILD_IN)/entry.rumor 65536 > $@.ir
	$(S8_BUILD)/ir_same $@.ir > $@.new
	$(S8_BUILD)/ir_same $< > $@.names
	cmp $@.new $@.names
	mv $@.new $@

# Each part of a result reads the old state. This `send` exchanges the two rows of
# the span, and the law in the file gives the wanted numbers.
$(S8_BUILD)/exchanged.wasm: $(S8_BUILD_IN)/exchanged.rumor $(S8_BUILD)/show $(LANGC) $(S7_STD) std/entry.rumor
	$(LANGC) check --json $< > $@.json
	$(S8_BUILD)/show entries send wasm $< 65536 $@.new
	mv $@.new $@

$(S8_BUILD)/exchanged.merged: $(S8_BUILD)/exchanged.wasm $(S8_BUILD_IN)/exchanged.calls $(S8_BUILD)/merge $(S8_BUILD)/engines
	$(S8_BUILD)/merge $< $(S8_BUILD_IN)/exchanged.calls $@.new
	$(S8_BUILD)/engines $@.new $(S8_BUILD_IN)/exchanged.calls "$(WASMTIME)" "$(WASM_INTERP)"
	mv $@.new $@

# The control: with the rows 3 4 and 3 4 the checker must refuse the law, and both
# engines must be wrong.
$(S8_BUILD)/exchanged.control: $(S8_BUILD)/exchanged.merged $(S8_BUILD_IN)/exchanged.rumor $(S8_BUILD_IN)/exchanged.calls $(S8_BUILD)/engines $(LANGC) $(S7_STD)
	sed 's/{select j {3, 4}, select j {1, 2}}/{select j {3, 4}, select j {3, 4}}/' $(S8_BUILD_IN)/exchanged.rumor > $@.rumor
	sed 's/^want 0 1 2 3 4 1 2 /want 0 1 2 3 4 3 4 /' $(S8_BUILD_IN)/exchanged.calls > $@.calls
	test "$$(diff $@.rumor $(S8_BUILD_IN)/exchanged.rumor | grep -c '^<')" = 1
	test "$$(diff $@.calls $(S8_BUILD_IN)/exchanged.calls | grep -c '^<')" = 1
	$(LANGC) check --json $@.rumor > $@.json 2> $@.err; test $$? -eq 1
	cat $@.json $@.err | grep -q '"PATH_BOUNDARY"'
	! $(S8_BUILD)/engines $(S8_BUILD)/exchanged.merged $@.calls "$(WASMTIME)" "$(WASM_INTERP)" > $@.out
	tail -n 1 $@.out | grep -q ': 1 tests in 2 engines, 2 wrong$$'
	touch $@

# Each cell of the state after one `send` and after one `receive`, in both engines.
$(S8_BUILD)/once.wasm: $(S8_BUILD_IN)/once.rumor $(S8_BUILD_IN)/entry.rumor $(S8_BUILD)/show $(LANGC) $(S7_STD) std/entry.rumor
	$(LANGC) check --json $< > $@.json
	$(S8_BUILD)/show entries ready,send,receive wasm $(S8_BUILD_IN)/entry.rumor 65536 $@.new
	mv $@.new $@

$(S8_BUILD)/once.merged: $(S8_BUILD)/once.wasm $(S8_BUILD_IN)/once.calls $(S8_BUILD)/merge $(S8_BUILD)/engines
	$(S8_BUILD)/merge $< $(S8_BUILD_IN)/once.calls $@.new
	$(S8_BUILD)/engines $@.new $(S8_BUILD_IN)/once.calls "$(WASMTIME)" "$(WASM_INTERP)"
	mv $@.new $@

# The control: one cell of the state gets one wrong number, in the law and in the
# calls. The checker must refuse the law, and both engines must be wrong one time.
$(S8_BUILD)/once.control: $(S8_BUILD)/once.merged $(S8_BUILD_IN)/once.rumor $(S8_BUILD_IN)/once.calls $(S8_BUILD)/engines $(LANGC) $(S7_STD)
	sed 's/2961 3180/2961 3181/' $(S8_BUILD_IN)/once.rumor > $@.rumor
	sed 's/2961 3180/2961 3181/' $(S8_BUILD_IN)/once.calls > $@.calls
	test "$$(diff $@.rumor $(S8_BUILD_IN)/once.rumor | grep -c '^<')" = 1
	test "$$(diff $@.calls $(S8_BUILD_IN)/once.calls | grep -c '^<')" = 1
	$(LANGC) check --json $@.rumor > $@.json 2> $@.err; test $$? -eq 1
	cat $@.json $@.err | grep -q '"PATH_BOUNDARY"'
	! $(S8_BUILD)/engines $(S8_BUILD)/once.merged $@.calls "$(WASMTIME)" "$(WASM_INTERP)" > $@.out
	tail -n 1 $@.out | grep -q ': 3 tests in 2 engines, 2 wrong$$'
	touch $@

.PHONY: s8-peer
s8-peer: $(S8_COMPARED) $(S8_BUILD)/receive.shown $(S8_BUILD)/peer.shown $(S8_BUILD)/exchanged.merged $(S8_BUILD)/exchanged.control $(S8_BUILD)/once.merged $(S8_BUILD)/once.control
	@echo "s8 peer: ok"

# Four graphs with 2 and 4 messages. The checker accepts each build file and each
# law of the tables, the cells and rank_4, and it refuses each control.
S8_PEERS := $(patsubst %,peers-%,ring-2 grid-2 star-2 complete-2 ring-4 grid-4 star-4 complete-4)
S8_PEERS_TABLES := $(patsubst %,peers-const-%,a-low a-high b-low b-high)
S8_PEERS_CELLS := $(patsubst %,%-cells,$(S8_PEERS))
S8_PEERS_LAWS := $(S8_PEERS_CELLS) peers-rank-4-values peers-const-cells $(S8_PEERS_TABLES)
S8_PEERS_GOOD := $(patsubst %,$(S8_BUILD)/%.good,$(S8_PEERS) $(S8_PEERS_LAWS))
S8_PEERS_NOT := $(patsubst %,$(S8_BUILD)/peers-x-%.not,ring-4-sent ring-4-got rank-4 const-cells grid-2-sent grid-4-got)

$(S8_PEERS_GOOD): LAWS := 0
$(patsubst %,$(S8_BUILD)/%.good,$(S8_PEERS_CELLS)): LAWS := 2
$(S8_BUILD)/peers-ring-4-cells.good: LAWS := 6
$(S8_BUILD)/peers-rank-4-values.good: LAWS := 1
$(S8_BUILD)/peers-const-cells.good: LAWS := 1
$(patsubst %,$(S8_BUILD)/%.good,$(S8_PEERS_TABLES)): LAWS := 8
$(S8_PEERS_GOOD): $(S8_BUILD)/%.good: $(S8_BUILD_IN)/%.rumor $(LANGC) $(S7_STD) std/entry.rumor | $(S8_BUILD)
	$(LANGC) check --json $< > $@.json
	grep -q '"laws_discharged":$(LAWS),' $@.json
	mv $@.json $@

$(S8_PEERS_NOT): $(S8_BUILD)/%.not: $(S8_BUILD_IN)/%.rumor $(LANGC) $(S7_STD) std/entry.rumor | $(S8_BUILD)
	$(LANGC) check --json $< > $@.json 2> $@.err; test $$? -eq 1
	cat $@.json $@.err | grep -q '"PATH_BOUNDARY"'
	mv $@.json $@

# The files that the laws of the cells and the controls import.
$(patsubst %,$(S8_BUILD)/%.good,$(S8_PEERS_CELLS)) $(S8_PEERS_NOT): $(S8_BUILD_IN)/peers-cells.rumor $(S8_BUILD_IN)/peers-ring-4-cells.rumor $(patsubst %,$(S8_BUILD_IN)/%.rumor,$(S8_PEERS))

# The list of the functions of a ring with 4 messages, made by hand.
$(S8_BUILD)/peers-ring-4.funs: $(S8_BUILD_IN)/peers-ring-4.funs $(S8_BUILD_IN)/peers-ring-4.rumor $(S8_BUILD)/show $(S8_BUILD)/ir_same std/entry.rumor $(S7_STD)
	$(S8_BUILD)/show entries ready,send,receive text $(S8_BUILD_IN)/peers-ring-4.rumor 65536 > $@.ir
	$(S8_BUILD)/ir_same $@.ir > $@.names
	grep '^fun ' $@.names > $@.new
	cmp $@.new $<
	mv $@.new $@

# The full text of a small `receive` with rank_4, made by hand.
$(S8_BUILD)/peers-rank-4.shown: $(S8_BUILD_IN)/peers-rank-4.ir $(S8_BUILD_IN)/peers-rank-4.rumor $(S8_BUILD)/show $(S8_BUILD)/ir_same std/entry.rumor $(S7_STD)
	$(S8_BUILD)/show entries receive text $(S8_BUILD_IN)/peers-rank-4.rumor 65536 > $@.ir
	$(S8_BUILD)/ir_same $@.ir > $@.new
	$(S8_BUILD)/ir_same $< > $@.names
	cmp $@.new $@.names
	mv $@.new $@

# The two lines and each object with its address, made by hand.
S8_PEERS_FULL := peers-ring-4 peers-grid-2
$(patsubst %,$(S8_BUILD)/%.ok,$(S8_PEERS_FULL)): $(S8_BUILD)/%.ok: $(S8_BUILD)/topology_case $(S8_BUILD_IN)/%.json $(S8_BUILD_IN)/%.lines $(S8_BUILD_IN)/%.rumor $(LANGC) std/entry.rumor $(S7_STD)
	rm -rf $(S8_BUILD)/$*
	$(LANGC) build --memory 65536 $(S8_BUILD_IN)/$*.rumor $(S8_BUILD)/$* > $(S8_BUILD)/$*.lines
	cmp $(S8_BUILD_IN)/$*.lines $(S8_BUILD)/$*.lines
	$< $(S8_BUILD_IN)/$*.json $(S8_BUILD)/$*
	touch $@

# The other six build files, each with its two lines and the first rows of topology.json,
# made by hand: the graph, the memory, the queues, the const and the state objects. Only
# the hash compares the rows after them. peers-wires is a ring of 4 peers with a
# different link, frame and queue on each edge, so exchanged edges are seen. It has no hash.
S8_PEERS_OTHER := $(filter-out $(S8_PEERS_FULL),$(S8_PEERS)) peers-wires
$(patsubst %,$(S8_BUILD)/%.ok,$(S8_PEERS_OTHER)): $(S8_BUILD)/%.ok: $(S8_BUILD)/topology_case $(S8_BUILD_IN)/%.start $(S8_BUILD_IN)/%.lines $(S8_BUILD_IN)/%.rumor $(LANGC) std/entry.rumor $(S7_STD)
	rm -rf $(S8_BUILD)/$*
	$(LANGC) build --memory 65536 $(S8_BUILD_IN)/$*.rumor $(S8_BUILD)/$* > $(S8_BUILD)/$*.lines
	cmp $(S8_BUILD_IN)/$*.lines $(S8_BUILD)/$*.lines
	$< start $(S8_BUILD_IN)/$*.start $(S8_BUILD)/$*
	touch $@

# Each cell of the two tables in the data section of the file is i % 257. The controls
# want one more in the first and the last cell of each table. const_cells.out, made by
# hand, has the one wrong cell of each control.
$(S8_BUILD)/const_cells: $(S8_BUILD_IN)/const_cells.c | $(S8_BUILD)
	$(TCC) $(CFLAGS) -o $@ $<

S8_PEERS_CONST := $(patsubst %,$(S8_BUILD)/%.const,$(S8_PEERS))
$(S8_PEERS_CONST): $(S8_BUILD)/%.const: $(S8_BUILD)/const_cells $(S8_BUILD_IN)/const_cells.out $(S8_BUILD)/%.ok
	for cell in 0 4092 4093 8183; do $< $(S8_BUILD)/$*/peer.wasm $$cell; test $$? -eq 1 || exit 1; done > $@.controls
	cmp $(S8_BUILD_IN)/const_cells.out $@.controls
	$< $(S8_BUILD)/$*/peer.wasm
	touch $@

# The same cells as both engines load them. The control has one wrong number. Each run
# starts the engines 512 times, so s8-peers takes one graph with 2 and one with 4
# messages. The other graphs have a target too.
$(S8_BUILD)/peers-const.calls: $(S8_BUILD)/peers_calls
	$< const > $@.new
	mv $@.new $@

S8_PEERS_LOADED := $(patsubst %,$(S8_BUILD)/%.loaded,$(S8_PEERS))
$(S8_PEERS_LOADED): $(S8_BUILD)/%.loaded: $(S8_BUILD)/peers-const.calls $(S8_BUILD)/%.ok $(S8_BUILD)/merge $(S8_BUILD)/engines
	$(S8_BUILD)/merge $(S8_BUILD)/$*/peer.wasm $< $@.new
	$(S8_BUILD)/engines $@.new $< "$(WASMTIME)" "$(WASM_INTERP)"
	mv $@.new $@

$(S8_BUILD)/peers-const.control: $(S8_BUILD)/peers-const.calls $(S8_BUILD)/peers-ring-2.loaded $(S8_BUILD)/engines
	sed '/^test const_255$$/,/^want/s/ 15401194$$/ 15401195/' $< > $@.calls
	test "$$(diff $@.calls $< | grep -c '^<')" = 1
	! $(S8_BUILD)/engines $(S8_BUILD)/peers-ring-2.loaded $@.calls "$(WASMTIME)" "$(WASM_INTERP)" > $@.out
	tail -n 1 $@.out | grep -q ': 256 tests in 2 engines, 2 wrong$$'
	touch $@

# The hashes of the 8 builds. They are recorded from a build, not made by hand: a
# different hash shows a change, and an equal hash does not show that a file is right.
$(S8_BUILD)/hashes: $(S8_BUILD_IN)/hashes.c src/sha3.c src/sha3.h | $(S8_BUILD)
	$(TCC) $(CFLAGS) -Isrc -o $@ $< src/sha3.c

$(S8_BUILD)/peers.hashes: $(S8_BUILD)/hashes $(S8_BUILD_IN)/peers.hashes $(patsubst %,$(S8_BUILD)/%.ok,$(S8_PEERS))
	$< $(S8_BUILD) $(S8_PEERS) > $@.new
	grep -v '^#' $(S8_BUILD_IN)/peers.hashes | cmp - $@.new
	mv $@.new $@

# A ring with 4 messages: each `in` cell at its largest value and one above it, each
# answer of `ready`, one `send` and two calls of `receive`. The other graphs: one `send`
# and one `receive`. Each cell of the state is read after each call.
$(S8_BUILD)/peers_calls: $(S8_BUILD_IN)/peers_calls.c | $(S8_BUILD)
	$(TCC) $(CFLAGS) -o $@ $<

S8_PEERS_MERGED := $(patsubst %,$(S8_BUILD)/%.merged,$(S8_PEERS))
$(S8_PEERS_MERGED): $(S8_BUILD)/%.merged: $(S8_BUILD)/peers_calls $(S8_BUILD)/%.ok $(S8_BUILD)/%-cells.good $(S8_BUILD)/merge $(S8_BUILD)/engines
	$< $* > $(S8_BUILD)/$*.calls
	$(S8_BUILD)/merge $(S8_BUILD)/$*/peer.wasm $(S8_BUILD)/$*.calls $@.new
	$(S8_BUILD)/engines $@.new $(S8_BUILD)/$*.calls "$(WASMTIME)" "$(WASM_INTERP)"
	mv $@.new $@

# The last of the 7 mesh cells in `in`: 3 is over its largest value, and 2 is good.
$(S8_BUILD)/mesh-grid-2.merged: $(S8_BUILD_IN)/mesh-grid-2.calls $(S8_BUILD)/peers-grid-2.ok $(S8_BUILD)/merge $(S8_BUILD)/engines
	$(S8_BUILD)/merge $(S8_BUILD)/peers-grid-2/peer.wasm $< $@.new
	$(S8_BUILD)/engines $@.new $< "$(WASMTIME)" "$(WASM_INTERP)"
	mv $@.new $@

# The controls: with one wrong result for `send`, both engines must be wrong.
S8_PEERS_CONTROLS := $(patsubst %,$(S8_BUILD)/%.control,$(S8_PEERS))
$(S8_PEERS_CONTROLS): PEERS_TESTS := 2
$(S8_BUILD)/peers-ring-4.control: PEERS_TESTS := 85
$(S8_PEERS_CONTROLS): $(S8_BUILD)/%.control: $(S8_BUILD)/%.merged $(S8_BUILD)/engines
	sed '/^test send_0$$/,/^want/s/^want 0 /want 1 /' $(S8_BUILD)/$*.calls > $@.calls
	! $(S8_BUILD)/engines $< $@.calls "$(WASMTIME)" "$(WASM_INTERP)" > $@.out
	tail -n 1 $@.out | grep -q ': $(PEERS_TESTS) tests in 2 engines, 2 wrong$$'
	touch $@

.PHONY: s8-peers
s8-peers: $(S8_PEERS_GOOD) $(S8_PEERS_NOT) $(S8_BUILD)/peers-ring-4.funs $(S8_BUILD)/peers-rank-4.shown $(S8_BUILD)/peers-ring-4.ok $(S8_BUILD)/peers-wires.ok $(S8_PEERS_MERGED) $(S8_BUILD)/mesh-grid-2.merged $(S8_PEERS_CONTROLS) $(S8_PEERS_CONST) $(S8_BUILD)/peers-ring-2.loaded $(S8_BUILD)/peers-ring-4.loaded $(S8_BUILD)/peers-const.control $(S8_BUILD)/peers.hashes
	@echo "s8 peers: ok, $(words $(S8_PEERS_GOOD)) good files, $(words $(S8_PEERS_NOT)) controls"

# The refusals of `langc build`, and the accepted runs beside them.
$(S8_BUILD)/command_cases: $(S8_BUILD_IN)/command_cases.c src/sha3.c src/sha3.h | $(S8_BUILD)
	$(TCC) $(CFLAGS) -Isrc -o $@ $< src/sha3.c

$(S8_BUILD)/command.ok: $(S8_BUILD)/command_cases $(S8_BUILD_IN)/command.cases $(S8_BUILD_IN)/entry.rumor $(wildcard $(S8_BUILD_IN)/command-*.rumor) $(S8_BUILD_IN)/fault-own.rumor $(LANGC) std/entry.rumor $(S7_STD)
	rm -rf $(S8_BUILD)/command
	mkdir $(S8_BUILD)/command
	$< $(LANGC) $(S8_BUILD_IN)/command.cases $(S8_BUILD)/command
	touch $@

# The two lines and topology.json of a graph with 4 peers, both made by hand.
$(S8_BUILD)/topology_case: $(S8_BUILD_IN)/topology_case.c src/sha3.c src/sha3.h | $(S8_BUILD)
	$(TCC) $(CFLAGS) -Isrc -o $@ $< src/sha3.c

$(S8_BUILD)/topology.ok: $(S8_BUILD)/topology_case $(S8_BUILD_IN)/topology-ring_4.json $(S8_BUILD_IN)/lines-ring_4.txt $(S8_BUILD_IN)/entry.rumor $(LANGC) std/entry.rumor $(S7_STD)
	rm -rf $(S8_BUILD)/ring_4
	$(LANGC) build --memory 65536 $(S8_BUILD_IN)/entry.rumor $(S8_BUILD)/ring_4 > $(S8_BUILD)/ring_4.lines
	cmp $(S8_BUILD_IN)/lines-ring_4.txt $(S8_BUILD)/ring_4.lines
	$< $(S8_BUILD_IN)/topology-ring_4.json $(S8_BUILD)/ring_4
	touch $@

# Equal bytes in a second run, and from a copy of the build file in a different folder.
$(S8_BUILD)/same.ok: $(S8_BUILD)/topology.ok
	rm -rf $(S8_BUILD)/ring_4-again $(S8_BUILD)/ring_4-moved
	cp $(S8_BUILD_IN)/entry.rumor $(S8_BUILD)/entry-moved.rumor
	$(LANGC) build --memory 65536 $(S8_BUILD_IN)/entry.rumor $(S8_BUILD)/ring_4-again > $(S8_BUILD)/ring_4-again.lines
	$(LANGC) build --memory 65536 $(S8_BUILD)/entry-moved.rumor $(S8_BUILD)/ring_4-moved > $(S8_BUILD)/ring_4-moved.lines
	diff -r $(S8_BUILD)/ring_4 $(S8_BUILD)/ring_4-again
	diff -r $(S8_BUILD)/ring_4 $(S8_BUILD)/ring_4-moved
	cmp $(S8_BUILD)/ring_4.lines $(S8_BUILD)/ring_4-again.lines
	cmp $(S8_BUILD)/ring_4.lines $(S8_BUILD)/ring_4-moved.lines
	touch $@

$(S8_BUILD)/command_race: $(S8_BUILD_IN)/command_race.c $(S8_LOWER_C) $(HEADERS) $(S8_LOWER_H) | $(S8_BUILD)
	$(TCC) $(CFLAGS) -Isrc -o $@ $< $(filter-out src/build/command.c,$(S8_LOWER_C)) -lsqlite3

.PHONY: s8-command
s8-command: $(S8_BUILD)/command.ok $(S8_BUILD)/topology.ok $(S8_BUILD)/same.ok $(S8_BUILD)/command_race
	$(S8_BUILD)/command_race
	@echo "s8 command: ok"

# The merged test module: the peer artifact of a ring with 4 peers and 2 messages, with
# the calls of a run of 4 steps (one time with equal seeds, one time with different
# seeds) or of one `send` from the largest seeds. The wanted cells are the right sides
# of these laws. The checker accepts each law and refuses each control.
S8_MERGED_LAWS := $(patsubst %,$(S8_BUILD)/%.good,run_4 run_4_seeds run_4_steps send_max)
S8_MERGED_NOT := $(patsubst %,$(S8_BUILD)/%.not,run_4_cell run_4_list run_4_seeds_banks send_max_wrong)
S8_MERGED_USES := $(patsubst %,$(S8_BUILD_IN)/%.rumor,run_4 run_4_seeds send_max entry once) $(wildcard $(S7_GOSSIP_IN)/*.rumor) $(S7_STD) $(LANGC)

$(S8_MERGED_LAWS): LAWS := 2
$(S8_BUILD)/run_4_steps.good: LAWS := 11
$(S8_BUILD)/send_max.good: LAWS := 1
$(S8_MERGED_LAWS): $(S8_BUILD)/%.good: $(S8_BUILD_IN)/%.rumor $(S8_MERGED_USES) | $(S8_BUILD)
	$(LANGC) check --json $< > $@.json
	grep -q '"laws_discharged":$(LAWS),' $@.json
	mv $@.json $@

$(S8_MERGED_NOT): $(S8_BUILD)/%.not: $(S8_BUILD_IN)/%.rumor $(S8_MERGED_USES) | $(S8_BUILD)
	$(LANGC) check --json $< > $@.json 2> $@.err; test $$? -eq 1
	cat $@.json $@.err | grep -q '"PATH_BOUNDARY"'
	mv $@.json $@

$(S8_BUILD)/run_calls $(S8_BUILD)/compared: $(S8_BUILD)/%: $(S8_BUILD_IN)/%.c | $(S8_BUILD)
	$(TCC) $(CFLAGS) -o $@ $<

# S8_MERGED_RUNS: both engines must give the wanted cells.
# S8_MERGED_LISTS: the list of the steps is changed and the wanted cells are not, so
# both engines must be wrong in the tests with the names in WRONG and in no other test.
S8_MERGED_RUNS := equal-good seeds-good send_max
S8_MERGED_LISTS := equal-peer equal-order seeds-peer seeds-order seeds-banks
S8_MERGED_ALL := $(S8_MERGED_RUNS) $(S8_MERGED_LISTS)

$(patsubst %,$(S8_BUILD)/merged-%.calls,$(filter-out send_max,$(S8_MERGED_ALL))): $(S8_BUILD)/merged-%.calls: $(S8_BUILD)/run_calls
	$< $(subst -, ,$*) > $@.new
	mv $@.new $@

$(S8_BUILD)/merged-send_max.calls: $(S8_BUILD_IN)/send_max.calls | $(S8_BUILD)
	cp $< $@

$(S8_MERGED_ALL:%=$(S8_BUILD)/merged-%.wasm): $(S8_BUILD)/merged-%.wasm: $(S8_BUILD)/merged-%.calls $(S8_BUILD)/topology.ok $(S8_BUILD)/merge
	grep -q "\"total\":$$(grep '^end ' $< | cut -c 5-)," $(S8_BUILD)/ring_4/topology.json
	$(S8_BUILD)/merge $(S8_BUILD)/ring_4/peer.wasm $< $@.new
	mv $@.new $@

# The controls of the lines `end` and `bank` in merge.c. A bank at the end of the peer is
# good. A bank below it, a range over it and a range that goes out of the bank are refused.
S8_MERGED_ENDS := $(patsubst %,$(S8_BUILD)/merged-end-%.control,low over out before)
$(S8_BUILD)/merged-end-before.control: WHY := an operation before the first test
$(S8_BUILD)/merged-end-low.control: WHY := the place of the bank
$(S8_BUILD)/merged-end-over.control: WHY := a range that is not in the peer and not in the bank
$(S8_BUILD)/merged-end-out.control: WHY := a range that is not in the peer and not in the bank
$(S8_MERGED_ENDS): $(S8_BUILD)/merged-end-%.control: $(S8_BUILD_IN)/merged_end_%.calls $(S8_BUILD)/topology.ok $(S8_BUILD)/merge
	$(S8_BUILD)/merge $(S8_BUILD)/ring_4/peer.wasm $< $@.wasm 2> $@.err; test $$? -eq 1
	grep -q '^merge: $(WHY)$$' $@.err
	touch $@

$(S8_BUILD)/merged-end-at.ran: $(S8_BUILD_IN)/merged_end_at.calls $(S8_BUILD)/topology.ok $(S8_BUILD)/merge $(S8_BUILD)/engines
	$(S8_BUILD)/merge $(S8_BUILD)/ring_4/peer.wasm $< $@.wasm
	$(S8_BUILD)/engines $@.wasm $< "$(WASMTIME)" "$(WASM_INTERP)"
	touch $@

# The functions and the data of the artifact are the first ones of the merged module.
$(S8_MERGED_ALL:%=$(S8_BUILD)/merged-%.compared): $(S8_BUILD)/merged-%.compared: $(S8_BUILD)/merged-%.wasm $(S8_BUILD)/compared
	$(S8_BUILD)/compared $(S8_BUILD)/ring_4/peer.wasm $< > $@.new
	test "$$(grep -c '^good ' $@.new)" = 4
	mv $@.new $@

$(S8_MERGED_RUNS:%=$(S8_BUILD)/merged-%.ran): TESTS := 8
$(S8_BUILD)/merged-send_max.ran: TESTS := 1
$(S8_MERGED_RUNS:%=$(S8_BUILD)/merged-%.ran): $(S8_BUILD)/merged-%.ran: $(S8_BUILD)/merged-%.wasm $(S8_BUILD)/merged-%.compared $(S8_MERGED_LAWS) $(S8_BUILD)/engines
	$(S8_BUILD)/engines $< $(S8_BUILD)/merged-$*.calls "$(WASMTIME)" "$(WASM_INTERP)" > $@.new || { cat $@.new; exit 1; }
	tail -n 1 $@.new
	tail -n 1 $@.new | grep -q ': $(TESTS) tests in 2 engines, 0 wrong$$'
	mv $@.new $@

$(S8_BUILD)/merged-equal-peer.refused: WRONG := frames peer_3
$(S8_BUILD)/merged-equal-order.refused: WRONG := frames peer_1 peer_2
$(S8_BUILD)/merged-seeds-peer.refused: WRONG := frames peer_3
$(S8_BUILD)/merged-seeds-order.refused: WRONG := frames peer_1 peer_2
$(S8_BUILD)/merged-seeds-banks.refused: WRONG := peer_1 peer_2
$(S8_MERGED_LISTS:%=$(S8_BUILD)/merged-%.refused): $(S8_BUILD)/merged-%.refused: $(S8_BUILD)/merged-%.wasm $(S8_BUILD)/merged-%.compared $(S8_MERGED_LAWS) $(S8_BUILD)/engines
	! $(S8_BUILD)/engines $< $(S8_BUILD)/merged-$*.calls "$(WASMTIME)" "$(WASM_INTERP)" > $@.out
	tail -n 1 $@.out
	tail -n 1 $@.out | grep -q ': 8 tests in 2 engines, '
	for name in $(WRONG); do echo "--invoke $$name"; echo "--run-export=$$name"; done | sort > $@.want
	grep '^wrong: ' $@.out | grep -E -o -e '--(invoke |run-export=)[a-z_0-9]+' | sort > $@.names
	cmp $@.names $@.want
	touch $@

# The controls of `compared`: one other bit in the data, one other number in a function,
# one more import, one other address of a segment, one other type of a function, and one
# byte less. The last one has no good form, so its exit code is 2.
S8_MERGED_CHANGED := $(patsubst %,$(S8_BUILD)/merged-%.control,data code import address type cut)
$(S8_MERGED_CHANGED): EXIT := 1
$(S8_BUILD)/merged-cut.control: EXIT := 2
$(S8_BUILD)/merged-data.control: WHY := wrong data segments:
$(S8_BUILD)/merged-code.control: WHY := wrong functions:
$(S8_BUILD)/merged-import.control: WHY := wrong imports:
$(S8_BUILD)/merged-address.control: WHY := wrong data segments:
$(S8_BUILD)/merged-type.control: WHY := wrong functions:
$(S8_BUILD)/merged-cut.control: WHY := a length goes over the end
$(S8_MERGED_CHANGED): $(S8_BUILD)/merged-%.control: $(S8_BUILD)/merged-equal-good.wasm $(S8_BUILD)/merged-equal-good.compared $(S8_BUILD)/compared
	$(S8_BUILD)/compared $(S8_BUILD)/ring_4/peer.wasm $< $* $@.wasm
	$(S8_BUILD)/compared $(S8_BUILD)/ring_4/peer.wasm $@.wasm > $@.out 2> $@.err; test $$? -eq $(EXIT)
	cat $@.out $@.err | grep -v '^good ' > $@.why
	test "$$(wc -l < $@.why | tr -d ' ')" = 1
	grep -q '$(WHY)' $@.why
	touch $@

# Only the artifact must have no custom section, so this control changes the artifact.
$(S8_BUILD)/merged-custom.control: $(S8_BUILD)/merged-equal-good.wasm $(S8_BUILD)/merged-equal-good.compared $(S8_BUILD)/compared
	$(S8_BUILD)/compared $(S8_BUILD)/ring_4/peer.wasm $(S8_BUILD)/ring_4/peer.wasm custom $@.wasm
	$(S8_BUILD)/compared $@.wasm $< > $@.out; test $$? -eq 1
	grep -v '^good ' $@.out > $@.why
	test "$$(wc -l < $@.why | tr -d ' ')" = 1
	grep -q '^wrong custom sections:' $@.why
	touch $@

# A segment of 11 bytes has a length that looks like the end of an address.
$(S8_BUILD)/segment.control: $(S8_BUILD_IN)/segment.ir $(S8_BUILD_IN)/segment_moved.hex $(S8_BUILD)/artifact $(S8_BUILD)/compared
	$(S8_BUILD)/artifact write $< $@.wasm
	$(S8_BUILD)/artifact bytes $(S8_BUILD_IN)/segment_moved.hex $@.want
	$(S8_BUILD)/compared $@.wasm $@.wasm address $@.new
	cmp $@.want $@.new
	touch $@

# The second module has no second function whose type can change.
$(S8_BUILD)/shorter.control: $(S8_BUILD)/all.wasm $(S8_BUILD)/one.wasm $(S8_BUILD)/compared
	! $(S8_BUILD)/compared $< $(S8_BUILD)/one.wasm type $@.new 2> $@.err
	echo "compared: $(S8_BUILD)/one.wasm: no function to change" | cmp - $@.err
	touch $@

S8_MERGED_CONTROLS := $(S8_MERGED_CHANGED) $(S8_BUILD)/merged-custom.control $(S8_MERGED_ENDS) $(S8_BUILD)/segment.control $(S8_BUILD)/shorter.control
.PHONY: s8-merged
s8-merged: $(S8_MERGED_LAWS) $(S8_MERGED_NOT) $(S8_MERGED_LISTS:%=$(S8_BUILD)/merged-%.refused) $(S8_MERGED_RUNS:%=$(S8_BUILD)/merged-%.ran) $(S8_MERGED_CONTROLS) $(S8_BUILD)/merged-end-at.ran
	@echo "s8 merged: ok, $(words $(S8_MERGED_RUNS)) runs, $(words $(S8_MERGED_LISTS)) changed lists, $(words $(S8_MERGED_CONTROLS)) controls"

# The scheduler of std/sched.rumor as WASM modules. sched_show is `show` with
# test/s8/sched/ports.c in the place of src/build/ports.c. It is a test tool and
# not trusted code, and each result of these modules depends on it. The hash of
# the type Turn comes from the checker.
$(S8_SCHED)/turn_hash.h: $(S8_SCHED_IN)/turn.rumor $(S7_STD) $(LANGC) Makefile | $(S8_SCHED)
	$(LANGC) hash $< > $@.all
	sed -n 's/^\([0-9a-f]*\) [0-9a-f]* Turn$$/#define TURN_HASH "\1"/p' $@.all > $@.new
	test "$$(grep -c '^#define TURN_HASH "[0-9a-f]\{64\}"$$' $@.new)" = 1
	mv $@.new $@

$(S8_SCHED)/sched_show: $(S8_SCHED_IN)/ports.c $(S8_SCHED)/turn_hash.h $(S8_BUILD_IN)/show.c $(S8_LOWER_C) $(HEADERS) $(S8_LOWER_H) Makefile | $(S8_SCHED)
	$(TCC) $(CFLAGS) -Isrc -I$(S8_SCHED) -o $@ $(S8_BUILD_IN)/show.c $(S8_SCHED_IN)/ports.c $(filter-out src/build/ports.c,$(S8_LOWER_C)) -lsqlite3

# The checker accepts the file, but its entry is not a Turn. No module is made.
$(S8_SCHED)/entry_other.refused: $(S8_SCHED_IN)/entry_other.rumor $(S8_SCHED_IN)/entry_other.expected $(S8_SCHED)/sched_show $(S8_SCHED_USES) $(LANGC)
	$(LANGC) check --json $< > $@.json
	rm -f $@.wasm
	$(S8_SCHED)/sched_show wasm $< 65536 $@.wasm 2> $@.new; test $$? -eq 1
	cmp $@.new $(S8_SCHED_IN)/entry_other.expected
	test ! -e $@.wasm
	mv $@.new $@

# next_*: one call of the scheduler. open_*: its first state.
S8_SCHED_MODULES := $(patsubst %,$(S8_SCHED)/%.wasm,next_slow open_slow next_pass open_pass next_late open_late)
$(S8_SCHED_MODULES): $(S8_SCHED)/%.wasm: $(S8_SCHED_IN)/%.rumor $(S8_SCHED)/sched_show $(S8_SCHED)/entry_other.refused $(S8_SCHED_USES)
	$(S8_SCHED)/sched_show wasm $< 65536 $@.new
	test -s $@.new
	mv $@.new $@

s8-sched: $(S8_SCHED)/entry_other.refused $(S8_SCHED_MODULES)

# The peer artifact of a ring of 4 peers, the scheduler and its first state, joined
# in one module with a fixed driver. drive is a test tool and not trusted code, and
# each trace depends on it.
S8_SCHED_IRS := $(S8_SCHED_MODULES:.wasm=.ir)
S8_SCHED_PARTS := $(S8_SCHED)/drive $(S8_SCHED)/peer.json $(S8_SCHED)/peer.wasm $(S8_SCHED_MODULES) $(S8_SCHED_IRS)

$(S8_SCHED)/drive: $(S8_SCHED_IN)/drive.c $(S8_SCHED_IN)/scenes.h Makefile | $(S8_SCHED)
	$(TCC) $(CFLAGS) -o $@ $<

$(S8_SCHED)/driver.ok: $(S8_SCHED_IN)/check_drive.c $(S8_SCHED)/run-late.wasm $(S8_SCHED)/fixture Makefile
	$(TCC) $(CFLAGS) -o $(S8_SCHED)/check_drive $<
	$(S8_SCHED)/check_drive $(S8_SCHED) "$(WASMTIME)" "$(WASM_INTERP)" $(S8_SCHED)/fixture
	touch $@

s8-sched: $(S8_SCHED)/driver.ok

$(S8_SCHED)/peer.wasm: $(S8_BUILD)/topology.ok | $(S8_SCHED)
	cp $(S8_BUILD)/ring_4/peer.wasm $@

$(S8_SCHED)/peer.json: $(S8_BUILD)/topology.ok | $(S8_SCHED)
	cp $(S8_BUILD)/ring_4/topology.json $@

$(S8_SCHED_IRS): $(S8_SCHED)/%.ir: $(S8_SCHED)/%.wasm
	$(S8_SCHED)/sched_show text $(S8_SCHED_IN)/$*.rumor 65536 > $@.new
	test -s $@.new
	mv $@.new $@

# SCENE-FROM-TO: the states from the call FROM to the call TO of a scene in scenes.h,
# with one law for each call. No call is left out between the parts of a scene.
S8_SCHED_TRACES := slow-0-10 slow-10-20 slow-20-28 pass-0-7 pass-7-14 shut0-0-10 shut0-10-20 shut3-0-10 shut3-10-20 shut2_0-0-10 shut2_0-10-20 shut2_0-20-28 shut2_1-0-10 shut2_1-10-20 shut2_1-20-27 late-0-7 late-7-14 late-14-21 late-21-28 late-28-34 late-34-40
S8_SCHED_SCENES := $(sort $(foreach trace,$(S8_SCHED_TRACES),$(firstword $(subst -, ,$(trace)))))
S8_SCHED_RUNS := $(S8_SCHED_SCENES:%=$(S8_SCHED)/run-%.wasm)

$(S8_SCHED_RUNS): $(S8_SCHED)/run-%.wasm: $(S8_SCHED_PARTS) Makefile
	$(S8_SCHED)/drive build $(S8_SCHED) $* right $(S8_SCHED)/run-$*.new.wasm 2> $@.err || { cat $@.err; exit 1; }
	$(S8_SCHED)/drive same $(S8_SCHED) $* $(S8_SCHED)/run-$*.new > $@.same
	mv $(S8_SCHED)/run-$*.new.wasm $@

# Both engines must give the same text before it goes to the checker, and the same
# sums of the memory, one sum for each state. The arguments are the scene, the
# module, the first call, the last call, the made file and the commands of wasmtime
# and wasm-interp.
define s8_sched_terms
$(S8_SCHED)/drive terms $(S8_SCHED) $(1) wasmtime "$(6)" look $(2) $(3) $(4) > $(5).one \
&& $(S8_SCHED)/drive terms $(S8_SCHED) $(1) interp "$(7)" look $(2) $(3) $(4) > $(5).two \
&& cmp $(5).one $(5).two && test -s $(5).one
endef

define s8_sched_sums
$(S8_SCHED)/drive sum wasmtime "$(6)" $(2) $(3) $(4) > $(5).sum_one \
&& $(S8_SCHED)/drive sum interp "$(7)" $(2) $(3) $(4) > $(5).sum_two \
&& cmp $(5).sum_one $(5).sum_two \
&& { test "$$(wc -l < $(5).sum_one | tr -d ' ')" -eq $$(( $(4) - $(3) + 1 )) \
|| { echo "wrong: $(5) needs one sum for each state"; false; }; }
endef

# As the two above, with the right commands. The text goes to the made file.
define s8_sched_trace
$(call s8_sched_terms,$(1),$(2),$(3),$(4),$(5),$(WASMTIME),$(WASM_INTERP)) \
&& $(call s8_sched_sums,$(1),$(2),$(3),$(4),$(5),$(WASMTIME),$(WASM_INTERP)) \
&& cp $(5).one $(5)
endef

# One of the two compares with wrong commands. drive must stop.
define s8_sched_wrong_engine
if { $(call $(1),slow,$(S8_SCHED)/run-slow.wasm,0,1,$@.rumor,$(2),$(3)); } > $@.out 2> $@.err; then \
	echo "wrong: $(1) passes with the commands $(2) and $(3)"; exit 1; \
fi; \
grep -q '^drive: ' $@.err
endef

$(S8_SCHED_TRACES:%=$(S8_SCHED)/%.laws): $(S8_SCHED)/%.laws: $(S8_SCHED_RUNS) $(S8_SCHED_USES) $(LANGC) Makefile
	@$(call s8_sched_trace,$(word 1,$(subst -, ,$*)),$(S8_SCHED)/run-$(word 1,$(subst -, ,$*)).wasm,$(word 2,$(subst -, ,$*)),$(word 3,$(subst -, ,$*)),$(S8_SCHED)/$*.rumor)
	@$(LANGC) check --json $(S8_SCHED)/$*.rumor > $@.json 2> $@.err || { echo "wrong: $*"; cut -c 1-200 $@.err; exit 1; }
	@test ! -s $@.err
	@grep -q '"ok":true,' $@.json
	@sed -n 's/.*"laws_discharged":\([0-9][0-9]*\),.*/\1/p' $@.json > $@.count
	@test -s $@.count
	@mv $@.count $@

$(S8_SCHED)/traces.ok: $(S8_SCHED_IN)/traces.expected $(S8_SCHED_TRACES:%=$(S8_SCHED)/%.laws) Makefile
	$(call s8_sched_counts,$(S8_SCHED_TRACES:%=%.rumor),laws,laws of traces)

# No engine can take the place of the other one. The right commands pass first. Then
# one command for both engines, or the two commands changed over, must fail.
$(S8_SCHED)/engines.refused: $(S8_SCHED)/traces.ok $(S8_SCHED_PARTS) Makefile
	@$(call s8_sched_terms,slow,$(S8_SCHED)/run-slow.wasm,0,1,$@.rumor,$(WASMTIME),$(WASM_INTERP))
	@$(call s8_sched_sums,slow,$(S8_SCHED)/run-slow.wasm,0,1,$@.rumor,$(WASMTIME),$(WASM_INTERP))
	@$(call s8_sched_wrong_engine,s8_sched_terms,$(WASMTIME),$(WASMTIME))
	@$(call s8_sched_wrong_engine,s8_sched_terms,$(WASM_INTERP),$(WASM_INTERP))
	@$(call s8_sched_wrong_engine,s8_sched_terms,$(WASM_INTERP),$(WASMTIME))
	@$(call s8_sched_wrong_engine,s8_sched_sums,$(WASMTIME),$(WASMTIME))
	@$(call s8_sched_wrong_engine,s8_sched_sums,$(WASM_INTERP),$(WASM_INTERP))
	@$(call s8_sched_wrong_engine,s8_sched_sums,$(WASM_INTERP),$(WASMTIME))
	@touch $@

# The parts of a scene are one run. A part that starts at a later call starts at the
# last state of the part before it. The state after N calls is in 8 definitions: pN_0
# to pN_3, rN, oN, sN and wN. Their text must be equal in both files.
$(S8_SCHED)/joined.ok: $(S8_SCHED)/traces.ok Makefile
	@all=0; for trace in $(S8_SCHED_TRACES); do \
		scene=$${trace%%-*}; from=$${trace#*-}; from=$${from%-*}; \
		if test "$$from" -eq 0; then continue; fi; \
		set --; for other in $(S8_SCHED_TRACES); do \
			case "$$other" in "$$scene"-*-"$$from") set -- "$$@" "$$other";; esac; \
		done; \
		test $$# -eq 1 || { echo "wrong: $$trace needs one part that ends at the call $$from"; exit 1; }; \
		grep "^def [oprsw]$$from[_ ]" $(S8_SCHED)/$$1.rumor > $@.last; \
		grep "^def [oprsw]$$from[_ ]" $(S8_SCHED)/$$trace.rumor > $@.first; \
		test "$$(wc -l < $@.last | tr -d ' ')" -eq 8 && cmp $@.last $@.first \
		|| { echo "wrong: $$trace does not start at the last state of $$1"; exit 1; }; \
		all=$$((all + 1)); \
	done; \
	echo "s8 sched: $$all parts start at the last state of the part before"; \
	test $$all -gt 0
	@touch $@

s8-sched: $(S8_SCHED)/engines.refused $(S8_SCHED)/joined.ok

# A linked module must import each peer: without the instance of one peer, wasmtime
# must name the missing import of this peer. A merged module has no import, so it
# does not pass. The arguments are the module and the file for the output.
define s8_sched_peers
for peer in 0 1 2 3; do ( \
	set --; for other in 0 1 2 3; do \
		test $$other -eq $$peer || set -- "$$@" --preload p$$other=$(S8_SCHED)/peer.wasm; \
	done; \
	"$(WASMTIME)" run "$$@" $(1) < /dev/null > $(2) 2>&1; \
	grep -q "unknown import: .p$$peer::" $(2) \
	|| { echo "wrong: $(1) does not import the peer $$peer"; exit 1; } \
) || exit 1; done
endef

# The linked host. wasmtime joins the driver with one instance of the real peer
# artifact for each peer, and the state of a peer stays in its instance. The states
# must be the text of the merged run, and that text has its laws. wasm-interp loads
# one module only, so it has no part in this.
S8_SCHED_LINKED := slow-0-10 slow-10-20 slow-20-28 late-28-34
S8_SCHED_LINKS := $(S8_SCHED_LINKED:%=$(S8_SCHED)/%.linked)

$(S8_SCHED_LINKS): $(S8_SCHED)/%.linked: $(S8_SCHED)/traces.ok $(S8_SCHED_PARTS) Makefile
	cmp $(S8_BUILD)/ring_4/peer.wasm $(S8_SCHED)/peer.wasm
	$(S8_SCHED)/drive link $(S8_SCHED) $(word 1,$(subst -, ,$*)) right $@.wasm 2> $@.err || { cat $@.err; exit 1; }
	@$(call s8_sched_peers,$@.wasm,$@.alone)
	$(S8_SCHED)/drive terms $(S8_SCHED) $(word 1,$(subst -, ,$*)) linked "$(WASMTIME)" look $@.wasm $(word 2,$(subst -, ,$*)) $(word 3,$(subst -, ,$*)) > $@.new
	test -s $@.new
	cmp $(S8_SCHED)/$*.rumor $@.new
	mv $@.new $@

# One changed value of a linked run, and the text is not the text of the merged run.
$(S8_SCHED)/linked.refused: $(S8_SCHED_IN)/trace-changed.cases $(S8_SCHED)/fixture $(S8_SCHED_LINKS)
	$(S8_SCHED)/fixture linked $< $(S8_SCHED_LINKED)
	@IFS='|' read -r trace old new rest < $<; \
	$(S8_SCHED_PUT) "$$old" "$$new" $(S8_SCHED)/$$trace.linked > $@.new || exit 1; \
	cmp $(S8_SCHED)/$$trace.rumor $@.new > $@.out; \
	test $$? -eq 1 || { echo "wrong: a changed value of $$trace.linked is accepted"; exit 1; }
	@mv $@.new $@

# The linked parts are a stored list. A part cannot go without a change of this list.
$(S8_SCHED)/linked.ok: $(S8_SCHED_IN)/linked.expected $(S8_SCHED_LINKS) Makefile
	@printf '%s\n' $(S8_SCHED_LINKED) | LC_ALL=C sort > $@.names
	@diff $@.names $< || { echo "wrong: $< needs one line for each linked part"; exit 1; }
	@echo "s8 sched: $$(wc -l < $< | tr -d ' ') linked parts"
	@touch $@

s8-sched: $(S8_SCHED_LINKS) $(S8_SCHED)/linked.refused $(S8_SCHED)/linked.ok

# Traces that a law must refuse. The good trace of the same calls passes first.
# trace-changed: TRACE|OLD|NEW|CODE|LAW, one text of a good trace is changed.
# trace-driver: TRACE|DRIVER|CODE|LAW, a wrong driver of drive.c makes the trace.
# trace-linked: TRACE|DRIVER|CODE|LAW, the same for a linked run.
# trace-cell: TRACE|CELL|CODE|LAW, the good trace against a cell of wrong-cell.cases.
S8_SCHED_TRACE_CASES := $(wildcard $(S8_SCHED_IN)/trace-*.cases)
S8_SCHED_SEEN_CASES := $(patsubst $(S8_SCHED_IN)/%.cases,$(S8_SCHED)/%.seen,$(S8_SCHED_TRACE_CASES))

$(S8_SCHED)/trace-linked.seen: $(S8_SCHED_LINKS)
$(S8_SCHED)/trace-changed.seen: $(S8_SCHED)/fixture
$(S8_SCHED)/trace-cell.seen: $(S8_SCHED)/names.ok

$(S8_SCHED_SEEN_CASES): $(S8_SCHED)/trace-%.seen: $(S8_SCHED_IN)/trace-%.cases $(S8_SCHED)/traces.ok $(S8_SCHED)/wrong.ok $(S8_SCHED_PARTS) Makefile
	@LC_ALL=C sort $< | uniq -d > $@.twice
	@test ! -s $@.twice || { echo "wrong: $< has a row two times"; cut -c 1-200 $@.twice; exit 1; }
	@all=0; bad=0; while IFS= read -r row || test -n "$$row"; do \
		all=$$((all + 1)); \
		set -f; IFS='|'; set -- $$row; unset IFS; set +f; \
		trace=$$1; file=$(S8_SCHED)/trace-$*.rumor; what="$$trace $$2"; \
		case " $(S8_SCHED_TRACES) " in *" $$trace "*) ;; *) echo "wrong: $< line $$all needs a good trace"; exit 1;; esac; \
		case "$*" in \
		changed) \
			$(S8_SCHED_PUT) "$$2" "$$3" $(S8_SCHED)/$$trace.rumor > $$file \
			|| { echo "wrong: $< line $$all does not have its old text one time"; exit 1; }; \
			shift;; \
		driver) \
			scene=$${trace%%-*}; part=$${trace#*-}; \
			$(S8_SCHED)/drive build $(S8_SCHED) $$scene "$$2" $(S8_SCHED)/trace-driver.wasm 2> $@.err \
			|| { cat $@.err; exit 1; }; \
			$(call s8_sched_trace,$$scene,$(S8_SCHED)/trace-driver.wasm,$${part%-*},$${part#*-},$$file) || exit 1;; \
		linked) \
			case " $(S8_SCHED_LINKED) " in *" $$trace "*) ;; *) echo "wrong: $< line $$all needs a good linked trace"; exit 1;; esac; \
			scene=$${trace%%-*}; part=$${trace#*-}; \
			$(S8_SCHED)/drive link $(S8_SCHED) $$scene "$$2" $(S8_SCHED)/trace-linked.wasm 2> $@.err \
			|| { cat $@.err; exit 1; }; \
			$(call s8_sched_peers,$(S8_SCHED)/trace-linked.wasm,$@.alone); \
			$(S8_SCHED)/drive terms $(S8_SCHED) $$scene linked "$(WASMTIME)" look $(S8_SCHED)/trace-linked.wasm $${part%-*} $${part#*-} > $$file \
			|| exit 1;; \
		cell) \
			test -f $(S8_SCHED)/wrong-cell/$$2/std/sched.rumor || { echo "wrong: $< line $$all needs a cell"; exit 1; }; \
			mkdir -p $(S8_SCHED)/wrong-cell/$$2/$(S8_SCHED) || exit 1; \
			file=$(S8_SCHED)/wrong-cell/$$2/$(S8_SCHED)/$$trace.rumor; \
			cp $(S8_SCHED)/$$trace.rumor $$file || exit 1;; \
		*) echo "wrong: $< has no rule"; exit 1;; \
		esac; \
		test $$# -eq 4 || { echo "wrong: $< line $$all has a wrong number of parts"; exit 1; }; \
		$(LANGC) check --json $$file > $@.json 2> $@.err; \
		if test $$? -ne 1 || test "$$($(S8_SCHED_SEEN) $@.json)" != "$$3 $$4"; then \
			bad=$$((bad + 1)); echo "wrong: $* $$what"; cut -c 1-200 $@.err; $(S8_SCHED_SEEN) $@.json; \
		fi; \
	done < $<; \
	if test $$all -eq 0 || test $$bad -ne 0; then \
		echo "s8 trace-$*: $$all cases, $$bad wrong"; exit 1; \
	fi; \
	echo $$all > $@

$(S8_SCHED)/trace-refused.ok: $(S8_SCHED_IN)/trace-refused.expected $(S8_SCHED_IN) $(S8_SCHED_SEEN_CASES) Makefile
	$(call s8_sched_counts,$(notdir $(S8_SCHED_TRACE_CASES)),seen,refused traces)

# A key cell of the mesh that stands for no value stops the tool.
$(S8_SCHED)/code.refused: $(S8_SCHED_PARTS) Makefile
	$(S8_SCHED)/drive build $(S8_SCHED) slow code $@.wasm 2> $@.err || { cat $@.err; exit 1; }
	$(S8_SCHED)/drive terms $(S8_SCHED) slow wasmtime "$(WASMTIME)" look $@.wasm 0 6 > $@.out 2> $@.err; test $$? -eq 1
	grep -q '^drive: a code that is too large$$' $@.err
	touch $@

s8-sched: $(S8_SCHED)/traces.ok $(S8_SCHED)/trace-refused.ok $(S8_SCHED)/code.refused

# Items from the store. The same build file has its imports from files, from the
# store and from both, and the IR is one text that was made by hand.
S8_STORED := $(S8_BUILD)/stored
S8_DB := $(S8_STORED)/a.db
S8_ADDED := std/graph.rumor std/peers.rumor std/coding.rumor std/entry.rumor $(S8_BUILD_IN)/stored_part.rumor
$(S8_DB): $(S8_ADDED) $(S7_STD) $(LANGC)
	mkdir -p $(S8_STORED)
	rm -f $@.new
	for file in $(S8_ADDED); do $(LANGC) --db $@.new add $$file > $@.json || exit 1; done
	mv $@.new $@
# Only an import by hash can have a different name. The text is that of `ready`.
$(S8_BUILD)/renamed.shown: $(S8_BUILD_IN)/ready.ir $(S8_BUILD)/show $(S8_BUILD_IN)/renamed.rumor $(S8_DB)
	$(LANGC) --db $(S8_DB) check --json $(S8_BUILD_IN)/renamed.rumor > $@.json
	$(S8_BUILD)/show text $(S8_BUILD_IN)/renamed.rumor 65536 $(S8_DB) > $@.new
	cmp $@.new $<
	mv $@.new $@
S8_SAME :=$(patsubst %,$(S8_STORED)/%.shown,stored-files stored-store stored-both stored-first)
$(S8_SAME): $(S8_STORED)/%.shown: $(S8_BUILD_IN)/%.rumor $(S8_BUILD_IN)/stored.ir $(S8_DB) $(S8_BUILD)/show
	$(LANGC) --db $(S8_DB) check --json $< > $@.json
	$(S8_BUILD)/show text $< 65536 $(S8_DB) > $@.new
	cmp $@.new $(S8_BUILD_IN)/stored.ir
	mv $@.new $@
$(S8_BUILD)/stored_show: $(S8_BUILD_IN)/stored_show.c $(S8_BUILD)/show
	$(TCC) $(CFLAGS) -Isrc -o $@ $(S8_BUILD_IN)/stored_show.c $(S8_LOWER_C) -lsqlite3
# The row of `mark` changes after the check: another text, or no row.
S8_NO_ROW := $(patsubst %,$(S8_STORED)/%.refused,stored-changed stored-gone)
$(S8_NO_ROW): $(S8_STORED)/%.refused: $(S8_BUILD_IN)/%.sql $(S8_BUILD_IN)/stored-row.expected $(S8_BUILD_IN)/stored-store.rumor $(S8_DB) $(S8_BUILD)/stored_show
	cp $(S8_DB) $@.db
	$(S8_BUILD)/stored_show $(S8_BUILD_IN)/stored-store.rumor $@.db mark
	$(S8_BUILD)/stored_show $(S8_BUILD_IN)/stored-store.rumor $@.db mark "$$(cat $<)" > $@.out 2> $@.new; test $$? -eq 1
	cmp $@.new $(S8_BUILD_IN)/stored-row.expected
	mv $@.new $@
# The whole store is taken away after the check, or a folder is in its place.
S8_NO_STORE := $(patsubst %,$(S8_STORED)/%.refused,stored-away stored-folder)
$(S8_STORED)/stored-away.refused: S8_HOW := -
$(S8_STORED)/stored-folder.refused: S8_HOW := /
$(S8_NO_STORE): $(S8_STORED)/%.refused: $(S8_BUILD_IN)/%.expected $(S8_BUILD_IN)/stored-store.rumor $(S8_DB) $(S8_BUILD)/stored_show
	rm -rf $@.db
	cp $(S8_DB) $@.db
	$(S8_BUILD)/stored_show $(S8_BUILD_IN)/stored-store.rumor $@.db mark '$(S8_HOW)' > $@.out 2> $@.new; test $$? -eq 1
	test ! -f $@.db
	cmp $@.new $<
	mv $@.new $@
# The IR from the files and the IR from the store are the same bytes.
$(S8_STORED)/same.ok: $(S8_STORED)/stored-files.shown $(S8_STORED)/stored-store.shown
	cmp $^
	touch $@
s8-stored: $(S8_SAME) $(S8_NO_ROW) $(S8_NO_STORE) $(S8_STORED)/same.ok
	@echo "s8 stored: ok, $(words $(S8_SAME) $(S8_NO_ROW) $(S8_NO_STORE)) files"

# One body for each form of a vector and of arithmetic, with the text by hand.
S8_FORMS := $(patsubst %,$(S8_BUILD)/%.shown,forms-table forms-concat forms-concat-both forms-concat-rows forms-concat-index forms-index forms-index-cell forms-index-nested forms-index-twice forms-index-other forms-index-let forms-index-base forms-index-row forms-index-power forms-index-concat forms-pick forms-power forms-power-one forms-scalar forms-repeat-let forms-cells forms-sums forms-number forms-zero forms-unit-select forms-unit-member forms-pair forms-pairs)
S8_FORMS += $(S8_BUILD)/forms-empty.shown
# The same for the order of calculation: section 7 of docs/IR.md, step 3.
S8_UNFOLD := $(patsubst %,$(S8_BUILD)/%.shown,unfold-arguments unfold-pair unfold-places unfold-fewer unfold-starts unfold-capture unfold-unused unfold-direct unfold-none unfold-type unfold-written \
  unfold-fun unfold-funs unfold-cells unfold-table unfold-parts unfold-order unfold-arms unfold-two unfold-index \
  unfold-level unfold-level-let unfold-level-row unfold-type-argument unfold-type-proofs unfold-type-names unfold-proof-term unfold-proof-let \
  unfold-two-sizes unfold-family unfold-chosen unfold-order-inner unfold-kept-call unfold-fun-table \
  unfold-variable unfold-variable-twice unfold-variable-pair unfold-variable-fun unfold-variable-select unfold-variable-some \
  unfold-const-users unfold-const-names unfold-const-cell unfold-const-one unfold-const-family unfold-const-later unfold-const-largest \
  unfold-const-order unfold-const-unused unfold-const-fun unfold-const-list unfold-const-place unfold-const-draw \
  unfold-two-entries unfold-two-order)
$(S8_FORMS) $(S8_UNFOLD): $(S8_BUILD)/%.shown:$(S8_BUILD_IN)/%.ir $(S8_BUILD_IN)/%.rumor $(S8_BUILD)/show std/entry.rumor $(S7_STD)
	$(S8_BUILD)/show entries $(S8_ENTRIES) text $(S8_BUILD_IN)/$*.rumor 65536 > $@.new
	cmp $@.new $<
	mv $@.new $@

# The definitions of all entries are in one list, section 7 of docs/IR.md, step 3.
$(S8_BUILD)/unfold-two-entries.shown $(S8_BUILD)/unfold-two-order.shown: S8_ENTRIES := ready,send,receive

# The control: without `receive`, the same file has one place of use and no `fun`.
$(S8_BUILD)/unfold-one-entry.shown: $(S8_BUILD_IN)/unfold-one-entry.ir $(S8_BUILD_IN)/unfold-two-entries.rumor $(S8_BUILD)/show std/entry.rumor $(S7_STD)
	$(S8_BUILD)/show entries ready,send text $(S8_BUILD_IN)/unfold-two-entries.rumor 65536 > $@.new
	cmp $@.new $<
	mv $@.new $@

# A form that is not lowered yet.
S8_NO_FORMS := $(patsubst %,$(S8_BUILD)/%.refused,forms-only forms-union forms-put forms-fold forms-member)
# A function that is left after step 3, with the full name of its definition.
S8_NO_UNFOLD := $(patsubst %,$(S8_BUILD)/%.refused,unfold-left-a unfold-left-b unfold-cap-parts)
# At the caps of a `call`: 64 objects in its arguments, 252 functions. Above them:
# unfold-cap-parts and unfold-cap-funs. The numbers are by hand.
S8_AT_CALLS := $(patsubst %,$(S8_BUILD)/%.passed,unfold-at-parts unfold-at-funs)
# The checker refuses each type and each form with a type variable in a part. So
# step 3 sees such a variable only as the whole type of a name, a `let` or a use.
S8_NO_OPEN := $(patsubst %,$(S8_BUILD)/%.unchecked,unfold-open-some unfold-open-pair unfold-open-sum unfold-open-table unfold-open-select)
$(S8_NO_OPEN): $(S8_BUILD)/%.unchecked: $(S8_BUILD_IN)/%.rumor $(S8_BUILD_IN)/%.expected $(S8_BUILD)/show $(LANGC) std/entry.rumor $(S7_STD)
	$(LANGC) check --json $< > $@.json 2> $@.err; test $$? -eq 1
	$(S8_BUILD)/show text $< 65536 > $@.out 2> $@.new; test $$? -eq 1
	cmp $@.new $(S8_BUILD_IN)/$*.expected
	mv $@.new $@
.PHONY: s8-unfold
s8-unfold: $(S8_UNFOLD) $(S8_BUILD)/unfold-one-entry.shown $(S8_NO_UNFOLD) $(S8_NO_OPEN) $(S8_AT_CALLS) $(S8_BUILD)/unfold-cap-funs.refused
	@echo "s8 unfold: ok"

$(S8_BUILD)/unfold-at-parts.rumor: $(S8_BUILD_IN)/unfold-at-parts.rumor | $(S8_BUILD)
	cp $< $@

# The four functions that use them count too, so 248 and 249 others.
$(S8_BUILD)/unfold-at-funs.rumor: S8_MANY := 248
$(S8_BUILD)/unfold-cap-funs.rumor: S8_MANY := 249
$(S8_BUILD)/unfold-at-funs.rumor $(S8_BUILD)/unfold-cap-funs.rumor: $(S8_BUILD_IN)/unfold-many.rumor Makefile | $(S8_BUILD)
	awk -v n=$(S8_MANY) '/^def f1 / { for (i = 1; i <= n; i++) { s = $$0; sub(/f1/, "f" i, s); sub(/ a 1 /, " a " i " ", s); print s }; next } / f1 a / { part++; for (i = 1; i <= n; i++) { j = part > 2 ? n + 1 - i : i; if ((j > 124) == (part == 2 || part == 3)) { s = $$0; sub(/f1/, "f" j, s); print s } }; next } { print }' $< > $@.new
	test "$$(grep -c '^def f' $@.new)" = $(S8_MANY)
	mv $@.new $@

$(S8_AT_CALLS): $(S8_BUILD)/%.passed: $(S8_BUILD)/%.rumor $(S8_BUILD_IN)/%.expected $(S8_BUILD)/show $(LANGC) std/entry.rumor $(S7_STD)
	$(LANGC) check --json $< > $@.json
	$(S8_BUILD)/show text $< 65536 > $@.ir
	printf 'fun %s\ncall %s\nstore %s\n' "$$(grep -c '^fun ' $@.ir)" "$$(grep -c '^ *call ' $@.ir)" "$$(grep -c ' := ' $@.ir)" > $@.new
	cmp $@.new $(S8_BUILD_IN)/$*.expected
	mv $@.new $@

$(S8_BUILD)/unfold-cap-funs.refused: $(S8_BUILD)/unfold-cap-funs.rumor $(S8_BUILD_IN)/unfold-cap-funs.expected $(S8_BUILD)/show $(LANGC) std/entry.rumor $(S7_STD)
	$(LANGC) check --json $< > $@.json
	$(S8_BUILD)/show text $< 65536 > $@.out 2> $@.new; test $$? -eq 1
	cmp $@.new $(S8_BUILD_IN)/unfold-cap-funs.expected
	mv $@.new $@

$(S8_NO_FORMS) $(S8_NO_UNFOLD): $(S8_BUILD)/%.refused:$(S8_BUILD_IN)/%.rumor $(S8_BUILD_IN)/%.expected $(S8_BUILD)/show $(LANGC) std/entry.rumor $(S7_STD)
	$(LANGC) check --json $< > $@.json
	$(S8_BUILD)/show text $< 65536 > $@.out 2> $@.new; test $$? -eq 1
	cmp $@.new $(S8_BUILD_IN)/$*.expected
	mv $@.new $@

# One cell more than forms-at-reads in the indexes of one statement: x.
$(S8_BUILD)/forms-cap-reads.refused: $(S8_BUILD_IN)/forms-at-reads.rumor $(S8_BUILD_IN)/forms-cap-reads.expected $(S8_BUILD)/show $(LANGC) std/entry.rumor $(S7_STD)
	sed 's/(nth (nth (nth (nth t q1) q2) q3) q4)/(times Field & (nth (nth (nth (nth t x) 0) 0) 0))/' $< > $@.rumor
	test "$$(diff $@.rumor $< | grep -c '^<')" = 1
	$(LANGC) check --json $@.rumor > $@.json
	$(S8_BUILD)/show text $@.rumor 65536 > $@.out 2> $@.new; test $$? -eq 1
	cmp $@.new $(S8_BUILD_IN)/forms-cap-reads.expected
	mv $@.new $@

# Only the two entries together have as many cells in all indexes as the cap.
S8_ENTRIES := ready
$(S8_BUILD)/forms-at-cells.passed $(S8_BUILD)/forms-cap-cells.refused: S8_ENTRIES := ready,receive

# One cell more than forms-at-cells in all indexes: x.
$(S8_BUILD)/forms-cap-cells.refused: $(S8_BUILD_IN)/forms-at-cells.rumor $(S8_BUILD_IN)/forms-cap-cells.expected $(S8_BUILD)/show $(LANGC) std/entry.rumor $(S7_STD)
	sed 's/(g10 4 t x)/(times Field &(nth (nth (nth (nth t x) 0) 0) 0))/' $< > $@.rumor
	test "$$(diff $@.rumor $< | grep -c '^<')" = 1
	$(LANGC) check --json $@.rumor > $@.json
	$(S8_BUILD)/show entries $(S8_ENTRIES) text $@.rumor 65536 > $@.out 2> $@.new; test $$? -eq 1
	cmp $@.new $(S8_BUILD_IN)/forms-cap-cells.expected
	mv $@.new $@

# At a cap, or at a smaller limit of the checker: a row of 4096, a select with
# 64 arms, 64 cells in the indexes of one statement. The checker refuses larger
# rows and larger selects. forms-at-cells has 32768 in all indexes, the cap, in its
# two entries. The numbers of `let` and of `if` are by hand.
S8_AT_CAP := $(patsubst %,$(S8_BUILD)/%.passed,forms-at-reads forms-at-arms forms-at-length forms-at-cells)
$(S8_AT_CAP): $(S8_BUILD)/%.passed: $(S8_BUILD_IN)/%.rumor $(S8_BUILD_IN)/%.expected $(S8_BUILD)/show $(LANGC) std/entry.rumor $(S7_STD)
	$(LANGC) check --json $< > $@.json
	$(S8_BUILD)/show entries $(S8_ENTRIES) text $< 65536 > $@.ir
	printf 'let %s\nif %s\n' "$$(grep -c '^ *let ' $@.ir)" "$$(grep -c '^ *if ' $@.ir)" > $@.new
	cmp $@.new $(S8_BUILD_IN)/$*.expected
	mv $@.new $@

# The numbers 0, 1 and 256 in each pair, for the sum, the scale and the negative.
# The same numbers for is_zero. Equal and unequal edges for same_number.
# The laws in the .rumor files give the wanted numbers.
S8_VALUES := $(S8_BUILD)/forms-values $(S8_BUILD)/forms-zero $(S8_BUILD)/forms-same
$(S8_VALUES:%=%.wasm): $(S8_BUILD)/%.wasm: $(S8_BUILD_IN)/%.rumor $(S8_BUILD)/show $(LANGC) $(S7_STD) std/entry.rumor
	$(LANGC) check --json $< > $@.json
	$(S8_BUILD)/show wasm $< 65536 $@.new
	mv $@.new $@

# `blank`, the map without items, is 0 in each cell. In blank-arm it is an arm of a
# `select`, in blank-mesh the whole mesh, in blank-argument an argument. The laws are in
# the build files, `langc build` accepts them, and the engines run the one entry `send`.
S8_BLANK := $(S8_BUILD)/blank-arm $(S8_BUILD)/blank-mesh $(S8_BUILD)/blank-argument
$(S8_BLANK:%=%.wasm): $(S8_BUILD)/%.wasm: $(S8_BUILD_IN)/%.rumor $(S8_BUILD)/show $(LANGC) $(S7_STD) std/entry.rumor
	$(LANGC) check --json $< > $@.json
	rm -rf $(S8_BUILD)/$*
	$(LANGC) build --memory 65536 $< $(S8_BUILD)/$* > $@.lines
	$(S8_BUILD)/show entries send wasm $< 65536 $@.new
	mv $@.new $@

$(S8_VALUES:%=%.merged) $(S8_BLANK:%=%.merged): $(S8_BUILD)/%.merged: $(S8_BUILD)/%.wasm $(S8_BUILD_IN)/%.calls $(S8_BUILD)/merge $(S8_BUILD)/engines
	$(S8_BUILD)/merge $< $(S8_BUILD_IN)/$*.calls $@.new
	$(S8_BUILD)/engines $@.new $(S8_BUILD_IN)/$*.calls "$(WASMTIME)" "$(WASM_INTERP)"
	mv $@.new $@

s8-forms: $(S8_FORMS) $(S8_NO_FORMS) $(S8_BUILD)/forms-cap-reads.refused $(S8_BUILD)/forms-cap-cells.refused $(S8_AT_CAP) $(S8_VALUES:%=%.merged) $(S8_BLANK:%=%.merged)
	@echo "s8 forms: ok"

# Strings in the store. A # in a string is not a use of a definition. The rules
# use s4_add_all, s4_want, s4_state and s4_update.
S5_STORE := $(S5)/strings/store
S5_STORE_IN := test/s5/strings/store

strings-store: $(patsubst %,$(S5_STORE)/%.ok,hash same update)

$(S5_STORE):
	mkdir -p $@

# hash.sql has the hashed bytes, so the expected hashes do not come from langc.
$(S5_STORE)/hash.ok: $(wildcard $(S5_STORE_IN)/hash.*) test/s4/update/tables.sql $(LANGC) Makefile | $(S5_STORE)
	rm -f $@.want
	cat test/s4/update/tables.sql $(S5_STORE_IN)/hash.sql | sqlite3 -bail $@.want
	sqlite3 -bail $@.want "SELECT hash||' '||type_hash||' '||name FROM file JOIN made USING(key) ORDER BY line" > $@.sums
	cmp $@.sums $(S5_STORE_IN)/hash.hashes
	$(LANGC) hash $(S5_STORE_IN)/hash.rumor > $@.out
	cmp $@.out $(S5_STORE_IN)/hash.hashes
	$(LANGC) fmt $(S5_STORE_IN)/hash.rumor > $@.once
	$(LANGC) hash $@.once > $@.again
	cmp $@.again $(S5_STORE_IN)/hash.hashes
	touch $@

# The five tables after the adds, after an export to a new store, and after a
# second add to the first store. That add compares the old dependencies.
$(S5_STORE)/same.ok: $(wildcard $(S5_STORE_IN)/same.* $(S5_STORE_IN)/same/*.rumor test/s4/update/*.sql) $(LANGC) Makefile | $(S5_STORE)
	rm -rf $@.db $@.dir $@.again $@.want
	cat test/s4/update/tables.sql $(S5_STORE_IN)/same.sql | sqlite3 -bail $@.want
	$(call s4_add_all,$@.db,$(patsubst %,$(S5_STORE_IN)/same/%.rumor,text user))
	$(call s4_state,0)
	$(LANGC) --db $@.db export $@.dir > $@.json 2> $@.err
	cmp $@.json $(S5_STORE_IN)/same.expected
	test ! -s $@.err
	diff -r $@.dir $(S5_STORE_IN)/same
	for i in $@.dir/*.rumor; do $(LANGC) fmt --check $$i || exit 1; done
	$(call s4_add_all,$@.again,$(patsubst %,$@.dir/%.rumor,text user))
	sqlite3 -bail $@.again < test/s4/update/state.sql | cmp - $@.rows
	$(call s4_add_all,$@.db,$(patsubst %,$(S5_STORE_IN)/same/%.rumor,text user))
	$(call s4_state,0)
	$(s4_passed)
	touch $@

# One byte of a string changes. The second run of the update changes nothing.
$(S5_STORE)/update.ok: $(wildcard $(S5_STORE_IN)/update/*.sql $(S5_STORE_IN)/update/*/*.rumor test/s4/update/*.sql) $(LANGC) Makefile | $(S5_STORE)
	$(call s4_want,$(S5_STORE_IN)/update)
	$(call s4_add_all,$@.db,$(patsubst %,$(S5_STORE_IN)/update/old/%.rumor,base caller))
	$(call s4_state,0)
	$(call s4_update,$(S5_STORE_IN)/update,1,0)
	$(call s4_state,1)
	sqlite3 $@.db .dump > $@.before
	$(call s4_update,$(S5_STORE_IN)/update,2,0)
	sqlite3 $@.db .dump | cmp $@.before -
	$(s4_passed)
	touch $@

$(S5):
	mkdir -p $(S5)

$(S5_FORMS): $(S5)/term-%.form: $(S5_TERM)/%.rumor $(S5_TERM)/%.fmt $(LANGC) Makefile | $(S5)
	$(LANGC) fmt $< > $@.once
	cmp $@.once $(S5_TERM)/$*.fmt
	$(LANGC) fmt $@.once > $@.twice
	cmp $@.once $@.twice
	$(LANGC) fmt --check $@.once
	touch $@

s5-quot: $(S5_QUOT_VALID) $(S5_QUOT_REFUSED) $(S5_IMPORT_VALID) $(S5)/family.hashes
	@echo "s5 quot: ok"

# The formatted text is checked again beside the files that it imports.
$(S5_IMPORT_VALID): $(S5)/import-%.valid: $(S5_IMPORT)/%.rumor $(S5_IMPORT)/%.expected $(wildcard $(S5_IMPORT)/*.rumor) $(LANGC) Makefile | $(S5)
	$(LANGC) check --json $< > $@.json 2> $@.err
	cmp $@.json $(S5_IMPORT)/$*.expected
	test ! -s $@.err
	rm -rf $@.dir
	mkdir -p $@.dir
	cp $(S5_IMPORT)/*.rumor $@.dir
	$(LANGC) fmt $< > $@.dir/$*.rumor
	$(LANGC) check --json $@.dir/$*.rumor > $@.again
	cmp $@.again $(S5_IMPORT)/$*.expected
	$(LANGC) fmt $@.dir/$*.rumor > $@.twice
	cmp $@.dir/$*.rumor $@.twice
	touch $@

# size-hash.sql has the hashed bytes of the size families, so the expected
# hashes do not come from langc.
$(S5)/family.hashes: $(S5_QUOT)/size-hash.rumor $(S5_QUOT)/size-hash.sql $(S5_QUOT)/size-hash.hashes $(LANGC) Makefile | $(S5)
	sqlite3 -bail :memory: < $(S5_QUOT)/size-hash.sql > $@.sums
	cmp $@.sums $(S5_QUOT)/size-hash.hashes
	$(LANGC) hash $< > $@.out
	cmp $@.out $(S5_QUOT)/size-hash.hashes
	$(LANGC) fmt $< > $@.once
	$(LANGC) hash $@.once > $@.again
	cmp $@.again $(S5_QUOT)/size-hash.hashes
	touch $@

s5-packet: $(S5)/packet.module $(S5_PACKET_VALID) $(S5_PACKET_REFUSED)
	@echo "s5 packet: ok"

$(S5)/packet.module: std/packet.rumor $(S5_PACKET)/module.expected $(LANGC) Makefile | $(S5)
	$(LANGC) check --json $< > $@.json 2> $@.err
	cmp $@.json $(S5_PACKET)/module.expected
	test ! -s $@.err
	$(LANGC) fmt $< > $@.once
	$(LANGC) fmt $@.once > $@.twice
	cmp $@.once $@.twice
	touch $@

$(S5_PACKET_VALID): $(S5)/packet-%.valid: $(S5_PACKET)/%.rumor $(S5_PACKET)/%.expected std/packet.rumor $(LANGC) Makefile | $(S5)
	$(LANGC) check --json $< > $@.json 2> $@.err
	cmp $@.json $(S5_PACKET)/$*.expected
	test ! -s $@.err
	$(LANGC) fmt $< > $@.once
	$(LANGC) fmt $@.once > $@.twice
	cmp $@.once $@.twice
	touch $@

$(S5_PACKET_REFUSED): $(S5)/packet-%.refused: $(S5_PACKET)/%.rumor $(S5_PACKET)/%.expected $(S5_PACKET)/%.stderr std/packet.rumor $(LANGC) Makefile | $(S5)
	$(LANGC) check --json $< > $@.json 2> $@.err; test $$? -eq 1
	cmp $@.json $(S5_PACKET)/$*.expected
	cmp $@.err $(S5_PACKET)/$*.stderr
	touch $@

# The updates with families. A case has the files of its store in the order of
# add, its new file, and the files that give the same names with add alone. A
# refused case does not have the last list.
S5_MOVE := $(S5_FAMILY)/update
S5_OLD_value := f a
S5_NEW_value := new/f
S5_ADD_value := new/f a
S5_OLD_chain := k g
S5_NEW_chain := new/k
S5_ADD_chain := new/k g
S5_OLD_above := plain above
S5_NEW_above := new/plain
S5_ADD_above := new/plain above
S5_OLD_both := f a
S5_NEW_both := both/f
S5_ADD_both := new/f a
S5_OLD_to-item := h r
S5_NEW_to-item := item/h
S5_ADD_to-item := item/h r
S5_OLD_to-family := item/h r
S5_NEW_to-family := h
S5_ADD_to-family := h r
S5_OLD_fewer := two/h s
S5_NEW_fewer := one/h
S5_ADD_fewer := one/h s
S5_OLD_more := one/h s
S5_NEW_more := two/h
S5_ADD_more := two/h s
S5_OLD_size := f w
S5_NEW_size := new/f
S5_OLD_law := f lf
S5_NEW_law := new/f
S5_OLD_chain-law := k g lc
S5_NEW_chain-law := new/k
S5_OLD_both-law := f p lf
S5_NEW_both-law := both-law/f
S5_OLD_args := f a
S5_NEW_args := args/f
S5_OLD_item := f a
S5_NEW_item := item/f
S5_OLD_sized := item/f q
S5_NEW_sized := new/f
S5_OLD_no-function := two/h s
S5_NEW_no-function := h
S5_OLD_contract-law := c
S5_NEW_contract-law := law/c
S5_OLD_contract-def := c
S5_NEW_contract-def := def/c
S5_OLD_contract-below := f ck
S5_NEW_contract-below := new/f
S5_MOVED := $(patsubst %,$(S5)/family-move-%.ok,value chain above both to-item to-family fewer more)
S5_UNMOVED := $(patsubst %,$(S5)/family-move-%.no,size law chain-law both-law args item sized no-function contract-law contract-def contract-below)
S5_MOVE_FILES := $(wildcard $(S5_MOVE)/*.rumor $(S5_MOVE)/*/*.rumor $(S5_MOVE)/*.sql)

s5-family: $(S5)/family-depth.ok $(S5)/family.sums $(S5)/family.db $(S5)/family-user.ok $(S5_MOVED) $(S5_UNMOVED) $(S5)/family-move-limit.no $(S5)/family-ask.ok $(S5)/family-ask-text.no $(S5)/family-ask-type.no $(S5_FAMILY_VALID) $(S5_FAMILY_REFUSED)
	@echo "s5 family: ok"

$(S5)/family-depth.ok: $(S5_FAMILY)/depth.c $(SOURCES) $(HEADERS) Makefile | $(S5)
	$(TCC) $(CFLAGS) -Isrc -o $(S5)/family-depth $< $(filter-out src/main.c,$(SOURCES)) -lsqlite3
	$(RM) $@.db
	$(S5)/family-depth $@.db
	touch $@

# hashes.sql has the hashed bytes, so the expected rows do not come from langc.
$(S5)/family.sums: $(S5_FAMILY)/hashes.sql $(S5_FAMILY)/hashes.sums Makefile | $(S5)
	sqlite3 -bail :memory: < $< > $@.new
	cmp $@.new $(S5_FAMILY)/hashes.sums
	mv $@.new $@

# The arguments are the store and the file with all its rows.
define s5_family_rows
sqlite3 -bail $(1) < test/s4/update/state.sql > $@.rows
cmp $@.rows $(2)
endef

# The rows after the adds, and after a second add that changes nothing.
$(S5)/family.db: $(S5_FAMILY)/never.rumor $(S5_FAMILY)/stored.rumor $(S5_FAMILY)/store.rows test/s4/update/state.sql $(LANGC) Makefile | $(S5)
	rm -f $@ $@.new
	$(call s4_add_all,$@.new,$(S5_FAMILY)/never.rumor $(S5_FAMILY)/stored.rumor)
	$(call s5_family_rows,$@.new,$(S5_FAMILY)/store.rows)
	$(call s4_add_all,$@.new,$(S5_FAMILY)/never.rumor $(S5_FAMILY)/stored.rumor)
	$(call s5_family_rows,$@.new,$(S5_FAMILY)/store.rows)
	mv $@.new $@

# The cases with pair in the name have a store with two families of one file.
$(S5)/family-pair.db: $(S5_FAMILY)/pair.rumor $(LANGC) Makefile | $(S5)
	rm -f $@ $@.new
	$(call s4_add_all,$@.new,$<)
	mv $@.new $@

# The argument is the name of the case.
define s5_family_store
cp $(S5)/family$(if $(filter pair-%,$(1)),-pair).db $@.db
$(if $(wildcard $(S5_FAMILY)/$(1).sql),sqlite3 -bail $@.db < $(S5_FAMILY)/$(1).sql)
endef

$(S5_FAMILY_VALID): $(S5)/family-%.valid: $(S5_FAMILY)/%.rumor $(S5_FAMILY)/%.expected $(wildcard $(S5_FAMILY)/*.sql) $(S5)/family.db $(S5)/family-pair.db $(LANGC) Makefile | $(S5)
	$(call s5_family_store,$*)
	$(LANGC) --db $@.db check --json $< > $@.json 2> $@.err
	cmp $@.json $(S5_FAMILY)/$*.expected
	test ! -s $@.err
	touch $@

$(S5_FAMILY_REFUSED): $(S5)/family-%.refused: $(S5_FAMILY)/%.rumor $(S5_FAMILY)/%.expected $(S5_FAMILY)/%.stderr $(wildcard $(S5_FAMILY)/*.sql) $(S5)/family.db $(S5)/family-pair.db $(LANGC) Makefile | $(S5)
	$(call s5_family_store,$*)
	$(LANGC) --db $@.db check --json $< > $@.json 2> $@.err; test $$? -eq 1
	cmp $@.json $(S5_FAMILY)/$*.expected
	cmp $@.err $(S5_FAMILY)/$*.stderr
	touch $@

# A file that uses a stored family goes into the store.
$(S5)/family-user.ok: $(S5_FAMILY)/user.rumor $(S5_FAMILY)/user.rows $(S5)/family.db test/s4/update/state.sql $(LANGC) Makefile | $(S5)
	cp $(S5)/family.db $@.db
	$(call s4_add_all,$@.db,$<)
	$(call s5_family_rows,$@.db,$(S5_FAMILY)/user.rows)
	touch $@

# The argument is a list of files of the updates, without the folder and the end.
s5_move = $(patsubst %,$(S5_MOVE)/%.rumor,$(1))

# The argument is the name of the case. The line in $@.json must be the wanted
# one.
define s5_answer
sqlite3 -bail :memory: "CREATE TABLE answer(name,j); INSERT INTO answer VALUES('$(1)',CAST(readfile('$@.json') AS TEXT))" '.read $(S5_MOVE)/cases.sql' > $@.wrong
test ! -s $@.wrong || { cat $@.wrong; exit 1; }
endef

# The names after the update are those of a store that add alone makes. The same
# update again changes no row. The exported files give the same names again.
$(S5_MOVED): $(S5)/family-move-%.ok: $(S5_MOVE_FILES) test/s4/update/state.sql $(LANGC) Makefile | $(S5)
	rm -rf $@.db $@.add $@.again $@.out
	$(call s4_add_all,$@.db,$(call s5_move,$(S5_OLD_$*)))
	$(LANGC) --db $@.db update $(call s5_move,$(S5_NEW_$*)) > $@.json 2> $@.err; $(call s5_answer,$*)
	test ! -s $@.err
	sqlite3 -bail $@.db < $(S5_MOVE)/names.sql > $@.names
	$(call s4_add_all,$@.add,$(call s5_move,$(S5_ADD_$*)))
	sqlite3 -bail $@.add < $(S5_MOVE)/names.sql > $@.add.names
	cmp $@.names $@.add.names
	sqlite3 -bail $@.db < test/s4/update/state.sql > $@.before
	$(LANGC) --db $@.db update $(call s5_move,$(S5_NEW_$*)) > $@.json
	$(call s5_family_rows,$@.db,$@.before)
	$(LANGC) --db $@.db export $@.out > $@.json
	$(call s4_add_all,$@.again,$(patsubst %,$@.out/%.rumor,$(notdir $(S5_ADD_$*))))
	sqlite3 -bail $@.again < $(S5_MOVE)/names.sql > $@.again.names
	cmp $@.names $@.again.names
	touch $@

# A refused update leaves each byte of the store.
$(S5_UNMOVED): $(S5)/family-move-%.no: $(S5_MOVE_FILES) $(LANGC) Makefile | $(S5)
	rm -f $@.db
	$(call s4_add_all,$@.db,$(call s5_move,$(S5_OLD_$*)))
	cp $@.db $@.copy
	$(LANGC) --db $@.db update $(call s5_move,$(S5_NEW_$*)) > $@.json 2> $@.err; test $$? -eq 1
	$(call s5_answer,$*)
	cmp $@.db $@.copy
	touch $@

# Two files use one family at 600 sizes each. Each add is below the limit of
# 1024 checks. The update of the family checks both files, so it is above it.
$(S5)/family-move-limit.no: $(S5_MOVE_FILES) $(LANGC) Makefile | $(S5)
	rm -rf $@.db $@.dir
	mkdir $@.dir
	for from in 3 603; do sqlite3 -bail :memory: "SELECT 'import f'; WITH RECURSIVE i(n) AS (VALUES($$from) UNION ALL SELECT n+1 FROM i WHERE n<$$from+599) SELECT 'def p'||n||' : Fin '||n||' := F '||n FROM i" > $@.dir/from$$from.rumor || exit 1; done
	$(call s4_add_all,$@.db,$(call s5_move,f) $@.dir/from3.rumor $@.dir/from603.rumor)
	cp $@.db $@.copy
	$(LANGC) --db $@.db update $(call s5_move,new/f) > $@.json 2> $@.err; test $$? -eq 1
	test "$$(cut -d: -f2 $@.err)" = ' FAMILY_LIMIT'
	cmp $@.db $@.copy
	touch $@

# items.sql has the rows, the questions and the answers, so none of them comes
# from langc.
S5_ASK := $(S5_FAMILY)/query
$(S5)/family-ask.db: $(S5_ASK)/base.rumor $(S5_ASK)/caller.rumor $(S5_ASK)/items.sql $(LANGC) Makefile | $(S5)
	rm -f $@ $@.new
	$(call s4_add_all,$@.new,$(S5_ASK)/base.rumor $(S5_ASK)/caller.rumor)
	sqlite3 -bail :memory: '.read $(S5_ASK)/items.sql' 'SELECT line FROM stored' > $@.want
	sqlite3 -bail $@.new "SELECT hash||' '||type_hash||' '||module||'.'||name FROM names JOIN definitions USING(hash) ORDER BY id" > $@.rows
	cmp $@.rows $@.want
	mv $@.new $@

# Each form of query with a family as the item or as a row of the answer.
$(S5)/family-ask.ok: $(S5)/family-ask.db $(S5_ASK)/items.sql $(LANGC) Makefile | $(S5)
	sqlite3 -bail :memory: '.read $(S5_ASK)/items.sql' 'SELECT line FROM question' > $@.asked
	sqlite3 -bail :memory: '.read $(S5_ASK)/items.sql' 'SELECT line FROM answer' > $@.want
	rm -f $@.got
	bad=0; while read -r form item; do $(LANGC) --db $< query $$form $$item >> $@.got || bad=1; done < $@.asked; test $$bad -eq 0
	cmp $@.got $@.want
	touch $@

# A row of a family with a wrong text or a wrong type hash stops each query that
# reads it.
$(S5)/family-ask-text.no $(S5)/family-ask-type.no: $(S5)/family-ask-%.no: $(S5_ASK)/%.sql $(S5_ASK)/items.sql $(S5)/family-ask.db $(LANGC) Makefile | $(S5)
	cp $(S5)/family-ask.db $@.db
	sqlite3 -bail $@.db < $<
	sqlite3 -bail :memory: '.read $(S5_ASK)/items.sql' "SELECT line FROM question JOIN reader USING(id) WHERE '$*' LIKE damage ORDER BY id" > $@.asked
	rm -f $@.err
	bad=0; while read -r form item; do $(LANGC) --db $@.db query $$form $$item > $@.json 2>> $@.err; test $$? -eq 1 || bad=1; done < $@.asked; test $$bad -eq 0
	test "$$(cut -d: -f2 $@.err | sort -u)" = ' STORE_INVALID'
	touch $@

$(S5_VALID): $(S5)/term-%.valid: $(S5_TERM)/%.rumor $(S5_TERM)/%.expected $(LANGC) Makefile | $(S5)
$(S5_QUOT_VALID): $(S5)/quot-%.valid: $(S5_QUOT)/%.rumor $(S5_QUOT)/%.expected $(LANGC) Makefile | $(S5)
$(S5_VALID) $(S5_QUOT_VALID):
	$(LANGC) check --json $< > $@.json 2> $@.err
	cmp $@.json $(basename $<).expected
	test ! -s $@.err
	$(LANGC) fmt $< > $@.once
	$(LANGC) fmt $@.once > $@.twice
	cmp $@.once $@.twice
	$(LANGC) check --json $@.once > $@.again
	cmp $@.again $(basename $<).expected
	touch $@

$(filter-out $(S5_ITEM),$(S5_REFUSED)): $(S5)/term-%.refused: $(S5_TERM)/%.rumor $(S5_TERM)/%.expected $(S5_TERM)/%.stderr $(LANGC) Makefile | $(S5)
$(S5_ITEM): $(S5)/term-%.refused: $(S5_TERM)/%.rumor $(S5_TERM)/%.expected $(S5_TERM)/%.stderr $(ITEM_LANGC) Makefile | $(S5)
$(S5_QUOT_REFUSED): $(S5)/quot-%.refused: $(S5_QUOT)/%.rumor $(S5_QUOT)/%.expected $(S5_QUOT)/%.stderr $(LANGC) Makefile | $(S5)
$(S5_REFUSED) $(S5_QUOT_REFUSED):
	$(CHECKER) check --json $< > $@.json 2> $@.err; test $$? -eq 1
	cmp $@.json $(basename $<).expected
	cmp $@.err $(basename $<).stderr
	$(s2_same)

clean:
	rm -rf $(BUILD)
