package exprs

// Precedence, from the highest to the lowest. Each operator groups to the left.
var (
	mul    = a + b * c
	add    = a * b + c
	left   = a - b - c
	left2  = a / b * c % d
	shifts = a + b << c & d &^ e >> f
	bits   = a | b ^ c & d
	comp   = a + b == c - d
	comp2  = a < b == c >= d
	and    = a == b && c != d
	or     = a && b || c && d
	or2    = a || b && c || d
	all    = a <= b || c > d && e + f * g < -h
	paren  = (a + b) * c
)

// Unary operators go before all of them.
var (
	neg    = -a * b
	not    = !a && b
	double = - -a - -b
	comp3  = ^a &^ ^b
	deref  = *p * *q
	addr   = &a[1]
	addr2  = &T{1}
	field  = *p.x
	recv   = <-c + <-d
	recv2  = <-<-c
	mixed  = -*&+x
)

var (
	selector = a.b.c.d
	index    = a[1][b[2]]
	slice1   = a[1:2]
	slice2   = a[:]
	slice3   = a[1:]
	slice4   = a[:2]
	slice5   = a[1:2:3]
	slice6   = a[:2:3]
	slice7   = a[f(x) : len(a)-1]
	assert   = a.(int).b.(*pkg.T)
	assert2  = a.(interface{ M() }).M()
	call     = f(a, b)(c)(d...)
	call2    = f(
		a,
		b...,
	)
	mix = a.b[c].(d)(e)[f:g].h
)

// Conversions, and types as arguments.
var (
	conv1 = []byte("x")
	conv2 = (*Point)(p)
	conv3 = <-chan int(c)   // same as <-(chan int(c))
	conv4 = (<-chan int)(c) // c is converted to <-chan int
	conv5 = (func())(x)
	conv6 = func() int(x) // x is converted to func() int
	conv7 = map[string]int(nil)
	conv8 = chan<- int(c)
	conv9 = interface{}(x)
	conva = []pkg.T(x)
	convb = [2]a.b(x)
	new1  = new(*T)
	make1 = make(chan int, 5)
	make2 = make([]pkg.T, 0)
	make3 = make(map[a.K]a.V)
	make4 = make(<-chan int)
	expr1 = (*T).Method
	expr2 = pkg.T.Method
	expr3 = interface{ M() }.M
)

var (
	lit1 = Point{1, 2}
	lit2 = Point{x: 1, y: 2}
	lit3 = pkg.Point{}
	lit4 = []int{1, 2: 3, 'a': 4}
	lit5 = [...]string{"a", "b"}
	lit6 = [2]pkg.T{{1}, {x: 2}}
	lit7 = map[Point]string{{0, 0}: "a", {1, 1}: "b"}
	lit8 = struct{ a, b int }{1, 2}
	lit9 = [][]Point{{{0, 1}, {1, 2}}}
	lita = map[string][]int{
		"a": {1, 2},
		"b": nil,
	}
	litb = []*Point{&Point{}, {1, 2}}
	litc = Point{1, 2}.x
	litd = []int{1, 2}[0]
	lite = T{}.M()
)

var (
	fn1 = func() {}
	fn2 = func(x, y int) int { return x + y }(1, 2)
	fn3 = func() (int, error) { return 0, nil }
	fn4 = func(a, b, c) func(T) (T) { return nil }
	fn5 = func(f func()) { f() }(func() { g() })
)
