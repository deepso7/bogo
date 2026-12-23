// Our own test guest. The header is little-endian u32s, then a table of data-in-code ranges.
        .text
hdr:    .ascii  "BGO1"
        .word   1                       // version
        .word   text - hdr              // text offset in the file
        .word   text_end - text         // text size
        .word   entry - text            // entry, relative to text
        .word   skips - hdr             // data-in-code table offset
        .word   1                       // data-in-code entries
        .word   0
skips:  .word   pool - text, pool_end - text
        .balign 16
text:
add_sq: svc     #1                      // x0 = x0 + x1 * x1
        ret
entry:  stp     x29, x30, [sp, #-48]!
        mov     x29, sp
        stp     x19, x20, [sp, #16]
        stp     x21, x22, [sp, #32]
        adr     x0, msg
        mov     x1, #(msg_end - msg)
        svc     #0x27                   // debug print
        mov     x19, #0                 // 1: many calls, sum of squares
        mov     x20, #1
1:      mov     x0, x19
        mov     x1, x20
        bl      add_sq
        mov     x19, x0
        add     x20, x20, #1
        cmp     x20, #10
        b.le    1b
        mov     x22, #1                 // 2: thread block round trip
        mrs     x8, tpidrro_el0
        mov     x9, #1000
        str     x9, [x8, #0x20]
        mrs     x21, tpidrro_el0
        ldr     x10, [x21, #0x20]
        add     x19, x19, x10
        mov     x22, #2                 // 3: awkward destinations
        mrs     x16, tpidrro_el0
        cmp     x16, x21
        b.ne    fail
        mrs     x30, tpidrro_el0
        cmp     x30, x21
        b.ne    fail
        mrs     x0, tpidrro_el0
        cmp     x0, x21
        b.ne    fail
        mov     x22, #3                 // 4: x16, x17, x30 and flags survive a call
        mov     x16, #0x1616
        mov     x17, #0x1717
        mov     x30, #0x3030
        cmp     x21, x21
        svc     #2
        b.ne    fail
        mov     x9, #0x1616
        cmp     x16, x9
        b.ne    fail
        mov     x9, #0x1717
        cmp     x17, x9
        b.ne    fail
        mov     x9, #0x3030
        cmp     x30, x9
        b.ne    fail
        mov     x22, #4                 // 5: vector registers survive a call
        movi    v0.16b, #0x5a
        movi    v31.16b, #0x7e
        svc     #0xffff
        umov    w9, v0.b[7]
        cmp     w9, #0x5a
        b.ne    fail
        umov    w9, v31.b[15]
        cmp     w9, #0x7e
        b.ne    fail
        mov     x22, #5                 // 6: a constant that looks like `svc #1` is untouched
        ldr     w9, pool
        ldr     w10, =0xd4000020
        add     w10, w10, #1
        cmp     w9, w10
        b.ne    fail
        mrs     x9, tpidr_el0           // must not be rewritten
        mov     x0, x19
        b       out
fail:   neg     x0, x22
out:    ldp     x21, x22, [sp, #32]
        ldp     x19, x20, [sp, #16]
        ldp     x29, x30, [sp], #48
        ret
        .balign 4
pool:   .word   0xd4000021
        .ltorg
msg:    .ascii  "guest: hello through svc\n"
msg_end:
        .balign 4
pool_end:
text_end:
