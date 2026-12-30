# The colm of an in-tree build. To use another one:
#   make check COLM=/opt/colm/bin/colm
COLM = ../../src/colm/colm
COLMFLAGS =

PROGRAMS = parserust roundtrip paren rename modernize

all: $(PROGRAMS)

$(PROGRAMS): %: %.lm rust.lm $(COLM)
	$(COLM) $(COLMFLAGS) -o $@ $<

test/errors: test/errors.lm rust.lm $(COLM)
	$(COLM) $(COLMFLAGS) -I . -o $@ $<

# Each check compares a run's output, and any leaks the runtime reports, with a
# file in test/. They don't depend on each other, so make -j runs them at once.
CHECKS = \
	check-roundtrip-items check-roundtrip-exprs check-roundtrip-syntax \
	check-paren-exprs check-paren-syntax check-parserust \
	check-rename-items check-rename-exprs \
	check-modernize check-modernize-again check-errors

RUN = COLM_LEAK_CHECK=1

check: $(CHECKS)
	@echo all tests passed

# A round trip gives back its input.
check-roundtrip-%: roundtrip
	$(RUN) ./roundtrip < test/$*.rs 2>&1 | diff -u test/$*.rs -

check-paren-%: paren
	$(RUN) ./paren < test/$*.rs 2>&1 | diff -u test/$*.paren.exp -

check-parserust: parserust
	$(RUN) ./parserust < test/items.rs 2>&1 | diff -u test/items.parserust.exp -

check-rename-items: rename
	$(RUN) ./rename Point Vertex < test/items.rs 2>&1 | diff -u test/items.rename.exp -

check-rename-exprs: rename
	$(RUN) ./rename a renamed < test/exprs.rs 2>&1 | diff -u test/exprs.rename.exp -

check-modernize: modernize
	$(RUN) ./modernize < test/modernize.rs 2>&1 | diff -u test/modernize.exp -

# There is nothing left to rewrite in what modernize wrote.
check-modernize-again: modernize
	$(RUN) ./modernize < test/modernize.exp 2>&1 | diff -u test/modernize.exp -

check-errors: test/errors
	$(RUN) test/errors < test/errors.in 2>&1 | diff -u test/errors.exp -

clean:
	rm -f $(PROGRAMS) $(PROGRAMS:=.c) test/errors test/errors.c

.PHONY: all check clean $(CHECKS)
