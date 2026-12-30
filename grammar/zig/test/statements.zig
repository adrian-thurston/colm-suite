// Statements. One that starts with a block, an if, a loop or a switch ends
// where that does, and needs no semicolon.

fn declarations() void {
    const a = 1;
    var b: u8 align(4) = 2;
    comptime var c = 3;
    comptime var d: u8 = 4;
    const e, var f: u8 = pair();
    x, const g = pair();
    x.y, z[1], var h = triple();
    const m, var n: u8, x, y[0], const o = five();
    const i, x = pair();
    comptime var j, var k = pair();
    comptime x, const l = pair();
}

fn assignments() void {
    a = b;
    a += b; a -= b; a *= b; a /= b; a %= b;
    a <<= b; a >>= b; a &= b; a ^= b; a |= b;
    a +%= b; a -%= b; a *%= b;
    a +|= b; a -|= b; a *|= b; a <<|= b;
    a, b = .{ b, a };
    a, b.c, d[0], _ = four();
    comptime a, b = pair();
    comptime a = b;
    comptime a += b;
    _ = a;
    a.b.* = c orelse d;
}

fn blocks() void {
    {}
    { a(); }
    outer: {
        break :outer;
    }
    comptime {
        a();
    }
    comptime outer: {
        break :outer;
    }
    comptime a();
    comptime if (a) b() else c();
    nosuspend {
        a();
    }
    nosuspend a();
    suspend {
        a();
    }
    defer a();
    defer {
        a();
    }
    defer if (a) b();
    defer a = b;
    errdefer a();
    errdefer |err| b(err);
    errdefer |err| {
        b(err);
    }
}

fn ifs() void {
    if (a) b();
    if (a) b() else c();
    if (a) {
        b();
    }
    if (a) {} else {}
    if (a) {} else b();
    if (a) b = c else {
        d();
    }
    if (a) {} else if (b) {} else if (c) d() else e();
    if (a) if (b) c() else d();
    if (a) |x| {
        b(x);
    } else |err| {
        c(err);
    }
    if (a) |*x| x.* = 1 else |_| {}
    if (a) return;
    if (a) return b else return c;
    if (a) {}
    -b;
    if (a) {}
    .{ 1, 2 };
    if (a) while (b) c() else for (d) |x| e(x);
}

fn loops() void {
    while (a) b();
    while (a) {}
    while (a) : (i += 1) {}
    while (a) : (i, j = k()) {}
    while (a) : ({
        i += 1;
        j += 1;
    }) {
        b();
    }
    while (a) |x| b(x) else |err| c(err);
    while (a) |*x| : (i += 1) {} else {}
    while (a) b() else c();
    outer: while (true) {
        while (true) continue :outer;
        break :outer;
    }
    inline while (a) {}
    outer: inline while (a) : (i += 1) {}
    for (a) |x| b(x);
    for (a) |x| {} else {}
    for (a, 0..) |*x, i| {}
    for (a, b, 1..n, 0..,) |x, *y, i, _,| {}
    for (0..10) |i| b(i) else c();
    outer: for (a) |_| {}
    inline for (a) |x| {}
    outer: inline for (a) |x| b(x);
    for (a) |x| for (x) |y| b(y);
}

fn switches() void {
    switch (a) {}
    switch (a) {
        1 => b(),
        2, 3 => {},
        4...6, 8, => c = d,
        .tag => |x| e(x),
        .other => |*x, tag| {},
        inline .a, .b => |x, tag| f(x, tag),
        inline 10...20 => {},
        error.Foo => return,
        inline else => |_| {},
    }
    state: switch (a) {
        1 => continue :state 2,
        2 => continue :state,
        else => break :state,
    }
    switch (a) {
        1 => if (b) c() else d(),
        2 => while (b) c(),
        else => comptime unreachable,
        _ => {},
    }
}

fn expressions() void {
    a();
    try a();
    a() catch {};
    a() catch |err| switch (err) {
        else => {},
    };
    _ = if (a) b else c;
    return;
}
