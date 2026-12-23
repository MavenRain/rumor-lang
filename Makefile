TCC ?= tcc
CFLAGS ?= -Wall -Werror
BUILD := build
LANGC := $(BUILD)/langc
SOURCES := src/main.c src/lex.c src/parse.c src/print.c
HEADERS := src/syntax.h

S1 := $(BUILD)/s1
S1_FORMS := $(patsubst test/s1/%.rumor,$(S1)/%.form,$(wildcard test/s1/*.rumor))
S1_FAULTS := $(patsubst test/s1/%.bad,$(S1)/%.refusal,$(wildcard test/s1/*.bad))
S1_LIMITS := $(patsubst %,$(S1)/%.refusal,depth name size arena)
STATUS := 1

.PHONY: build check s0 s1 clean

build: $(LANGC)

$(LANGC): $(SOURCES) $(HEADERS)
	mkdir -p $(BUILD)
	$(TCC) $(CFLAGS) -o $(LANGC) $(SOURCES)

check: s0 s1

s0: $(LANGC)
	$(LANGC) --version > $(BUILD)/version.out
	cmp $(BUILD)/version.out test/s0/version.expected
	: > $(BUILD)/empty.rumor
	$(LANGC) check --json $(BUILD)/empty.rumor > $(BUILD)/empty.out
	cmp $(BUILD)/empty.out test/s0/empty.expected
	$(LANGC) check --json test/s0/one.rumor > $(BUILD)/one.out 2> $(BUILD)/one.err; test $$? -eq 1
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

# A valid file: the check line, the canonical text and the fmt law. Until
# S2, a valid file with content gives NOT_YET and status 1.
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

clean:
	rm -rf $(BUILD)
