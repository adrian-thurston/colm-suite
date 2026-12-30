// Literals and names, comments, and text that isn't ASCII.

const integers = .{ 0, 7, 1234, 1_000_000, 0b0, 0b1010_1010, 0o17, 0o7_7, 0xff, 0xDEAD_beef };
const floats = .{ 0.0, 1.5, 1_0.2_5, 1e10, 1E+10, 1.5e-1_0, 0e0, 1e05 };
const hex_floats = .{ 0x1.8, 0x1.8p3, 0x1P-3, 0xa.bp+1_0, 0x1p05 };
const ranges = a[1..2];
const of_number = a[1.5..];

const chars = .{ 'a', ' ', '"', '\'', '\\', '\n', '\r', '\t', '\x7f', '\u{1F600}' };
const strings = .{ "", "a b", "\"", "'", "\\", "\n\r\t\'", "\x00\xff", "\u{e9}\u{10ffff}" };
const not_comments = .{ "// a", "/// b", "//! c", '/' };
const lines =
    \\one
    \\  "two" \n // not a comment
    \\
    \\
;
const lines_apart = f(
    \\one
    // This is a comment.
    \\two
, a);

const @"a name" = @"other name" + @"\x41\u{42}" + @"";
const almost_keywords = .{ iff, fn_, _, __, _1, If, structs, error_, anytype_, usingnamespace, async };
const almost_builtins = .{ @import("a"), @a1_() };

// é ∆ 😀 in a comment.
/// é ∆ 😀 in a doc comment.
const not_ascii = .{ "é ∆ 😀", 'é', '∆', '😀' };
const not_ascii_lines =
    \\é ∆ 😀
;

//
//// Four slashes start a plain comment.
////! This too.
///
///! A doc comment, which has a ! in it.
/// // The same.
const documented = 1; // After the end.
const divided = a / b; // c
const a = b //
    + c;
