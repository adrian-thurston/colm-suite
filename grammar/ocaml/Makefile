COLM = ../../src/colm/colm

all: ocaml

ocaml: ocaml.lm parseocaml.lm $(COLM)
	$(COLM) -o ocaml parseocaml.lm

check: ocaml
	sh test/run.sh ./ocaml

clean:
	rm -rf ocaml ocaml.c test/working

.PHONY: all check clean
