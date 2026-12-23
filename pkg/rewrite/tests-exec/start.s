// The few things harness.c can't say in C.
.text
.globl _start
_start:
    mov x0, sp
    and sp, x0, #-16
    bl start
    brk #0

.globl into_guest                   // the signal handler replaces the context here
into_guest:
    brk #100
    ret

.globl syscall6
syscall6:
    mov x8, x0
    mov x0, x1
    mov x1, x2
    mov x2, x3
    mov x3, x4
    mov x4, x5
    mov x5, x6
    svc #0
    ret

.globl restorer
restorer:
    mov x8, #139
    svc #0

.globl spawn                        // spawn(flags, stack_top, tls, fn, arg)
spawn:
    mov x9, x3
    mov x10, x4
    mov x3, x2
    mov x2, #0
    mov x4, #0
    mov x8, #220
    svc #0
    cbnz x0, 1f
    mov x0, x10
    blr x9
    mov x0, #0
    mov x8, #93
    svc #0
1:  ret

// uint64_t call_checked(fn, a, b, uint64_t *broken): calls fn(a, b) and counts the registers
// that a C function must keep and fn did not.
.globl call_checked
call_checked:
    stp x29, x30, [sp, #-176]!
    stp x19, x20, [sp, #16]
    stp x21, x22, [sp, #32]
    stp x23, x24, [sp, #48]
    stp x25, x26, [sp, #64]
    stp x27, x28, [sp, #80]
    stp d8, d9, [sp, #96]
    stp d10, d11, [sp, #112]
    stp d12, d13, [sp, #128]
    stp d14, d15, [sp, #144]
    str x3, [sp, #160]
    mov x9, x0
    mov x0, x1
    mov x1, x2
    .irp r, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29
    mov x\r, #(\r * 257)
    .endr
    .irp r, 8, 9, 10, 11, 12, 13, 14, 15
    mov x10, #(\r * 259)
    fmov d\r, x10
    .endr
    mov x18, #0x1818
    blr x9
    mov x11, #0
    .irp r, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29
    mov x10, #(\r * 257)
    cmp x\r, x10
    cinc x11, x11, ne
    .endr
    .irp r, 8, 9, 10, 11, 12, 13, 14, 15
    mov x10, #(\r * 259)
    fmov x12, d\r
    cmp x12, x10
    cinc x11, x11, ne
    .endr
    mov x10, #0x1818
    cmp x18, x10
    cinc x11, x11, ne
    ldr x3, [sp, #160]
    str x11, [x3]
    ldp x19, x20, [sp, #16]
    ldp x21, x22, [sp, #32]
    ldp x23, x24, [sp, #48]
    ldp x25, x26, [sp, #64]
    ldp x27, x28, [sp, #80]
    ldp d8, d9, [sp, #96]
    ldp d10, d11, [sp, #112]
    ldp d12, d13, [sp, #128]
    ldp d14, d15, [sp, #144]
    ldp x29, x30, [sp], #176
    ret
