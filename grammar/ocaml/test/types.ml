type t
type 'a t
type +'a t and -'b t and (+'a, -'b) t and +!'a t and !-'a t and _ t
type t = int
type t = private int
type t = int list
type t = (int, string) Hashtbl.t option
type t = M.t * M.N.t * F(X).t
type t = a -> b -> c
type t = (a -> b) -> c * d -> (e * f) * g
type t = x:a -> ?y:b -> (z:c -> d) -> e
type t = x:a * b * y:c -> d
type t = (a * b) list * (c -> d) list
type t = 'a as 'b
type t = a -> 'b list as 'b
type t = < > * < x : int > * < x : int; y : 'a. 'a -> 'a; > * < x : int; .. >
type t = #c * #M.c * int #c * (int, string) #c
type t = [ `A ] * [ | `A | `B of int ] * [ t | `C ] * [> ] * [> `A ] * [< `A ]
type t = [< `A | `B of int & string | `C of & int > `A `B ]
type t = (module S) * (module S with type t = int and type u = v)
type t = M.(int * u) list
type t = [%ext] * (int [@a]) * int [@a]

type t = A
type t = | A | B of int | C of int * string | D of (int * string)
type t = A of { x : int; mutable y : string; z : 'a. 'a -> 'a } | B
type _ t = A : int t | B : int -> int t | C : 'a * 'b -> ('a * 'b) t
type t = D : 'a. 'a -> t | E : 'a 'b. { x : 'a; y : 'b } -> t
type t = [] | (::) of int * t | () | true | false
type t = M.t = A | B
type t = M.t = private { x : int }
type t = private A | B
type t = ..
type t = private ..
type t += A | B of int | C = M.C | D : int -> t
type 'a M.t += private A
type t = { x : int }
type t = { x : int; mutable y : int -> int; z : int [@a]; }
type t = int constraint 'a = int constraint 'b = 'a list
type t = A of t [@a] | B [@b] [@@c]
type t = { a : u } and u = B of t and v = int
type nonrec t = t

exception E
exception E of int * string
exception E of { x : int }
exception E = M.E
exception E : int -> exn
external f : int -> int = "f"
external f : int -> int = "f_byte" "f" [@@noalloc]
external ( + ) : int -> int -> int = "%addint"
let f : 'a 'b. 'a -> 'b -> 'a = g
let f (x : int) (y : [> `A ]) : int -> int = g
