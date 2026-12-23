// Guest code for the execution tests. Labels starting with `d_` are run both as written and
// rewritten, from the same registers, up to their `brk`. The others run rewritten only.
.text
.arch armv8-a+crc

.macro case name
.globl \name
\name:
.endm

// Exclusive sequences that use x18.
case d_add
1:  ldaxr x18, [x0]
    add x18, x18, x1
    stlxr w2, x18, [x0]
    cbnz w2, 1b
    brk #1

case d_cas_equal                    // compare and swap that succeeds: x3 holds the old value
1:  ldaxr x18, [x3]
    cmp x18, x4
    b.ne 2f
    stlxr w2, x1, [x3]
    cbnz w2, 1b
    mov x5, #1
    brk #1
2:  clrex
    mov x5, #2
    brk #2

case d_cas_differs                  // the same, taking the failure path
1:  ldaxr x18, [x3]
    cmp x18, x1
    b.ne 2f
    stlxr w2, x1, [x3]
    cbnz w2, 1b
    mov x5, #1
    brk #1
2:  clrex
    mov x5, #2
    brk #2

case d_status                       // the status register is x18, and is tested outside
    ldxr w5, [x0]
    eor w5, w5, #1
    stxr w18, w5, [x0]
    cbnz w18, d_status
    brk #1

case d_base                         // the base is x18
    mov x18, x0
1:  ldxrb w5, [x18]
    orr w5, w5, #0x80
    stxrb w6, w5, [x18]
    cbnz w6, 1b
    brk #1

case d_pair
    mov x18, x0
1:  ldxp x5, x6, [x18]
    adds x5, x5, #1
    adc x6, x6, xzr
    stlxp w7, x5, x6, [x18]
    cbnz w7, 1b
    brk #1

case d_out_of_line                  // the store is elsewhere, and there are two of them
    ldxr x18, [x0]
    tbz x18, #0, 3f
    add x18, x18, #3
    stxr w2, x18, [x0]
    brk #1
2:  brk #2
3:  b 4f
    brk #3
4:  sub x18, x18, #5
    stxr w2, x18, [x0]
    cbnz w2, d_out_of_line
    b 2b

case d_address                      // pc-relative addresses inside the sequence
1:  ldxr x5, [x0]
    adr x18, d_add
    add x5, x5, x18
    adrp x18, d_add
    add x5, x5, x18
    stxr w6, x5, [x0]
    cbnz w6, 1b
    brk #1

case d_spin                         // a load-exclusive that has no store
    ldaxr w18, [x0]
    cmp w18, w1
    brk #1

case d_thread_pointer               // a thread pointer read inside
1:  ldxr x5, [x0]
    mrs x6, tpidr_el0
    add x5, x5, x6
    stxr w7, x5, [x0]
    cbnz w7, 1b
    brk #1

case d_untouched                    // no x18, so nothing is copied
1:  ldaxr x5, [x0]
    add x5, x5, #1
    stlxr w6, x5, [x0]
    cbnz w6, 1b
    brk #1

// Stack frames built with x18.
case d_frame
    stp x18, x30, [sp, #-96]!
    str x18, [sp, #40]
    mov x18, sp
    stp x0, x1, [x18, #16]
    ldr x18, [sp, #40]
    ldp x18, x30, [sp], #96
    brk #1

case d_dynamic_stack
    mov x18, #160
    sub sp, sp, x18
    mov x5, sp
    str x5, [sp]
    add x18, sp, #160
    mov sp, x18
    brk #1

case r_svc
    svc #0x27
    brk #1
case r_svc_max
    svc #0xffff
    brk #1
case r_counter_x5
    mrs x5, cntvct_el0
    brk #1
case r_counter_x18
    mrs x18, cntpct_el0
    brk #1
case r_counter_zero
    mrs xzr, cntpct_el0
    brk #1
case r_frequency
    mrs x5, cntfrq_el0
    mrs x18, cntfrq_el0
    mov x6, x18
    mrs xzr, cntfrq_el0
    brk #1
case r_tls
    mrs x3, tpidrro_el0
    mrs x18, tpidrro_el0
    mov x4, x18
    msr tpidr_el0, x18
    mrs x5, tpidr_el0
    msr tpidr_el0, xzr
    mrs x30, tpidr_el0
    msr tpidr_el0, x16
    mrs xzr, tpidrro_el0
    mrs x16, tpidrro_el0
    mrs x18, tpidr_el0
    brk #1

// uint64_t g_sum(uint64_t a, uint64_t b): goes through nested system calls and imports.
case g_sum
    stp x29, x30, [sp, #-32]!
    str x19, [sp, #16]
    mov x18, x0
    mov x19, x1
    svc #1                          // the host enters g_leaf(a) here, and puts its result in x0
    add x0, x0, x19
    add x0, x0, x18
    ldr x19, [sp, #16]
    ldp x29, x30, [sp], #32
    ret
case g_leaf
    mov x18, #1000
    mul x0, x0, x18
    svc #3
    ret
case g_never_returns
    sub sp, sp, #4096
    svc #2                          // the host leaves the guest here
    brk #9

// uint64_t g_two_modules(own_import, function, its_import): calls import 0 of this module, then a
// function of another module that calls import 0 of its own.
case g_two_modules
    stp x29, x30, [sp, #-32]!
    stp x19, x20, [sp, #16]
    mov x19, x1
    mov x20, x2
    blr x0
    mov x18, x0
    mov x0, x20
    blr x19
    add x0, x0, x18, lsl #16
    ldp x19, x20, [sp, #16]
    ldp x29, x30, [sp], #32
    ret

// void g_count(uint64_t *counter, uint64_t times)
case g_count
1:  ldaxr x18, [x0]
    add x18, x18, #1
    stlxr w9, x18, [x0]
    cbnz w9, 1b
    subs x1, x1, #1
    b.ne g_count
    ret
