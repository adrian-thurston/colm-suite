import A
import A, B.C, ..D, ...E.F
import A: b, c as d, @m, +, ==, $e
import A.b as c, D as E
import Base.+, Base.:-, Base.==, Base.@time
import Base: (*), !, &,
    <, # comments can come between names
    >
using A, B
using .A: x
using $A, $(A.B)
export a, @m, +, ∘,
    b
public a, ⊕
import A; import B
if x import C end
@m import A: b, c
x = 1
as = outer = mutable = abstract = type = 2
f(as, outer)
