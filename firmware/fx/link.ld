/* AXI: the program (the loader copies it there), what the DMA must reach, and three of the four sound memories.
 * D2: the fourth, and the reverb's. DTCM: everything else and the stack. */
ENTRY(reset)
MEMORY {
  AXI (rwx) : ORIGIN = 0x24000000, LENGTH = 0x80000
  DTCM (rw) : ORIGIN = 0x20000000, LENGTH = 0x20000
}
SECTIONS {
  .text 0x24000000 : { KEEP(*(.vectors)) *(.text*) *(.rodata*) *(.data*) . = ALIGN(4); } > AXI
  .ARM.exidx : { *(.ARM.exidx*) } > AXI
  .init_array : { KEEP(*(.init_array*)) } > AXI
  .big (NOLOAD) : { . = ALIGN(32); __bss_start = .; *(.bss.dma*) . = ALIGN(32); __bss_end = .; } > AXI
  .bss (NOLOAD) : { *(.bss*) *(COMMON) . = ALIGN(4); __fast_end = .; } > DTCM
  soundA = 0x30000000; soundA_end = soundA + 148480;
  soundR = soundA_end; soundR_end = 0x30048000;
  soundB = 0x24080000 - 3 * 148480; soundC = soundB + 148480; soundD = soundC + 148480;
  __stack_top = 0x20020000;
  ASSERT(SIZEOF(.init_array) == 0, "something wants to run before main")
  ASSERT(SIZEOF(.text) <= 0x3FFF0, "larger than the program area")
  ASSERT(__bss_end <= soundB, "the program runs into the sound memory")
  ASSERT(__fast_end <= 0x2001C000, "too little room for the stack")
}
