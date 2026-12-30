# Conditional commands.
[[ a ]]
[[ $a ]]
[[ -f a ]]
[[ -n "$a" && -z ${b} ]]
[[ a = b ]]
[[ $a == b* || "$a" != [cd]?"e" ]]
[[ ! -e a ]]
[[ ! ( a = b || c < d ) && e > f ]]
[[ a -eq 1 && b -ne 2 || c -nt d ]]
[[ b = -h ]] || a
[[ a = -h && ! b ]]
[[ a =~ ^b+c$ ]]
[[ $a =~ ^(b|c d)*[[:space:]]$e"f g"\ h$ && i ]]
[[ (a =~ b) ]]
[[ a =~ $b ]] && c
[[ a =~ ((b)|(c)) || d ]]
[[ a == @(b|c) ]]
[[
	a &&
	-f b
	&& !
	( c = d
	) # a comment
]]
[[ a = b
]]
[[ -v a[1] ]] >b
if [[ a ]] then b; fi
[[ -x$a ]]
[[ -t 1 && -o a && $a$b -ef c"d" ]]
[[ a = = ]]
