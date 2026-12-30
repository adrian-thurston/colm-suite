X = 1 # c
Y = a \
	b
all: x \
	y
	@cmd $(X)
	a \
	b

define D
a
endef
ifdef X
Z := $(X)
endif
