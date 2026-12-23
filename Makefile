TCC ?= tcc
CFLAGS ?= -Wall -Werror
BUILD := build
LANGC := $(BUILD)/langc
SOURCES := src/main.c src/lex.c src/parse.c src/print.c src/kernel.c src/eval.c src/path.c src/compose.c src/finite.c src/count.c src/data.c src/monoid.c src/table.c src/set.c src/sha3.c src/identity.c src/load.c src/import.c src/stored.c src/store.c
HEADERS := src/syntax.h src/kernel.h src/finite.h src/sha3.h src/identity.h src/load.h src/store.h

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
S4_CHAIN := $(wildcard test/s4/import/chain-*.rumor)
S4_CHECKS := $(addprefix $(S4)/,scopes.ok replaced.ok repeated.ok relative.ok lifetime.ok store-reuse.ok stored.ok)
S4_BROKEN := $(addprefix $(S4)/,history.broken current.broken missing.broken extra.broken)
S4_STORES := $(addprefix $(S4)/,store-grow.ok store-fresh.ok store-names.ok store-damaged.ok store-integrity.ok store-scope.ok store-forms.ok store-hot.ok store-byte.ok cut-add.ok) $(S4_BROKEN)
S4_CHANGED := $(patsubst test/s4/changed/%.sql,$(S4)/%.changed,$(wildcard test/s4/changed/*.sql))
S4_KEPT := $(patsubst test/s4/kept/%.sql,$(S4)/%.kept,$(wildcard test/s4/kept/*.sql))
S4_STORES += $(S4_CHANGED) $(S4_KEPT)

# A second checker has a small total of fuel. It is above ITEM_FUEL and the
# items of conversion-fuel, so that one item can still use its own limit. In
# units, the head costs 314, a law of burn 2807 and an import 8192.
TOTAL := 69085
S4_TOTALS := $(patsubst test/s4/total/%.expected,$(S4)/total-%.ok,$(wildcard test/s4/total/*.expected))
burn = seq -f 'law $(1)%g : Path Bin (combine four) plus := refl' $(2)
distinct = for i in $$(seq $(1)); do echo "law s$$i : Path (Fin $$i -> Bin) (fun (z : Fin $$i) => combine four) (fun (z : Fin $$i) => plus) := refl"; done

.PHONY: build check s0 s1 s2 s3 s4 clean

build: $(LANGC)

$(LANGC): $(SOURCES) $(HEADERS)
	mkdir -p $(BUILD)
	$(TCC) $(CFLAGS) -o $(LANGC) $(SOURCES) -lsqlite3

check: s0 s1 s2 s3 s4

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
$(LANGC) check --json $< > $@.json 2> $@.err; test $$? -eq 1
cmp $@.json test/s2/$*.expected
cmp $@.err test/s2/$*.stderr
endef

# The canonical text gets the same code and message. Its positions can change.
define s2_same
$(LANGC) fmt $< > $@.once
$(LANGC) check --json $@.once > $@.again 2> $@.why; test $$? -eq 1
cut -d: -f1,2,5- $@.err > $@.want
cut -d: -f1,2,5- $@.why > $@.got
cmp $@.got $@.want
touch $@
endef

$(S2_REFUSED): $(S2)/%.refused: test/s2/%.rumor test/s2/%.expected test/s2/%.stderr $(LANGC) Makefile | $(S2)
	$(s2_refusal)
	$(s2_same)

$(S2_OVER): $(S2)/%.refused: $(S2)/%.input test/s2/%.expected test/s2/%.stderr $(LANGC) Makefile
	$(s2_refusal)
	$(s2_same)

# Each run takes about 4100 cells. The file has 524288 cells, so 126 runs
# fit and run 127 does not.
$(S2)/arena-full.input: test/s2/arena.rumor Makefile | $(S2)
	{ cat $<; seq -f 'def run%g : I := step 0' 126; } > $@

$(S2)/arena-over.input: test/s2/arena.rumor Makefile | $(S2)
	{ cat $<; seq -f 'def run%g : I := step 0' 127; } > $@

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

s4: $(S4_HASHED) $(S4_VALID) $(S4_REFUSED) $(S4_LINKED) $(S4)/sha3.ok $(S4)/refused.ok $(S4)/stderr.ok $(S4)/bare.ok $(S4)/names-full.valid $(S4_CHECKS) $(S4_STORES) $(S4_MORE) from $(S4_TOTALS) $(S4)/item.ok $(S4)/again.ok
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

$(S4)/stderr: test/s4/stderr.c $(SOURCES) $(HEADERS) Makefile | $(S4)
	$(TCC) $(CFLAGS) -Isrc -o $@ $< $(filter-out src/main.c,$(SOURCES)) -lsqlite3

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

# Count only the allocations of the imports. The file store.c makes the texts
# and names that stored.c frees, so all three files must use the same calls.
S4_COUNTED := $(addprefix $(S4)/,import.o stored.o store.o)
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
	touch $@

# An add to a store that is cut in the middle leaves the file as it is.
$(S4)/cut-add.ok: $(S4)/more.db
	head -c $$(($$(wc -c < $(S4)/more.db) / 2)) $(S4)/more.db > $@.db
	cp $@.db $@.copy
	$(call s4_no_add,$@.db,test/s4/more/lib/forms.rumor,invalid,1)
	cmp $@.db $@.copy
	touch $@

# A declaration can hide a built-in only for the items that follow it.
$(S4)/store-scope.ok:
	rm -f $@.db
	$(call s4_add,$@.db,test/s4/store/scope.rumor,first)
	$(call s4_rows,$@.db,scope)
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
	touch $@

$(S4)/small: $(SOURCES) $(HEADERS) Makefile | $(S4)
	$(TCC) $(CFLAGS) -DTOTAL_FUEL=$(TOTAL) -o $@ $(SOURCES) -lsqlite3

# 24 laws fit in the total and 25 do not. The files half and together have 12
# laws each and fit alone, but together imports half.
$(S4)/total.made: test/s4/total/head.rumor Makefile | $(S4)
	mkdir -p $(S4)/total/lib
	{ cat $<; $(call burn,burn,24); } > $(S4)/total/alone.rumor
	{ cat $<; $(call burn,burn,25); } > $(S4)/total/over.rumor
	cp $(S4)/total/over.rumor $(S4)/total/lib/over.rumor
	echo 'import "lib/over.rumor"' > $(S4)/total/import.rumor
	{ cat $<; $(call burn,half,12); } > $(S4)/total/half.rumor
	{ echo 'import "half.rumor" (half1)'; cat $<; $(call burn,root,12); } > $(S4)/total/together.rumor
	echo 'import few' > $(S4)/total/stored.rumor
	echo 'import many' > $(S4)/total/stored-over.rumor
	printf 'import few\nimport rest\n' > $(S4)/total/stored-together.rumor
	for i in $$(seq 8); do echo 'import tiny'; done > $(S4)/total/opens.rumor
	for i in $$(seq 9); do echo 'import tiny'; done > $(S4)/total/opens-over.rumor
	touch $@

# The same for stored items. Equal laws are one stored item, so each law here
# is different. It costs a little more than a law of burn. The module many
# does not fit. The modules few and rest fit alone, but not together. Eight
# imports of the module tiny fit and nine do not.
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
	$(TCC) $(CFLAGS) -Isrc -DTOTAL_FUEL=$(TOTAL) -o $@ $< $(S4_COUNTED) $(S4_SOURCES) -lsqlite3

$(S4)/again.ok: $(S4)/imports-small $(S4)/total.made
	$< $(S4) again
	touch $@

clean:
	rm -rf $(BUILD)
