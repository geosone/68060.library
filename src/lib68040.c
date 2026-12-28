/* SPDX-License-Identifier: LGPL-2.1-only
 * Copyright (C) 2026 SpeedUP PPC 1200 project
 *
 * 68040.library, the companion of 68060.library: the system's SetPatch (and other software) opens
 * "68040.library" on anything that looks like a 68040, which is how Kickstart sees a 68060. This one only
 * opens 68060.library, which does the work, and keeps it open. Four standard functions, nothing else -
 * like the Phase5 companion.
 */
#include <exec/types.h>
#include <exec/execbase.h>
#include <exec/memory.h>
#include <exec/resident.h>
#include <exec/libraries.h>
#include <dos/dos.h>
#include <proto/exec.h>

#define REG(r, decl) register decl __asm(#r)

int lib68040_not_a_program(void)
{
    return -1;
}

#define LIB_VERSION  47
#define LIB_REVISION 1
static const char lib_name[] = "68040.library";
static const char lib_id[] = "68040.library 47.1 (27.12.2026) SpeedUP PPC 1200 project\r\n";

struct Lib040 {
    struct Library lib;
    UWORD pad;
    BPTR segments;
    struct Library *lib060;
};

static struct Library *L_Open(REG(a6, struct Lib040 *base))
{
    base->lib.lib_OpenCnt++;
    base->lib.lib_Flags &= ~LIBF_DELEXP;
    return &base->lib;
}

static BPTR L_Close(REG(a6, struct Lib040 *base))
{
    base->lib.lib_OpenCnt--;
    return 0;
}

static BPTR L_Expunge(void)
{
    return 0;
}

static ULONG L_Nothing(void)
{
    return 0;
}

static struct Library *L_Init(REG(d0, struct Lib040 *base), REG(a0, BPTR segments), REG(a6, struct ExecBase *SysBase))
{
    base->segments = segments;
    base->lib.lib_Node.ln_Type = NT_LIBRARY;
    base->lib.lib_Node.ln_Name = (char *)lib_name;
    base->lib.lib_Flags = LIBF_SUMUSED | LIBF_CHANGED;
    base->lib.lib_Version = LIB_VERSION;
    base->lib.lib_Revision = LIB_REVISION;
    base->lib.lib_IdString = (APTR)lib_id;
    base->lib060 = OpenLibrary((STRPTR)"68060.library", 0);
    if (base->lib060)
        return &base->lib;
    /* no 68060 (or no 68060.library): this companion has nothing to offer */
    FreeMem((UBYTE *)base - base->lib.lib_NegSize, base->lib.lib_NegSize + base->lib.lib_PosSize);
    return 0;
}

static const APTR functions[] = {
    (APTR)L_Open, (APTR)L_Close, (APTR)L_Expunge, (APTR)L_Nothing,
    (APTR)-1
};

static const ULONG init_table[] = {
    sizeof(struct Lib040), (ULONG)functions, 0, (ULONG)L_Init
};

extern const struct Resident lib68040_resident;
const struct Resident lib68040_resident __attribute__((aligned(4))) = {       /* ramlib only finds it on a long boundary */
    RTC_MATCHWORD, (struct Resident *)&lib68040_resident, (APTR)(&lib68040_resident + 1),
    RTF_AUTOINIT | RTF_COLDSTART, LIB_VERSION, NT_LIBRARY, 0,
    (char *)lib_name, (char *)lib_id, (APTR)init_table
};
