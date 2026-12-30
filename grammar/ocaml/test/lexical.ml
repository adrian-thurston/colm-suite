(* Comments (* nest *), and "strings *)" in them don't end them, nor do
   {|quoted *) strings|}, {id|ones |} with *) a name|id} or '"' characters. *)
(** A documentation comment is a comment too. *)
(**)
let ints = [1; 1_000; 0xFF; 0Xdead_beef; 0o17; 0b1010; 12l; 12L; 12n; 3g]
let floats = [1.; 1.5; 1e10; 1.5E-3; 0x1.8p3; 1_0.0_1; 2.5k]
let chars = ['a'; '"'; '\''; '\\'; '\n'; '\065'; '\x41'; '\o101'; '('; ' ']
let strings = [""; "a\"b"; "\\"; "tab\tand \065\x41\u{1F600}"; "one \
    line"; "(* no comment *)"]
let quoted = [{||}; {|a "b" \ |c|}; {id|has |} in it|id}; {a|x|b}|a}; {a||a|a}]
let labels ~a ~b:c ?d ?e:(f = 1) () = f ~a ~b:c ?d ?e:None
let primes = a' :: b'' :: x'y :: _z :: _' :: []
let type_variables : 'a -> 'b_1 -> 'c_' = fun (x : 'a) 'b' -> f 'c' x
let raw = \#let + \#match
let accents = été + naïve + Élan.x
let operators = a <=> b, a @@ b, a |> b, a >>= b, a ** b, a ## b, !!a, ?!b, ~~c
let names = ( + ), ( * ), ( ~- ), ( mod ), (!), ( .%() ), ( .%[]<- ), ( let* ),
	( and+ ), ( := ), ( :: )
let no_space=a<-1
let minus = a-1, a -1, a - 1, (-1), f (-1), -1, - 1., -a.b, a.(-1)
let dots = a.b, a.(b), a.[b], a.{b}, a.{b, c}, a.%(b), a.%[b; c], M.a, M.(a), 1.
# 100 "elsewhere.ml"
let after_a_line_directive = 1
let last = () (* no newline at the end *)