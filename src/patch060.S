/* SPDX-License-Identifier: LGPL-2.1-only
 * Copyright (C) 2026 SpeedUP PPC 1200 project
 *
 * 68060.library: small replacements of exec functions and the access error entry, for things a 68060 does
 * differently from the processors Kickstart knows.
 *
 * What has to be done comes from the behaviour of the Phase5 library (doc/interface.md, "exec functions
 * replaced") and from Motorola's M68060 User's Manual (FPU state frames; branch prediction error in the fault
 * status long word). How it is done here is this project's own.
 */
        .text
        .globl  _p060_old, _p060_old_buserr
        .globl  _p060_supervisor, _p060_buserr
        .globl  _p060_setintvector, _p060_addintserver, _p060_addlibrary, _p060_adddevice, _p060_addresource
        .globl  _p060_addtask

        .data
        .even
_p060_old:      .space  7*4             /* Supervisor, SetIntVector, AddIntServer, AddLibrary, AddDevice,
                                           AddResource, AddTask */
_p060_old_buserr: .long 0

        .text
        .even
/* The way programs written for 68881/68882/68040 reset the FPU from supervisor mode: an empty state frame of
 * one long. On a 68060 an empty frame is three longs, so this frestore would take two longs too many from
 * the stack. Kept here as the instructions themselves, to compare a routine handed to Supervisor() with. */
fpu_reset_68k:
        clr.l   -(sp)
        frestore (sp)+
        rte
        .equ    fpu_reset_words, (.-fpu_reset_68k)/2

        .even
/* exec Supervisor(a5 routine): a routine that is exactly the sequence above is not run. */
_p060_supervisor:
        movem.l d0/a0-a1,-(sp)
        lea     fpu_reset_68k(pc),a0
        move.l  a5,a1
        moveq   #fpu_reset_words-1,d0
1:      cmpm.w  (a0)+,(a1)+
        dbne    d0,1b
        movem.l (sp)+,d0/a0-a1          /* leaves the condition codes alone */
        beq.s   2f                      /* all words the same: nothing to do */
        move.l  _p060_old,-(sp)
2:      rts

        .even
/* Access error (vector 2). Frame of the 68060: status register, program counter, format word, fault
 * address, fault status long word. A branch prediction error (bit 2 of that long word) means the branch
 * cache holds an entry that no longer fits the code: the branch cache is emptied. If nothing else is
 * reported the instruction is run again, otherwise the handler that was there before gets the fault.
 * (Bit positions as recalled from the User's Manual, section on the fault status long word - to be checked
 * against it; a wrong "nothing else" only costs one more fault, which then comes without the bit.) */
        .equ    FSLW_BPE, 0x00000004
        .equ    FSLW_OTHER, 0x00007FF9  /* the other error bits */
        .equ    CACR_CABC, 0x00400000   /* write only: clear all branch cache entries */
_p060_buserr:
        move.l  d1,-(sp)
        move.l  16(sp),d1               /* fault status long word (12 + the saved register) */
        and.l   #FSLW_BPE,d1
        beq.s   1f
        movec   cacr,d1
        or.l    #CACR_CABC,d1
        movec   d1,cacr
        move.l  16(sp),d1
        and.l   #FSLW_OTHER,d1
        bne.s   1f
        move.l  (sp)+,d1
        rte
1:      move.l  (sp)+,d1
        move.l  _p060_old_buserr,-(sp)
        rts

/* The exec functions through which new code is put into the system. The 68060's branch cache remembers
 * branches by address; clearing the caches first keeps it from predicting with what it learned from code
 * that was at the same addresses before. One common part; each entry says which function it stands for. */
        .even
_p060_setintvector:     pea     4.w
                        bra.s   clear_then_old
_p060_addintserver:     pea     8.w
                        bra.s   clear_then_old
_p060_addlibrary:       pea     12.w
                        bra.s   clear_then_old
_p060_adddevice:        pea     16.w
                        bra.s   clear_then_old
_p060_addresource:      pea     20.w
                        bra.s   clear_then_old
_p060_addtask:          pea     24.w
clear_then_old:
        movem.l d0-d1/a0-a1,-(sp)       /* the place in _p060_old is now at 16(sp) */
        jsr     -636(a6)                /* CacheClearU */
        move.l  16(sp),d0
        lea     _p060_old,a0
        move.l  (a0,d0.l),16(sp)        /* becomes the address to go on to */
        movem.l (sp)+,d0-d1/a0-a1
        rts

/* utility.library UMult64(d0, d1) and SMult64(d0, d1): product in d0 (low long) and d1 (high long). The
 * versions before V45 use the multiply with a 64 bit result, which a 68060 leaves to the trap handler -
 * right but slow. Here from four 16 x 16 bit multiplies. */
        .globl  _p060_umult64, _p060_smult64
        .even
_p060_umult64:
        movem.l d2-d4,-(sp)
        move.l  d0,d2
        swap    d2                      /* d2.w = high word of the first number */
        move.l  d1,d3
        swap    d3                      /* d3.w = high word of the second */
        move.w  d0,d4
        mulu.w  d1,d4                   /* low * low */
        mulu.w  d2,d1                   /* high1 * low2 */
        mulu.w  d3,d0                   /* low1 * high2 */
        mulu.w  d3,d2                   /* high * high */
        add.l   d1,d0                   /* the two middle products, 33 bits: carry in X */
        moveq   #0,d1
        addx.l  d1,d1
        swap    d1                      /* the carry is worth 2^48 */
        move.l  d0,d3
        clr.w   d3
        swap    d3                      /* upper half of the middle sum goes into the high long */
        add.l   d3,d1
        add.l   d2,d1
        swap    d0
        clr.w   d0                      /* lower half of the middle sum, shifted up */
        add.l   d4,d0
        moveq   #0,d3
        addx.l  d3,d1
        movem.l (sp)+,d2-d4
        rts

        .even
_p060_smult64:
        movem.l d5-d6,-(sp)
        move.l  d0,d5
        move.l  d1,d6
        bsr.s   _p060_umult64
        tst.l   d5                      /* a negative number counted 2^32 too much, times the other */
        bpl.s   1f
        sub.l   d6,d1
1:      tst.l   d6
        bpl.s   2f
        sub.l   d5,d1
2:      movem.l (sp)+,d5-d6
        rts
