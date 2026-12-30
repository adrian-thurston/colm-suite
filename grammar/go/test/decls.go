package decls

import (
	"fmt"
	m "math"
	. "strings"
	_ "embed"
)
import ()

const Pi float64 = 3.14
const (
	Sunday = iota
	Monday
	Tuesday, Wednesday = iota, iota + 1
	Thursday uint = 4
)
const ()

var i int
var U, V, W float64
var k = 0
var x, y float32 = -1, -2
var (
	i2       int
	u, v, s = 2.0, 3.0, "bar"
)

type Plain int
type Alias = Plain
type (
	Point struct{ x, y float64 }
	Polar Point
	F     = func(int) string
)

// The body is elsewhere.
func Implemented(x int, y ...string) (n int, err error)

func noResult()
func oneResult() int
func namedResult() (n int)
func parenthesized() (error)
func twoResults() (int, error)
func types(int, string, ...*Point)
func grouped(a, b int, c string, d, e func(x, y int) (z bool))
func trailing(
	a int,
	b string,
) (
	c int,
)

// In (a, b, c), all three are types. In (a, b c), only c is one.
func onlyTypes(a, b, c)
func onlyNames(a, b c)
func ambiguous(a [5]int, b [n]T, c m.T, d []m.T)
func instances(a[int], b[k, v], m.T[x])

func (p *Point) Scale(factor float64) { p.x *= factor }
func (p Point) String() string        { return fmt.Sprint(p.x) }
func (*Point) unnamed()               {}
func (Point) external()
func (l List[T]) Len() int { return 0 }
func (l *Map[K, _]) Get(k K) (v int, ok bool) {
	const local = 1
	type T struct{}
	var t T
	return
}
