/* SPDX-License-Identifier: LGPL-2.1-only
 * Copyright (C) 2026 SpeedUP PPC 1200 project
 *
 * 68060.library: the frame around Motorola's M68060 Software Package for AmigaOS.
 *
 * The package (motorola-060sp/, Motorola's own notice applies to it and is kept there) comes as two position
 * independent binary modules: the integer module (instructions a 68060 does not have: 64 bit multiply and
 * divide, movep, cmp2, chk2, cas2, misaligned cas) and the floating point module (functions the 68060's FPU
 * leaves to software, packed decimal, denormalised and unnormalised operands, some addressing modes). Each
 * module wants, directly in front of it, a table of 32 "call-outs" - offsets of routines of the host system,
 * relative to the start of the table - and offers entry points at fixed places behind that table. Both
 * layouts are Motorola's documented interface (isp.doc, fpsp.doc). This file is those two tables, the
 * call-outs for AmigaOS and the vector entries. The behaviour of the exits for enabled floating point
 * exceptions before a system handler is reached follows Motorola's sample call-outs (fskeletn.s).
 *
 * AmigaOS has one address space and no memory protection: the memory call-outs are plain moves and never fail.
 */
        .text
        .globl  _sp060_isp_unimp, _sp060_fpsp_snan, _sp060_fpsp_operr, _sp060_fpsp_ovfl, _sp060_fpsp_unfl
        .globl  _sp060_fpsp_dz, _sp060_fpsp_inex, _sp060_fpsp_fline, _sp060_fpsp_unsupp, _sp060_fpsp_effadd
        .globl  _sp060_old

/* The handlers that were in the vector table before the library took the vectors (filled in at start), by
 * vector number 0-63; an exit "to the system's handler" goes there with the exception frame untouched. */
        .data
        .even
_sp060_old:
        .fill   64,4,0
        .globl  _sp060_fpuctrl
_sp060_fpuctrl: .byte 0             /* bit set = that FPU exception is dropped; bits as FPUControl's */
        .even

        .text
        .even
/* leave to the handler vector \n had before us; nothing but the return address slot is touched */
        .macro  to_old n
        subq.l  #4,sp
        move.l  a0,-(sp)
        lea     _sp060_old,a0
        move.l  4*\n(a0),4(sp)
        move.l  (sp)+,a0
        rts
        .endm

/* an enabled FPU exception: to the handler before, or - if FPUControl (library offset -222) or the Phase5
 * switch (-150) has it disabled - cleared in the FPU and dropped. The clearing sequence is the one of
 * Motorola's sample call-outs (motorola-060sp/fskeletn.s, under Motorola's notice in that file). */
        .macro  fpu_exc n, bit
        btst    #\bit,_sp060_fpuctrl
        bne.s   1f
        to_old  \n
1:      fsave   -(sp)
        move.w  #0x6000,2(sp)
        frestore (sp)+
        rte
        .endm

/* ---------------------------------------------------------------- call-outs both modules use */

/* a0 source, a1 destination, d0 number of bytes -> d1 = 0 (success) */
mem_copy:
        subq.l  #1,d0
1:      move.b  (a0)+,(a1)+
        dbra    d0,1b
        moveq   #0,d1
        rts
/* a0 address -> d0 value, d1 = 0 */
mem_read_byte:
        moveq   #0,d0
        move.b  (a0),d0
        moveq   #0,d1
        rts
mem_read_word:
        moveq   #0,d0
        move.w  (a0),d0
        moveq   #0,d1
        rts
mem_read_long:
        move.l  (a0),d0
        moveq   #0,d1
        rts
/* a0 address, d0 value -> d1 = 0 */
mem_write_byte:
        move.b  d0,(a0)
        moveq   #0,d1
        rts
mem_write_word:
        move.w  d0,(a0)
        moveq   #0,d1
        rts
mem_write_long:
        move.l  d0,(a0)
        moveq   #0,d1
        rts

real_trace:     to_old 9
real_access:    to_old 2
package_done:   rte

/* ---------------------------------------------------------------- integer module */

real_chk:       to_old 6
real_divbyzero: to_old 5
/* cas / cas2: the emulation inside the package is good enough here (no paging) */
real_cas:       bra.l   isp_top+0x80+0x08
real_cas2:      bra.l   isp_top+0x80+0x10
/* a0 address, d0 length, d1 access: nothing to lock without paging -> d0 = 0 (success) */
real_lock_page:
        moveq   #0,d0
        rts
real_unlock_page:
        rts

_sp060_isp_unimp:
        bra.l   isp_top+0x80+0x00

        .even
isp_top:
        .long   real_chk-isp_top, real_divbyzero-isp_top, real_trace-isp_top, real_access-isp_top
        .long   package_done-isp_top
        .long   real_cas-isp_top, real_cas2-isp_top, real_lock_page-isp_top, real_unlock_page-isp_top
        .long   0, 0, 0, 0, 0, 0, 0
        .long   mem_copy-isp_top, mem_copy-isp_top, mem_copy-isp_top
        .long   mem_read_word-isp_top, mem_read_long-isp_top
        .long   mem_read_byte-isp_top, mem_read_word-isp_top, mem_read_long-isp_top
        .long   mem_write_byte-isp_top, mem_write_word-isp_top, mem_write_long-isp_top
        .long   0, 0, 0, 0, 0
        .incbin "isp.bin"

/* ---------------------------------------------------------------- floating point module */

/* An enabled floating point exception: the package has done its part, the exception frame is that of the
 * exception and the FPU's state frame holds the operand. The handler the system had gets it. */
real_bsun:
        btst    #0,_sp060_fpuctrl
        bne.s   1f
        to_old  48
1:      fsave   -(sp)
        fmove.l fpsr,-(sp)
        and.b   #0xFE,(sp)
        fmove.l (sp)+,fpsr
        lea     12(sp),sp
        rte
real_inex:
        fpu_exc 49, 1
real_dz:
        fpu_exc 50, 2
real_unfl:
        fpu_exc 51, 3
real_operr:
        fpu_exc 52, 6
real_ovfl:
        fpu_exc 53, 4
real_snan:
        fpu_exc 54, 5
/* an F-line instruction that is none of the FPU's: the system's own F-line handler */
real_fline:     to_old 11
/* ftrapcc with a true condition */
real_trap:      to_old 7
/* an FPU instruction while the FPU is switched off: switch it on and run the instruction again
 * (frame: +2 = program counter to return to, +12 = address of the instruction) */
real_fpu_disabled:
        move.l  d0,-(sp)
        .short  0x4E7A,0x0808           /* movec pcr,d0 */
        bclr    #1,d0
        .short  0x4E7B,0x0808           /* movec d0,pcr */
        move.l  (sp)+,d0
        move.l  12(sp),2(sp)
        rte

_sp060_fpsp_snan:   bra.l   fpsp_top+0x80+0x00
_sp060_fpsp_operr:  bra.l   fpsp_top+0x80+0x08
_sp060_fpsp_ovfl:   bra.l   fpsp_top+0x80+0x10
_sp060_fpsp_unfl:   bra.l   fpsp_top+0x80+0x18
_sp060_fpsp_dz:     bra.l   fpsp_top+0x80+0x20
_sp060_fpsp_inex:   bra.l   fpsp_top+0x80+0x28
_sp060_fpsp_fline:  bra.l   fpsp_top+0x80+0x30
_sp060_fpsp_unsupp: bra.l   fpsp_top+0x80+0x38
_sp060_fpsp_effadd: bra.l   fpsp_top+0x80+0x40

        .even
fpsp_top:
        .long   real_bsun-fpsp_top, real_snan-fpsp_top, real_operr-fpsp_top, real_ovfl-fpsp_top
        .long   real_unfl-fpsp_top, real_dz-fpsp_top, real_inex-fpsp_top, real_fline-fpsp_top
        .long   real_fpu_disabled-fpsp_top, real_trap-fpsp_top, real_trace-fpsp_top, real_access-fpsp_top
        .long   package_done-fpsp_top
        .long   0, 0, 0
        .long   mem_copy-fpsp_top, mem_copy-fpsp_top, mem_copy-fpsp_top
        .long   mem_read_word-fpsp_top, mem_read_long-fpsp_top
        .long   mem_read_byte-fpsp_top, mem_read_word-fpsp_top, mem_read_long-fpsp_top
        .long   mem_write_byte-fpsp_top, mem_write_word-fpsp_top, mem_write_long-fpsp_top
        .long   0, 0, 0, 0, 0
        .incbin "fpsp.bin"
        .even
