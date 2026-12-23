// Jumps that look like recoverable switches or tail calls and are not. After each name is the
// reason that `refusals` must give for it.
.arch armv8.3-a
.macro function name
    .p2align 2
    .globl \name
    .type \name, %function
    \name:
.endm
.macro jump index                   // through the table at 7f, relative to 6f
    adr x3, 7f
    ldrb w18, [x3, \index]
    adr x3, 6f
    add x18, x3, x18, lsl #2
    br x18
.endm
.macro cases                        // the table's four entries, all valid
6:  add x0, x1, x16
    ret
    add x0, x1, x17
    ret
7:  .byte 0, 2, 0, 2
9:  ret
.endm
.text

function r_unchecked_path           // it jumps to an address that can't be determined
    tbz w1, #0, 1f                  // one way in skips the check
    cmp w0, #3
    b.hi 9f
1:  jump x0
    cases
    .size r_unchecked_path, . - r_unchecked_path

function r_signed_check             // it jumps to an address that can't be determined
    cmp x0, #3
    b.gt 9f                         // negative numbers pass
    jump x0
    cases
    .size r_signed_check, . - r_signed_check

function r_wrong_way                // it jumps to an address that can't be determined
    cmp x0, #3
    b.ls 9f
    jump x0
    cases
    .size r_wrong_way, . - r_wrong_way

function r_changed_after_check      // it jumps to an address that can't be determined
    cmp x0, #3
    b.hi 9f
    ldr x0, [x2]
    jump x0
    cases
    .size r_changed_after_check, . - r_changed_after_check

function r_other_flags              // it jumps to an address that can't be determined
    cmp x0, #3
    adds x1, x1, #1                 // these are the flags that get tested
    b.hi 9f
    jump x0
    cases
    .size r_other_flags, . - r_other_flags

function r_flags_from_call          // it jumps to an address that can't be determined
    stp x29, x30, [sp, #-16]!
    mov x19, x0
    cmp x19, #3
    bl r_wrong_way
    ldp x29, x30, [sp], #16
    b.hi 9f
    jump x19
    cases
    .size r_flags_from_call, . - r_flags_from_call

function r_upper_half               // it jumps to an address that can't be determined
    cmp w0, #3                      // says nothing about bits 32 to 63
    b.hi 9f
    jump x0
    cases
    .size r_upper_half, . - r_upper_half

function r_older_value              // it jumps to an address that can't be determined
    mov x9, #0
1:  ldr w0, [x2], #4                // the value checked is from a later turn than the one used
    cbnz x9, 2f
    mov w8, w0
    mov x9, #1
    b 1b
2:  cmp w0, #3
    b.hi 9f
    jump x8
    cases
    .size r_older_value, . - r_older_value

function r_older_check              // it jumps to an address that can't be determined
1:  mov w8, w0
    ldr w0, [x2], #4                // checked, then used only after another load
    cmp w8, #3
    b.hi 9f
    tbz w1, #0, 1b
    mov w8, w0
    jump x8
    cases
    .size r_older_check, . - r_older_check

function r_loaded_twice             // it jumps to an address that can't be determined
    ldr w8, [x2]                    // used
    ldr w9, [x2]                    // checked, but the memory may have changed
    cmp w9, #3
    b.hi 9f
    jump x8
    cases
    .size r_loaded_twice, . - r_loaded_twice

function r_unseen_way_in            // it jumps to an address that can't be determined
    cmp x0, #3
    b.hi 9f
    b 1f
    add x1, x1, #1                  // nothing shows how control gets here, as in an exception handler
1:  jump x0
    cases
    .size r_unseen_way_in, . - r_unseen_way_in

function r_bad_entry                // it jumps to an address that can't be determined
    cmp x0, #3
    b.hi 9f
    adr x3, 7f
    ldr w18, [x3, x0, lsl #2]
    add x18, x3, x18
    br x18
6:  ret
7:  .word 6b - 7b, 6b - 7b, 2, 0x100000
9:  ret
    .size r_bad_entry, . - r_bad_entry

function r_beside_unknown_jump      // another jump in the same function can't be followed
    cmp x0, #3
    b.hi 8f
    jump x0
    cases
8:  add x9, x0, x1
    br x9
    .size r_beside_unknown_jump, . - r_beside_unknown_jump

function r_computed                 // it jumps to an address that can't be determined
    add x18, x0, #8
    br x18
    .size r_computed, . - r_computed

function r_saved_register_lost      // it jumps through a pointer in the middle of a function
    ldr x18, [x0]
    mov x19, x1
    br x18
    .size r_saved_register_lost, . - r_saved_register_lost

function r_stack_not_restored       // it jumps through a pointer in the middle of a function
    stp x29, x30, [sp, #-32]!
    ldr x18, [x0]
    ldp x29, x30, [sp], #16
    br x18
    .size r_stack_not_restored, . - r_stack_not_restored

function r_wrong_register_restored  // it jumps through a pointer in the middle of a function
    stp x19, x20, [sp, #-16]!
    mov x19, x1
    ldr x18, [x0]
    ldp x20, x19, [sp], #16
    br x18
    .size r_wrong_register_restored, . - r_wrong_register_restored

function r_signed                   // it jumps through a signed address in x18
    ldr x18, [x0]
    braaz x18
    .size r_signed, . - r_signed

function r_too_many                 // it jumps to many places that together need every register
    cmp x0, #69
    b.hi 9f
    adr x18, 7f
    ldrb w18, [x18, x0]
    adr x30, 6f
    add x18, x30, x18, lsl #2
    br x18
6:  .rept 70
    b 8f
    .endr
7:  .set n, 0
    .rept 70
    .byte n
    .set n, n + 1
    .endr
    .p2align 2
8:  .irp r, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17
    add x0, x0, x\r
    .endr
    add x0, x0, x1
9:  ret
    .size r_too_many, . - r_too_many

function r_labels_need_both         // it jumps to many places that together need every register
    cmp x0, #1
    b.hi 9f
    sub sp, sp, #16
    adr x3, 1f
    adr x4, 2f
    stp x3, x4, [sp]
    ldr x18, [sp, x0, lsl #3]
    add sp, sp, #16
    br x18
1:  add x0, x1, x17
    ret
2:  add x0, x1, x16
9:  ret
    .size r_labels_need_both, . - r_labels_need_both

function r_first_choice_unknown     // it jumps to an address that can't be determined
    cmp x0, #3
    csel x18, x2, xzr, eq
    adr x3, 1f
    add x18, x18, x3
    br x18
1:  ret
    .size r_first_choice_unknown, . - r_first_choice_unknown

function r_second_choice_unknown    // it jumps to an address that can't be determined
    cmp x0, #3
    csel x18, xzr, x2, eq
    adr x3, 1f
    add x18, x18, x3
    br x18
1:  ret
    .size r_second_choice_unknown, . - r_second_choice_unknown

function r_chosen_middle            // it jumps to an address that can't be determined
    cmp x0, #0
    adr x3, plain + 4
    ldr x4, [x2, #64]
    csel x18, x3, x4, eq
    br x18
    .size r_chosen_middle, . - r_chosen_middle

function plain
    nop
    add x0, x0, x16
    add x0, x0, x17
    ret
    .size plain, . - plain
