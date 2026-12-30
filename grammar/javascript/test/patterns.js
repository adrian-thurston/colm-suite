// Declared.
let { a } = b;
let { c, d: e, f = 1, g: h = 2, [i]: j, 'k': l, 3: m, ...n } = o;
let { p: { q: [r] } } = s;
let [t] = u;
let [v, , w = 1, [x], { y }, ...z] = a;
let [, ...aa] = a;
let [] = a, { } = b;
var [bb, , ] = a;
const cc = 1, { dd } = b, [ee] = c;

// Assigned.
[a, b] = [b, a];
[a.b, c[d], , e = 1, ...f.g] = h;
[[a], { b }] = c;
[...[a]] = b;
({ a } = b);
({ a, b: c.d, e: f = 1, g = 2, [h]: i[j], ...k } = l);
({ a: { b }, c: [d] } = e);
({ a: [b, c] = d, } = e);
a = [b] = c;
a = { b } = c;

// In a loop.
for (const [a, b] of c);
for (let { a, b } of c);
for ([a, b] of c);
for ({ a, b: c.d } of e);
for (a.b in c);
for (var ff in b, c);

// Not a pattern.
[a, b];
[a, b].c = d;
[a = 1, b];
({ a, b });
({ a, b }).c = d;
