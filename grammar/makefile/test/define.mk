define plain
line one
	$(line) two  # not a comment
endef

define recursive =
$(1): $(2)
	$$(CC) -o $$@ $(call f,$$^)
endef

define simple :=   # comment
endef

define append +=
x \
endef
endef # the line above is joined to the one before it

  define indented
  x
  endef

override define modified
x
endef

export override define twice

endef

# Only a define at the start of a line nests, and not after a tab.
define outer
define inner
x
endef
	define
	endef
defined
endefs
override define
endef

define a name with blanks
x
endef

define $(computed)_name
endef

# A reference in the body can go on over many lines.
define lines
$(foreach x,$(1),
  $(eval $(x) :=
    $(x:.a=.b)))
endef

# Anything can be in the body of a define that is never expanded.
define unbalanced
$(foo
endef

all:
	$(plain)
