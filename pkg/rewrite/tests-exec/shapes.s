// Switches in shapes that clang doesn't emit: GCC's, older compilers', and a few harder ones.
// Same signature as in switches.c: x0 = x, x1 = a, x2 = m.
.macro function name
    .p2align 2
    .globl \name
    .type \name, %function
    \name:
.endm
.macro bodies                       // six cases and the default, reading every register a stub might take
0:  add x0, x1, #100
    ret
1:  eor x0, x1, x16
    ret
2:  add x0, x16, x17
    ret
3:  ldr x0, [x2, #8]
    ret
4:  add x0, x1, x9
    str x0, [x2]
    ret
5:  mvn x0, x1
9:  add x0, x0, x17
    ret
.endm
.macro keep                         // values that the cases read
    mov x16, #0x1600
    add x17, x1, #0x17
    mov x9, #0x99
.endm
.text

function s_gcc_byte                 // signed bytes, relative to the end of the jump
    keep
    cmp w0, #5
    b.hi 9f
    adrp x18, 7f
    add x18, x18, :lo12:7f
    ldrb w18, [x18, w0, uxtw]
    adr x3, 6f
    add x18, x3, w18, sxtb #2
    br x18
6:  bodies
    .size s_gcc_byte, . - s_gcc_byte
.pushsection .rodata
7:  .byte (0b - 6b) / 4, (1b - 6b) / 4, (2b - 6b) / 4, (3b - 6b) / 4, (4b - 6b) / 4, (5b - 6b) / 4
.popsection

function s_gcc_half                 // signed halfwords, some of them negative
    keep
    cmp w0, 5
    b.ls 8f
    b 9f
    nop
.Lbefore:
    sub x0, x1, x17
    ret
8:  adrp x3, 7f
    add x3, x3, :lo12:7f
    ldrh w18, [x3, w0, uxtw #1]
    adr x3, 6f
    add x18, x3, w18, sxth #2
    br x18
6:  bodies
    .size s_gcc_half, . - s_gcc_half
.pushsection .rodata
    .p2align 1
7:  .hword (.Lbefore - 6b) / 4, (1b - 6b) / 4, (2b - 6b) / 4, (3b - 6b) / 4, (4b - 6b) / 4, (5b - 6b) / 4
.popsection

function s_words_in_text            // word distances from a table inside the code, `lo` as the bound
    keep
    adr x3, 7f
    cmp x0, #6
    b.lo 8f
    b 9f
7:  .word 0f - 7b, 1f - 7b, 2f - 7b, 3f - 7b, 4f - 7b, 5f - 7b
8:  ldrsw x18, [x3, x0, lsl #2]
    add x18, x18, x3
    br x18
    bodies
    .size s_words_in_text, . - s_words_in_text

function s_pointer_to_entry         // the entry's address computed first, unscaled halfwords
    keep
    sub w18, w0, #3
    cmp w18, #5
    b.hs 9f
    adrp x3, 7f
    add x3, x3, :lo12:7f
    add x18, x3, x18, lsl #1
    ldrh w18, [x18]
    adr x3, 6f
    add x18, x3, x18
    br x18
6:  bodies
    .size s_pointer_to_entry, . - s_pointer_to_entry
.pushsection .rodata
    .p2align 1
7:  .hword 5b - 6b, 4b - 6b, 3b - 6b, 2b - 6b, 1b - 6b
.popsection

function s_limit_in_register        // the bound comes from a register, on one of two paths
    keep
    mov w4, #4
    tbz w1, #0, 1f
    mov w4, #5
1:  cmp w0, w4
    b.hi 9f
    uxtw x5, w0
    adrp x3, 7f
    add x3, x3, :lo12:7f
    ldr w18, [x3, x5, lsl #2]
    add x18, x3, w18, sxtw
    br x18
    bodies
    .size s_limit_in_register, . - s_limit_in_register
.pushsection .rodata
    .p2align 2
7:  .word 0b - 7b, 1b - 7b, 2b - 7b, 3b - 7b, 4b - 7b, 5b - 7b
.popsection

function s_two_checks               // the index is checked on two paths, with different bounds
    keep
    mov w5, w0
    tbnz w1, #1, 1f
    cmp w0, #3
    b.hi 9f
    b 2f
1:  cmp w5, #5
    b.hi 9f
2:  adrp x3, 7f
    add x3, x3, :lo12:7f
    ldrsb x18, [x3, x5]
    adr x3, 6f
    add x18, x3, x18, lsl #2
    br x18
6:  bodies
    .size s_two_checks, . - s_two_checks
.pushsection .rodata
7:  .byte (5b - 6b) / 4, (4b - 6b) / 4, (3b - 6b) / 4, (2b - 6b) / 4, (1b - 6b) / 4, (0b - 6b) / 4
.popsection

function s_no_free_register         // each case reads other registers, together all of them
    stp x29, x30, [sp, #-16]!
    mov x29, sp
    mov x3, #3
    mov x4, #4
    mov x5, #5
    mov x6, #6
    mov x7, #7
    mov x8, #8
    mov x9, #9
    mov x10, #10
    mov x11, #11
    mov x12, #12
    mov x13, #13
    mov x14, #14
    mov x15, #15
    mov x16, #16
    mov x17, #17
    cmp x0, #2
    b.hi 3f
    adr x18, 6f
    ldrb w18, [x18, x0]
    b 7f
6:  .byte (0f - 0f) / 4, (1f - 0f) / 4, (2f - 0f) / 4, 0
7:  adr x30, 0f
    add x18, x30, x18, lsl #2
    br x18
0:  add x0, x0, x1
    add x0, x0, x3, lsl #4
    add x0, x0, x4, lsl #8
    add x0, x0, x5, lsl #12
    add x0, x0, x6, lsl #16
    b 3f
1:  ldr x0, [x2]
    eor x0, x0, x7, lsl #4
    eor x0, x0, x8, lsl #8
    eor x0, x0, x9, lsl #12
    eor x0, x0, x10, lsl #16
    eor x0, x0, x11, lsl #20
    cset w1, lo                     // the flags survive the jump too
    add x0, x0, x1
    b 3f
2:  add x0, x12, x13, lsl #4
    add x0, x0, x14, lsl #8
    add x0, x0, x15, lsl #12
    add x0, x0, x16, lsl #16
    add x0, x0, x17, lsl #20
3:  ldp x29, x30, [sp], #16
    ret
    .size s_no_free_register, . - s_no_free_register

function s_late_read                // the cases read registers only behind a branch
    keep
    mov x3, #33
    cmp x0, #2
    b.hi 9f
    adr x18, 7f
    ldrb w18, [x18, x0]
    adr x4, 6f
    add x18, x4, x18, lsl #2
    br x18
6:  tbnz w1, #0, 8f
    mov x17, #0
    ret
1:  cbz x1, 9f
    cbnz x1, 8f
2:  mov x0, #0
    b 5f
7:  .byte 0, (1b - 6b) / 4, (2b - 6b) / 4, 0
8:  add x0, x17, x16, lsl #20
9:  add x0, x0, x1
5:  add x0, x0, x3
    ret
    .size s_late_read, . - s_late_read

function s_tail_restored            // everything put back, then on through x18
    stp x29, x30, [sp, #-48]!
    stp x19, x20, [sp, #16]
    str x21, [sp, #32]
    mov x29, sp
    mov x19, x0
    mov x20, x2
    mov x21, x1
    mov x0, x21
    bl f_two
    mov x1, x0
    and x18, x19, #1
    add x18, x20, x18, lsl #3
    ldr x18, [x18, #64]
    mov x0, x19
    mov x2, x20
    ldr x21, [sp, #32]
    ldp x19, x20, [sp, #16]
    ldp x29, x30, [sp], #48
    br x18
    .size s_tail_restored, . - s_tail_restored

function s_return                   // returns through x18
    mov x18, x30
    add x0, x0, x1
    mov x30, #0
    ret x18
    .size s_return, . - s_return

.macro through_labels               // through one of three label addresses in memory
    cmp x0, #2
    b.hi 9f
    sub sp, sp, #32
    adr x3, 1f
    adr x4, 2f
    stp x3, x4, [sp]
    adr x3, 3f
    str x3, [sp, #16]
    ldr x18, [sp, x0, lsl #3]
    add sp, sp, #32
    br x18
.endm

function s_labels_read_x17          // so the jump must use x16
    keep
    through_labels
1:  add x0, x1, x17
    ret
2:  eor x0, x1, x17
    ret
3:  mvn x0, x17
9:  ret
    .size s_labels_read_x17, . - s_labels_read_x17

function s_checked_byte             // the index comes from one table, is checked, and goes into another
    keep
    cmp w0, #5
    b.hi 9f
    adr x3, 8f
    ldrb w4, [x3, w0, uxtw]
    sub w4, w4, #65
    cmp w4, #5
    b.hi 9f
    adr x3, 7f
    ldrb w18, [x3, w4, uxtw]
    adr x3, 6f
    add x18, x3, w18, uxtb #2
    br x18
6:  bodies
7:  .byte (5b - 6b) / 4, (4b - 6b) / 4, (3b - 6b) / 4, (2b - 6b) / 4, (1b - 6b) / 4, (0b - 6b) / 4
8:  .byte 70, 66, 0, 65, 200, 68
    .p2align 2
    .size s_checked_byte, . - s_checked_byte

function s_tail_chosen              // on to one of two functions
    tst x1, #1
    adr x3, s_return
    adr x4, s_checked_byte
    csel x18, x3, x4, eq
    br x18
    .size s_tail_chosen, . - s_tail_chosen

function s_tail_paired              // the function's address is loaded together with its argument
    add x3, x2, #64
    ldp x18, x4, [x3]
    br x18
    .size s_tail_paired, . - s_tail_paired

function s_switch_then_label        // the switch must keep x17 for a label that a case jumps on to
    keep
    adr x4, 5f
    str x4, [x2]
    ldr x5, [x2]
    str xzr, [x2]
    cmp x0, #3
    b.hi 9f
    adr x3, 7f
    ldrb w18, [x3, x0]
    adr x3, 6f
    add x18, x3, x18, lsl #2
    br x18
6:  br x5
    add x0, x1, #1
    ret
5:  add x0, x1, x17
9:  ret
7:  .byte 0, 1, 2, 0
    .p2align 2
    .size s_switch_then_label, . - s_switch_then_label

function s_chosen_middle            // on to the start of a function or to the middle of one that reads x16 and x17
    keep
    tst x1, #1
    adr x3, .Lmiddle
    adr x4, s_return
    csel x18, x3, x4, eq
    br x18
    .size s_chosen_middle, . - s_chosen_middle

function s_with_middle
    keep
.Lmiddle:
    add x0, x0, x16
    add x0, x0, x17
    ret
    .size s_with_middle, . - s_with_middle

// Loops around a switch whose cases leave no register from x0 to x17 free, so that the stub has to
// compare x18 with each target.
.macro crowd
    .irp r, 2, 3, 4, 7, 8, 9, 10, 11, 12, 13, 14, 16, 17
    mov x\r, #\r * 77
    .endr
    mov x5, #0
    adrp x15, 7f
    add x15, x15, :lo12:7f
.endm
.macro crowded_cases index
    adr x18, 1f
    ldrb w6, [x15, \index]
    add x18, x18, x6, lsl #2
    br x18
1:  .irp r, 0, 2, 3, 4, 5, 6, 7, 8
    add x1, x1, x\r
    .endr
2:  .irp r, 9, 10, 11, 12, 13, 14, 16, 17
    add x1, x1, x\r
    .endr
    b 5f
3:  eor x1, x1, x9
4:  ror x1, x1, #7
.endm
.macro crowded_table
.pushsection .rodata
7:  .byte 0, (2b - 1b) / 4, (3b - 1b) / 4, (4b - 1b) / 4
.popsection
.endm

function s_loop_same_index          // the index is computed once, then checked and used in every turn
    crowd
    sub w14, w0, #1
    b 8f
9:  eor x1, x1, #0xff               // the default has code of its own before both ways meet
    b 5f
8:  cmp w14, #3
    b.hi 9b
    crowded_cases x14
5:  add x5, x5, #1
    cmp x5, #20
    b.ne 8b
    mov x0, x1
    ret
    crowded_table
    .size s_loop_same_index, . - s_loop_same_index

function s_loop_fails_check_first   // the first turn's index is a constant that is out of range
    crowd
    mov w8, #0
8:  sub w12, w8, #1
    cmp w12, #3
    b.hi 5f
    crowded_cases x12
5:  add w8, w0, w5
    and w8, w8, #7
    add x5, x5, #1
    cmp x5, #20
    b.ne 8b
    crowded_table
    mov x5, #0                      // a second switch, for a wrong idea of the first one's targets
    and w12, w0, #7                 // to lead into
8:  cmp w12, #3
    b.hi 5f
    crowded_cases x12
5:  add x5, x5, #1
    cmp x5, #20
    b.ne 8b
    mov x0, x1
    ret
    .size s_loop_fails_check_first, . - s_loop_fails_check_first

function s_loop_behind_filler       // the loop is aligned, so nops that never run stand before it
    crowd
    sub w14, w0, #1
    b 6f
    .p2align 4
8:  cmp w14, #3
    b.hi 6f
    crowded_cases x14
5:  sub w14, w14, #1
6:  add x5, x5, #1
    cmp x5, #20
    b.ne 8b
    mov x0, x1
    ret
    crowded_table
    .size s_loop_behind_filler, . - s_loop_behind_filler

function s_index_of_two_parts       // nothing compares the index: each part is small by itself
    crowd
    mov w8, wzr
8:  lsr w14, w0, #1
    and w14, w14, #2
    orr w14, w14, w8
    crowded_cases x14
5:  and x8, x5, #1
    add x5, x5, #1
    cmp x5, #20
    b.ne 8b
    mov x0, x1
    ret
    crowded_table
    .size s_index_of_two_parts, . - s_index_of_two_parts

function s_index_with_field         // the same, with bfi
    crowd
8:  and w14, w5, #1
    lsr w6, w0, #1
    bfi w14, w6, #1, #1
    crowded_cases x14
5:  add x5, x5, #1
    cmp x5, #20
    b.ne 8b
    mov x0, x1
    ret
    crowded_table
    .size s_index_with_field, . - s_index_with_field
