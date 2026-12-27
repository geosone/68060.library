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
