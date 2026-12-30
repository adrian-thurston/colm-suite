COLM = ../../src/colm/colm

all: julia

julia: julia.lm operators.lm parsejulia.lm $(COLM)
	$(COLM) -o julia parsejulia.lm

# The non-ASCII operators, from the tables of an installed Julia.
operators:
	julia --startup-file=no operators.jl > operators.lm

# Each program in test/ must parse, and print back as it was. Each in
# test/reject/ must not parse.
check: julia
	@for f in test/*.jl; do \
		./julia < $$f | cmp - $$f || { echo "FAILED: $$f"; exit 1; }; \
	done
	@for f in test/reject/*.jl; do \
		if ./julia < $$f > /dev/null 2>&1; then echo "FAILED: $$f"; exit 1; fi; \
	done
	@echo "all tests passed"

.PHONY: all operators check
