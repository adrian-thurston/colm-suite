COLM = ../../src/colm/colm

# A tree, an ignore list or a string that a program loses fails its check.
export COLM_LEAK_CHECK = 1

# Valid programs. For each, test/NAME.exp is the outline that javascript -t
# prints for it, and javascript must give it back as it is.
PROGRAMS = semicolons operators literals functions patterns classes modules \
	statements script

all: javascript

javascript: javascript.lm parsejavascript.lm $(COLM)
	$(COLM) -o $@ parsejavascript.lm

test/snippets: test/snippets.lm javascript.lm $(COLM)
	$(COLM) -I . -o $@ $<

test/transform: test/transform.lm javascript.lm $(COLM)
	$(COLM) -I . -o $@ $<

check: $(PROGRAMS:%=check-%) check-snippets check-transform
	@echo "all passed"

$(PROGRAMS:%=check-%): check-%: javascript
	./javascript -t < test/$*.js | diff -u test/$*.exp -
	./javascript < test/$*.js | cmp - test/$*.js

check-snippets: test/snippets
	./test/snippets < test/snippets.txt

check-transform: test/transform
	./test/transform < test/transform.in | diff -u test/transform.exp -

clean:
	rm -f javascript javascript.c test/snippets test/snippets.c
	rm -f test/transform test/transform.c
	rm -Rf .libs test/.libs

.PHONY: all check clean check-snippets check-transform $(PROGRAMS:%=check-%)
