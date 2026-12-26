/*
 * FieldCam CFW — Linker Script for XYX-4M Host
 * Placed at 0x02015c28 inside isolated Game 0 slot [0x02015c28, 0x020165b8) (2448 bytes).
 */
ENTRY(fc_host_entry)
SECTIONS {
  . = 0x02015c28;
  .text : { KEEP(*(.text.entry)) *(.text .text.*) }
  ASSERT(fc_host_entry == 0x02015c28, "Wrong Arcade entry address")
  .rodata : ALIGN(4) { *(.rodata .rodata.*) }
  .data : ALIGN(4) { *(.data .data.*) }
  .bss : ALIGN(4) { *(.bss .bss.* COMMON) }
  /DISCARD/ : { *(.comment) *(.eh_frame) }
}
