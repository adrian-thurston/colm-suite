"plain", "with \"quotes\" and \$x", ""
"a $name and $(f(x, "nested $(y + 1) string")) end", "$x!"
"""
A "triple" quoted $string with $(a + "b") in it.
"""
""" ends with a quote \""""
'a', '\n', '\'', '"', 'α', '\u03b1', '"'
r"[a-z]+\d$"i, raw"C:\dir", b"bytes", v"1.12", r"""a "b" $c"""x
`ls -l $dir`, ```echo `a` ```, cmd`run`
A.r"x", var"a name" + var"end"
a', a.b', f(x)', [1 2]', a'b'

"The docstring of f."
f(x) = x

"""
Of a type.
"""
struct A
    "Of a field."
    x::Int

    "No docstring."

    y
end

"No docstring, for the empty line."

"Of g." g(x) = x

@doc "Of h."
h(x) = x

@doc raw"""
    Of $i.
""" i
