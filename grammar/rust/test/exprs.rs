// Expressions, patterns, statements and tokens.
#![allow(unused, unreachable_code, unconditional_recursion, path_statements)]

use std::collections::HashMap;

#[derive(Clone, Copy, PartialEq, PartialOrd, Default, Debug)]
struct S { a: i32, b: i32 }
struct T(i32, (i32, (i32, i32)));
#[derive(PartialEq, Debug)]
enum E { A, B(i32), C { x: i32 } }
const LO: u8 = 1;
const HI: u8 = 9;

fn literals() {
	let _ = (0, 1_000, 0xff_u8, 0o17i64, 0b1010_1010, 12usize, 0xE + 1, 1e3, 2.5, 1_0.0_1f32);
	let _ = (1.0e-7, 3E+2_f64, 2f32, 1., 7.0_f64);
	let _: f64 = 1. + 2.;
	let _ = ('a', '\'', '"', '\\', '\n', '\x7f', '\u{1F600}', 'é', '✓', ' ', b'x', b'\'');
	let _ = ("", "a \"quoted\" one", "back\\", "two\
		lines", "// not a comment", b"bytes\x00", c"see");
	let _ = (r"\", r#"a "quoted" one"#, r##"one "# in it"##, r#"  "#, br#"b"ytes"#, br"\", cr"c");
	let _ = 1.max(2) + 1i32.min(3); let _ = 2.0_f64.sqrt() + 2.0f64.powi(2);
	/* one /* two /* three */ */ still /**/ one */
	/***/ /**/ /* * / ** */
	let r#type = 1; let _x = r#type; let été = 2;
}

fn operators(a: i32, b: i32, c: i32, p: bool, q: bool) -> bool {
	let x = a + b * c - -a / b % c;
	let x = a << 2 | b >> 1 & c ^ !a;
	let x = a < b && b <= c || a > c && c >= b || a == b;
	let x = a as i64 as u8 as char;
	let x = a as usize >> 2;
	let x = (a as usize) < 3;
	let x = a - b as i32 * 2;
	let x = -a.pow(2) + (-a).pow(2);
	let mut y = 1; y += 1; y -= a; y *= 2; y /= 2; y %= 7; y ^= 1; y &= 3; y |= 8; y <<= 1; y >>= 1;
	let v: Vec<Vec<i32>>= vec![vec![1]]; let w: Option<i32>=None;
	let r = &a; let rr = &&a; let rrr = & & &a; let d = **rr + *r;
	let m = &mut y; *m = 3;
	let raw = 1; let e = &raw; let f = &raw const raw;
	let n = !p && !q || p & q | p ^ q;
	p && return q || p;
	*r == **rr && &a == r
}

fn ranges(v: &[i32], n: usize) {
	let _ = (0..n, 0..=n, ..n, ..=n, n.., .., n + 1..n * 2, ..n - 1);
	let _ = &v[1..]; let _ = &v[..n]; let _ = &v[..]; let _ = &v[n - 1..=n];
	for i in 0..n { drop(i) }
	for i in (0..n).rev() {}
	for i in 0.. { break }
	for i in 0..{ break }
	for i in n..n + 1 { { drop(i) } }
}

fn postfix(t: T, v: Vec<Vec<i32>>, f: fn(i32) -> fn(i32) -> i32) -> Result<i32, String> {
	let _ = t.1.1.0 + t.1 .0 + v[0][1] + f(1)(2) + t.0;
	let _ = v.iter().map(|x| x.len()).collect::<Vec<_>>().len();
	let _ = Vec::<Vec<i32>>::with_capacity(3); let _ = <Vec<i32>>::new();
	let _ = <i32 as Default>::default(); let _ = <<Vec<i32> as IntoIterator>::Item as Default>::default();
	let _ = Vec::<<Vec<i32> as IntoIterator>::Item>::new();
	let x: Result<i32, String> = Ok(1);
	let y = x.clone()?.abs() + x?;
	let _ = "12".parse::<i32>().map_err(|e| e.to_string())?;
	let _ = f as usize as *const u8;
	Ok(y)
}

fn structs(a: i32, m: HashMap<i32, i32>) -> S {
	let s = S { a, b: 2 }; let u = S { a: 1, ..s }; let v = S { ..Default::default() };
	let T { 0: first, .. } = T(1, (2, (3, 4))); let w = T { 0: 1, 1: (1, (2, 3)) };
	let e = E::C { x: { 1 } };
	if s == (S { a: 1, b: 2 }) { }
	if s.a == a { }
	if a == u.a { return s } { }
	while a < u.b { break }
	match a { a => { } }
	match (S { a, b: 1 }) { S { a: 1, .. } => {} S { .. } => {} }
	if vec![S { a, b: 1 }].len() > 0 { }
	if [S { a, b: 2 }; 2].is_empty() { }
	if { let k = S { a, b: 3 }; k.a > 1 } { }
	if (|| S { a, b: 3 })() == s { }
	for x in [a] { x; }
	S { a, b: a, }
}

fn blocks(mut a: i32, p: &mut i32, o: Option<i32>) -> i32 {
	if a > 1 { a = 2; }
	*p = 3;
	match a { _ => {} }
	(a, a);
	if a > 2 { 1 } else if a > 3 { 2 } else { 3 };
	unsafe { a = 3 }
	&a;
	{ a = 4 }
	[a, a];
	loop { break }
	-a;
	match a { 1 => "x", _ => "y" }.len();
	if true { vec![1] } else { vec![] }.len();
	let x = if a > 1 { 1 } else { 2 } + 3;
	let y = 'outer: loop { 'inner: loop { break 'outer 5 + 1; } };
	let z = 'block: { if a > 1 { break 'block 1; } 2 };
	'rows: for i in 0..3 { for j in 0..3 { if j > i { continue 'rows; } } }
	while let Some(x) = o { break; }
	let Some(k) = o else { return 0 };
	let w: i32; w = 1; let (mut q, _r) = (1, 2); (q, _) = (3, 4); [q, ..] = [1, 2, 3];
	#[allow(unused)] let att = 1; #[cfg(any())] { nothing() } #[cfg(all())] drop(1);
	let arr = [#[cfg(any())] 1, 2];
	fn nested() -> i32 { 1 }
	const INNER: i32 = 3; struct Local; use std::mem::swap;
	macro_rules! add { ($a:expr, $b:expr) => ($a + $b); }
	println!("{} {x:?}", add!(1, 2)); eprintln!["{}", 1]; assert!{ true } ;;
	const { 1 + 1 };
	if let Some(1 | 2) | None = o && a > 1 {}
	return if a > 1 { 1 } else { 2 };
}

fn chains(o: Option<i32>, b: bool) -> i32 {
	if let Some(x) = o && x > 1 && let Some(y) = o && b { return x + y }
	while b && let Some(x) = o { return x }
	0
}

fn patterns(n: u8, e: E, r: &(i32, &str), s: &[u8], c: char, p: S) -> i32 {
	match n { 0 => 1, 1..=3 | 7 => 2, LO..=HI => 3, 10..20 => 4, 200.. => 5, _ => { 6 } };
	match -1i32 { -5..=-1 => {} ..=-6 => (), 0 | 1 => {}, _ if n > 1 && n < 3 => {}, x => drop(x) }
	match e { E::A => 1, E::B(x @ (1 | 2)) => x, E::B(ref x) => *x, E::C { x: y @ 1..=5 } => y, E::C { x } => x };
	match r { (1, "a") | &(2, "b") => {} (_, s) if s.len() == S { a: 1, b: 1 }.a as usize => {} _ => {} }
	match s { [] => 0, [a] => 1, [first, .., last] => 2, [a, rest @ ..] => 3 };
	match c { 'a'..='z' | 'A'..='Z' => {}, '\'' => {} _ => {} }
	let S { a: ref aa, mut b, .. } = p; let &&x = &&1; let ((a, _), b) = ((1, 2), 3); let x = 3;
	match n { std::u8::MAX => 1, <u8>::MIN => 2, _ => 3 }
}

fn closures(v: Vec<i32>) -> impl Fn(i32) -> Box<dyn Fn(i32) -> i32> {
	let a = |x: i32| x + 1; let b = |x: i32| -> i32 { x * 2 }; let c = || (); let d = move || v.len();
	let e = |&(ref x, y): &(i32, i32), S { a, .. }: S| x + y == a || false;
	let f = [3, 1].iter().filter(|x| **x > 1 && **x < 9).count();
	std::thread::spawn(move || { a(1) }); drop(&|x: i32| x == 1 || x == 2); let g = &mut || 1;
	move |x| Box::new(move |y| x + y)
}

async fn waits(f: impl std::future::Future<Output = i32>) -> i32 {
	let a = async { 1 }; let b = async move { a.await + f.await }; let c = async |x: i32| x;
	b.await + c(1).await
}

fn main() {}
