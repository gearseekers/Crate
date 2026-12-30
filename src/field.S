| Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE.
| field.S - numbers modulo 2^255 - 19 for ed25519.c, as sixteen 16-bit limbs, lowest first.
|   void fe_mul(u16 *o, const u16 *a, const u16 *b);      void fe_sqr(u16 *o, const u16 *a);
| Column by column: d1 and d2 hold the sum of one column's products, which is all that has to be carried. A square has
| each product twice, so it needs little more than half of them.
    .section .text.field,"ax"
    .globl fe_mul
    .globl fe_sqr
    .macro STEP
    move.w (%a0)+,%d0
    mulu.w -(%a1),%d0
    add.l %d0,%d1
    addx.w %d7,%d2
    .endm
    .macro COLEND
    move.w %d1,(%a2)+
    move.w %d2,%d1
    swap %d1
    moveq #0,%d2
    .endm
    .macro COL i, j, n
    lea 2*(\i)(%a3),%a0
    lea 2*(\j)+2(%a4),%a1
    .rept \n
    STEP
    .endr
    COLEND
    .endm
fe_mul:
    movem.l %d2-%d7/%a2-%a4,-(%sp)          | 36
    movem.l 44(%sp),%a3-%a4
    lea -64(%sp),%sp
    move.l %sp,%a2
    moveq #0,%d7
    moveq #0,%d1
    moveq #0,%d2
    .irp k,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15
    COL 0, \k, \k+1
    .endr
    .irp k,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15
    COL \k, 15, 16-\k
    .endr
    bra reduce
    .macro SQCOL i, j, n, even
    lea 2*(\i)(%a3),%a0
    lea 2*(\j)+2(%a3),%a1
    moveq #0,%d1
    .rept \n
    STEP
    .endr
    add.l %d1,%d1
    addx.w %d2,%d2
    .if \even
    move.w (%a0),%d0
    mulu.w %d0,%d0
    add.l %d0,%d1
    addx.w %d7,%d2
    .endif
    add.l %d3,%d1
    addx.w %d7,%d2
    move.w %d1,(%a2)+
    move.w %d2,%d1
    swap %d1
    move.l %d1,%d3
    moveq #0,%d2
    .endm
fe_sqr:
    movem.l %d2-%d7/%a2-%a4,-(%sp)
    move.l 44(%sp),%a3
    lea -64(%sp),%sp
    move.l %sp,%a2
    moveq #0,%d7
    moveq #0,%d2
    moveq #0,%d3
    .irp k,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15
    SQCOL 0, \k, (\k+1)/2, 1-(\k&1)
    .endr
    .irp k,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15
    SQCOL \k, 15, (16-\k)/2, (\k&1)
    .endr
    move.l %d3,%d1
reduce:                                     | the upper half counts 38 times: 2^256 = 38
    move.w %d1,(%a2)+
    lea -64(%a2),%a0
    lea -32(%a2),%a1
    move.l 104(%sp),%a2                     | o: 64 + 36 + the way back
    moveq #38,%d6
    moveq #0,%d1
    .rept 16
    move.w (%a1)+,%d0
    mulu.w %d6,%d0
    add.l %d1,%d0
    moveq #0,%d1
    move.w (%a0)+,%d1
    add.l %d1,%d0
    move.w %d0,(%a2)+
    clr.w %d0
    swap %d0
    move.l %d0,%d1
    .endr
1:  lea -32(%a2),%a2                        | what was carried out of that goes in below, and once more in the rarest of cases
    mulu.w %d6,%d1
    add.w %d1,(%a2)+
    bcc.s 9f
    moveq #14,%d0
2:  addq.w #1,(%a2)+
    dbcc %d0,2b
    bcc.s 9f
    moveq #1,%d1
    bra.s 1b
9:  lea 64(%sp),%sp
    movem.l (%sp)+,%d2-%d7/%a2-%a4
    rts
