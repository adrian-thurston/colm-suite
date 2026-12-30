//! Containers: files, structs, enums, unions and opaques.
//!
//! A file is the inside of a struct, so it can have fields.

const std = @import("std");
usingnamed: u8,
/// A field with a doc comment
/// of two lines.
count: usize = 0,
aligned: [4]u8 align(16) = .{ 1, 2, 3, 4 },
comptime fixed: u32 = 7,
switched: switch (N) {
    1 => u8,
    else => u16,
} = 0,
looped: for (N) |n| n else u8,
labeled: outer: while (N) |n| n else u8,

pub const Empty = struct {};
const Point = struct { x: i32, y: i32 };
const Trailing = struct {
    x: i32,
    y: i32,
};
const Ordered = extern struct { a: u8, b: u8 align(4) };
const Bits = packed struct(u8) { low: u4, high: u4 };
const PlainBits = packed struct { a: bool, b: u7 };

// Fields without names make a tuple.
const Tuple = struct { u8, []const u8, comptime u32 = 3, *const fn (u8) void, ?*Tuple };
const One = struct { u8 };

const Mixed = struct {
    const Self = @This();
    var shared: u8 = 0;

    first: u8,
    second: u8 = 2,

    /// A method.
    pub fn sum(self: Self) u8 {
        return self.first + self.second;
    }

    fn none() void {}

    test sum {
        _ = Self;
    }

    comptime {
        _ = Self;
    }
};

const Color = enum { red, green, blue };
const Tagged = enum(u8) {
    a = 1,
    b,
    c = 1 << 3,
    @"with space" = 0x10,
    _,

    pub fn first() Tagged {
        return .a;
    }
};

const Untagged = union { int: i32, float: f32 };
const Raw = extern union { word: u32, bytes: [4]u8 };
const PackedUnion = packed union { a: u8, b: i8 };
const Auto = union(enum) { none, some: u8, more: struct { u8, u8 } };
const AutoInt = union(enum(u4)) { none = 1, some: u8 = 2 };
const By = union(Color) { red: u8, green: void, blue };

const Handle = opaque {};
const Methods = opaque {
    //! The inside of any container can start with these.
    extern fn close(*Methods) void;
};

test "a string name" {}
test {
    _ = Point;
}
test Point {}

comptime {
    _ = Point;
}
