COLM = ../../src/colm/colm

# A program that loses a tree or a string says so on stderr, and still exits
# with 0. The checks read stderr with the output, so it fails them.
export COLM_LEAK_CHECK = 1

# Programs that use the grammar. For each, test/NAME.exp is what test/NAME.lm
# prints, with test/NAME.in as its input if there is one.
TESTS = tree accept reject utf8 transform

all: json

json: parsejson.lm json.lm $(COLM)
	$(COLM) -o $@ $<

$(TESTS:%=test/%): test/%: test/%.lm json.lm $(COLM)
	$(COLM) -I . -o $@ $<

check: $(TESTS:%=check-%) check-json
	@echo "all passed"

$(TESTS:%=check-%): check-%: test/%
	./test/$* < $(or $(wildcard test/$*.in),/dev/null) 2>&1 | diff -u test/$*.exp -

# The driver prints its input back, or the error, and then it exits with 1.
check-json: json
	./json < test/tree.in 2>&1 | cmp - test/tree.in
	./json < test/bad.in 2>&1 | diff -u test/bad.exp -
	! ./json < test/bad.in 2> /dev/null

clean:
	rm -f json json.c $(TESTS:%=test/%) $(TESTS:%=test/%.c)

.PHONY: all check clean check-json $(TESTS:%=check-%)
