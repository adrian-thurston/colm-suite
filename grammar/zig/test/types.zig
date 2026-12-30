// Types, as they are written after a colon and as expressions.

const optional: ?u8 = null;
const optionals: ??*?u8 = null;
const pointers: struct {
    *u8,
    *const u8,
    *volatile u8,
    *allowzero u8,
    *align(4) u8,
    *align(4:2:1) u8,
    *addrspace(.gs) u8,
    *allowzero align(@alignOf(T)) addrspace(.gs) const volatile u8,
    *volatile const align(4) u8,
    **u8,
    **const *u8,
    ***const u8,
} = undefined;
const many: struct {
    [*]u8,
    [*]const u8,
    [*:0]const u8,
    [*:.{ .a = 1 }]align(4) u8,
    [*c]u8,
    [*c]const volatile u8,
    [*c][*c]u8,
} = undefined;
const slices: struct {
    []u8,
    []const u8,
    [:0]const u8,
    [:a + b]align(4) allowzero u8,
    [][]u8,
    []?*[]const u8,
} = undefined;
const arrays: struct {
    [3]u8,
    [a + b:0]u8,
    [2][3]u8,
    [c]u8,
    [blk: { break :blk 3; }]u8,
    [if (a) 1 else 2]u8,
    [2]*u8,
    [a: { break :a 1; }:0]u8,
} = undefined;
const errors: struct {
    error{}!u8,
    error{A}!u8,
    error{ A, B, }!u8,
    anyerror!void,
    E!?u8,
    a.b.E!F!u8,
    @TypeOf(a)!u8,
} = undefined;
const Documented = error{
    /// The first.
    First,
    /// The second,
    /// on two lines.
    Second,
    Third,
};
const function: fn () void = undefined;
const functions: struct {
    *const fn (a: u8, u8) callconv(.c) u8,
    *const fn (...) void,
    *const fn () !void,
    ?fn () anyerror!void,
} = undefined;
const names: struct {
    a.b.C,
    f(u8),
    f(u8).T,
    std.ArrayList([]const u8),
    @TypeOf(a),
    @Vector(4, u8),
    anyframe,
    anyframe->u8,
    struct { u8 },
    enum { a },
    (u8),
} = undefined;

var conditional: if (a) u8 else u16 = 0;
var conditional_capture: if (a) |b| b else |err| err = 0;
var chosen: switch (a) {
    1 => u8,
    else => u16,
} = 0;
var computed: comptime T(u8) = 0;
var blocked: blk: {
    break :blk u8;
} = 0;
var looped: for (a) |x| x else u8 = 0;
var looped_label: outer: inline for (a, 0..) |x, i| x else u8 = 0;
var waited: while (a) |x| : (i += 1) x else |err| err = 0;
var waited_label: outer: while (a) x else y = 0;

var conditional_only: if (a) u8 = 0;
var looped_only: for (a) |x| x = 0;
var waited_only: inline while (a) x = 0;

const as_values = .{ ?u8, *u8, []const u8, [3]u8, E!u8, [*:0]u8, anyframe->u8 };
const compared = T == []const u8 and U != ?*u8;
const union_of = A!B == C;
