| Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE.
| sha512.S - one 128-byte block of SHA-512 for the 68000. void sha512_blk(u64 h[8], const u8 *p);
| A 64-bit number is turned right by n < 32 by turning both halves, and then exchanging their top n bits.
| The eight state words lie on the stack, and the whole row slides down one place a round: only a and e are written.
    .section .text.sha512,"ax"
    .globl sha512_blk
    .macro XCH h, l, t, mask                | exchange the bits of the mask
    move.l \h,\t
    eor.l \l,\t
    and.l #\mask,\t
    eor.l \t,\h
    eor.l \t,\l
    .endm
    .macro XCHW h, l, t, mask               | the same for a mask that leaves the upper word alone
    move.l \h,\t
    eor.l \l,\t
    and.w #\mask,\t
    eor.l \t,\h
    eor.l \t,\l
    .endm
    .set FRAME,1344                         | w: 80 * 8, then the row: 80 + 8 places of 8
sha512_blk:
    movem.l %d2-%d7/%a2-%a6,-(%sp)          | 44
    move.l 52(%sp),%a1
    lea -FRAME(%sp),%sp
    move.l %sp,%a0
    move.l %a1,%d0
    moveq #31,%d7
    btst #0,%d0
    bne.s 2f
1:  move.l (%a1)+,(%a0)+
    dbra %d7,1b
    bra.s 3f
2:  move.b (%a1)+,(%a0)+                    | at an odd address a 68000 has to take it byte by byte
    move.b (%a1)+,(%a0)+
    move.b (%a1)+,(%a0)+
    move.b (%a1)+,(%a0)+
    dbra %d7,2b
3:  move.l %sp,%a0
    moveq #63,%d7
4:  movem.l (%a0)+,%d0-%d1                  | w[i-16]
    add.l 68(%a0),%d1                       | w[i-7]
    move.l 64(%a0),%d2
    addx.l %d2,%d0
    movem.l (%a0),%d2-%d3                   | s0(w[i-15]) = R1(x ^ R7(x)) ^ x >> 7
    move.l %d2,%d4
    move.l %d3,%d5
    ror.l #7,%d4
    ror.l #7,%d5
    XCH %d4, %d5, %d6, 0xfe000000
    eor.l %d4,%d2
    eor.l %d5,%d3
    ror.l #1,%d2
    ror.l #1,%d3
    XCH %d2, %d3, %d6, 0x80000000
    and.l #0x01ffffff,%d4
    eor.l %d4,%d2
    eor.l %d5,%d3
    add.l %d3,%d1
    addx.l %d2,%d0
    movem.l 104(%a0),%d2-%d3                | s1(w[i-2]), y = R6(x): L9(y ^ R22(y)) ^ x >> 6
    ror.l #6,%d2
    ror.l #6,%d3
    XCH %d2, %d3, %d6, 0xfc000000
    move.l %d2,%d4
    move.l %d3,%d5
    swap %d4
    swap %d5
    ror.l #6,%d4
    ror.l #6,%d5
    XCHW %d4, %d5, %d6, 0xfc00
    eor.l %d2,%d4
    eor.l %d3,%d5
    swap %d4                                | L9 is R55: the halves change places, then R23
    swap %d5
    ror.l #7,%d4
    ror.l #7,%d5
    XCHW %d5, %d4, %d6, 0xfe00
    and.l #0x03ffffff,%d2
    eor.l %d5,%d2
    eor.l %d4,%d3
    add.l %d3,%d1
    addx.l %d2,%d0
    movem.l %d0-%d1,120(%a0)
    dbra %d7,4b
    move.l FRAME+48(%sp),%a1
    lea FRAME-64(%sp),%a5
    move.l %a5,%a0
    moveq #15,%d7
5:  move.l (%a1)+,(%a0)+
    dbra %d7,5b
    move.l %sp,%a4
    lea 640(%sp),%a3
    lea k512(%pc),%a6
6:  movem.l 32(%a5),%d0-%d1                 | e
    move.l %d0,%d2
    move.l %d1,%d3
    swap %d2
    swap %d3
    ror.l #7,%d2
    ror.l #7,%d3
    XCHW %d2, %d3, %d4, 0xfe00
    eor.l %d0,%d2
    eor.l %d1,%d3
    ror.l #4,%d2
    ror.l #4,%d3
    XCH %d2, %d3, %d4, 0xf0000000
    eor.l %d0,%d2
    eor.l %d1,%d3
    swap %d2
    swap %d3
    rol.l #2,%d2
    rol.l #2,%d3
    XCH %d2, %d3, %d4, 0xfffc0000           | R14(R4(R23(e) ^ e) ^ e)
    movem.l 40(%a5),%d4-%d5
    move.l 48(%a5),%d6
    eor.l %d6,%d4
    and.l %d0,%d4
    eor.l %d6,%d4
    move.l 52(%a5),%d6
    eor.l %d6,%d5
    and.l %d1,%d5
    eor.l %d6,%d5
    add.l %d5,%d3
    addx.l %d4,%d2                          | ch(e,f,g)
    add.l 60(%a5),%d3
    move.l 56(%a5),%d4
    addx.l %d4,%d2                          | h
    move.l (%a6)+,%d4
    add.l (%a6)+,%d3
    addx.l %d4,%d2                          | k
    move.l (%a4)+,%d4
    add.l (%a4)+,%d3
    addx.l %d4,%d2                          | w
    movem.l 24(%a5),%d4-%d5
    add.l %d3,%d5
    addx.l %d2,%d4
    movem.l %d4-%d5,24(%a5)                 | the next e, where d was
    movem.l (%a5),%d0-%d1                   | a
    move.l %d0,%d4
    move.l %d1,%d5
    ror.l #5,%d4
    ror.l #5,%d5
    XCH %d4, %d5, %d6, 0xf8000000
    eor.l %d0,%d4
    eor.l %d1,%d5
    ror.l #6,%d4
    ror.l #6,%d5
    XCH %d4, %d5, %d6, 0xfc000000
    eor.l %d0,%d4
    eor.l %d1,%d5
    rol.l #4,%d4
    rol.l #4,%d5
    XCHW %d4, %d5, %d6, 0xfff0              | R28(R6(R5(a) ^ a) ^ a)
    add.l %d5,%d3
    addx.l %d4,%d2
    move.l 8(%a5),%d4
    move.l %d4,%d5
    or.l %d0,%d4
    and.l 16(%a5),%d4
    and.l %d0,%d5
    or.l %d5,%d4
    move.l 12(%a5),%d5
    move.l %d5,%d6
    or.l %d1,%d5
    and.l 20(%a5),%d5
    and.l %d1,%d6
    or.l %d6,%d5
    add.l %d5,%d3
    addx.l %d4,%d2                          | maj(a,b,c)
    move.l %d3,-(%a5)
    move.l %d2,-(%a5)
    cmp.l %a3,%a4
    bne 6b
    move.l FRAME+48(%sp),%a1
    moveq #7,%d7
7:  movem.l (%a1),%d0-%d1
    move.l (%a5)+,%d2
    add.l (%a5)+,%d1
    addx.l %d2,%d0
    move.l %d0,(%a1)+
    move.l %d1,(%a1)+
    dbra %d7,7b
    lea FRAME(%sp),%sp
    movem.l (%sp)+,%d2-%d7/%a2-%a6
    rts
    .align 2
k512:
    .long 0x428a2f98,0xd728ae22,0x71374491,0x23ef65cd,0xb5c0fbcf,0xec4d3b2f,0xe9b5dba5,0x8189dbbc
    .long 0x3956c25b,0xf348b538,0x59f111f1,0xb605d019,0x923f82a4,0xaf194f9b,0xab1c5ed5,0xda6d8118
    .long 0xd807aa98,0xa3030242,0x12835b01,0x45706fbe,0x243185be,0x4ee4b28c,0x550c7dc3,0xd5ffb4e2
    .long 0x72be5d74,0xf27b896f,0x80deb1fe,0x3b1696b1,0x9bdc06a7,0x25c71235,0xc19bf174,0xcf692694
    .long 0xe49b69c1,0x9ef14ad2,0xefbe4786,0x384f25e3,0x0fc19dc6,0x8b8cd5b5,0x240ca1cc,0x77ac9c65
    .long 0x2de92c6f,0x592b0275,0x4a7484aa,0x6ea6e483,0x5cb0a9dc,0xbd41fbd4,0x76f988da,0x831153b5
    .long 0x983e5152,0xee66dfab,0xa831c66d,0x2db43210,0xb00327c8,0x98fb213f,0xbf597fc7,0xbeef0ee4
    .long 0xc6e00bf3,0x3da88fc2,0xd5a79147,0x930aa725,0x06ca6351,0xe003826f,0x14292967,0x0a0e6e70
    .long 0x27b70a85,0x46d22ffc,0x2e1b2138,0x5c26c926,0x4d2c6dfc,0x5ac42aed,0x53380d13,0x9d95b3df
    .long 0x650a7354,0x8baf63de,0x766a0abb,0x3c77b2a8,0x81c2c92e,0x47edaee6,0x92722c85,0x1482353b
    .long 0xa2bfe8a1,0x4cf10364,0xa81a664b,0xbc423001,0xc24b8b70,0xd0f89791,0xc76c51a3,0x0654be30
    .long 0xd192e819,0xd6ef5218,0xd6990624,0x5565a910,0xf40e3585,0x5771202a,0x106aa070,0x32bbd1b8
    .long 0x19a4c116,0xb8d2d0c8,0x1e376c08,0x5141ab53,0x2748774c,0xdf8eeb99,0x34b0bcb5,0xe19b48a8
    .long 0x391c0cb3,0xc5c95a63,0x4ed8aa4a,0xe3418acb,0x5b9cca4f,0x7763e373,0x682e6ff3,0xd6b2b8a3
    .long 0x748f82ee,0x5defb2fc,0x78a5636f,0x43172f60,0x84c87814,0xa1f0ab72,0x8cc70208,0x1a6439ec
    .long 0x90befffa,0x23631e28,0xa4506ceb,0xde82bde9,0xbef9a3f7,0xb2c67915,0xc67178f2,0xe372532b
    .long 0xca273ece,0xea26619c,0xd186b8c7,0x21c0c207,0xeada7dd6,0xcde0eb1e,0xf57d4f7f,0xee6ed178
    .long 0x06f067aa,0x72176fba,0x0a637dc5,0xa2c898a6,0x113f9804,0xbef90dae,0x1b710b35,0x131c471b
    .long 0x28db77f5,0x23047d84,0x32caab7b,0x40c72493,0x3c9ebe0a,0x15c9bebc,0x431d67c4,0x9c100d4c
    .long 0x4cc5d4be,0xcb3e42b6,0x597f299c,0xfc657e2a,0x5fcb6fab,0x3ad6faec,0x6c44198c,0x4a475817
