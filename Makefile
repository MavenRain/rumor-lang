TCC ?= tcc
CFLAGS ?= -Wall -Werror
BUILD := build
LANGC := $(BUILD)/langc

.PHONY: build check clean

build: $(LANGC)

$(LANGC): src/main.c
	mkdir -p $(BUILD)
	$(TCC) $(CFLAGS) -o $(LANGC) src/main.c

check: build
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

clean:
	rm -rf $(BUILD)
