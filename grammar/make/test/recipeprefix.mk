.RECIPEPREFIX = >
all:
>@echo $(x)
	X = 1
one:
>	cmd
> - cmd
two: ; cmd
>cmd
define X
>endef
	endef
.RECIPEPREFIX :=
three:
	cmd
>: x
