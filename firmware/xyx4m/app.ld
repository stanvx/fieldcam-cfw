/*
 * FieldCam CFW — Linker Script for Self-Relocating EXPLORER.BIN (OR1K-LE)
 * Linked at 0 with --emit-relocs (-q); packed by tools/fw/mkexplorer.py.
 */
ENTRY(_start)
SECTIONS {
  . = 0;
  .text : { KEEP(*(.text.entry)) *(.text .text.*) }
  .rodata : ALIGN(4) { *(.rodata .rodata.*) }
  .data : ALIGN(4) { *(.data .data.* .sdata .sdata.*) }
  .bss : ALIGN(4) {
    __bss_start = .;
    *(.bss .bss.* .sbss .sbss.* COMMON)
    . = ALIGN(4);
    __bss_end = .;
  }
  /DISCARD/ : { *(.comment) *(.eh_frame) }
}
