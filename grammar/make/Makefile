COLM = ../../src/colm/colm

all: parsemakefile

parsemakefile: parsemakefile.lm makefile.lm $(COLM)
	$(COLM) -o $@ parsemakefile.lm

check: parsemakefile
	sh test/run.sh ./parsemakefile

.PHONY: all check
