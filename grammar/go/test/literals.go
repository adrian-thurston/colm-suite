// The file starts with a byte order mark, which Go allows.
package literals

// Letters and digits from all of Unicode, in names.
var treeß, 世界, _x9, Ünïcödé, x٣ int

var ints = []int{
	42,
	4_2,
	0600,
	0_600,
	0o600,
	0O600, // second character is capital letter 'O'
	0xBadFace,
	0xBad_Face,
	0x_67_7a_2f_cc_40_c6,
	0b1011,
	0B_1,
	0,
	00,
}

var big = 170141183460469231731687303715884105727 + 170_141183_460469_231731_687303_715884_105727

var floats = []float64{
	0.,
	72.40,
	072.40, // == 72.40
	2.71828,
	1.e+0,
	6.67428e-11,
	1E6,
	.25,
	.12345E+5,
	1_5.,         // == 15.0
	0.15e+0_2,    // == 15.0
	0x1p-2,       // == 0.25
	0x2.p10,      // == 2048.0
	0x1.Fp+0,     // == 1.9375
	0X.8p-0,      // == 0.5
	0X_1FFFP-16,  // == 0.1249847412109375
	0x15e-2,      // == 0x15e - 2 (integer subtraction)
}

var imaginary = []complex128{
	0i,
	0123i, // == 123i for backward-compatibility
	0o123i,
	0xabci,
	0.i,
	2.71828i,
	1.e+0i,
	.12345E+5i,
	0x1p-2i,
	089i,
}

var runes = []rune{
	'a',
	'ä',
	'本',
	'\t',
	'\\',
	'\000',
	'\007',
	'\377',
	'\x07',
	'\xff',
	'\u12e4',
	'\ud7ff',
	'\U00101234',
	'\'', // rune literal containing single quote character
	'"',
	'`',
}

var strings = []string{
	``,
	`abc`, // same as "abc"
	`\n
\n`, // same as "\\n\n\\n"
	`"quoted" // not a comment`,
	"",
	"\n",
	"\"", // same as `"`
	"\\", "\\\"", // the first ends before the comma
	"Hello, world!\n",
	"日本語",
	"\u65e5本\U00008a9e",
	"\xff\u00FF",
	"/* not a comment */ // nor this",
	"it's",
}
