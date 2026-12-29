/* AXI: the program (the loader copies it there) and the sound buffers, which the DMA must reach. DTCM: the rest. */
ENTRY(reset)
MEMORY {
  AXI (rwx) : ORIGIN = 0x24000000, LENGTH = 0x80000
  DTCM (rw) : ORIGIN = 0x20000000, LENGTH = 0x20000
}
SECTIONS {
  .text 0x24000000 : { KEEP(*(.vectors)) *(.text*) *(.rodata*) *(.data*) . = ALIGN(4); } > AXI
  .ARM.exidx : { *(.ARM.exidx*) } > AXI
  .big (NOLOAD) : { . = ALIGN(32); __bss_start = .; *(.bss.dma*) . = ALIGN(32); __bss_end = .; } > AXI
  .bss (NOLOAD) : { *(.bss*) *(COMMON) . = ALIGN(4); __fast_end = .; } > DTCM
  __stack_top = 0x20020000;
  ASSERT(SIZEOF(.text) <= 0x3FFF0, "larger than the program area")
  ASSERT(__fast_end <= 0x2001C000, "too little room for the stack")
}
