| Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE.
| sha256.S - one 64-byte block of SHA-256 for the 68000. void sha256_blk(u32 h[8], const u8 *p);
| a and e live in d0 and d1, b c d and f g h in address registers that only change their roles, and a6 walks along the
| schedule, to which the constants were added already. So a round never goes to memory for the state.
| Three turns of one number are done as one inside the other: R(e,6)^R(e,11)^R(e,25) = R(R(R(e,14)^e,5)^e,6).
| maj(a,b,c) = ((a^b) & (b^c)) ^ b, and this round's a^b is the next one's b^c.
    .section .text.sha256,"ax"
    .globl sha256_blk
    .macro RND b, c, d, f, g, h, now, was
    move.l %d1,%d2
    swap %d2
    rol.l #2,%d2
    eor.l %d1,%d2
    ror.l #5,%d2
    eor.l %d1,%d2
    ror.l #6,%d2                | S1(e)
    move.l \g,%d3
    move.l \f,%d4
    eor.l %d3,%d4
    and.l %d1,%d4
    eor.l %d3,%d4
    add.l %d4,%d2               | ch(e,f,g)
    add.l \h,%d2
    add.l (%a6)+,%d2
    move.l %d1,\h               | e is the next f
    add.l %d2,\d
    move.l \d,%d1               | the next e
    move.l %d0,%d3
    swap %d3
    rol.l #7,%d3
    eor.l %d0,%d3
    swap %d3
    rol.l #5,%d3
    eor.l %d0,%d3
    ror.l #2,%d3                | S0(a)
    add.l %d3,%d2
    move.l \b,%d4
    move.l %d0,\now
    eor.l %d4,\now
    and.l \now,\was
    eor.l %d4,\was
    add.l \was,%d2              | maj(a,b,c)
    move.l %d0,\d               | a is the next b
    move.l %d2,%d0
    .endm
    .macro SIX
    RND %a0, %a1, %a2, %a3, %a4, %a5, %d5, %d7
    RND %a2, %a0, %a1, %a5, %a3, %a4, %d7, %d5
    RND %a1, %a2, %a0, %a4, %a5, %a3, %d5, %d7
    RND %a0, %a1, %a2, %a3, %a4, %a5, %d7, %d5
    RND %a2, %a0, %a1, %a5, %a3, %a4, %d5, %d7
    RND %a1, %a2, %a0, %a4, %a5, %a3, %d7, %d5
    .endm
sha256_blk:
    move.l 8(%sp),%a0
    movem.l %d2-%d7/%a2-%a6,-(%sp)
    lea -512(%sp),%sp
    move.l %sp,%a1              | w
    lea 256(%sp),%a2            | w + k
    lea k256(%pc),%a3
    moveq #15,%d7
    move.l %a0,%d0
    btst #0,%d0
    bne.s 2f
1:  move.l (%a0)+,%d0
    move.l %d0,(%a1)+
    add.l (%a3)+,%d0
    move.l %d0,(%a2)+
    dbra %d7,1b
    bra.s 3f
2:  move.b (%a0)+,%d0           | at an odd address a 68000 has to take it byte by byte
    lsl.w #8,%d0
    move.b (%a0)+,%d0
    swap %d0
    move.b (%a0)+,%d0
    lsl.w #8,%d0
    move.b (%a0)+,%d0
    move.l %d0,(%a1)+
    add.l (%a3)+,%d0
    move.l %d0,(%a2)+
    dbra %d7,2b
3:  moveq #47,%d7
    move.l %sp,%a0              | w[i-16]
    lea 36(%sp),%a4             | w[i-7]
    lea 56(%sp),%a5             | w[i-2]
    move.l (%a0)+,%d4           | w[i-16], and what was w[i-15] is that the next time
4:  move.l (%a0)+,%d5
    move.l %d5,%d0
    swap %d0
    rol.l #5,%d0
    eor.l %d5,%d0
    ror.l #7,%d0
    move.l %d5,%d1
    lsr.l #3,%d1
    eor.l %d1,%d0               | s0(w[i-15])
    add.l %d4,%d0
    move.l %d5,%d4
    add.l (%a4)+,%d0
    move.l (%a5)+,%d2
    move.l %d2,%d1
    ror.l #2,%d1
    eor.l %d2,%d1
    swap %d1
    ror.l #1,%d1
    lsr.l #8,%d2
    lsr.l #2,%d2
    eor.l %d2,%d1               | s1(w[i-2])
    add.l %d1,%d0
    move.l %d0,(%a1)+
    add.l (%a3)+,%d0
    move.l %d0,(%a2)+
    dbra %d7,4b
    move.l 560(%sp),%a6         | h: 512 + 11 registers + the way back
    movem.l (%a6),%d0/%a0-%a2
    movem.l 16(%a6),%d1/%a3-%a5
    lea 256(%sp),%a6
    move.l %a0,%d7
    move.l %a1,%d4
    eor.l %d4,%d7               | b ^ c
    .rept 10
    SIX
    .endr
    RND %a0, %a1, %a2, %a3, %a4, %a5, %d5, %d7
    RND %a2, %a0, %a1, %a5, %a3, %a4, %d7, %d5
    RND %a1, %a2, %a0, %a4, %a5, %a3, %d5, %d7
    RND %a0, %a1, %a2, %a3, %a4, %a5, %d7, %d5
    move.l 560(%sp),%a6         | now b c d are in a2 a0 a1, f g h in a5 a3 a4
    add.l %d0,(%a6)+
    move.l %a2,%d0
    add.l %d0,(%a6)+
    move.l %a0,%d0
    add.l %d0,(%a6)+
    move.l %a1,%d0
    add.l %d0,(%a6)+
    add.l %d1,(%a6)+
    move.l %a5,%d0
    add.l %d0,(%a6)+
    move.l %a3,%d0
    add.l %d0,(%a6)+
    move.l %a4,%d0
    add.l %d0,(%a6)
    lea 512(%sp),%sp
    movem.l (%sp)+,%d2-%d7/%a2-%a6
    rts
    .align 2
k256:
    .long 0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5
    .long 0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174
    .long 0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da
    .long 0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967
    .long 0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85
    .long 0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070
    .long 0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3
    .long 0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
