package stmts

func simple() {
	x := 1
	x, y := f()
	x = 2
	x, y = y, x
	a[i], b.c, *p = 1, 2, 3
	x += 1; x -= 1; x *= 2; x /= 2; x %= 2
	x &= 1; x |= 1; x ^= 1; x <<= 1; x >>= 1; x &^= 1
	x++
	a[i].b--
	ch <- x
	ch <- <-ch
	<-ch
	f(x)
	(<-ch)
	go f(x)
	go func() { x++ }()
	defer mu.Unlock()
	const c = 1
	type T int
	var v T
	goto done
	{
		x := 3
		_ = x
	}
done:
	return
}

// A { after a name in a header opens the block. In parentheses or brackets, or
// after any other type, it is a composite literal.
func headers() {
	if x == T {
	}
	if x == pkg.T {
	}
	if x == T[int] {
	}
	if (x == T{}) {
	}
	if f(T{}) {
	}
	if a[T{1}] {
	}
	if x == (T{1, 2}) {
	}
	if x := (T{}); x.ok {
	}
	if x == [2]T{} {
	}
	if len([]T{{}, {}}) > 0 {
	}
	if x == struct{}{} {
	}
	for _, x := range []T{{1}, {2}} {
	}
	for range T {
	}
	for x = range (T{}) {
	}
	switch x {
	}
	switch (T{}) {
	}
	switch f := func() T { return T{} }; f() {
	}
	if f(func() bool { a(); return T{} == x }) {
	}
	for range func(yield func(int) bool) { yield(1); yield(2) } {
	}
}

func ifs() int {
	if x > max {
		x = max
	}
	if x := f(); x < y {
		return x
	} else if x > z {
		return z
	} else {
		return y
	}
	if ; x {
	}
	if a, err := g(func() { h() }); err != nil {
	}
	return 0
}

func switches() {
	switch tag {
	default:
		s3()
	case 0, 1, 2, 3:
		s1()
	case 4, 5:
	}
	switch x := f(); {
	case x < 0:
		return
	case x > 0, x == -1:
		fallthrough
	default:
		return
	}
	switch x := f(); x {
	}
	switch {
	case x < y: f1(); f2()
	case x == T{}.v:
	case a[1:2] == b:
	}
	switch x.(type) {
	}
	switch i := x.(type) {
	case nil:
		printString("x is nil")
	case int, *pkg.T, []string:
		printInt(i)
	case func(int) float64, map[string]int:
	case <-chan int, chan<- int, struct{}:
	case List[int]:
	default:
		printString("don't know the type")
	}
	switch y := f(); i := y.(type) {
	}
	switch y := f(func() { g() }); y.x.(type) {
	}
}

func fors() {
	for {
	}
	for a < b {
		a *= 2
	}
	for i := 0; i < 10; i++ {
		f(i)
	}
	for ; ; {
	}
	for ; i < 10; {
	}
	for i, j = 0, 1; ; i, j = i+1, j-1 {
	}
	for i, x := range a {
	}
	for i = range a {
	}
	for a[0], b.c = range m {
	}
	for range ch {
	}
	for i := range 10 {
	}
outer:
	for {
		for {
			break outer
			continue outer
			break
			continue
		}
	}
}

func selects() {
	select {}
	select {
	case i1 = <-c1:
		print("received ", i1)
	case c2 <- i2:
		print("sent ", i2)
	case i3, ok := (<-c3): // same as: i3, ok := <-c3
		if ok {
			print("received ", i3)
		}
	case a[f()] = <-c4:
	case <-c5:
	default:
		print("no communication")
	}
}
