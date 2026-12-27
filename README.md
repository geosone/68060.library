# 68060.library

An open `68060.library` (and its small companion `68040.library`) for AmigaOS 3.x, written for the
SpeedUP PPC 1200 accelerator project: a 68060 in an FPGA beside a PowerPC 750GL.

**State: nothing implemented yet.** This repository currently holds the plan (`doc/interface.md`).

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

Planned third-party part: Motorola's M68060 Software Package (integer and floating point support for
the instructions a 68060 traps), under Motorola's own notice, which permits use, modification and
distribution and stays in those files. The card's FPGA core traps the same instruction groups as a
real 68060, so the package is needed.

## Licence

LGPL-2.1-only, see `COPYING` (libraries of the project are LGPL so that other software can use them; drivers and programs are GPL-2.0-only). Copyright (C) 2026 SpeedUP PPC 1200 project.
