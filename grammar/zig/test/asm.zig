// Inline assembly.

fn all() void {
    asm volatile ("nop");
    asm ("nop" ++ "\n");
    asm volatile (
        \\one
        \\two
    );
    asm volatile ("" ::: .{ .memory = true });
    asm volatile ("" : : : .{});
    asm volatile ("" :: [a] "r" (b) : .{ .rcx = true, .r11 = true });
    asm volatile (""
        : [ret] "={rax}" (-> usize),
          [other] "=r" (other),
    );
    const x = asm volatile ("syscall"
        : [ret] "={rax}" (-> usize),
        : [number] "{rax}" (@intFromEnum(number)),
          [arg1] "{rdi}" (arg1 + 1),
        : .{ .memory = true });
    const y = asm ("" : [a] "=r" (-> if (b) u8 else u16) : [c] "r" (d)) + 1;
    asm volatile ("" ::);
    asm volatile ("" :);
}
