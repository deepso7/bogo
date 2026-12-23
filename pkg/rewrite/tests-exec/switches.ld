SECTIONS {
    .text 0 : { *(.text .text.*) . = ALIGN(4096); text_end = .; }
    .rodata : { *(.rodata .rodata.*) }
    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}
