module Example

#= Comments #= nest =# =#
const N, M = 1, 2
global x::Int = 1
global a, b
abstract type Shape{T} <: Any end
primitive type Byte <: Integer 8 end
struct Empty end
mutable struct Point{T<:Real} <: Shape{T}
    x::T
    const y::T
    @atomic z::Int
    Point{T}(x, y) where T = new{T}(x, y)
end

function f end
function f(x::T, y = 1, zs...; key = 2, rest...)::T where {T <: Real}
    local s = 0
    for i in 1:3, (j, k) = pairs(y) s += i end
    for outer i = 1:3
        i == 2 && continue
        i > 2 || break
    end
    while true break end
    if x < y return x elseif x == y
        return
    else y end
    if x -y end
    s
end
function (p::Point)(x) -x end
function f(x) :x end
(x::Int, y; z = 1) -> x + y
function (x, y)
    x, y
end
macro m(ex...) esc(ex) end
Base.:+(a::Point, b::Point) = Point(a.x + b.x, a.y + b.y)

r = try
    open(path) do io, mode
        read(io)
    end
catch e
    e isa IOError || rethrow()
    nothing
else
    1
finally
    close(io)
end
try f() catch; end
try f() finally g() end

let x = 1, y = x
    x + y
end
let; x end
let
    x
end
map(xs) do x; x + 1 end'
map(do_it, xs) do (a, b)
    a + b
end.x
begin a; b end, (a; b), (a; b = 1), (; a, b = 2), (a = 1, b), ()
quote
    $x + $(f(y)) + $(esc(z))...
    :($a.$b = $(Expr(:call, :f, args...)))
end
ends = endpoint = iffy = in_x = 1
x = if a b else c end + 1

end # module Example
