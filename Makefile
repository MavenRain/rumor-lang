TCC ?= tcc
CFLAGS ?= -Wall -Werror
BUILD := build
LANGC := $(BUILD)/langc
SOURCES := src/main.c src/lex.c src/parse.c src/print.c src/kernel.c src/eval.c src/path.c src/compose.c src/finite.c src/count.c src/data.c src/monoid.c src/table.c src/set.c
HEADERS := src/syntax.h src/kernel.h src/finite.h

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

.PHONY: build check s0 s1 s2 s3 clean

build: $(LANGC)

$(LANGC): $(SOURCES) $(HEADERS)
	mkdir -p $(BUILD)
	$(TCC) $(CFLAGS) -o $(LANGC) $(SOURCES)

check: s0 s1 s2 s3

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
	$(LANGC) check --json $< > $@.json 2> $@.err; test $$? -eq $(STATUS)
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
	$(TCC) $(CFLAGS) -Isrc -o $(S2)/recheck $< $(filter-out src/main.c,$(SOURCES))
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

clean:
	rm -rf $(BUILD)
