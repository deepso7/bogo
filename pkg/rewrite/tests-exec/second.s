// A second module, loaded beside guest.s.
.text

// uint64_t s_use_import(own_import)
.globl s_use_import
s_use_import:
    stp x29, x30, [sp, #-16]!
    blr x0
    add x0, x0, #1
    ldp x29, x30, [sp], #16
    ret

// Moves this module's import stubs away from where guest.s has them.
    svc #9
