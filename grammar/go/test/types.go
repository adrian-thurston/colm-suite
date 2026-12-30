package types

type (
	Array1 [32]byte
	Array2 [2 * N]struct{ x, y int32 }
	Array3 [2][2][2]float64
	Array4 [len([...]int{1, 2})]*pkg.T
	Slice  []pkg.T
	Paren  (((*(T))))
	Map    map[string]map[pkg.K][]interface{}
)

type (
	Chan1 chan T
	Chan2 chan<- float64
	Chan3 <-chan int
	Chan4 chan<- chan int   // same as chan<- (chan int)
	Chan5 chan<- <-chan int // same as chan<- (<-chan int)
	Chan6 <-chan <-chan int // same as <-chan (<-chan int)
	Chan7 chan (<-chan int)
	Chan8 chan chan<- int
	Chan9 chan <-chan int // same as Chan4
)

type (
	Func1 func()
	Func2 func(x int) int
	Func3 func(a, _ int, z float32) bool
	Func4 func(prefix string, values ...int)
	Func5 func(int, int, float64) (float64, *[]int)
	Func6 func(n int) func(p *T) (func(a, b) c)
)

type Struct struct {
	T1        // field name is T1
	*T2       // field name is T2
	P.T3      // field name is T3
	*P.T4     // field name is T4
	List[int] // field name is List
	*P.Map[string, int]
	x, y          int
	array         [N]int
	u             float32 "a tag"
	_             float32
	A             *[]int
	F             func()
	microsec      uint64 `protobuf:"1"`
	Embedded      `json:",inline"`
	nested        struct{ a, b T }
	last          struct{}
}

type Interface interface {
	Read([]byte) (n int, err error)
	Close() error
	Locker
	pkg.Stringer
	List[int]
	interface{ String() string }
	~int
	int | ~string | []byte | pkg.T
	*T
}
