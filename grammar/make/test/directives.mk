include a.mk
-include a.mk b/*.mk $(files) # comment
-include $(deps:.o=.d) c:/x.mk a=b
sinclude x.mk
	sinclude indented.mk
-include \
	a.mk \
	b.mk
include

vpath %.c src:../src
vpath %.h $(dirs) include
vpath %.c
vpath

load x.so(init)
-load ./a.so ./b.so(init)
-load $(so)

# These only start with the names of directives.
include.mk: a
export-x := 1
define$(x): a
includes: b
endif.x: include export define endif
ifeq$(x) = 1
