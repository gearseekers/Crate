| Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE.
| watch.S - what sits in front of dos.library while a program's own installer runs (inst.c puts it there).
| Copied to memory of its own, because another program may have put itself in front as well by the time we go: then it
| has to stay, switched off. So: everything relative to pc, and no more than the plain 68000 knows.
| Tasks that were there before are left alone. For any other, before it writes, deletes, renames or makes a drawer,
| a message goes to Crate, which keeps a copy of what was there and answers.
    .text
    .even
    .globl watch_code, watch_end, w_open, w_delete, w_rename, w_mkdir, w_write, w_close
watch_code:
w_on:    .long 0                    |   0
w_port:  .long 0                    |   4
w_old:   .long 0,0,0,0,0,0          |   8  open delete rename mkdir write close
w_seen:  .space 64                  |  32  file handles already asked about
w_next:  .long 0                    |  96
w_ntask: .long 0                    | 100
w_task:  .space 1024                | 104

w_mine:                             | d0 = 0: not one of the installer's. Uses d0 d1 a0 a1
    move.l w_on(%pc),%d0
    beq.s 9f
    move.l 4.w,%a0
    move.l 276(%a0),%d0             | this task
    move.l %d0,%a0
    cmp.b #13,8(%a0)                | a process?
    bne.s 8f
    lea w_task(%pc),%a1
    move.l w_ntask(%pc),%d1
    bra.s 3f
2:  cmp.l (%a1)+,%d0
    beq.s 8f
3:  dbra %d1,2b
    moveq #1,%d0
    rts
8:  moveq #0,%d0
9:  rts

w_ask:                              | d0 = what, a0 a1 = with what. d0 = 0: go ahead
    movem.l %d2-%d7/%a2-%a6,-(%sp)
    lea -80(%sp),%sp                | 0 reply port, 36 message
    move.l %d0,56(%sp)
    move.l %a0,60(%sp)
    move.l %a1,64(%sp)
    clr.l 72(%sp)
    move.l 4.w,%a6
    move.l 276(%a6),%a2
    move.l 152(%a2),68(%sp)         | its current drawer
    move.l %sp,%a3
    clr.l (%a3)
    clr.l 4(%a3)
    move.w #0x0400,8(%a3)
    clr.l 10(%a3)
    move.w #0x0004,14(%a3)          | signal, SIGB_SINGLE
    move.l %a2,16(%a3)
    lea 24(%a3),%a0
    move.l %a0,20(%a3)
    clr.l 24(%a3)
    lea 20(%a3),%a0
    move.l %a0,28(%a3)
    lea 36(%a3),%a4
    clr.l (%a4)
    clr.l 4(%a4)
    move.w #0x0500,8(%a4)
    clr.l 10(%a4)
    move.l %a3,14(%a4)
    move.w #40,18(%a4)
    moveq #0,%d0
    moveq #16,%d1
    jsr -306(%a6)                   | SetSignal
    move.l w_port(%pc),%a0
    move.l %a4,%a1
    jsr -366(%a6)                   | PutMsg
1:  move.l %a3,%a0
    jsr -384(%a6)                   | WaitPort
    move.l %a3,%a0
    jsr -372(%a6)                   | GetMsg
    tst.l %d0
    beq.s 1b
    move.l 72(%sp),%d0
    beq.s 2f
    move.l %d0,148(%a2)             | what IoErr() says
2:  lea 80(%sp),%sp
    movem.l (%sp)+,%d2-%d7/%a2-%a6
    rts

    .macro START
    movem.l %d0-%d1/%a0-%a1,-(%sp)
    bsr w_mine
    tst.l %d0
    .endm
    .macro GO n
    movem.l (%sp)+,%d0-%d1/%a0-%a1
    move.l w_old+4*\n(%pc),-(%sp)
    rts
    .endm
w_no:
    movem.l (%sp)+,%d0-%d1/%a0-%a1
    moveq #0,%d0
    rts

w_open:
    START
    beq.s 1f
    cmp.l #1005,%d2                 | only to read
    beq.s 1f
    move.l 4(%sp),%a0
    move.l %d2,%a1
    moveq #1,%d0
    bsr w_ask
    tst.l %d0
    bne.s w_no
1:  GO 0
w_delete:
    START
    beq.s 1f
    move.l 4(%sp),%a0
    moveq #2,%d0
    bsr w_ask
    tst.l %d0
    bne.s w_no
1:  GO 1
w_rename:
    START
    beq.s 1f
    move.l 4(%sp),%a0
    move.l %d2,%a1
    moveq #3,%d0
    bsr w_ask
    tst.l %d0
    bne.s w_no
1:  GO 2
w_mkdir:
    START
    beq.s 1f
    move.l 4(%sp),%a0
    moveq #4,%d0
    bsr w_ask
    tst.l %d0
    bne w_no
1:  GO 3
w_find:                             | d1 = handle; a1 = where it is in the list plus 4, or d0 = 0
    lea w_seen(%pc),%a1
    moveq #15,%d0
1:  cmp.l (%a1)+,%d1
    beq.s 2f
    dbra %d0,1b
    moveq #0,%d0
    rts
2:  moveq #1,%d0
    rts
w_write:
    START
    beq.s 1f
    move.l 4(%sp),%d1
    beq.s 1f
    bsr.s w_find
    tst.l %d0
    bne.s 1f
    move.l 4(%sp),%a0
    moveq #5,%d0
    bsr w_ask
    tst.l %d0
    bne w_no
    lea w_next(%pc),%a0
    move.l (%a0),%d0
    addq.l #4,%d0
    and.l #60,%d0
    move.l %d0,(%a0)
    lea w_seen(%pc),%a1
    move.l 4(%sp),(%a1,%d0.l)
1:  GO 4
w_close:
    START
    beq.s 1f
    move.l 4(%sp),%d1
    beq.s 1f
    bsr.s w_find
    tst.l %d0
    beq.s 1f
    clr.l -(%a1)
1:  GO 5
watch_end:
    .long 0
