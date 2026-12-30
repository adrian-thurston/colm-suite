open M
open! M.N
open struct let x = 1 end
include M
include F (X)
include struct type t = int end

module M = N
module M = struct end
module M = struct let x = 1 type t = int module N = struct end end
module M : S = N
module M : sig val x : int end = struct let x = 1 end
module M (X : S) = N
module M (X : S) (Y : T) () (_ : U) : V = N
module _ = N
module M = F (X) (Y) ()
module M = F (G (X)) (struct type t = int end)
module M = functor (X : S) -> functor (Y : T) () -> F (X)
module M = (N : S)
module M = (F (X) : S with type t = int)
module M = (val m)
module M = (val m : S)
module M = (val m x : S :> T)
module M = [%ext] [@a]
module rec M : S = N and N : T = M

module type S
module type S = T
module type S = M.T
module type S = F(X).T
module type S = sig end
module type S = sig
	type t
	val x : t
	module M : S
	module N = M
	module type T
	include S with type t := t
end
module type S = functor (X : A) (Y : B) () -> C
module type S = (X : A) -> () -> C
module type S = A -> B -> C
module type S = (A -> B) -> C
module type S = T with type t = int and type 'a u = 'a list and module M = N
module type S = T with type t := int with module M := N.O
module type S = T with module type U = V and module type W := sig end
module type S = A -> B with type t = int
module type S = module type of M
module type S = module type of F (X) with type t = int
module type S = [%ext] [@a]

let x = 1
;;
open M;;
f x;;
module M = struct f x;; let y = 1;; g y end
