.syntax unified
.cpu cortex-m7
.fpu fpv5-d16
.thumb
.section .vectors,"a",%progbits
.word 0x24070000           /* what the loader sees, as every version so far; reset moves it to __stack_top */
.word reset
.rept 71
.word fault
.endr
.word audio_irq          /* interrupt 57: DMA2 stream 1 */
.rept 92
.word fault
.endr

.text
.global reset
.thumb_func
.type reset,%function
reset:
    cpsid i
    ldr r0, =0xe000ef94      /* the fast data memory on (it is, unless something turned it off) .. */
    ldr r1, [r0]
    orr r1, r1, #1
    str r1, [r0]
    dsb
    isb
    ldr r0, =0x20000000      /* .. and all of it written once, a word at a time, before anything reads it */
    ldr r1, =0x20020000
    movs r2, #0
9:  str r2, [r0], #4
    cmp r0, r1
    blo 9b
    dsb
    ldr r0, =__stack_top
    msr msp, r0
    movs r1, #0
    msr control, r1
    isb
    ldr r0, =0xe000e010      /* SysTick off */
    str r1, [r0]
    ldr r0, =0xe000ed04      /* a waiting SysTick or PendSV forgotten */
    mov r2, #0x0a000000
    str r2, [r0]
    ldr r0, =0xe000ed08      /* vector table */
    ldr r2, =0x24000000
    str r2, [r0]
    dsb
    isb
    ldr r0, =0xe000ef50      /* fresh instruction cache, then on */
    str r1, [r0]
    dsb
    isb
    ldr r0, =0xe000ed14
    ldr r2, [r0]
    orr r2, r2, #(1 << 17)
    str r2, [r0]
    dsb
    isb
    movs r1, #0
    ldr r0, =0xe000ed94      /* memory protection off: default map */
    dmb
    str r1, [r0]
    dsb
    isb
    ldr r0, =0xe000ed88      /* floating point on */
    ldr r2, [r0]
    orr r2, r2, #(0xf << 20)
    str r2, [r0]
    dsb
    isb
    ldr r0, =0xe000ed14      /* data cache: if off, forget its contents and turn it on */
    ldr r7, [r0]
    tst r7, #(1 << 16)
    bne 7f
    ldr r0, =0xe000ed84
    str r1, [r0]
    dsb
    ldr r0, =0xe000ed80
    ldr r1, [r0]
    ubfx r2, r1, #13, #15
    ubfx r3, r1, #3, #10
    ldr r0, =0xe000ef60
5:  mov r4, r3
6:  lsl r5, r4, #30
    orr r5, r5, r2, lsl #5
    str r5, [r0]
    subs r4, r4, #1
    bpl 6b
    subs r2, r2, #1
    bpl 5b
    dsb
    ldr r0, =0xe000ed14
    orr r7, r7, #(1 << 16)
    str r7, [r0]
    dsb
    isb
7:  ldr r0, =0xe000e180      /* every interrupt off and forgotten */
    mov r1, #0xffffffff
    movs r3, #8
8:  str r1, [r0, #0x100]
    str r1, [r0], #4
    subs r3, r3, #1
    bne 8b
    ldr r0, =__bss_start
    ldr r1, =__bss_end
    movs r2, #0
1:  cmp r0, r1
    bhs 2f
    str r2, [r0], #4
    b 1b
2:  movs r0, #0
    bl main_loop
3:  b 3b

.thumb_func
.type fault,%function
fault:
    b fault
