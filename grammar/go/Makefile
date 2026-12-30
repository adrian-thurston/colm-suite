COLM = ../../src/colm/colm

# Valid programs. For each, test/NAME.exp is what parsego prints for it, and
# parsego -p must give it back as it is.
PROGRAMS = literals semicolons decls types generics exprs stmts

all: go

go: go.lm parsego.lm utf8.lm $(COLM)
	$(COLM) -o go parsego.lm

test/snippets: test/snippets.lm go.lm utf8.lm $(COLM)
	$(COLM) -I . -o $@ $<

test/trees: test/trees.lm go.lm utf8.lm $(COLM)
	$(COLM) -I . -o $@ $<

check: $(PROGRAMS:%=check-%) check-snippets check-trees
	@echo "all passed"

$(PROGRAMS:%=check-%): check-%: go
	./go < test/$*.go | diff -u test/$*.exp -
	./go -p < test/$*.go | cmp - test/$*.go

check-snippets: test/snippets
	./test/snippets < test/snippets.txt

check-trees: test/trees
	./test/trees < test/trees.go | diff -u test/trees.exp -

clean:
	rm -f go go.c test/snippets test/snippets.c test/trees test/trees.c
	rm -Rf .libs test/.libs

# The letters and digits come from the Unicode version that Go uses, 15.0.0 in
# Go 1.26. UnicodeData.txt is at https://www.unicode.org/Public/15.0.0/ucd/
utf8: UnicodeData.txt
	echo 'rl unicode_letter /' >utf8.lm
	ruby utf8pat.rb 'L[ultmo]' 1 UnicodeData.txt >> utf8.lm
	echo '/' >>utf8.lm
	echo 'rl unicode_digit /' >>utf8.lm
	ruby utf8pat.rb 'Nd' 1 UnicodeData.txt >> utf8.lm
	echo '/' >>utf8.lm

.PHONY: all check clean utf8 check-snippets check-trees $(PROGRAMS:%=check-%)
