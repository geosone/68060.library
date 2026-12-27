/* SPDX-License-Identifier: LGPL-2.1-only
 * Copyright (C) 2026 SpeedUP PPC 1200 project
 *
 * 68060.library: task switching with the FPU registers.
 *
 * Kickstart starts on a 68060 without knowing its FPU (the processor comes out of reset with the FPU switched
 * off), so exec uses its task switch that leaves the FPU registers alone; and its own FPU variant tells an
 * unused FPU by the first byte of the state frame, which is where the 68040 has the frame format - the 68060
 * has it in the third byte. So the library brings its own pair:
 *
 *  switch060   replaces exec's Switch (library offset -54): saves the context of the task that loses the
 *              processor on its stack and goes on to exec's Dispatch (-60), which picks the next task
 *  launch060   goes into ExecBase.ex_LaunchPoint, through which Dispatch gives the processor to that task
 *
 * What a context on a task's stack looks like to the rest of exec is not changed: tc_SPReg points at
 * program counter (long), status register (word), d0-d7/a0-a6 - that is also what exec builds for a new task.
 * The FPU part lies ABOVE that, where nothing else looks:
 *      [program counter][status register][d0-a6]  { [fpcr fpsr fpiar][fp0-fp7] }  [FPU state frame, 12 bytes]
 * Two bits of the saved status register word say what is there (they are free in a user mode status register
 * and are taken out again before the word goes back to the processor):
 *      bit 11  an FPU state frame follows the registers
 *      bit 12  the FPU registers are there too (the frame was not the "never used" one)
 * A context without bit 11 (a new task, or one saved before this library started) gets a fresh FPU.
 *
 * Structure offsets are those of exec/execbase.h and exec/tasks.h.
 */
        .text
        .globl  _switch060, _launch060

        .equ    ThisTask, 276
        .equ    IDNestCnt, 294          /* with TDNestCnt behind it: taken as one word */
        .equ    tc_Flags, 14
        .equ    tc_IDNestCnt, 16
        .equ    tc_SPReg, 54
        .equ    tc_Switch, 66
        .equ    TB_SWITCH, 6
        .equ    Dispatch, -60
        .equ    INTENA, 0xDFF09A

        .even
/* In supervisor mode; on the supervisor stack: status register, program counter and format word of the
 * exception that led here. The format word stays there for launch060's rte. */
_switch060:
        move.w  #0x2000,sr
        move.l  a5,-(sp)
        move.l  usp,a5
        fsave   -(a5)
        tst.b   2(a5)                   /* frame format: 0 = FPU not used since it was reset */
        beq.s   1f
        fmovem.x fp0-fp7,-(a5)
        fmovem.l fpcr/fpsr/fpiar,-(a5)
        move.w  #0x1800,-(sp)
        bra.s   2f
1:      move.w  #0x0800,-(sp)
2:      movem.l d0-d7/a0-a6,-(a5)
        move.w  (sp)+,d1                /* the two bits */
        move.l  (sp)+,52(a5)            /* a5 as the task had it */
        move.w  (sp)+,d0
        or.w    d1,d0
        move.w  d0,-(a5)                /* status register */
        move.l  (sp)+,-(a5)             /* program counter */

        move.l  4.w,a6
        move.w  IDNestCnt(a6),d0
        move.w  #-1,IDNestCnt(a6)
        move.w  #0xC000,INTENA          /* interrupts off until the next task is in place */
        move.l  ThisTask(a6),a3
        move.w  d0,tc_IDNestCnt(a3)
        move.l  a5,tc_SPReg(a3)
        btst    #TB_SWITCH,tc_Flags(a3)
        beq.s   3f
        move.l  tc_Switch(a3),a5
        jsr     (a5)
3:      jmp     Dispatch(a6)

        .even
/* From Dispatch: a5 = tc_SPReg of the task that gets the processor, supervisor mode. */
_launch060:
        move.w  4(a5),d0
        lea     66(a5),a2               /* behind program counter, status register, 15 registers */
        btst    #11,d0
        beq.s   2f
        btst    #12,d0
        beq.s   1f
        fmovem.l (a2)+,fpcr/fpsr/fpiar
        fmovem.x (a2)+,fp0-fp7
1:      frestore (a2)+
        bra.s   3f
2:      clr.l   -(sp)                   /* no FPU part: a fresh FPU ("never used" frame) */
        clr.l   -(sp)
        clr.l   -(sp)
        frestore (sp)+
3:      move.l  a2,usp
        and.w   #0xE7FF,d0
        move.l  (a5)+,-(sp)             /* program counter */
        addq.l  #2,a5
        move.w  d0,-(sp)                /* status register; the format word is still on the stack */
        movem.l (a5),d0-d7/a0-a6
        rte
