package semicolons; import "fmt"; import ("os"; "io")

type ( A int; B struct { x int; y, z string }; C interface { M(); N() } )

var a, b = 1, 2 // a comment, and then the newline

var c = f(a,
	b,
) /* a comment on one line */ /* and one more */

var d = a /* a comment over two
lines acts like a newline */ var e = b

var g = a + /* but not after an operator
*/ b

var h = a /* one * two ** three */ + /**/ b /***/

func tokens() (x int) {
	x++
	x--
	x = 0x1F
	x = 1.5
	x = 2i
	x = 'c'
	x = "s"
	x = `
`
	x = a[1]
	x = f()
	{
	}
	for {
		break
		continue
	}
	switch {
	case true:
		fallthrough
	default:
	}
	return
}

func one_line() { x := 1; y := 2; fmt.Println(x, y) }
func final() int { return 1; }
func empty() { ; ; }
func nothing() {}

func open_lines() {
	x := a +
		b
	fmt.
		Println(
			x,
		)
	if x == 1 {
	} else if x == 2 { } else {
	}
	var break_, returned, typed int
	_, _, _ = break_, returned,
		typed
}

func labels() {
L:
	for { break L }
M: ;
end:
}
