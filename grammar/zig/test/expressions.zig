// Expressions: what each operator takes, and what goes with what.

const levels = a or b and c == d & e << f + g * !h;
const levels_back = !a * b + c << d & e == f and g or h;
const comparisons = .{ a == b, a != b, a < b, a > b, a <= b, a >= b };
const bitwise = a & b ^ c | d orelse e catch f;
const shifts = a << b >> c <<| d;
const additive = a + b - c ++ d +% e -% f +| g -| h;
const multiplicative = a * b / c % d ** e *% f *| g || h;
const group = (a + b) * (c - (d));
const left = a - b - c;
const mixed = a + b * c - d / e;
const ors = a or b or c and d and e;

const prefixes = .{ !a, -a, ~a, -%a, &a, try a, - -a, !!a, -~a, &&a };
const prefix_first = -a + -b * -c.d;
const try_first = try a + try b.c();
const address = &a.b[c];
const catches = a catch |err| b(err) catch c;
const catch_return = a catch return b + c;
const orelses = a orelse b orelse return;
const caught = a() catch |err| if (err == error.A) b else c;

const suffixes = a.b.c.*.?.d(e)[f](g, h,).i;
const spaced = a. ?;
const calls = a()(b)(c, d);
const index = a[b][c + d];
const slices = .{ a[b..], a[b..c], a[b.. :0], a[b..c :0], a[1..][0..2] };
const builtins = .{ @This(), @as(u8, 1), @min(a, b, c,) };
const deref = a.*.b.* + c.*;

const inits = .{
    .{},
    T{},
    .{ 1, 2, 3 },
    .{ 1, },
    .{ .a = 1, .b = 2 },
    .{ .a = .{ .b = 1 }, },
    T{ 1, 2 },
    T{ .a = 1 },
    a.b(c){ .d = e },
    [3]u8{ 1, 2, 3 },
    [_]u8{1} ** 3,
    [_:0]u8{},
    []const u8{},
    struct { x: u8 }{ .x = 1 },
    *const T{},
    &[_]u8{ a, b },
};
const init_suffix = (T{}).a;
const init_field = .{ .a = b, .@"c d" = e };

const ifs = if (a) b else c;
const if_none = f(if (a) b);
const if_nested = if (a) if (b) c else d else e;
const if_last = if (a) b else c + d;
const if_chain = if (a) b else if (c) d else e;
const if_capture = if (a) |b| b else |err| err;
const if_blocks = if (a) { b(); } else { c(); };
const if_second = a + if (b) c else d + e;

const labeled = blk: {
    break :blk 1;
};
const plain = {};
const jumps = {
    _ = a orelse break;
    _ = a orelse break :b;
    _ = a orelse break :b c + d;
    _ = a orelse break c;
    _ = a orelse continue;
    _ = a orelse continue :b;
    _ = a orelse return c + d;
    _ = comptime a + b;
    _ = nosuspend a + b;
    _ = resume a;
};

const for_else = for (a) |x| {
    if (x) break x;
} else 0;
const for_label = outer: for (a, 0..) |x, i| b else c;
const for_inline = inline for (a) |x| x else y;
const while_else = while (a) |x| : (i += 1) x else |err| err + 1;
const while_label = outer: inline while (a) b else c;

const switched = switch (a) {
    1, 2 => b,
    3...4 => |x| x + 1,
    else => c,
} + 1;
const switched_field = switch (a) { else => b }.c;
const switched_label = again: switch (a) { else => continue :again 1 };

const closest = .{ a.b{ .c = d }, !a{}, a{} == b{} };
const error_value = error.Foo == error.@"b c";
const unreachables = a orelse unreachable;
const merged = error{A} || error{B} || C;
const literal = .a == .@"b c";
