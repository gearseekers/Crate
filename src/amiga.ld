/* Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE. */
ENTRY(_start)
SECTIONS {
  . = 0;
  .prog : { *(.text.start) *(.text .text.*) *(.rodata .rodata.*) *(.data .data.*) . = ALIGN(4); }
  .bss : { *(.bss .bss.* COMMON) . = ALIGN(4); }
  /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) *(.gnu*) }
}
