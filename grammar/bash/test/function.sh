# Functions and coprocesses.
a() { b; }
a () { b; } >c 2>&1
a()
{
	b
}
a()

# a comment
(b)
a-b.c::d() { e; }
a() if b; then c; fi
a() [[ b ]]
a() ((b))
a() for b in c; do d; done
function a { b; }
function a() { b; }
function a ()
{
	b
}
function a
(b)
function a-b { c; }
a() { b() { c; }; b; }
a() { local b=$1; return 0; }; a && b
coproc a
coproc a b | c
coproc a "b" >c
coproc { a; }
coproc A { a; }
coproc A (b) >c
coproc A while b; do c; done
coproc while a; do b; done
