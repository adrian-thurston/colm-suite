ifeq (a,b)
X = 1
endif

ifeq ($(CC),gcc)
X = 1
else
X = 2
endif

ifneq ( $(strip $(X)) , a b )
endif
ifeq "a" "b"
endif
ifeq 'a' "$(b) c"
endif
ifneq "it's"'"' # comment
endif
ifeq (,$(findstring a,b,c))
endif
ifeq ((a,b),(c,d),e)
endif
ifeq ({a,b})
endif

ifdef X
  ifndef Y
    Z = 1
  else ifdef $(name)
    Z = 2
  else ifeq ($(X),1) # comment
    Z = 3
  else
    Z = 4
  endif # Y
endif

# Make only warns about the text after these.
ifdef X
else junk
endif junk

# In a recipe.
all:
	cmd 1
ifdef X
	cmd 2
  ifeq ($(a),b)
	cmd 3

  endif
else ifdef Z
	# comment
else
	cmd 4
endif

	cmd 5

# A conditional with anything but recipe lines in it ends the rule.
one:
	cmd 1
ifdef X
	cmd 2
Y = 1
endif

# The recipe is for either rule.
ifdef X
two: a
else
two: b
endif
	cmd 1
	cmd 2

# A rule is open on the last line only if X is not defined.
three:
ifdef W
Y = 1
endif
	cmd

# No rule is open in the else, nor after the endif.
X = 1
ifndef X
four:
	cmd
else
	Y = 2
endif
X = 1
ifdef X
	Y = 3
else
	Y = 4
endif
	Y = 5
