let rec even n = n = 0 || odd (n - 1)
and odd n = n <> 0 && even (n - 1)

let bindings =
	let x = 1 in
	let y = 2 and z = 3 in
	let rec f x = g x and g x = f x in
	let (a, b), { c; _ } = pair and _ = () in
	let id : 'a. 'a -> 'a = fun x -> x in
	let typed : int = 1 and coerced : t :> u = v in
	let poly : type a b. a -> b = fun x -> x in
	let ~l:m, n = labeled in
	x

let binding_operators =
	let* x = a in
	let+ y = b and+ z = c in
	let* w in
	return (x + y)

let functions = [
	(fun x -> x);
	(fun x y : int -> x + y);
	(fun ~a ~(b : int) ~c:(d, e) ?f ?(g = 1) ?h:(i : int = 2) ?j:k () -> a);
	(fun (type a b) (x : a) (type c) -> x);
	(function 0 -> a | 1 | 2 -> b | n when n < 0 -> c | _ -> .);
	fun x -> function | A -> x | B -> x
]

let matching = match x, y with
	| Some x, None | None, Some x -> x
	| exception Not_found -> 0
	| effect Yield, k -> continue k ()
	| exception (Failure s | Invalid_argument s) when s = "" -> 1
	| _ -> assert false

let trying = try let x = f () in x with Not_found -> 0 | Exit -> 1

let loops =
	while !continue do step (); incr n done;
	for i = 0 to n - 1 do print i done;
	for _ = n downto 0 do () done

let conditionals =
	if a then b;
	if a then (b; c) else begin d; e end;
	if a then b else if c then d else e

let records = [
	{ a = 1; b = 2 }; { a; b; }; { r with a = 1; M.b; };
	{ a : int = 1; b : int }; { M.a = 1, 2; b = fun x -> x };
	{ (f x) with a = 1 }; { a.b with c }
]

let collections = [], [a], [a; b;], [| |], [|a; b|], [a, b; c], [(a; b)]

let units = (), begin end, (a), begin a end, (a : t), (a :> t), (a : t :> u)

let tuples = ~a, b, ~(c : int), ~d:e, ~f:(g h)

let labels = f ~a ~b:c ~(d : int) ?e ?f:g ~h:(i j) ~k:l.m ~n:!o

let objects =
	new c, new M.c x, object method m = 1 end, {< >}, {< x = 1; y >}, o#m x

let local =
	let open M in
	let open! M.N in
	let open struct let x = 1 end in
	let module N = F (X) in
	let module N (X : S) : T = struct end in
	let module _ = N in
	let exception E of int * string in
	M.(x + y), M.[x; y], M.[|x|], M.{x; y}, M.{<x>}, M.N.(), M.[], M.(+)

let first_class = (module M), (module M : S), (module F (X) : S with type t = u)

let unreachable = function _ -> .

let () = print_endline "a"; print_endline "b"
let _ = ignore 1
;;
print_string "an expression";;
let x = 1 ;;
x; y
