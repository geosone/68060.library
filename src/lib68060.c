/* SPDX-License-Identifier: LGPL-2.1-only
 * Copyright (C) 2026 SpeedUP PPC 1200 project
 *
 * 68060.library for AmigaOS 3.x: sets the 68060 up after Kickstart has started it as a "68040 without FPU",
 * and stands in for the instructions the processor leaves to software (Motorola's M68060 Software Package,
 * motorola-060sp/, with the frame in sp060.S).
 *
 * At start, on a 68060 only:
 *  - processor configuration register: superscalar dispatch on, FPU on
 *  - the vector table moves into Fast RAM
 *  - vectors for unimplemented integer and floating point instructions, unsupported data types and addressing
 *    modes and the floating point exceptions go to the package; what they had before is kept for its exits
 *  - branch cache on (cleared first); the data cache is NOT switched on here, see doc/interface.md
 *  - with an FPU: exec's task switch is replaced by one that keeps the FPU registers of every task
 *    (switch060.S)
 *  - exec's processor flags get the 68060 and FPU bits
 *
 * Functions: only -78, the board type the Phase5 PowerPC libraries ask for (doc/interface.md). The other 21
 * slots up to -162 exist and return 0.
 *
 * Can be started from a ROM (as a load file copied to RAM: it has data) or loaded from LIBS:.
 */
#include <exec/types.h>
#include <exec/execbase.h>
#include <exec/memory.h>
#include <exec/resident.h>
#include <exec/libraries.h>
#include <dos/dos.h>
#include <proto/exec.h>

#define REG(r, decl) register decl __asm(#r)

int lib68060_not_a_program(void)
{
    return -1;
}

#define LIB_VERSION  47
#define LIB_REVISION 1
static const char lib_name[] = "68060.library";
static const char lib_id[] = "68060.library 47.1 (27.12.2026) SpeedUP PPC 1200 project\r\n";

struct Lib060 {
    struct Library lib;
    UWORD pad;
    BPTR segments;
    ULONG board_type;       /* what -78 returns */
    ULONG pcr;              /* processor configuration register as found */
    ULONG *vectors;         /* the vector table in Fast RAM, 0 if it stayed where it was */
    ULONG mmu;              /* 1 = address translation set up (mmu060.c) */
};

/* ---------------------------------------------------------------- supervisor part (sp060.S has the handlers) */

extern ULONG sp060_old[64];
extern void sp060_isp_unimp(void), sp060_fpsp_snan(void), sp060_fpsp_operr(void), sp060_fpsp_ovfl(void);
extern void sp060_fpsp_unfl(void), sp060_fpsp_dz(void), sp060_fpsp_inex(void), sp060_fpsp_fline(void);
extern void sp060_fpsp_unsupp(void), sp060_fpsp_effadd(void);

extern void switch060(void), launch060(void);

/* patch060.S */
extern ULONG p060_old[7], p060_old_buserr;
extern void p060_supervisor(void), p060_buserr(void), p060_setintvector(void), p060_addintserver(void);
extern void p060_addlibrary(void), p060_adddevice(void), p060_addresource(void), p060_addtask(void);
extern void p060_umult64(void), p060_smult64(void);

/* mmu060.c */
extern int mmu_setup(ULONG board_type);
extern void mmu_flush_direct(void);
extern void X_FillDummy(void), X_UnmappedMode(void), X_DummyPage(void), X_PageZeroMode(void), X_WriteProtect(void);
extern void X_RomAddress(void), X_FlushAt(void), X_CacheMode(void), X_WindowMake(void), X_WindowDrop(void);
extern void X_WindowPoint(void), X_TestModified(void), X_PageBits(void), X_Remap(void);
extern void mmu_stub_predma(void), mmu_stub_postdma(void), X_FPUControl(void);
extern void X_Flush(void), X_BridgeId(void), X_FpuForward(void), X_DmaNode(void), X_DmaNodeFree(void);

ULONG setup_pcr;            /* out: the register as found, 0 = no 68060 */
ULONG *setup_table;         /* in: memory for the vector table or 0 */
ULONG setup_fpu;            /* out: 1 = the processor has an FPU */

void setup_probe(void);
void setup_install(void);
__asm(
"       .text\n"
"       .even\n"
/* Is this a 68060? Reads the processor configuration register, which only it has; the illegal instruction\n"
 * vector is ours for that one instruction. Called through Supervisor() with interrupts off. */
"_setup_probe:\n"
"       movec   vbr,a0\n"
"       move.l  0x10(a0),d1\n"
"       lea     1f(pc),a1\n"
"       move.l  a1,0x10(a0)\n"
"       move.l  sp,a1\n"
"       .short  0x4E7A,0x0808\n"            /* movec pcr,d0 */
"       bra.s   2f\n"
"1:     move.l  a1,sp\n"
"       moveq   #0,d0\n"
"2:     move.l  d1,0x10(a0)\n"
"       move.l  d0,_setup_pcr\n"
"       rte\n"
/* The set-up itself, same calling conditions. */
"_setup_install:\n"
"       movem.l d2/a2,-(sp)\n"
"       movec   vbr,a0\n"
"       move.l  _setup_table,d0\n"          /* move the vector table */
"       beq.s   2f\n"
"       move.l  d0,a1\n"
"       move.l  a0,a2\n"
"       move.w  #255,d1\n"
"1:     move.l  (a2)+,(a1)+\n"
"       dbra    d1,1b\n"
"       move.l  d0,a0\n"
"       movec   a0,vbr\n"
"2:     lea     _sp060_old,a1\n"            /* keep what the vectors had */
"       move.l  a0,a2\n"
"       moveq   #63,d1\n"
"3:     move.l  (a2)+,(a1)+\n"
"       dbra    d1,3b\n"
"       move.l  #_sp060_isp_unimp,61*4(a0)\n"
"       move.l  _setup_pcr,d0\n"
"       swap    d0\n"
"       cmp.w   #0x0430,d0\n"               /* 0430 = 68060 with FPU, 0431 = without */
"       sne     d2\n"
"       swap    d0\n"
"       tst.b   d2\n"
"       bne.s   4f\n"
"       move.l  #_sp060_fpsp_fline,11*4(a0)\n"
"       move.l  #_sp060_fpsp_inex,49*4(a0)\n"
"       move.l  #_sp060_fpsp_dz,50*4(a0)\n"
"       move.l  #_sp060_fpsp_unfl,51*4(a0)\n"
"       move.l  #_sp060_fpsp_operr,52*4(a0)\n"
"       move.l  #_sp060_fpsp_ovfl,53*4(a0)\n"
"       move.l  #_sp060_fpsp_snan,54*4(a0)\n"
"       move.l  #_sp060_fpsp_unsupp,55*4(a0)\n"
"       move.l  #_sp060_fpsp_effadd,60*4(a0)\n"
"       bclr    #1,d0\n"                    /* FPU on */
"       moveq   #1,d1\n"
"       move.l  d1,_setup_fpu\n"
"4:     bset    #0,d0\n"                    /* superscalar dispatch on */
"       .short  0x4E7B,0x0808\n"            /* movec d0,pcr */
"       movec   cacr,d0\n"
"       or.l    #0x00C00000,d0\n"           /* branch cache on, cleared */
"       movec   d0,cacr\n"
"       movem.l (sp)+,d2/a2\n"
"       rte\n"
/* exec ColdReboot (a6 = ExecBase). The reset instruction leaves the vector base register and the caches as\n"
 * they are, and a Kickstart that does not know the 68060 (3.1) starts again with its vectors expected at 0:\n"
 * with the table still in RAM it never came up again. So: caches off, vector base back to 0, the processor\n"
 * configuration register as it was found (FPU, superscalar dispatch), then exec's own. */
"       .globl  _reboot060\n"
"_reboot060:\n"
"       lea     1f(pc),a5\n"
"       jmp     -30(a6)\n"                 /* Supervisor */
"1:     ori.w   #0x0700,sr\n"
"       .short  0xF478\n"                  /* cpusha dc */
"       moveq   #0,d0\n"
"       movec   d0,cacr\n"
"       .short  0xF4D8\n"                  /* cinva bc */
"       movec   d0,vbr\n"
"       move.l  _setup_pcr,d0\n"           /* the processor configuration as it was found */
"       .short  0x4E7B,0x0808\n"           /* movec d0,pcr */
"       move.l  _reboot060_old,a0\n"
"       jmp     (a0)\n");

ULONG reboot060_old;
extern void reboot060(void);

/* ---------------------------------------------------------------- board type */

#define SUP_ID_REG   0xD0000000UL       /* SpeedUP PPC 1200: identification word of its register page */
#define SUP_ID       0x53555031UL
#define SUP_MODE_REG 0xD0000220UL       /* settings in use, byte 0: mode, 0 = compatible with the Phase5 card */

/* What the Phase5 PowerPC libraries get from -78: 0 none, 2 CyberStorm PPC, 3 CyberStorm MK3, 4 Blizzard PPC.
 * The Phase5 firmware tells by an identification module in its ROM; the SpeedUP PPC 1200 in compatible mode
 * is a Blizzard PPC for them. (Value 1, a card answering without such a module, is not produced here.) */
static ULONG find_board_type(struct ExecBase *SysBase)
{
    /* our own firmware first: its loader module tells that the register page may be read. Its ROM carries
     * the Blizzard PPC identification module in both modes, so the mode setting decides. */
    if (FindResident((STRPTR)"sup1200.loader") && *(volatile ULONG *)SUP_ID_REG == SUP_ID)
        return *(volatile UBYTE *)SUP_MODE_REG == 0 ? 4 : 0;
    if (FindResident((STRPTR)"BlizzardPPC.IDTag"))
        return 4;
    if (FindResident((STRPTR)"CyberstormPPC.IDTag"))
        return 2;
    if (FindResident((STRPTR)"CyberstormMK3.IDTag"))
        return 3;
    return 0;
}

/* ---------------------------------------------------------------- library frame */

static struct Library *L_Open(REG(a6, struct Lib060 *base))
{
    base->lib.lib_OpenCnt++;
    base->lib.lib_Flags &= ~LIBF_DELEXP;
    return &base->lib;
}

static BPTR L_Close(REG(a6, struct Lib060 *base))
{
    base->lib.lib_OpenCnt--;
    return 0;
}

/* The library stays: the processor's vectors point into it. */
static BPTR L_Expunge(void)
{
    return 0;
}

static ULONG L_Nothing(void)
{
    return 0;
}

/* -78 */
static ULONG L_BoardType(REG(a6, struct Lib060 *base))
{
    return base->board_type;
}

static struct Library *L_Init(REG(d0, struct Lib060 *base), REG(a0, BPTR segments), REG(a6, struct ExecBase *SysBase))
{
    base->segments = segments;
    base->lib.lib_Node.ln_Type = NT_LIBRARY;
    base->lib.lib_Node.ln_Name = (char *)lib_name;
    base->lib.lib_Flags = LIBF_SUMUSED | LIBF_CHANGED;
    base->lib.lib_Version = LIB_VERSION;
    base->lib.lib_Revision = LIB_REVISION;
    base->lib.lib_IdString = (APTR)lib_id;

    /* Kickstart takes a 68060 for a 68040; anything less cannot be one */
    if (!(SysBase->AttnFlags & AFF_68040))
        goto fail;
    Disable();
    setup_pcr = 0;
    Supervisor((ULONG (*)())setup_probe);
    Enable();
    if ((setup_pcr >> 17) != (0x0430 >> 1))         /* 0430 or 0431 */
        goto fail;
    base->pcr = setup_pcr;

    setup_table = AllocMem(1024, MEMF_PUBLIC | MEMF_FAST);
    base->vectors = setup_table;
    Disable();
    Supervisor((ULONG (*)())setup_install);
    SysBase->AttnFlags |= AFF_68060;
    if (setup_fpu) {
        /* first the task switch that knows the FPU, then tell the system that there is one */
        /* AFF_PRIVATE stays clear: with it exec's AddTask would build contexts for exec's own FPU switch */
        SetFunction(&SysBase->LibNode, -54, (ULONG (*)())switch060);
        SysBase->ex_LaunchPoint = (ULONG)launch060;
        SysBase->AttnFlags |= AFF_FPU40 | AFF_68881 | AFF_68882;
    }
    if (base->vectors)      /* the table moved: put it back before a reboot */
        reboot060_old = (ULONG)SetFunction(&SysBase->LibNode, -726, (ULONG (*)())reboot060);
    /* patch060.S */
    if (base->vectors) {
        p060_old_buserr = base->vectors[2];
        base->vectors[2] = (ULONG)p060_buserr;
    }
    /* the old addresses first: SetFunction itself goes through Supervisor() (it clears the caches) */
    {
        static const WORD offs[7] = { -30, -162, -168, -396, -432, -486, -282 };
        static void (* const news[7])(void) = { p060_supervisor, p060_setintvector, p060_addintserver,
                                                p060_addlibrary, p060_adddevice, p060_addresource, p060_addtask };
        int i;
        for (i = 0; i < 7; i++)
            p060_old[i] = *(ULONG *)((UBYTE *)SysBase + offs[i] + 2);
        for (i = 0; i < 7; i++)
            SetFunction(&SysBase->LibNode, offs[i], (ULONG (*)())news[i]);
    }
    Enable();
    CacheClearU();

    {   /* utility.library before V45: its two 64 bit multiplies without the trap (it stays open) */
        struct Library *u = OpenLibrary("utility.library", 39);
        if (u && u->lib_Version < 45) {
            SetFunction(u, -198, (ULONG (*)())p060_smult64);
            SetFunction(u, -204, (ULONG (*)())p060_umult64);
        } else if (u)
            CloseLibrary(u);
    }
    base->board_type = find_board_type(SysBase);
    base->mmu = mmu_setup(base->board_type);
    return &base->lib;

fail:
    FreeMem((UBYTE *)base - base->lib.lib_NegSize, base->lib.lib_NegSize + base->lib.lib_PosSize);
    return 0;
}

static const APTR functions[] = {
    (APTR)L_Open, (APTR)L_Close, (APTR)L_Expunge, (APTR)L_Nothing,                /* -6 ... -24 */
    (APTR)X_FillDummy, (APTR)X_UnmappedMode, (APTR)X_DummyPage, (APTR)X_PageZeroMode,     /* -30 ... -48 */
    (APTR)X_WriteProtect, (APTR)X_RomAddress, (APTR)X_FlushAt, (APTR)X_CacheMode,         /* -54 ... -72 */
    (APTR)L_BoardType,                                                                    /* -78 */
    (APTR)X_WindowMake, (APTR)X_WindowDrop, (APTR)X_WindowPoint, (APTR)X_TestModified,    /* -84 ... -102 */
    (APTR)X_PageBits, (APTR)mmu_stub_predma, (APTR)mmu_stub_postdma, (APTR)X_Remap,       /* -108 ... -126 */
    (APTR)X_Flush, (APTR)mmu_flush_direct, (APTR)X_BridgeId, (APTR)X_FpuForward,          /* -132 ... -150 */
    (APTR)X_DmaNode, (APTR)X_DmaNodeFree,                                                 /* -156, -162 */
    (APTR)L_Nothing, (APTR)L_Nothing, (APTR)L_Nothing, (APTR)L_Nothing, (APTR)L_Nothing,  /* -168 ... -192 */
    (APTR)L_Nothing, (APTR)L_Nothing, (APTR)L_Nothing, (APTR)L_Nothing,                   /* -198 ... -216 */
    (APTR)X_FPUControl,                                                                   /* -222 */
    (APTR)-1
};

static const ULONG init_table[] = {
    sizeof(struct Lib060), (ULONG)functions, 0, (ULONG)L_Init
};

extern const struct Resident lib68060_resident;
const struct Resident lib68060_resident __attribute__((aligned(4))) = {       /* ramlib only finds it on a long boundary */
    RTC_MATCHWORD, (struct Resident *)&lib68060_resident, (APTR)(&lib68060_resident + 1),
    RTF_AUTOINIT | RTF_COLDSTART, LIB_VERSION, NT_LIBRARY, 0,
    (char *)lib_name, (char *)lib_id, (APTR)init_table
};
