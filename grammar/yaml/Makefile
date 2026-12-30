# The colm in this source tree, which has to be built first. To use one that is
# installed: make COLM=colm COLMFLAGS=
COLM = ../../src/colm/colm
COLMFLAGS = -B ../..

all: parseyaml

parseyaml: parseyaml.lm yaml.lm $(wildcard $(COLM))
	$(COLM) $(COLMFLAGS) -o $@ $<

check: parseyaml
	test/runtests.sh ./parseyaml

clean:
	rm -f parseyaml parseyaml.c

.PHONY: all check clean
