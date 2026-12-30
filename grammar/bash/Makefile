COLM = ../../src/colm/colm

all: parsebash outline

parsebash: parsebash.lm bash.lm $(wildcard $(COLM))
	$(COLM) -o $@ parsebash.lm

outline: outline.lm bash.lm $(wildcard $(COLM))
	$(COLM) -o $@ outline.lm

check: all
	./test/run.sh

clean:
	rm -f parsebash parsebash.c outline outline.c

.PHONY: all check clean
