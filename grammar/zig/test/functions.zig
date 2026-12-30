// Functions and variables, with everything that can go before and after them.

fn nothing() void {}
pub fn add(a: u32, b: u32) u32 {
    return a + b;
}
fn trailing(
    a: u32,
    b: u32,
) void {}
fn unnamed(u32, []const u8, anytype) void {}
fn special(comptime T: type, noalias p: *T, _: anytype, comptime n: anytype) void {}
fn specialUnnamed(comptime type, noalias *u8) void {}
fn documented(
    /// The first.
    a: u8,
    /// The second,
    /// on two lines.
    b: u8,
) void {}

export fn exported() void {}
pub inline fn inlined() void {}
noinline fn never() void {}
extern fn declared(c_int) c_int;
pub extern "c" fn printf(format: [*:0]const u8, ...) c_int;
extern "c" fn onlyMore(...) void;
fn proto() void;

fn attributes() align(16) addrspace(.generic) linksection(".text") callconv(.c) noreturn {
    while (true) {}
}
fn inferred() !void {}
fn explicit() error{ Oops, Again }!u8 {}
fn named() Error!?*const u8 {}
fn typed(comptime T: type) if (T == u8) u16 else T {}
fn blockType() blk: {
    break :blk u8;
} {
    return 1;
}
fn switched(comptime n: u8) switch (n) {
    0 => u8,
    else => u16,
} {}

const a = 1;
var b: u32 = 2;
pub const c: []const u8 = "c";
threadlocal var d: u8 = 0;
pub threadlocal var e: u8 = 0;
export var f: u8 = 0;
extern var g: u8;
extern "c" const h: c_int;
pub extern "c" threadlocal var errno: c_int;
var i: u8 align(4) addrspace(.gs) linksection(".data") = undefined;
var j align(8) = @as(u8, 1);

const Callback = *const fn (?*anyopaque, u8) callconv(.c) void;
const Returns = fn () fn () void;
const Named = fn named(a: u8) void;
