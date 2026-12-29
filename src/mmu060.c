/* SPDX-License-Identifier: LGPL-2.1-only
 * Copyright (C) 2026 SpeedUP PPC 1200 project
 *
 * 68060.library: address translation tables and the functions that work on them.
 *
 * The map follows what the Phase5 library sets up on the same machine (compared with the test aid mmudump):
 * three table levels, 4 KiB pages. Every address that nothing claims goes, through one shared descriptor, to
 * one "dummy" page of RAM - reading or writing a stray address neither faults nor reaches hardware. What is
 * claimed: the memory of exec's memory list, the expansion boards, the fixed ranges of the machine and of the
 * card, page 0 (moved to a copy in Fast RAM).
 *
 * Cache modes are entered as the original has them and the data cache is switched on. The emulator the
 * library was tried in does not model the data cache, so their effect is untested (see doc/interface.md).
 */
#include <exec/types.h>
#include <exec/execbase.h>
#include <exec/memory.h>
#include <libraries/configvars.h>
#include <libraries/configregs.h>
#include <proto/exec.h>
#include <proto/expansion.h>

#define REG(r, decl) register decl __asm(#r)
#define SysBase (*(struct ExecBase **)4)

#define PAGE    0x1000UL
#define RESIDENT 1UL
#define WPROT   4UL
#define MODIFIED 0x10UL
#define CM(n)   ((ULONG)(n) << 5)       /* 0 writethrough, 1 copyback, 2 no cache serialized, 3 no cache */
#define CM_MASK CM(3)
#define WINDOW  0x10000000UL            /* the window of the functions -84, -90, -96 */
#define CHUNK   0x40000UL

ULONG mmu_root;                         /* for the supervisor part */
ULONG mmu_bridge_id;
UBYTE *mmu_page0_copy;
ULONG mmu_old_addmemlist, mmu_old_addconfigdev, mmu_old_coldreboot;
extern void mmu_on_sup(void), mmu_flush_sup(void), mmu_flush_direct(void);
extern void mmu_stub_addmemlist(void), mmu_stub_addconfigdev(void), mmu_stub_coldreboot(void);
extern void mmu_stub_cachecontrol(void), mmu_stub_predma(void), mmu_stub_postdma(void), mmu_cacr_sup(void);

static ULONG *root, *def_ptr, *def_page, *shared, *page0_slot;
static UBYTE *dummy;
static int ready;
static LONG fpu_forward = -1;
extern UBYTE sp060_fpuctrl;
static UBYTE *pool;
static ULONG pool_left;
static ULONG chunks[32];
static int chunk_count;
static struct DmaNode { struct DmaNode *next; ULONG pad; ULONG first, last; } *dma_nodes;

static ULONG set_attr(ULONG addr, ULONG len, ULONG keep, ULONG bits);

static APTR pool_get(ULONG size, ULONG align)
{
    ULONG p = ((ULONG)pool + align - 1) & ~(align - 1);

    if (!pool || p + size > (ULONG)pool + pool_left) {
        UBYTE *c = AllocMem(CHUNK + PAGE, MEMF_PUBLIC | MEMF_FAST | MEMF_CLEAR);
        if (!c)
            return 0;
        pool = (UBYTE *)(((ULONG)c + PAGE - 1) & ~(PAGE - 1));
        pool_left = CHUNK;
        p = (ULONG)pool;
        if (ready)
            set_attr(p, CHUNK, ~CM_MASK, CM(3));
        else if (chunk_count < 32)
            chunks[chunk_count++] = p;
    }
    pool_left -= p + size - (ULONG)pool;
    pool = (UBYTE *)(p + size);
    return (APTR)p;
}

/* the place of a page's descriptor; with make, tables of its own are made for it where it still uses the
 * shared ones */
static ULONG *slot(ULONG addr, int make)
{
    ULONG *pt, *pg;
    int i;

    pt = (ULONG *)(root[addr >> 25] & ~0x1FFUL);
    if (pt == def_ptr) {
        if (!make || !(pt = pool_get(512, 512)))
            return 0;
        for (i = 0; i < 128; i++)
            pt[i] = def_ptr[i];
        root[addr >> 25] = (ULONG)pt | 3;
    }
    pg = (ULONG *)(pt[(addr >> 18) & 127] & ~0xFFUL);
    if (pg == def_page) {
        if (!make || !(pg = pool_get(256, 256)))
            return 0;
        for (i = 0; i < 64; i++)
            pg[i] = def_page[i];
        pt[(addr >> 18) & 127] = (ULONG)pg | 3;
    }
    return &pg[(addr >> 12) & 63];
}

/* the descriptor that counts for a page */
static ULONG descriptor(ULONG *s)
{
    ULONG d = s ? *s : *shared;

    if ((d & 3) == 2)
        d = *(ULONG *)(d & ~3UL);
    return d;
}

static ULONG last_page(ULONG addr, ULONG len)
{
    return (addr + (len ? len - 1 : 0)) & ~(PAGE - 1);
}

/* pages of the range go to phys, phys + 4K ..., with the attribute bits given */
static int map(ULONG addr, ULONG len, ULONG phys, ULONG attr)
{
    ULONG a = addr & ~(PAGE - 1), end = last_page(addr, len), *s;

    if (!len)
        return 1;
    phys &= ~(PAGE - 1);
    for (;; a += PAGE, phys += PAGE) {
        if (!(s = slot(a, 1)))
            return 0;
        *s = phys | attr | RESIDENT;
        if (a == end)
            return 1;
    }
}

/* pages of the range keep the descriptor bits in keep and get bits; result: the descriptor the last page had */
static ULONG set_attr(ULONG addr, ULONG len, ULONG keep, ULONG bits)
{
    ULONG a = addr & ~(PAGE - 1), end = last_page(addr, len), *s, d = 0;

    if (!len)
        return 0;
    for (;; a += PAGE) {
        if (!(s = slot(a, 1)))
            return d;
        d = descriptor(s);
        *s = (d & keep) | bits;
        if (a == end)
            return d;
    }
}

static void flush(void)
{
    Supervisor((ULONG (*)())mmu_flush_sup);
}

/* ---------------------------------------------------------------- set-up */

static const struct { ULONG addr, len, attr; } fixed_amiga[] = {
    { 0x00600000, 0x00441000, CM(2) },          /* A1200 card slot */
    { 0x00BC0000, 0x00040000, CM(2) },          /* CIAs */
    { 0x00D80000, 0x00080000, CM(2) },          /* clock, IDE, custom chips */
    { 0x00E00000, 0x00100000, CM(2) },          /* board configuration space and what else sits there (the
                                                   original leaves most of it unclaimed) */
    { 0x00F00000, 0x00080000, CM(2) },          /* card ROM */
    { 0x00F80000, 0x00080000, CM(1) },          /* Kickstart */
};
static const struct { ULONG addr, len, attr; } fixed_p5[] = {       /* ranges of the Phase5 card presentation */
    { 0xD0000000, 0x00010000, CM(2) },          /* register page of the SpeedUP card (not on a Phase5 card) */
    { 0xD0080000, 0x00080000, CM(2) },          /* SpeedUP card: the whole 512 KiB flash can be read here; the
                                                   ROM's loader takes its packed files from this window */
    { 0xFFF00000, 0x00080000, CM(2) },          /* write protection of FFF02000.. is the ppc.library's doing */
    { 0xFFF80000, 0x00061000, CM(2) },
};

int mmu_setup(ULONG board_type)
{
    struct Library *ExpansionBase;
    struct MemHeader *mh;
    struct ConfigDev *cd = 0;
    ULONG i, lower;
    int ok = 1;

    mmu_bridge_id = (board_type == 4) ? 0xFFFFFFFF : 0;
    dummy = pool_get(PAGE, PAGE);
    mmu_page0_copy = pool_get(PAGE, PAGE);
    root = pool_get(512, 512);
    def_ptr = pool_get(512, 512);
    def_page = pool_get(256, 256);
    shared = pool_get(4, 4);
    if (!shared)
        return 0;
    *shared = (ULONG)dummy | CM(2) | RESIDENT;
    for (i = 0; i < 64; i++)
        def_page[i] = (ULONG)shared | 2;
    for (i = 0; i < 128; i++) {
        def_ptr[i] = (ULONG)def_page | 3;
        root[i] = (ULONG)def_ptr | 3;
    }

    Forbid();
    for (mh = (struct MemHeader *)SysBase->MemList.lh_Head; mh->mh_Node.ln_Succ;
         mh = (struct MemHeader *)mh->mh_Node.ln_Succ) {
        lower = (ULONG)mh->mh_Lower & ~(PAGE - 1);
        if (lower < PAGE)
            lower = PAGE;
        ok &= map(lower, (ULONG)mh->mh_Upper - lower, lower, (mh->mh_Attributes & MEMF_CHIP) ? CM(3) : CM(1));
        /* Phase5 presentation: the 512 KiB above the card's memory header belong to the PowerPC side and are
         * not in exec's list. The Phase5 library maps them not cached and writable (it is the Phase5
         * ppc.library that write-protects them afterwards, and the original WarpOS lifts that for its first
         * page by writing the page descriptor itself). The original WarpOS writes there when it starts and
         * hangs if it cannot. */
        if (board_type == 4 && !(mh->mh_Attributes & MEMF_CHIP) && (ULONG)mh->mh_Upper >= 0x01000000) {
            ULONG top = ((ULONG)mh->mh_Upper + PAGE - 1) & ~(PAGE - 1);
            ok &= map(top, 0x80000, top, CM(2));
        }
    }
    Permit();
    {   /* as the Phase5 library: 32 KiB of RAM at the top of the address space (reachable with short
         * absolute addresses); no user of it is known */
        APTR blk = AllocMem(0x8000 + PAGE, MEMF_FAST | MEMF_CLEAR);
        if (blk)
            ok &= map(0xFFFF8000, 0x8000, ((ULONG)blk + PAGE - 1) & ~(PAGE - 1), CM(1));
    }
    for (i = 0; i < sizeof(fixed_amiga) / sizeof(fixed_amiga[0]); i++)
        ok &= map(fixed_amiga[i].addr, fixed_amiga[i].len, fixed_amiga[i].addr, fixed_amiga[i].attr);
    /* the SpeedUP card has these ranges in both of its modes */
    if (board_type == 4 || (FindResident("sup1200.loader") && *(volatile ULONG *)0xD0000000 == 0x53555031))
        for (i = 0; i < sizeof(fixed_p5) / sizeof(fixed_p5[0]); i++)
            ok &= map(fixed_p5[i].addr, fixed_p5[i].len, fixed_p5[i].addr, fixed_p5[i].attr);
    /* SpeedUP card, own address map: the kernel area of the PowerPC side (top 64 MiB of the card RAM, not
     * in exec's memory list; docs/abi.md of the SpeedUP project). The 68k halves of the PowerPC libraries
     * work in it. Cached like other RAM - those libraries flush where the two processors hand data over.
     * Not there in the Phase5 presentation (card RAM at 70000000). */
    if (FindResident("sup1200.loader") && *(volatile ULONG *)0xD0000000 == 0x53555031 &&
        !(TypeOfMem((APTR)0x70000000)))
        ok &= map(0xBC000000, 0x04000000, 0xBC000000, CM(1));
    if ((ExpansionBase = OpenLibrary("expansion.library", 0))) {
        while ((cd = FindConfigDev(cd, -1, -1)))
            if (!(cd->cd_Rom.er_Type & ERTF_MEMLIST) && cd->cd_BoardSize)
                ok &= map((ULONG)cd->cd_BoardAddr, cd->cd_BoardSize, (ULONG)cd->cd_BoardAddr, CM(2));
    }
    page0_slot = slot(0, 1);
    if (!ok || !page0_slot) {
        if (ExpansionBase)
            CloseLibrary(ExpansionBase);
        return 0;                       /* the tables stay allocated and unused */
    }

    Disable();
    for (i = 0; i < PAGE / 4; i++)
        ((ULONG *)mmu_page0_copy)[i] = ((volatile ULONG *)0)[i];
    *page0_slot = (ULONG)mmu_page0_copy | CM(1) | RESIDENT;
    mmu_root = (ULONG)root;
    Supervisor((ULONG (*)())mmu_on_sup);
    ready = 1;
    for (i = 0; i < (ULONG)chunk_count; i++)
        set_attr(chunks[i], CHUNK, ~CM_MASK, CM(3));
    flush();
    mmu_old_addmemlist = (ULONG)SetFunction(&SysBase->LibNode, -618, (ULONG (*)())mmu_stub_addmemlist);
    mmu_old_coldreboot = (ULONG)SetFunction(&SysBase->LibNode, -726, (ULONG (*)())mmu_stub_coldreboot);
    if (ExpansionBase)                  /* stays open: its function is replaced */
        mmu_old_addconfigdev = (ULONG)SetFunction(ExpansionBase, -30, (ULONG (*)())mmu_stub_addconfigdev);
    /* the caches: exec's functions for a 68060, then the data cache on (the cache modes are in the tables) */
    SetFunction(&SysBase->LibNode, -648, (ULONG (*)())mmu_stub_cachecontrol);
    SetFunction(&SysBase->LibNode, -762, (ULONG (*)())mmu_stub_predma);
    SetFunction(&SysBase->LibNode, -768, (ULONG (*)())mmu_stub_postdma);
    Supervisor((ULONG (*)())mmu_cacr_sup);
    Enable();
    CacheControl(CACRF_EnableD, CACRF_EnableD);
    return 1;
}

/* from the replaced AddMemList, before the memory is added */
void mmu_c_addmem(ULONG size, ULONG attr, ULONG base)
{
    Disable();
    map(base, size, base, (attr & MEMF_CHIP) ? CM(3) : CM(1));
    flush();
    Enable();
}

/* from the replaced AddConfigDev */
void mmu_c_addconfigdev(struct ConfigDev *cd)
{
    if (!cd || (cd->cd_Rom.er_Type & ERTF_MEMLIST) || !cd->cd_BoardSize)
        return;
    Disable();
    map((ULONG)cd->cd_BoardAddr, cd->cd_BoardSize, (ULONG)cd->cd_BoardAddr, CM(2));
    flush();
    Enable();
}

/* ---------------------------------------------------------------- library functions */

/* -30: fill the dummy page with one long; result: its first long before */
ULONG X_FillDummy(REG(d0, ULONG value))
{
    ULONG *p = (ULONG *)dummy, old, i;

    if (!ready)
        return 0;
    old = p[0];
    for (i = 0; i < PAGE / 4; i++)
        p[i] = value;
    return old;
}

/* -36: 0 = unclaimed addresses go to the dummy page, else they fault; result: the shared descriptor before */
ULONG X_UnmappedMode(REG(d0, ULONG mode))
{
    ULONG old;

    if (!ready)
        return 0;
    Disable();
    old = *shared;
    *shared = (old & ~3UL) | ((UWORD)mode ? 0 : RESIDENT);
    flush();
    Enable();
    return old;
}

/* -42 */
APTR X_DummyPage(void)
{
    return dummy;
}

/* -48: page 0: 0 = the copy in RAM, 2 = the dummy page. 1 (page 0 faults) is refused here: this library has
 * no fault handler that would keep the system alive with it. Result: the descriptor before */
ULONG X_PageZeroMode(REG(d0, ULONG mode))
{
    ULONG old;

    if (!ready)
        return 0;
    Disable();
    old = *page0_slot;
    if (mode == 0)
        *page0_slot = (ULONG)mmu_page0_copy | CM(1) | RESIDENT;
    else if (mode == 2)
        *page0_slot = (ULONG)dummy | CM(3) | RESIDENT;
    flush();
    Enable();
    return old;
}

/* -54: write protection of a range on (flag not 0) or off */
ULONG X_WriteProtect(REG(a1, ULONG addr), REG(d0, ULONG len), REG(d1, ULONG on))
{
    ULONG d;

    if (!ready)
        return 0;
    Disable();
    d = set_attr(addr, len, ~WPROT, (UWORD)on ? WPROT : 0);
    flush();
    Enable();
    return d;
}

/* -60: the Kickstart range shows the 512 KiB image at a0 instead, write protected */
ULONG X_RomAddress(REG(a0, ULONG image))
{
    ULONG *s;

    if (!ready || image == 0xF80000)
        return 0;
    s = slot(0xF80000, 0);
    if (!s || (descriptor(s) & ~(PAGE - 1)) != 0xF80000)
        return 0;
    Disable();
    map(0xF80000, 0x80000, image, CM(1) | WPROT);
    flush();
    Enable();
    return 1;
}

/* -66: after a change at one address; here the same as -132 */
void X_FlushAt(void)
{
    if (ready)
        flush();
}

/* -72: cache mode of a range (bits 5 and 6 as in a page descriptor) */
ULONG X_CacheMode(REG(a1, ULONG addr), REG(d0, ULONG len), REG(d1, ULONG mode))
{
    ULONG d;

    if (!ready)
        return 0;
    Disable();
    d = set_attr(addr, len, ~CM_MASK, mode & CM_MASK);
    flush();
    Enable();
    return d;
}

/* -84: tables for a window of the given length at 10000000 */
ULONG X_WindowMake(REG(d0, ULONG len))
{
    int ok;

    if (!ready)
        return 0;
    Disable();
    ok = map(WINDOW, len, WINDOW, CM(3));
    flush();
    Enable();
    return ok ? WINDOW : 0;
}

/* -90: the window from a0 to its end (10000000 + d0) is unclaimed again */
void X_WindowDrop(REG(a0, ULONG start), REG(d0, ULONG len))
{
    ULONG a, *s;

    if (!ready || start < WINDOW || start - WINDOW >= len)
        return;
    Disable();
    for (a = start & ~(PAGE - 1); a - WINDOW < len; a += PAGE)
        if ((s = slot(a, 0)))
            *s = (ULONG)shared | 2;
    CacheClearU();
    flush();
    Enable();
}

/* -96: the window shows the memory at a1; result 0 if it did already */
ULONG X_WindowPoint(REG(a1, ULONG phys), REG(d0, ULONG len))
{
    ULONG *s;

    if (!ready)
        return 0;
    s = slot(WINDOW, 0);
    if (s && (*s & 3) != 2 && (*s & ~(PAGE - 1)) == (phys & ~(PAGE - 1)))
        return 0;
    Disable();
    map(WINDOW, len, phys, CM(3));
    CacheClearU();
    flush();
    Enable();
    return 1;
}

/* -102: were pages of the range written to since the last call? Clears the marks. The original also calls a
 * hook; what it passes could not be told, so no hook is called here. */
ULONG X_TestModified(REG(a0, ULONG addr), REG(d0, ULONG len))
{
    ULONG a = addr & ~(PAGE - 1), end = last_page(addr, len), *s, any = 0;

    if (!ready || !len)
        return 0;
    for (;; a += PAGE) {
        if ((s = slot(a, 0)) && (*s & 3) != 2 && (*s & MODIFIED)) {
            *s &= ~MODIFIED;
            any = 1;
        }
        if (a == end)
            return any;
    }
}

/* -108: the low twelve descriptor bits of a range, the pages stay where they are */
ULONG X_PageBits(REG(a1, ULONG addr), REG(d0, ULONG len), REG(d1, ULONG bits))
{
    ULONG d;

    if (!ready)
        return 0;
    Disable();
    d = set_attr(addr, len, ~(PAGE - 1), bits & (PAGE - 1));
    flush();
    Enable();
    return d;
}

/* -126: pages of a range go to other memory, one long per page in the buffer keeps what is needed to put
 * write protection back. Flags: bit 0 the caller has interrupts off and flushes itself, bit 1 flush as from
 * supervisor mode at the end, bit 2 second call (restore write protection from the buffer). */
void X_Remap(REG(a0, ULONG virt), REG(d0, ULONG len), REG(a1, ULONG phys), REG(d1, ULONG step),
             REG(d2, ULONG flags), REG(a2, ULONG *buffer))
{
    ULONG n = len / PAGE, i, d, *s;

    if (!ready)
        return;
    if (!(flags & 1))
        Disable();
    for (i = 0; i < n; i++, virt += PAGE, phys += step) {
        if (!(s = slot(virt, 1)))
            break;
        d = descriptor(s) & (PAGE - 1);
        if (!(flags & 4)) {
            buffer[i] = d;
            d &= ~WPROT;
        } else
            d |= buffer[i] & WPROT;
        *s = (phys & ~(PAGE - 1)) | d;
    }
    if (!(flags & 1)) {
        flush();
        Enable();
    }
    if (flags & 2)
        mmu_flush_direct();
}

/* -132 */
void X_Flush(void)
{
    flush();
}

/* -144: identification of the PCI bridge the original found. On the emulated BlizzardPPC with its PCI
 * bridge the original gives -1; what other values mean is not known. Here: -1 in the Phase5 presentation. */
ULONG X_BridgeId(void)
{
    return mmu_bridge_id;
}

/* -150: whether enabled FPU exceptions go on to the handler that was there before; result: the value before.
 * 0 = all of them are dropped. */
LONG X_FpuForward(REG(d0, LONG value))
{
    LONG old = fpu_forward;

    fpu_forward = value;
    sp060_fpuctrl = value ? 0 : 0x7F;
    return old;
}

/* -222, as documented for the 68060.library of AmigaOS 3.2 (MuManual): FPUControl(flags, mask) - a set bit
 * disables that FPU exception (0 branch/set on unordered, 1 inexact, 2 divide by zero, 3 underflow,
 * 4 overflow, 5 signalling NAN, 6 operand error); result: the settings before */
ULONG X_FPUControl(REG(d0, ULONG flags), REG(d1, ULONG mask))
{
    ULONG old = sp060_fpuctrl;

    sp060_fpuctrl = ((old & ~mask) | (flags & mask)) & 0x7F;
    return old;
}

/* -156: a node with one counter word per page for the range; -162 frees it */
APTR X_DmaNode(REG(d0, ULONG lower), REG(d1, ULONG upper))
{
    ULONG first = lower >> 12, last = (upper + PAGE - 1) >> 12;     /* as seen from the original: rounded up */
    struct DmaNode *n, **p;

    if (last < first || !(n = AllocVec(sizeof(*n) + 2 * (last - first + 1), MEMF_PUBLIC | MEMF_CLEAR)))
        return 0;
    n->first = first;
    n->last = last;
    Disable();
    for (p = &dma_nodes; *p; p = &(*p)->next)
        ;
    *p = n;
    Enable();
    return n;
}

void X_DmaNodeFree(REG(a0, struct DmaNode *n))
{
    struct DmaNode **p;

    if (!n)
        return;
    Disable();
    for (p = &dma_nodes; *p; p = &(*p)->next)
        if (*p == n) {
            *p = n->next;
            break;
        }
    Enable();
    FreeVec(n);
}
