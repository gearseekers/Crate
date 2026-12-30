| Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE.
| Entry point: get a decent stack, then call amiga_main(cmdline, length).
    .section .text.start,"ax"
    .globl _start
_start:
    movem.l %d2-%d7/%a2-%a6,-(%sp)
    move.l %d0,cmdlen
    move.l %a0,cmdptr
    move.l 4.w,%a6
    move.l %a6,SysBase
    move.l #STACK,%d0
    move.l #0x10000,%d1
    jsr -198(%a6)               | AllocMem
    tst.l %d0
    beq.s 1f
    move.l %d0,stk
    move.l %d0,newstk           | struct StackSwapStruct
    add.l #STACK,%d0
    move.l %d0,newstk+4
    move.l %d0,newstk+8
    lea newstk,%a0
    jsr -732(%a6)               | StackSwap
    move.l cmdlen,-(%sp)
    move.l cmdptr,-(%sp)
    jsr amiga_main
    addq.l #8,%sp
    move.l %d0,%d2
    move.l SysBase,%a6
    lea newstk,%a0
    jsr -732(%a6)
    move.l stk,%a1
    move.l #STACK,%d0
    jsr -210(%a6)               | FreeMem
    move.l %d2,%d0
    movem.l (%sp)+,%d2-%d7/%a2-%a6
    rts
1:  moveq #20,%d0
    movem.l (%sp)+,%d2-%d7/%a2-%a6
    rts
    .set STACK,131072          | AmiSSL is thirsty

| 32-bit multiply/divide for the plain 68000 (no libgcc)
    .globl __mulsi3
__mulsi3:
    move.l %d2,-(%sp)
    move.w 8(%sp),%d0           | a.hi
    mulu.w 14(%sp),%d0          | * b.lo
    move.w 10(%sp),%d1          | a.lo
    mulu.w 12(%sp),%d1          | * b.hi
    add.w %d1,%d0
    swap %d0
    clr.w %d0
    move.w 10(%sp),%d1
    mulu.w 14(%sp),%d1
    add.l %d1,%d0
    move.l (%sp)+,%d2
    rts

    .bss
    .even
    .globl SysBase
SysBase: .long 0
cmdlen: .long 0
cmdptr: .long 0
stk:    .long 0
newstk: .long 0,0,0
