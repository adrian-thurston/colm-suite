//! Prints how the compiler's own parser reads a Zig file, in the format that
//! parsezig prints, so that the two can be compared. The Makefile's compare and
//! exp targets use it. It's for the version of Zig the grammar is for, as the
//! syntax tree it walks changes between versions.
//!
//!   ast FILE            print the outline of FILE
//!   ast --cases FILE    check that the compiler agrees with a file of cases

const std = @import("std");
const Ast = std.zig.Ast;
const Node = Ast.Node;
const Token = Ast.TokenIndex;

pub fn main(init: std.process.Init) !void {
    const arena = init.arena.allocator();
    const args = try init.minimal.args.toSlice(arena);
    const cases = args.len == 3 and std.mem.eql(u8, args[1], "--cases");
    if (args.len != 2 and !cases) {
        std.debug.print("usage: ast [--cases] FILE\n", .{});
        std.process.exit(2);
    }

    const path = args[args.len - 1];
    const source = try std.Io.Dir.cwd().readFileAllocOptions(
        init.io,
        path,
        arena,
        .unlimited,
        .of(u8),
        0,
    );

    var buffer: [4096]u8 = undefined;
    var stdout = std.Io.File.stdout().writer(init.io, &buffer);
    const ok = if (cases)
        try checkCases(arena, source, &stdout.interface)
    else
        try printFile(arena, path, source, &stdout.interface);
    try stdout.interface.flush();
    if (!ok) std.process.exit(1);
}

fn printFile(
    arena: std.mem.Allocator,
    path: []const u8,
    source: [:0]const u8,
    out: *std.Io.Writer,
) !bool {
    const tree = try Ast.parse(arena, source, .zig);
    if (tree.errors.len > 0) {
        const at = tree.tokenLocation(0, tree.errors[0].token);
        try out.print("{s}:{d}:{d}: ", .{ path, at.line + 1, at.column + 1 });
        try tree.renderError(tree.errors[0], out);
        try out.writeAll("\n");
        return false;
    }

    var printer: Printer = .{ .tree = tree, .out = out };
    try printer.containerDocs(0);
    for (tree.rootDecls()) |member| try printer.member(member);
    return true;
}

/// The cases are in the format testcases.lm describes.
fn checkCases(arena: std.mem.Allocator, source: []const u8, out: *std.Io.Writer) !bool {
    var wrong: usize = 0;
    var rest = source;
    while (std.mem.cutPrefix(u8, rest, "=== ")) |after| {
        const title, const text = std.mem.cutScalar(u8, after, '\n').?;
        const end = if (std.mem.startsWith(u8, text, "=== "))
            0
        else if (std.mem.indexOf(u8, text, "\n=== ")) |at|
            at + 1
        else
            text.len;
        rest = text[end..];

        const tree = try Ast.parse(arena, try arena.dupeZ(u8, text[0..end]), .zig);
        const accepts = tree.errors.len == 0 and literalsAreValid(tree);
        if (accepts != std.mem.startsWith(u8, title, "accept: ")) {
            wrong += 1;
            try out.print("the compiler {s}: {s}", .{
                if (accepts) "accepts" else "rejects", title,
            });
            if (tree.errors.len > 0) {
                try out.writeAll(": ");
                try tree.renderError(tree.errors[0], out);
            }
            try out.writeAll("\n");
        }
    }
    return wrong == 0;
}

/// The compiler checks what is inside a literal in a step after the parser.
fn literalsAreValid(tree: Ast) bool {
    for (tree.tokens.items(.tag), 0..) |tag, i| {
        const text = tree.tokenSlice(@intCast(i));
        switch (tag) {
            .number_literal => switch (std.zig.parseNumberLiteral(text)) {
                .failure => return false,
                else => {},
            },
            .char_literal => switch (std.zig.parseCharLiteral(text)) {
                .failure => return false,
                else => {},
            },
            .string_literal => {
                var buffer: [64]u8 = undefined;
                var discard: std.Io.Writer.Discarding = .init(&buffer);
                const result = std.zig.string_literal.parseWrite(&discard.writer, text) catch
                    unreachable;
                if (result == .failure) return false;
            },
            else => {},
        }
    }
    return true;
}

const Printer = struct {
    tree: Ast,
    out: *std.Io.Writer,
    depth: usize = 0,
    /// The first token of the last type that had a name and a colon before it.
    type_start: Token = 0,

    const Error = std.Io.Writer.Error;

    /// Starts a line. The words that follow go on it, up to the next line.
    fn begin(p: *Printer, kind: []const u8) Error!void {
        try p.out.splatByteAll(' ', p.depth * 2);
        try p.out.writeAll(kind);
    }

    fn word(p: *Printer, w: []const u8) Error!void {
        try p.out.print(" {s}", .{w});
    }

    fn token(p: *Printer, maybe: ?Token) Error!void {
        if (maybe) |t| try p.word(p.text(t));
    }

    fn end(p: *Printer) Error!void {
        try p.out.writeAll("\n");
    }

    fn line(p: *Printer, kind: []const u8) Error!void {
        try p.begin(kind);
        try p.end();
    }

    fn text(p: *Printer, t: Token) []const u8 {
        return p.tree.tokenSlice(t);
    }

    fn tag(p: *Printer, t: Token) std.zig.Token.Tag {
        return p.tree.tokenTag(t);
    }

    fn child(p: *Printer, node: Node.Index) Error!void {
        p.depth += 1;
        defer p.depth -= 1;
        try p.expr(node);
    }

    fn children(p: *Printer, nodes: []const Node.Index) Error!void {
        for (nodes) |node| try p.child(node);
    }

    /// A line for the role of a node, with the node under it.
    fn part(p: *Printer, role: []const u8, node: Node.Index) Error!void {
        p.depth += 1;
        defer p.depth -= 1;
        try p.line(role);
        try p.child(node);
    }

    fn optPart(p: *Printer, role: []const u8, node: Node.OptionalIndex) Error!void {
        if (node.unwrap()) |n| try p.part(role, n);
    }

    /// The names of a capture, from the first token after its |.
    fn capture(p: *Printer, first: ?Token) Error!void {
        var t = first orelse return;
        while (p.tag(t) != .pipe) : (t += 1) switch (p.tag(t)) {
            .asterisk => {
                try p.out.print(" *{s}", .{p.text(t + 1)});
                t += 1;
            },
            .comma => {},
            else => try p.token(t),
        };
    }

    fn capturePart(p: *Printer, role: []const u8, first: ?Token, node: Node.Index) Error!void {
        p.depth += 1;
        defer p.depth -= 1;
        try p.begin(role);
        try p.capture(first);
        try p.end();
        try p.child(node);
    }

    /// The label before a token. In a: for (b) |c| d, as a field, the a isn't one.
    fn label(p: *Printer, first: Token) Error!void {
        if (first < p.type_start + 2) return;
        if (p.tag(first - 1) == .colon and p.tag(first - 2) == .identifier)
            try p.out.print(" {s}:", .{p.text(first - 2)});
    }

    fn containerDocs(p: *Printer, first: Token) Error!void {
        var t = first;
        while (p.tag(t) == .container_doc_comment) : (t += 1) {
            try p.begin("container_doc");
            try p.token(t);
            try p.end();
        }
    }

    /// The doc comments that end just before a token.
    fn docs(p: *Printer, before: Token) Error!void {
        var t = before;
        while (t > 0 and p.tag(t - 1) == .doc_comment) t -= 1;
        while (t < before) : (t += 1) {
            try p.begin("doc");
            try p.token(t);
            try p.end();
        }
    }

    fn member(p: *Printer, node: Node.Index) Error!void {
        const tree = p.tree;
        try p.docs(tree.firstToken(node));
        if (tree.fullContainerField(node)) |field| {
            try p.begin("field");
            try p.token(field.comptime_token);
            if (!field.ast.tuple_like) {
                try p.token(field.ast.main_token);
                p.type_start = field.ast.main_token + 2;
            }
            try p.end();
            try p.optPart("type", field.ast.type_expr);
            try p.optPart("align", field.ast.align_expr);
            try p.optPart("value", field.ast.value_expr);
            return;
        }
        if (tree.nodeTag(node) == .test_decl) {
            const name, const body = tree.nodeData(node).opt_token_and_node;
            try p.begin("test");
            try p.token(name.unwrap());
            try p.end();
            return p.child(body);
        }
        try p.expr(node);
    }

    fn function(p: *Printer, proto: Ast.full.FnProto) Error!void {
        const tree = p.tree;
        try p.begin("fn");
        try p.token(proto.name_token);
        try p.token(proto.visib_token);
        try p.token(proto.extern_export_inline_token);
        try p.token(proto.lib_name);
        try p.end();

        p.depth += 1;
        var params = proto.iterate(&tree);
        while (params.next()) |param| {
            if (param.first_doc_comment) |first| {
                var last = first;
                while (p.tag(last) == .doc_comment) last += 1;
                try p.docs(last);
            }
            try p.begin("param");
            try p.token(param.comptime_noalias);
            try p.token(param.name_token);
            try p.token(param.anytype_ellipsis3);
            try p.end();
            if (param.name_token) |name| p.type_start = name + 2;
            if (param.type_expr) |node| try p.child(node);
        }
        p.depth -= 1;

        try p.optPart("align", proto.ast.align_expr);
        try p.optPart("addrspace", proto.ast.addrspace_expr);
        try p.optPart("linksection", proto.ast.section_expr);
        try p.optPart("callconv", proto.ast.callconv_expr);
        const result = proto.ast.return_type.unwrap().?;
        const inferred = p.tag(tree.firstToken(result) - 1) == .bang;
        try p.part(if (inferred) "return !" else "return", result);
    }

    fn variable(p: *Printer, decl: Ast.full.VarDecl) Error!void {
        try p.begin(p.text(decl.ast.mut_token));
        try p.token(decl.ast.mut_token + 1);
        try p.token(decl.visib_token);
        try p.token(decl.extern_export_token);
        try p.token(decl.lib_name);
        try p.token(decl.threadlocal_token);
        try p.token(decl.comptime_token);
        try p.end();
        p.type_start = decl.ast.mut_token + 3;
        try p.optPart("type", decl.ast.type_node);
        try p.optPart("align", decl.ast.align_node);
        try p.optPart("addrspace", decl.ast.addrspace_node);
        try p.optPart("linksection", decl.ast.section_node);
        try p.optPart("value", decl.ast.init_node);
    }

    fn container(p: *Printer, decl: Ast.full.ContainerDecl) Error!void {
        const tree = p.tree;
        try p.begin(p.text(decl.ast.main_token));
        try p.token(decl.layout_token);
        try p.token(decl.ast.enum_token);
        try p.end();
        try p.optPart("tag", decl.ast.arg);

        var brace = if (decl.ast.arg.unwrap()) |arg|
            tree.lastToken(arg)
        else
            decl.ast.main_token;
        while (p.tag(brace) != .l_brace) brace += 1;

        p.depth += 1;
        defer p.depth -= 1;
        try p.containerDocs(brace + 1);
        for (decl.ast.members) |node| try p.member(node);
    }

    fn pointer(p: *Printer, ptr: Ast.full.PtrType) Error!void {
        try p.begin("pointer");
        try p.word(@tagName(ptr.size));
        try p.token(ptr.allowzero_token);
        try p.token(ptr.const_token);
        try p.token(ptr.volatile_token);
        try p.end();
        try p.optPart("sentinel", ptr.ast.sentinel);
        try p.optPart("align", ptr.ast.align_node);
        try p.optPart("start", ptr.ast.bit_range_start);
        try p.optPart("end", ptr.ast.bit_range_end);
        try p.optPart("addrspace", ptr.ast.addrspace_node);
        try p.child(ptr.ast.child_type);
    }

    fn assembly(p: *Printer, full: Ast.full.Asm) Error!void {
        const tree = p.tree;
        try p.begin("asm");
        try p.token(full.volatile_token);
        try p.end();
        try p.child(full.ast.template);
        p.depth += 1;
        for (full.outputs) |output| {
            const name = tree.nodeMainToken(output);
            try p.begin("output");
            try p.token(name);
            try p.token(name + 2);
            const result = tree.nodeData(output).opt_node_and_token[0].unwrap();
            if (result == null) try p.token(name + 4);
            try p.end();
            if (result) |node| try p.child(node);
        }
        for (full.inputs) |input| {
            const name = tree.nodeMainToken(input);
            try p.begin("input");
            try p.token(name);
            try p.token(name + 2);
            try p.end();
            try p.child(tree.nodeData(input).node_and_token[0]);
        }
        p.depth -= 1;
        try p.optPart("clobbers", full.ast.clobbers);
    }

    fn expr(p: *Printer, node: Node.Index) Error!void {
        const tree = p.tree;
        const main_token = tree.nodeMainToken(node);
        const data = tree.nodeData(node);
        var one: [1]Node.Index = undefined;
        var two: [2]Node.Index = undefined;

        if (tree.fullVarDecl(node)) |decl| return p.variable(decl);
        if (tree.fullContainerDecl(&two, node)) |decl| return p.container(decl);
        if (tree.fullPtrType(node)) |ptr| {
            // Both pointers of a ** have it as their token.
            const inner = tree.fullPtrType(ptr.ast.child_type);
            if (p.tag(main_token) == .asterisk_asterisk and inner != null and
                inner.?.ast.main_token == main_token)
            {
                try p.line("pointer one");
                return p.child(ptr.ast.child_type);
            }
            return p.pointer(ptr);
        }
        if (tree.fullAsm(node)) |full| return p.assembly(full);
        if (tree.nodeTag(node) != .fn_decl) {
            if (tree.fullFnProto(&one, node)) |proto| return p.function(proto);
        }

        if (tree.blockStatements(&two, node)) |statements| {
            try p.begin("block");
            try p.label(main_token);
            try p.end();
            return p.children(statements);
        }
        if (tree.fullIf(node)) |full| {
            try p.line("if");
            try p.child(full.ast.cond_expr);
            try p.capturePart("then", full.payload_token, full.ast.then_expr);
            if (full.ast.else_expr.unwrap()) |other|
                try p.capturePart("else", full.error_token, other);
            return;
        }
        if (tree.fullWhile(node)) |full| {
            try p.begin("while");
            try p.token(full.inline_token);
            try p.label(full.inline_token orelse full.ast.while_token);
            try p.end();
            try p.child(full.ast.cond_expr);
            try p.optPart("continue", full.ast.cont_expr);
            try p.capturePart("body", full.payload_token, full.ast.then_expr);
            if (full.ast.else_expr.unwrap()) |other|
                try p.capturePart("else", full.error_token, other);
            return;
        }
        if (tree.fullFor(node)) |full| {
            try p.begin("for");
            try p.token(full.inline_token);
            try p.label(full.inline_token orelse full.ast.for_token);
            try p.end();
            try p.children(full.ast.inputs);
            try p.capturePart("body", full.payload_token, full.ast.then_expr);
            return p.optPart("else", full.ast.else_expr);
        }
        if (tree.fullSwitch(node)) |full| {
            try p.begin("switch");
            try p.label(full.ast.switch_token);
            try p.end();
            try p.child(full.ast.condition);
            return p.children(full.ast.cases);
        }
        if (tree.fullSwitchCase(node)) |full| {
            try p.begin("case");
            try p.token(full.inline_token);
            if (full.ast.values.len == 0) try p.word("else");
            try p.end();
            try p.children(full.ast.values);
            return p.capturePart("then", full.payload_token, full.ast.target_expr);
        }
        if (tree.fullCall(&one, node)) |full| {
            try p.line("call");
            try p.child(full.ast.fn_expr);
            return p.children(full.ast.params);
        }
        if (tree.builtinCallParams(&two, node)) |params| {
            try p.line(p.text(main_token));
            return p.children(params);
        }
        if (tree.fullStructInit(&two, node)) |full| {
            try p.line("init");
            try p.optPart("type", full.ast.type_expr);
            p.depth += 1;
            defer p.depth -= 1;
            for (full.ast.fields) |value| {
                try p.begin("set");
                try p.token(tree.firstToken(value) - 2);
                try p.end();
                try p.child(value);
            }
            return;
        }
        if (tree.fullArrayInit(&two, node)) |full| {
            try p.line("init");
            try p.optPart("type", full.ast.type_expr);
            return p.children(full.ast.elements);
        }
        if (tree.fullArrayType(node)) |full| {
            try p.line("array");
            try p.child(full.ast.elem_count);
            try p.optPart("sentinel", full.ast.sentinel);
            return p.child(full.ast.elem_type);
        }
        if (tree.fullSlice(node)) |full| {
            try p.line("slice");
            try p.child(full.ast.sliced);
            try p.child(full.ast.start);
            try p.optPart("end", full.ast.end);
            return p.optPart("sentinel", full.ast.sentinel);
        }

        switch (tree.nodeTag(node)) {
            .fn_decl => {
                try p.expr(data.node_and_node[0]);
                try p.child(data.node_and_node[1]);
            },
            .assign_destructure => {
                const full = tree.assignDestructure(node);
                try p.begin("destructure");
                try p.token(full.comptime_token);
                try p.end();
                for (full.ast.variables) |target| {
                    var decl = tree.fullVarDecl(target) orelse {
                        try p.child(target);
                        continue;
                    };
                    // The comptime is the whole statement's.
                    decl.comptime_token = null;
                    p.depth += 1;
                    try p.variable(decl);
                    p.depth -= 1;
                }
                try p.part("value", full.ast.value_expr);
            },
            .@"defer", .@"comptime", .@"nosuspend", .@"suspend", .@"resume" => {
                try p.line(p.text(main_token));
                try p.child(data.node);
            },
            .@"errdefer" => {
                try p.begin("errdefer");
                try p.token(data.opt_token_and_node[0].unwrap());
                try p.end();
                try p.child(data.opt_token_and_node[1]);
            },
            .@"break", .@"continue" => {
                try p.begin(p.text(main_token));
                if (data.opt_token_and_opt_node[0].unwrap()) |name|
                    try p.out.print(" :{s}", .{p.text(name)});
                try p.end();
                if (data.opt_token_and_opt_node[1].unwrap()) |value| try p.child(value);
            },
            .@"return" => {
                try p.line("return");
                if (data.opt_node.unwrap()) |value| try p.child(value);
            },
            .bool_not, .negation, .bit_not, .negation_wrap, .address_of, .@"try" => {
                try p.begin("prefix");
                try p.token(main_token);
                try p.end();
                try p.child(data.node);
            },
            .@"catch" => {
                try p.begin("catch");
                if (p.tag(main_token + 1) == .pipe) try p.capture(main_token + 2);
                try p.end();
                try p.child(data.node_and_node[0]);
                try p.child(data.node_and_node[1]);
            },
            .for_range => {
                try p.line("..");
                try p.child(data.node_and_opt_node[0]);
                if (data.node_and_opt_node[1].unwrap()) |last| try p.child(last);
            },
            .optional_type => {
                try p.line("optional");
                try p.child(data.node);
            },
            .anyframe_type => {
                try p.line("anyframe");
                try p.child(data.token_and_node[1]);
            },
            .array_access => {
                try p.line("index");
                try p.child(data.node_and_node[0]);
                try p.child(data.node_and_node[1]);
            },
            .field_access => {
                try p.begin("access");
                try p.token(data.node_and_token[1]);
                try p.end();
                try p.child(data.node_and_token[0]);
            },
            .deref => {
                try p.line("deref");
                try p.child(data.node);
            },
            .unwrap_optional => {
                try p.line("unwrap");
                try p.child(data.node_and_token[0]);
            },
            .grouped_expression => {
                try p.line("group");
                try p.child(data.node_and_token[0]);
            },
            .error_set_decl => {
                try p.line("error_set");
                p.depth += 1;
                defer p.depth -= 1;
                var t = data.token_and_token[0] + 1;
                while (t < data.token_and_token[1]) : (t += 1) {
                    if (p.tag(t) != .identifier) continue;
                    try p.docs(t);
                    try p.begin("name");
                    try p.token(t);
                    try p.end();
                }
            },
            .multiline_string_literal => {
                try p.line("multiline");
                p.depth += 1;
                defer p.depth -= 1;
                var t = data.token_and_token[0];
                while (t <= data.token_and_token[1]) : (t += 1) {
                    try p.begin("line");
                    try p.token(t);
                    try p.end();
                }
            },
            .identifier => try p.leaf("id", main_token),
            .number_literal => try p.leaf("number", main_token),
            .char_literal => try p.leaf("char", main_token),
            .string_literal => try p.leaf("string", main_token),
            .enum_literal => try p.leaf("literal", main_token),
            .error_value => try p.leaf("error", main_token + 2),
            .anyframe_literal, .unreachable_literal => try p.line(p.text(main_token)),

            // Every other node is an operator between two expressions.
            else => {
                try p.line(p.text(main_token));
                try p.child(data.node_and_node[0]);
                try p.child(data.node_and_node[1]);
            },
        }
    }

    fn leaf(p: *Printer, kind: []const u8, t: Token) Error!void {
        try p.begin(kind);
        try p.token(t);
        try p.end();
    }
};
