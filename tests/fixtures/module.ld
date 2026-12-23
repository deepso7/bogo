/* Three segments, as in an NSO: text, read-only data, writable data then BSS. Writable data starts
   at least 16 KB after the text ends, so the two never share an Android page. */
PHDRS {
    text PT_LOAD FLAGS(5);
    ro PT_LOAD FLAGS(4);
    data PT_LOAD FLAGS(6);
    dynamic PT_DYNAMIC FLAGS(6);
}
SECTIONS {
    . = 0;
    .text : { KEEP(*(.head)) *(.text .text.*) *(.plt .plt.*) } :text
    . = ALIGN(0x1000);
    .rodata : { *(.rodata .rodata.*) } :ro
    .dynsym : { *(.dynsym) } :ro
    .dynstr : { *(.dynstr) } :ro
    .hash : { *(.hash) } :ro
    .gnu.hash : { *(.gnu.hash) } :ro
    .rela.dyn : { *(.rela.dyn) } :ro
    .rela.plt : { *(.rela.plt) } :ro
    .relr.dyn : { *(.relr.dyn) } :ro
    .note.gnu.build-id : { *(.note.gnu.build-id) } :ro
    HIDDEN(__eh_frame_hdr_start = .);
    .eh_frame_hdr : { *(.eh_frame_hdr) } :ro
    HIDDEN(__eh_frame_hdr_end = .);
    .eh_frame : { *(.eh_frame) } :ro
    . = ALIGN(0x4000) + 0x4000;
    .data : { *(.data .data.*) } :data
    .data.rel.ro : { *(.data.rel.ro .data.rel.ro.*) } :data
    .dynamic : { *(.dynamic) } :data :dynamic
    .got : { *(.got) *(.got.plt) } :data
    . = ALIGN(16);
    HIDDEN(__bss_start = .);
    .bss : { *(.bss .bss.* COMMON) } :data
    . = ALIGN(16);
    HIDDEN(__bss_end = .);
    /DISCARD/ : { *(.comment) *(.note.GNU-stack) *(.interp) }
}
