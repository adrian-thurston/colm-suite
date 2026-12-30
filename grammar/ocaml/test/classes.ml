class c = object end
class virtual c = object end
class ['a, +'b] c = object end
class c x ~y ?(z = 1) = object end
class c = d
class c = d x ~y:1
class c = ['a, int] M.d x
class c = fun x -> fun y z -> d x y
class c = let x = 1 in let rec f y = y in d x
class c = let open M in d
class c = (d : e)
class c : d = e
class c : int -> ?x:int -> y:int -> d = e
class c x : object method m : int end = object method m = x end
class c = object end and virtual d = object end

class c = object (self : 'self)
	inherit d
	inherit! M.d x as super
	val x = 1
	val mutable y : int = 2
	val! z = 3
	val virtual v : int
	val mutable virtual w : int
	val virtual mutable u : int
	method a = x
	method b x y = x + y
	method private c : int = 1
	method! d : 'a. 'a -> 'a = fun x -> x
	method e : type a. a -> a = fun x -> x
	method f x : int = y <- x; self#a
	method virtual g : int -> int
	method private virtual h : int
	method virtual private i : 'a. 'a -> 'a
	constraint 'self = < a : int; .. >
	initializer y <- 1; print y
	method z = {< x = 2; y >} [@@a]
	[@@@b]
	[%%c]
end

class type c = object end
class type virtual ['a] c = object ('self)
	inherit d
	inherit ['a] M.d
	val x : int
	val mutable virtual y : int
	method m : int -> int
	method private n : 'a. 'a -> 'a
	method virtual o : int
	constraint 'a = int
end
class type c = d and d = ['a] M.e
class type c = object end [@@a]

let o = object
	method m = 1
	method n = object (_) val x = 1 end
end
let x = o#m + (new c 1)#n#o 2
