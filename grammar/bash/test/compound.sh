# Compound commands.
{ a; b; }
{ a & }
{
	a
	b
}
(a)
(a; b &)
( (a); (b) )
((a); (b))
if a; then b; fi
if a; b; then c; d; elif e
then f; elif g; then h; else i; fi
if (a) then (b) else { c; } fi
if { a; } then b; fi
if ! a; then b; elif [[ c ]] then d; fi
while a; do b; done
until a
do
	b
done
while a; b; do c; break; done
for a in b c "$d" $(e); do f; done
for a in *; do b; done
for a
in b c
do
	d
done
for a in; do b; done
for a; do b; done
for a do b; done
for a
do b; done
for a in b; { c; }
for ((i = 0; i < 3; i++)); do a; done
for ((;;)) do a; done
for ((i = 0, j = 1; i < 3 && j; i++, j--))
{
	a
}
select a in b c; do d; done
select a; do b; done
for if in do done; do echo done; done
if a; then
	while b; do
		for c in d; do
			case e in
				f) { g; } ;;
			esac
		done
	done
fi
if a; then b & fi
{ (a) }
{ { a; } }
