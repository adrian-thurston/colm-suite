# Pipelines and lists.
a; b
a & b &
a | b |& c
a && b || c && d
a && b | c || ! d;
! a | b
! ! a
time a | b
time -p a
time -- a
time ! a
! time -p -- a
time { a; }
time; !
a |
	b |

	# a comment
	c
a &&
	b ||

	c
a;


b
{ a; } && (b) || c &
(a) | { b; } | c
if a; then b; fi && c
