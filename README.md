# 68060.library

An open `68060.library` (and its small companion `68040.library`) for AmigaOS 3.x, written for the
SpeedUP PPC 1200 accelerator project: a 68060 in an FPGA beside a PowerPC 750GL.

**State (2026-12-28): runs in an emulator only** (FS-UAE with a model of the card; the emulated 68060 set to
trap what a real one traps and to translate addresses). Compared line by line with the Phase5 firmware on the
same emulated machine - same output: board type, the instructions a 68060 leaves to software (movep, 64 bit
multiply and divide, cmp2, an FPU function, FMOVECR, packed decimal), FPU registers across task switches, the
Phase5 extension functions that can be called safely, the address map outside the card's RAM, the cache
control register and exec's CacheControl - also after SetPatch of AmigaOS 3.2 and of 3.1. Untested: everything
the data cache does (the emulator does not model it); some extension functions are written from the analysis
alone (see `doc/interface.md`). Nothing has run on hardware.

## Build

    cmake -S . -B build
    cmake --build build

Needs m68k-amigaos-gcc (default place `/opt/amiga/bin`, else `-DM68K_BIN=<directory>`) and python3. Results in
`build/out` (`-DLIB68060_OUT=<directory>` for another place): `68060.library`, `68040.library`. The directory
can also be taken into another CMake project with `add_subdirectory()`.

## What is where

- `src/lib68060.c` - library frame, processor set-up, board type function
- `src/sp060.S` - frame around Motorola's package: call-out tables, call-outs for AmigaOS, vector entries
- `src/switch060.S` - task switch that keeps the FPU registers of every task
- `src/mmu060.c`, `src/mmu060sup.S` - address translation tables, the Phase5-style functions on them, cache
  functions; since 47.2 the tables also map the card's flash read window D0080000-D00FFFFF, from which the
  card ROM loader reads its files
- `src/patch060.S` - small exec replacements and the access error entry
- `src/lib68040.c` - the companion `68040.library`
- `motorola-060sp/` - Motorola's M68060 Software Package, unchanged, under Motorola's own notice
  (`motorola-060sp/README.SpeedUP.md`)
- `tools/sa2bin.py` - Motorola's hex images to binary, for the build
- `doc/interface.md` - functions, start-up work, what is open

## Why an own library

- The processor set-up for the card's 68060 (caches, vector base, processor flags in exec, support
  for instructions the processor does not execute itself - as far as the FPGA core needs it).
- **Phase5 compatibility:** the original PowerUp `ppc.library` and WarpOS do not ask the hardware
  which card is present, they ask the card's `68060.library` (or `68040.library`) through one
  additional library function. In the card's compatibility mode this library provides that function,
  so the original PowerPC libraries find the card. Generic 68060 libraries do not have it.
- `68040.library`: AmigaOS 3.1 `SetPatch` opens `68040.library` first; the companion only passes on
  to `68060.library` and offers the same additional function.

## Sources of the interface

Published documentation (AmigaOS NDK, Motorola 68060 user's manual, the PowerUp developer package's
notes) and interoperability facts from static analysis of the original libraries (function offset,
argument and result of the board-type function). No code of the Phase5 libraries or of other 68060
libraries is used.

Third-party part: Motorola's M68060 Software Package (integer and floating point support for
the instructions a 68060 traps), under Motorola's own notice, which permits use, modification and
distribution and stays in those files (`motorola-060sp/`). The card's FPGA core traps the same instruction groups as a
real 68060, so the package is needed.

## Licence

LGPL-2.1-only, see `COPYING` (libraries of the project are LGPL so that other software can use them; drivers and programs are GPL-2.0-only). Copyright (C) 2026 SpeedUP PPC 1200 project.
