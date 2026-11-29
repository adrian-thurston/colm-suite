# The fence model of #788. It isn't part of the top-level build: run it with
# make -C experiment/fence check, valgrind or bench.

# make's own default CC is cc, which a ?= would keep.
ifeq ($(origin CC),default)
CC = gcc
endif
CFLAGS ?= -O2 -g
MODEL_CFLAGS = -std=gnu11 -Wall -Wextra

MODEL = heap.c tree.c struct.c undo.c parser.c fence.c dump.c
CASES = runner.c t_lifetime.c t_interfere.c t_copy.c t_results.c
HEADERS = model.h test.h

all: fence-test fence-bench

fence-test: $(MODEL) $(CASES) $(HEADERS)
	$(CC) $(CFLAGS) $(MODEL_CFLAGS) -o $@ $(MODEL) $(CASES)

# Freed memory goes back to malloc, so valgrind sees a use after free.
fence-test-malloc: $(MODEL) $(CASES) $(HEADERS)
	$(CC) -O0 -g $(MODEL_CFLAGS) -DMODEL_MALLOC -o $@ $(MODEL) $(CASES)

# The bench gives freed memory back, as colm's runtime does.
BENCH_CFLAGS = -O2 -g -DMODEL_MALLOC

fence-bench: $(MODEL) bench.c model.h
	$(CC) $(BENCH_CFLAGS) $(MODEL_CFLAGS) \
		-DBENCH_FLAGS='"$(BENCH_CFLAGS) $(MODEL_CFLAGS)"' -o $@ $(MODEL) bench.c

check: fence-test
	./fence-test

valgrind: fence-test-malloc
	./fence-test-malloc -V

bench: fence-bench
	./fence-bench

clean:
	rm -f fence-test fence-test-malloc fence-bench

.PHONY: all check valgrind bench clean
