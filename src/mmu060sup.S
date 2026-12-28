/* SPDX-License-Identifier: LGPL-2.1-only
 * Copyright (C) 2026 SpeedUP PPC 1200 project
 *
 * 68060.library: the supervisor part of the address translation (mmu060.c) and the entries of the replaced
 * system functions.
 */
        .text
        .globl  _mmu_on_sup, _mmu_flush_sup, _mmu_flush_direct
        .globl  _mmu_stub_addmemlist, _mmu_stub_addconfigdev, _mmu_stub_coldreboot

        .even
/* through Supervisor(): tables in, translation on, the transparent ranges Kickstart set up off */
_mmu_on_sup:
        ori.w   #0x0700,sr
        cpusha  bc
        move.l  _mmu_root,d0
        movec   d0,urp
        movec   d0,srp
        pflusha
        move.l  #0x8008,d0
        movec   d0,tc
        moveq   #0,d0
        movec   d0,itt0
        movec   d0,itt1
        movec   d0,dtt0
        movec   d0,dtt1
        rte

        .even
/* through Supervisor(): after a change in the tables */
_mmu_flush_sup:
        ori.w   #0x0700,sr
        cpusha  bc
        pflusha
        rte

        .even
/* library function -138: the same for a caller that is in supervisor mode already */
_mmu_flush_direct:
        cpusha  bc
        pflusha
        rts

        .even
/* exec AddMemList(d0 size, d1 attributes, d2 priority, a0 base, a1 name): the range into the tables first */
_mmu_stub_addmemlist:
        movem.l d0-d1/a0-a1,-(sp)
        move.l  a0,-(sp)
        move.l  d1,-(sp)
        move.l  d0,-(sp)
        jsr     _mmu_c_addmem
        lea     12(sp),sp
        movem.l (sp)+,d0-d1/a0-a1
        move.l  _mmu_old_addmemlist,-(sp)
        rts

        .even
/* expansion AddConfigDev(a0 board) */
_mmu_stub_addconfigdev:
        movem.l d0-d1/a0-a1,-(sp)
        move.l  a0,-(sp)
        jsr     _mmu_c_addconfigdev
        addq.l  #4,sp
        movem.l (sp)+,d0-d1/a0-a1
        move.l  _mmu_old_addconfigdev,-(sp)
        rts

        .even
/* exec ColdReboot (a6 = ExecBase): the reset instruction does not switch translation off, so do it before:
 * caches off, translation off, page 0 as it is now back to where it really is */
_mmu_stub_coldreboot:
        lea     1f(pc),a5
        jmp     -30(a6)                 /* Supervisor */
1:      ori.w   #0x0700,sr
        cpusha  bc
        moveq   #0,d0
        movec   d0,cacr
        cinva   bc
        move.l  _mmu_page0_copy,a0
        movec   d0,tc
        pflusha
        sub.l   a1,a1
        move.w  #1023,d1
2:      move.l  (a0)+,(a1)+
        dbf     d1,2b
        move.l  _mmu_old_coldreboot,a0
        jmp     (a0)

        .globl  _mmu_stub_cachecontrol, _mmu_stub_predma, _mmu_stub_postdma

        .even
/* exec CacheControl(d0 bits, d1 mask), result the settings before. exec's own writes a 68040 value into the
 * cache control register and so loses the branch cache. Here: instruction cache and data cache on/off,
 * everything else of the register (store buffer, branch cache) stays; both caches are pushed on every
 * call; "clear instruction cache" also empties the branch cache. Reported: exec's flags for instruction
 * cache + burst, data cache + burst + copyback. */
_mmu_stub_cachecontrol:
        movem.l d2-d4/a5,-(sp)
        move.l  d0,d2
        move.l  d1,d3
        lea     1f(pc),a5
        jsr     -30(a6)                 /* Supervisor */
        movem.l (sp)+,d2-d4/a5
        rts
1:      ori.w   #0x0700,sr
        movec   cacr,d1
        moveq   #0,d0
        tst.w   d1
        bpl.s   2f
        or.w    #0x0011,d0
2:      tst.l   d1
        bpl.s   3f
        or.l    #0x80001100,d0
3:      move.l  d0,d4
        and.l   d3,d2
        not.l   d3
        and.l   d0,d3
        or.l    d3,d2                   /* the settings wanted */
        and.l   #0x7FFF7FFF,d1
        btst    #0,d2
        beq.s   4f
        or.w    #0x8000,d1
4:      btst    #8,d2
        beq.s   5f
        or.l    #0x80000000,d1
5:      cpusha  bc
        btst    #3,d2
        beq.s   6f
        or.l    #0x00400000,d1
6:      movec   d1,cacr
        move.l  d4,d0
        rte

        .even
/* exec CachePreDMA(a0 address, a1 pointer to length, d0 flags) and CachePostDMA; also library functions
 * -114 and -120 (a6 = ExecBase). Before a device reads or writes memory itself the data cache is pushed and
 * emptied; after a device wrote memory, again. Addresses are not changed (memory is mapped where it is).
 * Not covered: a program that writes, during the transfer, to bytes sharing a cache line with the buffer. */
_mmu_stub_postdma:
        btst    #3,d0                   /* DMA_ReadFromRAM: nothing came in */
        bne.s   1f
_mmu_stub_predma:
        movem.l d1/a0-a1/a5,-(sp)
        lea     2f(pc),a5
        jsr     -30(a6)
        movem.l (sp)+,d1/a0-a1/a5
1:      move.l  a0,d0
        rts
2:      cpusha  dc
        rte

        .globl  _mmu_cacr_sup
        .even
/* through Supervisor(): the register as the original leaves it apart from the two enable bits: store buffer
 * on, the two "no allocate" modes off */
_mmu_cacr_sup:
        movec   cacr,d0
        tst.l   d0                      /* data cache still off: empty it before it is used the first time */
        bmi.s   1f
        cinva   dc
1:
        and.l   #0xF7FFDFFF,d0
        or.l    #0x20000000,d0
        movec   d0,cacr
        rte
