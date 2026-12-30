// Code that rustc parses, though it doesn't all compile.
fn nesting() -> Result<Vec<Box<dyn Fn() -> Vec<Vec<u8>>>>, ()> {}
fn double_refs(x: &&str, y: &&mut u8, g: impl Fn(&&u8) -> &&u8) {}
fn generics<'a, 'b: 'a, T: 'a + Copy = u8, const N: usize>() where 'b: 'a, T:, {}
type Projected = <T as B>::C<u8>::D;
type Object = dyn for<'a> Fn(&'a u8) -> u8 + Send;
impl<T> !Send for S<T> {}
pub(crate) struct A(pub (crate) u8, pub (u8, u8));

fn exprs() {
	let x = #[a] 1;
	x.0.0.0.0.0; 1..2; a..=b; x.0..x.1; 1.0.x(); 1.e5(); 0x1.x;
	loop {} - 1;
	x = y = z; x += return; return || 1; let z = return;
	return |x| x || y;
	p && |x| x || y;
	a::<u8>(1) < b as u8; (a as u8) < b; a >= b; a >>= b; a < <u8>::MIN;
	let x = if a { b } else { c }.d; f()(); (f)(); x[1](2)?.g::<T>(3).await?;
	async move {}.await; x as fn() -> u8; &x as &dyn A; union.x; raw + 1;
	match r { A => |x| x + 1, B => return, C if a => break, D => {} (e, f) => {} -1 => {} }
	m!(1 .. 2 $x #[a] ~ 'a' 'b >>= ); m![]; m!{}
}

fn heads() {
	if x == (S {}) {}
	if let S { a } = s {}
	if S::a { }
	match S::<u8>::N {}
	match x.. {}
	for y in ..{}
	if let A(x) | B(x) = y {}
	while a < b && let P { x } = q { }
	if f(S { a }) { }
	if x { a } { b }
}
