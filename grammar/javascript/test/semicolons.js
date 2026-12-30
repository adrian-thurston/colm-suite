// Where a semicolon goes in, and where it doesn't.
a
b
var c
var d = 1
let e, f

// A line that could go on with the one before it does.
a = b
(c)
a = b
[c].d
a = b
/c/g
a = b
`c`
a = b +
c
a
.b

// Unless nothing can go on with the one before.
a = () => { b }
(c)
a = async () => { b }
[c]
a++
(b)
a
++b
a
++
b
var x
(y)

// An ending at a }, and one after a comment.
{ a }
{ a; b }
function g() { return }
function h() { return a }
a /* on
two lines */ b
a // to the end of the line
b

// A line end ends these at once.
function* i() {
	return
	a
	yield
	b
}
j: for (;;) {
	continue
	j
}
j: for (;;) {
	break
	j
}

// These need no semicolon at all.
if (a) b
else c
do a
while (b) c
do a; while (b) c
for (a in b) c
while (a)
	b
;;
class K {
	a = b
	c
	['d'] = 1
	e = () => { }
	['f'] = 2
	get
	g() { }
	static
	h
}

// The names that are only sometimes keywords.
async
function l() { }
let async
async = 1
debugger
throw a
