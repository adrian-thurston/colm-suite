COLM = ../../src/colm/colm
ZIG = zig

# The programs in test/, each with the outline that parsezig should print in
# NAME.exp.
TESTS = asm containers expressions functions literals statements types

all: parsezig

parsezig: parsezig.lm zig.lm $(COLM)
	$(COLM) -o $@ parsezig.lm

testcases: test/testcases.lm zig.lm $(COLM)
	$(COLM) -I . -o $@ test/testcases.lm

# For each test: the outline is the one expected, and -p gives the file back.
# Then the small programs that zig.lm should take or refuse. COLM_LEAK_CHECK
# makes a colm program fail when it loses memory.
check: parsezig testcases
	@mkdir -p working; failed=0; \
	export COLM_LEAK_CHECK=1; \
	for t in $(TESTS); do \
		if ./parsezig < test/$$t.zig > working/$$t.out 2>&1 && \
			diff -u test/$$t.exp working/$$t.out && \
			./parsezig -p < test/$$t.zig > working/$$t.zig 2>&1 && \
			diff -u test/$$t.zig working/$$t.zig; \
		then echo "ok $$t"; else echo "FAILED $$t"; failed=1; fi; \
	done; \
	if ./testcases < test/cases.txt; \
	then echo "ok cases"; else echo "FAILED cases"; failed=1; fi; \
	exit $$failed

# The rest needs Zig 0.16. ast prints the same outline from the tree of the
# compiler's own parser, so what the tests expect doesn't come from zig.lm.
ast: test/ast.zig
	$(ZIG) build-exe -femit-bin=$@ --cache-dir working/cache test/ast.zig

# Writes the .exp files, and checks the expectations in cases.txt.
exp: ast
	for t in $(TESTS); do ./ast test/$$t.zig > test/$$t.exp || exit 1; done
	./ast --cases test/cases.txt

# Compares the outlines of any Zig files: make compare FILES="a.zig b.zig"
compare: parsezig ast
	@mkdir -p working; failed=0; \
	for f in $(FILES); do \
		./ast $$f > working/compare.exp; \
		./parsezig < $$f > working/compare.out 2>&1; \
		cmp -s working/compare.exp working/compare.out || \
			{ echo "differs: $$f"; failed=1; }; \
	done; \
	exit $$failed

clean:
	rm -f parsezig parsezig.c testcases testcases.c ast
	rm -rf working .libs

.PHONY: all check exp compare clean
