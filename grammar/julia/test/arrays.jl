# In brackets, the space around an operator says if it is between two operands.
[a -b], [a - b], [a-b], [a -b + c d], [f (x)], [f(x)]
[a ' ' b'], [a :b], [a : b], [x ? y : z w], [!a !b], [a, -b]
[1 2; 3 4], [1; 2;; 3; 4], [;;], [], [1,], Int[], T[1 2 3]
[
    1 2 # one row
    3 4

    -5 +6
]
[a
 , b]
[
    f(x),
    g(y), # the last
]
{a, b}, {1 2}

# The begin and end of an index, and of a block in one.
a[end], a[begin:end-1], a[end÷2, f(end)], a[b[end], end]
a[(i = 1; end)], a[x -> x == end]
a[1; 2], a[i, :], a[i][j].k[end]

# Generators.
[x^2 for x in 1:10], [x + y for x = 1:3, y ∈ 1:3 if x != y]
[(x, y) for x in xs for y in x if y > 0]
sum(x for x in xs if x > 0; init = 0)
Dict(k => v for (k, v) in pairs(d))
[
    x
    for x in xs
]
f(@foo x for x in xs)
Int[i for i in 1:3]
