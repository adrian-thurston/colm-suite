(* From the loosest to the tightest. *)
let sequence = a; b; c, (d; e;)
let assign = a := b := c, d
let tuple = a || b, c, d && e
let disj = a || b or c && d || e
let conj = a && b & c = d && e
let relation = a = b < c == d <> e |> f $ g != h
let concat = a ^ b @ c ^ d = e @@ f
let cons = a :: b + c :: d @ e :: f
let add = a + b - c +. d -. e +! f
let mul = a * b / c mod d land e lor f lxor g % h
let mixed = a + b * c - d / e
let pow = a ** b ** c lsl d lsr e asr f
let pow_in_mul = a * b ** c * d
let unary = - a ** b, - f x, -. a * b, + a + b, - - a, a - - b, ~- a + b
let app = f a b + g (h c) d
let nested = f (a, b) [c; d] {e = g h} (i; j)
let constructors = A, A b, A (b, c), M.A b :: c, `A, `A b, `A b + c
let assertion = assert a && b, lazy a + b
let prefix = !a + !b.c, !(a.b), !a.(i), !!a b, f !a !b
let hash = a#b, a#b#c d, a#b.c, a ## b ## c, a ## b.c, f a#b
let field = a.b.c, a.M.b, a.b.(c).d, f a.b c.d, a.(i).[j]
let compare = not a && b, not (a && b)

(* What a let, a fun, an if and so on take in, as an operand. *)
let let_operand = a + let x = b in x + c
let let_sequence = let x = a in b; c
let fun_operand = a >>= fun x -> b >>= fun y -> c; d
let if_sequence = if a then b else c; d
let if_dangling = if a then if b then c else d
let if_operand = if a then b else c + d, e
let if_tuple = if a then b, c
let if_assign = if a then b := c else d := e
let if_set = if a then b.c <- d; e
let match_nested = match a with b -> (match c with d -> e | f -> g) | h -> i
let match_sequence = match a with b -> c; d | e -> f; g
let match_operand = a :: match b with c -> d :: e
let try_operand = 1 + try a with b -> c + d
let set = a.b <- c, d; e.(f) <- g + h; i <- j; k#l
let set_nested = a.b <- c.d <- e
let set_if = a.b <- if c then d else e; f
let attributes = a + b [@x], (a + b) [@x], f a [@x], a :: b [@x] :: c
