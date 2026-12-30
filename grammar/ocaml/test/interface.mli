(** An interface. *)
open M
open! M.N
open F(X)
include S
include S with type t := int
include module type of M

val x : int
val f : int -> ?x:int -> y:int -> int
val f : 'a 'b. 'a -> 'b
val ( + ) : int -> int -> int
val ( let* ) : 'a t -> ('a -> 'b t) -> 'b t
val x : int [@@deprecated "use y"]
external f : int -> int = "f" "g"

type t
type 'a t = A of 'a | B : int -> int t
type t = private { x : int }
type t += A of int
type t := int and u := string
exception E of int

module M : S
module M : sig end
module M (X : S) () : T
module M = N
module M := N.O
module _ : S
module rec M : S and N : T
module type S
module type S = sig val x : int end
module type S := T
class c : int -> object method m : int end
class virtual ['a] c : d and e : ['a] f
class type c = object inherit d method x : int end
[@@@a]
[%%a x]
val y : t;;
val z : t
