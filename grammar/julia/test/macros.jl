@m; @m a; @m a b c; @m(a, b); @m (a, b); @m (a) b; @m[1 2]; @m [1] x; @m{T}
@m a -b, c; @m a - b c; @m x = 1 y; @m a, b = c, d; @m a => b "s"
@time f(x) + 1
@inline function f(x) x end
@assert x == 1 "message"
@a @b x @c
Base.@time @Base.time x
A.B.@m x y
x = @m y + 1 z
x && @m a b
-@m x
f(@m, @m x, @__MODULE__)
f(@m a,
  b)
(@m a
)
(@doc "Of f."
f)
[@m a b
 @m c]
@m if x y end z
@m f(x) do y y end
@m begin
    x
end y
@. y = a * x + b
@v1.0 x
@m for i in 1:3 i end
[@m x for x in xs]
@eval begin $x end
@var"a b" x
:(@m a b)
:@m x
@+ 1 2
