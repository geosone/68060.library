# Motorola M68060 Software Package (unchanged)

The files in this directory are Motorola's "M68060 Software Package, Production Release": hex images
(`*.sa`), sources (`*.s`), documentation (`*.doc`, `readme`, `errata`, `changes`, `misc`), Motorola's sample
call-outs (`iskeletn.s`, `fskeletn.s`, `os.s`) and test programs. They are **not** under the licence of this
repository: Motorola's own notice, at the head of every file, applies. It permits use, modification and
distribution as long as the notice is kept and modified versions are marked as such.

Nothing in here was changed by the SpeedUP PPC 1200 project. The copy was taken on 2026-12-27 from the AROS
source tree (`arch/m68k-all/m680x0/060sp/dist`), which has it from NetBSD (`sys/arch/m68k/060sp/dist`); the
`$NetBSD$` identification lines at the head of the files come from there.

Used by the library: `isp.sa` and `fpsp.sa`, turned into binaries by `tools/sa2bin.py` at build time and
taken in by `src/sp060.S`, which is this project's own frame around them.
