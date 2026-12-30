COLM = ../../src/colm/colm

all: parseruby

parseruby: parseruby.lm ruby.lm $(COLM)
	$(COLM) -o $@ $<

testruby: testruby.lm ruby.lm $(COLM)
	$(COLM) -o $@ $<

# The cases, each with the result it had before, and a program that has to
# print as it was. A difference shows what changed. A program that loses memory
# says so on stderr and still exits with 0, so that goes in the output too.
check: parseruby testruby
	mkdir -p working
	COLM_LEAK_CHECK=1 ./testruby < test/cases.txt > working/cases.txt 2>&1
	diff -u test/cases.txt working/cases.txt
	COLM_LEAK_CHECK=1 ./parseruby < test/sample.rb > working/sample.rb 2>&1
	diff -u test/sample.rb working/sample.rb
	@echo "ruby grammar: passed"

# Take the results the cases have now. Read the diff before committing it.
update: testruby
	mkdir -p working
	./testruby < test/cases.txt > working/cases.txt
	cp working/cases.txt test/cases.txt

clean:
	rm -rf parseruby parseruby.c testruby testruby.c working .libs

.PHONY: all check update clean
