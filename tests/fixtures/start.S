// The first bytes of a module. 0x80 bytes are kept free so the same ELF can become an NRO.
    .section .head, "ax"
    .globl module_start
    .hidden module_start
module_start:
    b       fixture_entry
    .word   module_header - module_start
    .space  0x78

    .balign 4
module_header:
    .ascii  "MOD0"
    .word   _DYNAMIC - module_header
    .word   __bss_start - module_header
    .word   __bss_end - module_header
    .word   __eh_frame_hdr_start - module_header
    .word   __eh_frame_hdr_end - module_header
    .word   __bss_start - module_header
