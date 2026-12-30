let f = function
	| x -> 0
	| _ -> 0
	| 1 | -1 | 1.5 | - 2.5 | 'a' | "s" | {|q|} -> 0
	| 'a'..'z' | 'A' .. 'Z' | 0 .. 9 -> 0
	| () | [] | [||] | true | false -> 0
	| A | A x | A (x, y) | M.A x | M.N.A | A _ | A B | A (B x) | A -1 -> 0
	| A (type a) (x : a) -> 0
	| A (type a b) (x, y : a * b) -> 0
	| `A | `A x | `A (x, y) | #t | #M.t -> 0
	| x, y, z | (x, y), z -> 0
	| x :: y :: z | (x :: y) :: z | A x :: `B y :: [] -> 0
	| [x; y] | [x; y;] | [|x; y|] | [x, y; z | t] -> 0
	| { a; b } | { a = 1; b = x, y; _ } | { M.a; c : int; d : int = 2; } -> 0
	| x as y | A x as y, z as t | (x | y as z) | x | y as z -> 0
	| (x : int) | (x : int as 'a) | (A x : t) -> 0
	| lazy x | lazy (A x) | exception E | exception E x | E, x -> 0
	| ~x, ~y:z, ~(t : int) | ~x, .. | x, ~y, .. -> 0
	| M.(x) | M.[x] | M.[|x|] | M.{x} | M.() | M.[] | M.[||] -> 0
	| (module M) | (module M : S) | (module _) | (module M : S with type t = u) -> 0
	| (x [@a]) | x [@a] | A x [@a] | x, y [@a] | [%ext? p] | {%e|s|} -> 0
	| (+) | ( mod ) | (let*) | ( := ) -> 0
	| x when x > 0 && y -> 0

let (x, y) = p
let A x = p
let { a; b } = p
let [a; b] = p
let x :: y = p
let (x : int), y = p
let x as y = p
let (A x | B x) = p
let ( + ) a b = a
let () = ()
let f (x, y) [z] { t } (A u) (B : v) (lazy w) _ () "s" 1 'c' = 0
let f ~x ~y:(A z) ?t ?(u = 1) ?v:w ?v:(A w = 2) ?(z : int = 3) ~(k : int) = 0
