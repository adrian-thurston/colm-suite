#!/usr/bin/env run-cargo-script
//! Items of every kind.
#![allow(dead_code, unused_imports, unused_variables, unused_mut)]

extern crate core;
extern crate alloc as heap;

use std::collections::{self, hash_map::{Entry, HashMap}, BTreeMap as Tree};
use std::fmt::{Debug, Display};
use ::std::cmp::*;
use {std::rc::Rc, std::sync::Arc,};
use self::inner::deep as _;
pub(crate) use std::mem;

/// A documented struct.
#[derive(Debug, Clone, PartialEq)]
pub struct Point<T = i32> {
	pub x: T,
	pub(crate) y: T, // no comma needed below
	#[doc = "last"] z: Option<Box<Point<T>>>
}

struct Unit;
struct Pair(pub i32, (u8, u8));
struct Tagged<'a, T: 'a + ?Sized, const N: usize>(&'a T, [u8; N]) where T: Debug;
struct Defaulted<const N: usize = 3, const B: bool = { !false }>;
struct Where<T> where T: Fn(i32) -> i32 + Send, for<'a> &'a T: Sized, { f: T }

#[repr(C)]
union Bits { int: u32, float: f32 }

#[repr(u8)]
enum Shape {
	Empty = 1 << 0,
	#[allow(unused)]
	Circle(f64) = 2,
	Rect { w: f64, h: f64, },
}

enum Never {}

pub(in crate) mod nested {}

mod inner {
	#![allow(non_snake_case)]
	pub mod deep { pub(super) fn f() {} pub(in super::super) fn g() {} }
	pub fn union(auto: u8) -> u8 { let raw = auto; let safe = raw; safe }
}

const LIMIT: usize = 10;
const _: () = assert!(LIMIT > 3);
static NAME: &'static str = "name";
static mut COUNT: u32 = 0;

type Callback<'a> = Box<dyn Fn(&str, u8) -> Result<(), std::fmt::Error> + Send + 'a>;
type Raw = unsafe extern "C" fn(*const u8, len: usize, ...) -> *mut u8;
type Higher = for<'a> fn(&'a str) -> &'a str;
type Row = (u8, [u16; 4], &'static [u32], (), (i64,), fn());

trait Shapes: Debug + 'static {
	const SIDES: usize;
	const DEFAULT: usize = 4;
	type Unit: Default + Copy;
	type Lend<'a>: Iterator<Item = &'a u8> where Self: 'a;

	fn area(&self) -> f64;
	fn name(&self) -> String { String::from("shape") }
	fn grow(&mut self, by: f64) where Self: Sized;
	fn consume(self: Box<Self>);
	fn long<'a>(&'a mut self, other: Vec<Vec<u8>>) -> &'a u8;
	fn new() -> Self where Self: Sized;
}

unsafe trait Danger {}
unsafe impl Danger for Unit {}
unsafe impl<T> Send for Point<T> where T: Danger {}

impl<T: Clone> Point<T> {
	pub const ZERO: u8 = 0;

	pub const fn get(&self) -> &T { &self.x }
	pub(crate) async fn later(self) -> T { self.x }
	#[inline]
	#[must_use]
	unsafe fn poke(&mut self, Point { x, y: _, .. }: Point<T>) { self.x = x; }
}

impl<'a, T, const N: usize> Drop for Tagged<'a, T, N> where T: Debug + ?Sized {
	fn drop(&mut self) {}
}

impl<T> std::ops::Index<usize> for Where<T>
where
	T: Fn(i32) -> i32 + Send,
	for<'a> &'a T: Sized,
{
	type Output = u8;
	fn index(&self, i: usize) -> &<Self as std::ops::Index<usize>>::Output { &0 }
}

fn assoc<I>(i: I) -> Option<<I as Iterator>::Item> where I: Iterator<Item: Copy> { None }
fn split<T: Iterator>(v: Vec<<T as Iterator>::Item>) -> Vec<Vec<T::Item>> { vec![v] }
fn arr<const N: usize>() -> [u8; N] { [0; N] }
fn call_arr() -> [u8; 4] { arr::<{ 2 + 2 }>() }
fn neg<const I: i8>() {}
fn call_neg() { neg::<-1>(); neg::<3>() }
fn opaque<'a>(x: &'a u8) -> impl Fn() -> u8 + use<'a> { move || *x }
fn dynamic(f: &(dyn Fn() + Send), g: &mut dyn FnMut(u8)) {}
fn tuple((a, b): (u8, u8), [c, .., d]: [u8; 4], &e: &u8, _: ()) -> ! { loop {} }
extern "C" fn callback(x: i32) {}

unsafe extern "C" {
	pub safe fn abs(x: i32) -> i32;
	unsafe fn printf(format: *const u8, ...) -> i32;
	static environ: *const u8;
}

macro_rules! maximum {
	($x:expr) => { $x };
	($x:expr, $($rest:expr),+ $(,)?) => {{
		let a = $x; let b = maximum!($($rest),+);
		if a > b { a } else { b }
	}};
}

macro_rules! empty { () => {} }
empty!();
empty! {}
thread_local! { static LOCAL: std::cell::Cell<u8> = const { std::cell::Cell::new(1) }; }

fn main() {}
