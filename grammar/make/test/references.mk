# Variables.
a = $(x) ${x} $x $@ $(@) $(@D) $$ $$x $$(x) $(a b) $() ${}
a = $(x)$(y)z$(w)
a = $($(x)) $(x_$(y)_z) ${x$(y)} $($(x)_$(y))
a = trailing $
a = $ x

# Substitution references.
a = $(x:.c=.o) ${x:%.c=$(dir)/%.o} $(x:=.o) $(x:a=) $($(x):$(y)=$(z))
a = $(x:a=b:c=d) $(x:%=a b)
a = $(x:y)

# Functions, and the names of functions with no blank after them.
a = $(sort b a) ${sort b a} $(sort) $(dir) $(dirs a) $(dir_x) $(dir:a=b)
a = $(subst a,b,c) $(subst a, b , c ) $(subst	a,b,c)
a = $(strip $(wildcard *.c)) $(filter-out %.a,$(filter %.b %.a,$(x)))
a = $(if $(x),$(y),$(z)) $(if x,y) $(or a,b,,c) $(and )
a = $(foreach f,$(files),$(call do,$(f),$$(f)))
a = $(call $(name),a, b ,$(c),d,e,f,g)

# After its last argument, commas are text.
a = $(strip a,b,c)
a = $(subst a,b,c,d,e)
a = $(shell echo a,b)
a = $(if a,b,c,d)
a = $(intcmp 1,2,a,b,c,d)

# Brackets of the same kind nest, and hide commas. The other kind is text.
a = $(subst (a,b),x,(a,b)) ${subst {a,b},x,{a,b}}
a = $(strip {a) ${strip (a} $(strip a}) $(call f,{a,b})
a = $(shell awk '{ print $$1 "()" }' | sed 's/,/;/')
a = $(shell echo "$$(echo "$$(echo)")")

# With no reference in it, a name ends at the first closing bracket.
a = $(x(y)) $(x($(y)))

# A hash is text in a reference, and a backslash escapes nothing.
a = $(subst \,/,$(x)) $(subst #,x,a#b) # comment
a = $(subst \$(x),\\,\)

# Joined lines.
a = $(foreach x, \
	a b \
	c, \
	$(x))
a = $(subst\
	a,b,c) $(x\
y)
