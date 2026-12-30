// Everything modernize.lm rewrites, and what it must leave alone.
#![allow(unused)]

struct Point { x: i32, y: i32 }

const NAMES: &'static [&'static str] = &["a", "b"]; // kept
static TITLE: &'static str = "try!(x)";
const PLAIN: &str = "";
const MUTABLE: fn(&'static str) = drop;

impl Point {
	const ORIGIN: &'static str = "origin";

	fn new(x: i32, y: i32) -> Point { Point { x: x, y: /* why */ y /* because */ } }
	fn valid(self) -> Result<Point, std::num::ParseIntError> { Ok(self) }
	fn swap(self) -> Point { let Point { x: x, y: y } = self; Point { x: y, y: x } }
	fn same(self) -> Point { Point { x: self.x, y: -self.y } }
}

fn read(path: &str) -> Result<Point, std::num::ParseIntError> {
	let x = try!(path.parse::<i32>()); // the first
	let y = try!(try!(Ok(path.parse::<i32>())) /* inner */) + 1;
	let z = -try!(if x > 1 { Ok(1) } else { Ok(2) });
	let s = r#try!(Ok(1) as Result<i32, std::num::ParseIntError>).pow(2);
	if try!(check(Point { x: x, y: y })) { try!(Point { x: x, y: y }.valid()); return Ok(Point { x: x, y: 1 }) }
	Ok(Point { x: match x { 0 ... 9 => 1, 10...19 => 2, 20..=29 => 3, _ => 4 }, y: y, })
}

fn check(p: Point) -> Result<bool, std::num::ParseIntError> { Ok(p.x > p.y) }

fn main() {}
