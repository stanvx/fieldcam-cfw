/*
 * FieldCam CFW: linker script for the XYX-4M resident code.
 * [0x02047580, 0x02047c5c) is one stock function with no caller, pointer or branch into it.
 */
SECTIONS {
  . = 0x02047580;
  .text : { *(.text .text.*) }
  .rodata : ALIGN(4) { *(.rodata .rodata.*) }
  .data : ALIGN(4) { *(.data .data.*) }
  .bss : ALIGN(4) { *(.bss .bss.* COMMON) }
  ASSERT(. <= 0x02047c5c, "Resident code exceeds the unused function")
  /DISCARD/ : { *(.comment) *(.eh_frame) }
}
