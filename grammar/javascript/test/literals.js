// Numbers.
[0, 1.5, .5, 5., 1e3, 1.5E-3, 1_000, 0xFf, 0b101, 0o17, 10n, 0xFn];
1..a;
1.0.a;

// Strings.
["a'b", 'a"b', '\'', "\"", '\\', 'a\
b', '\u{1F600}', '\x41', '// a', "/* a"];

// Templates.
``;
`a`;
`a${b}c`;
`a${`b${c}d`}e`;
`${{ a: { b: 1 } }.a}`;
`$a $ {b} $${c}$`;
`\`\${a}`;
`a
	b // c /* d ' "`;
`${a}${b}`;
`${function () { return `}` }}`;
a`\unicode`;

// Regular expressions.
[/a/, /[/\]]/gi, /\//, /(?<a>b)\k<a>/v, /a{1,2}/];

// Arrays and their holes.
[];
[,];
[a, , b];
[, , a, ];
[...a, b, ...c];

// Objects.
({ a, b: 1, 'c': 2, 3: 4, [d]: 5, ...e });
({ a() { }, get b() { }, set b(c) { }, async d() { }, *e() { }, async *f() { } });
({ get, set, async, static: 1, of });
({ get: 1, set: 2, async: 3, get() { }, set() { }, async() { } });
({ if: 1, class: 2, get if() { }, async [a]() { }, get 'b'() { }, get 1() { } });

// Names.
$; _; $a1; café; π; 变量; \u0061b; \u{62}c;
get; set; of; from; as; async; target; meta;
null; true; false; this;
