all: a b ; @echo inline
	@echo "$@: $^"
	-cmp a b # part of the command
	+@$(MAKE) -C sub

# This comment and the blank lines are in the recipe.

	 - @ : x
	@

	echo $$HOME $$$$ a\$$b $(HOME) \$(HOME) 100%
	if test -f x; then \
		echo "a # b"; \
	  fi
	echo a\
b
	VAR = not an assignment
	ifdef X
	include x
	#	comment for the shell
	echo a = b := c : d ; e
empty: ;
empty2: ; # part of the command
flags: ; -@ cmd

# This comment is not in the recipe.
next:
    # An indented comment.
	cmd

# With no rule before them, lines that start with a tab are not recipe lines.
X = 1
	Y = 2
	# comment
	ifdef X
	Z = 3
	endif

all: V = 1
	W = 4
$(info x)
	U = 5
