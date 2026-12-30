# Precedence, from the loosest to the tightest.
f = x -> y = x + 1
a, b = b, a
x, = pair
a, (b, c...) = 1, (2, 3, 4)
c = a ? b : c ? d : e, f
c = a == 'a' ? :b : :c
x += y ~ z
"key" => a ? b : c
a --> b --> c
a || b && c || return a, b
a < b <= c != d === e
x in xs && y ∈ ys && z ∉ zs && w isa T
data |> sort |> f <| g
1:2:n+1
a..b
a + b - c ⊕ d | e ⊻ f
a * b / c % d ÷ e & f ∘ g \ h
1//2x + 1 << 3 >>> 2
-x^2 + 2^-y - 2^3x^n
!a & ~b, √x, ∛2y, +(a, b), - 1, ¬p
a .+ b .* c .^ d .== e .&& f .|| .!g
x .= y .+= 1
a +₁ b ⊗′ c
A' * B'' - a.b'^2
x::Int = 1; ::Type{T}; &x
x::Vector{T} where T <: Real
x where {T, S<:T, Int <: U <: Real} where V>:Int

# Operators as names.
map(+, xs, -), reduce(*, xs; init = 1), (==), [+, -, !]
Base.:+(a, b), a.:(==), :+, :(:), :(=>), :., (:), x[:]
f(op = +, ! = 4)
<:(A, B), T{<:Integer, >:Int}
sort(xs, lt = <)

# Numbers.
1_000, 0xff_ff, 0b1010, 0o17, 1.5e-3, 1f0, .5, 1., 0x1.8p3, 1e10
1.:3, 1:3, 1..3, 2x, 2(x + 1), (a)b, 1.5x', 3.0im, 2π
