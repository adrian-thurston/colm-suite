package generics

type List[T any] struct {
	next *List[T]
	val  T
}
type Pair[K comparable, V any] struct{ k K; v V }
type Same[A, B, C any, D interface{ M() }] int
type Set[T comparable] = map[T]struct{}
type Tree[T interface{ ~int | ~string }] struct{}
type Trailing[
	T any,
] int
type Self[P Self[P]] interface{}
type Slices[S ~[]E, E any] func(S) E

// These could be a type parameter, or the length of an array. They are lengths.
type Length1 [P * C]int
type Length2 [P (C)]int
type Length3 [P * C | Q]int
type Length4 [N]int
type Length5 [a.N]int
type Length6 [f(x)[1]]int

// These are type parameters.
type Param1[P *C,] int
type Param2[P *C, Q any] int
type Param3[P *struct{}] int
type Param4[P *struct{} | int] int
type Param5[P interface{ *C }] int
type Param6[P []int] int
type Param7[P [N]int] int
type Param8[P func(int) string] int
type Param9[P (*struct{})] int

func Map[T, U any](s []T, f func(T) U) []U {
	r := make([]U, 0, len(s))
	return append(r, Map[T, U](s, f)...)
}

func Min[T ~int | ~float64](x, y T) T { return x }
func Pointer[T any, PT interface{ *T; M() }](x T)
func Trailer[T any,](x T)

func use() {
	f := Min[int]
	x := Min[int](1, 2)
	l := List[int]{}
	p := pkg.Pair[string, []int]{k: "a", v: nil}
	q := &Pair[struct{ x int; y int }, func(int) bool]{}
	n := []List[int]{{val: 1}, {val: 2}}
	a := s[i]
	m := make(map[string]List[int], 10)
	var z List[List[int]]
	c := List[pkg.T](z)
	g(a[b], c[d](e))
}
