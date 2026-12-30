# The flavors of assignment.
recursive = a b
simple := a
posix ::= b
immediate :::= c
append += d
conditional ?= e
shell != echo f
tight=a
empty =
empty_simple :=
	indented = with a tab

# Comments and escapes.
comment = value # comment
hash = a\#b
backslash = a\\# comment
backslash_ref = \$(simple)\$$
colon = a:b=c;d | e
join = one \
	two \
  three
join_none = one$\
   two
even = ends in a backslash\\
after = 1

# Names.
c++ = 1
c+++=2
a-b.c/d%e = 3
$(simple)_x = 4
x_$(simple)_$(posix) := 5
${simple}$(posix)=6
what? = 7
not!=true

# Variables with the names of directives.
include = 1
export = 2
define = 3
endif = 4
else := 5
ifdef += 6
override ?= 7
vpath=8

# Modifiers.
override o = 1
export e = 1
private p = 1
export override private oep := 1
override export := 2
	export indented = 1

# Directives.
export
export simple
export $(simple) posix  # comment
unexport
unexport simple posix
undefine simple
override undefine posix
undefine a name with blanks
