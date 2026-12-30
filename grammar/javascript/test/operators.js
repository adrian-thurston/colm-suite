// Precedence, and the side each operator groups on.
a + b * c - d;
a - b - c;
a ** b ** c;
(-a) ** b;
a || b && c | d ^ e & f == g < h << i + j * k;
a ?? b ?? c;
a = b = c;
a ? b : c ? d : e;
a ? (b, c) : d;
a, b, c;
a ? b : c, d;

// Unary ones, and the ones that need a line end or a space.
!a instanceof b;
typeof void delete a.b;
- -a + +b;
a+ ++b;
a++ + ++b;
a-- - --b;
~a, !!b;
await a;

// Every binary one.
a == b, a != b, a === b, a !== b;
a < b, a > b, a <= b, a >= b, a in b, a instanceof b;
a << b, a >> b, a >>> b;
a % b / c;

// Every assignment.
a += b; a -= b; a *= b; a /= b; a %= b; a **= b;
a <<= b; a >>= b; a >>>= b; a &= b; a |= b; a ^= b;
a &&= b; a ||= b; a ??= b;

// A regular expression, or a division.
a / b / c;
a = /b/ / c;
(a) / b / c;
a[0] / b / c;
a++ / b / c;
/a/g.test(b);
f(/a/, /[/]\/(b)/u);
{ } /a/g;
if (a) /b/.c;
x = { } / 1;
!/a/;

// A ?. or a ? and a number.
a?.b;
a?.5:1;

// Members, calls and new.
a.b.c;
a.b[c](d).e;
a?.b?.[c]?.(d).e(f);
new a;
new a.b;
new a.b(c).d;
new new a(b)(c);
new (a())(b);
new a[b]`c`;
a`b``c`;
a.if.class;
import.meta.url;
import('a').then(b);
f(...a, b, ...c,);
({ }).a;
