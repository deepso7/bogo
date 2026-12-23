        .text
        .globl  shim_asm_add
shim_asm_add:
#if defined(__aarch64__)
        add     x0, x0, x1
#else
        lea     (%rdi,%rsi), %rax
#endif
        ret
        .section .note.GNU-stack,"",%progbits
