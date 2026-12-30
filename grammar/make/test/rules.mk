all: one two
one two:
one: a b c
	cmd
none :
spaced  :  a   b  # comment

# Kinds of rules.
double:: a
double:: b ; cmd
grouped other &: a ; cmd
grouped2&: a
	cmd
double_grouped other2 &:: a ; cmd
order: a | b c
order2: | b
order3:a|b
static.o other.o: %.o: %.c
static2.o : %.o : %.c %.h | dir ; cmd
%.o: %.c
.PHONY: all
.c.o:
: no targets

# Words.
$(objects): $(sources) $(dir)/x.$(ext)
$(dir)/%.o x$(ext)%: lib(member.o) *.c ~/file
$@: $<
colon\:name: a\ b a\\ b \# c\|d
long: a \
	b \
  c
a=b: c
target a=b c+=d: e f=g
a&b c&: d&e ; cmd
$(target)$(colon): $$(@D)/x

# Variables for some targets.
all: CFLAGS = -g
all other: CFLAGS += -O2 $(more) # comment
%.o: private override CFLAGS := -g
double:: export X ?= 1
all: X=1
all: X != echo a
all: export Y
	cmd
all: private a b

# References that make up a whole line.
$(eval $(call rule,a,b))
$(info a) $(info b)
  $(info indented)
$(a)$(b) # comment
$x
