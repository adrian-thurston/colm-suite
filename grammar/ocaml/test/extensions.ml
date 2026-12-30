[@@@a]
[@@@a.b.c let x = 1 let y = 2]
[%%a]
[%%a x y; z]
[%%a type t = int] [@@b]
[%%a: int -> int]
[%%a? Some x when x > 0]
[%%a: val x : int type t]
{%%a|a string|}
{%%a.b id|a |} string|id}

let x = 1 [@@a] [@@b "c"]
let[@a] x = 1 [@@b]
let%a x = 1
let%a[@b] rec x = 1 and[@c] y = 2 [@@d]
let x = [%a] + [%a.b x] + {%a|s|} + {%a id|s|id}
let x = let%a y = 1 in let[@b] z = 2 in y
let x = (fun%a x -> x), (function%a x -> x), (fun[@b] x -> x)
let x = (match%a x with y -> z), (try%a x with y -> z), (if%a x then y else z)
let x = while%a x do y done; for%a i = 1 to 2 do y done; begin%a x end
let x = assert%a x, lazy%a x, new%a c, object%a end, (module%a M)
let x = let open%a M in let module%a N = M in let exception%a E in x
let x = a ;%a b
let x = x [@a] [@b], (x [@a]) y, f x y [@a], (x : t [@a])
let x = x [@a 1 + 2] [@a: int] [@a? _] [@a type t] [@if x] [@and.type]
let x = f (x [@a]) (fun x -> y [@b]) [@c]
type%a t = int
type[@a] t = int [@@b] and[@c] u = int
module%a M = N
module M = N [@a] [@@b]
module type%a S = T
open%a M
include%a M
exception%a E
external%a f : int = "f"
class%a c = d
class c = d [@a] [@@b]
class c = [%a]
type t = A of int [@b] | B [@a] | C [@@c]
type t = { x : int [@a]; y : int; [@b] }
