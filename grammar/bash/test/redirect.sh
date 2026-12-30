# Redirections.
a <b >c >>d 2>e 2>>f >|g <>h
a &>b &>>c
a 2>&1 >&2 <&3 >&- 2>&- 3<&4- >&$x
a >&2</dev/null 3>&1>b
a <<<b <<<"$c d" 3<<<$e
exec {fd}<a {out}>>"$b" {fd}>&-
>a
<a >b c d >e f
a >b$c"d" > "e f"
a 2 >b a2>c a 2>d
{ a; } >b 2>&1
(a) <b >c
if a; then b; fi <c >>d
while read a; do b; done < <(c)
{a}b >c {a}
a>b;c<d|e>f&
