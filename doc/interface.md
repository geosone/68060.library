# Interface plan

## Library functions

| offset | name (ours) | purpose |
|---|---|---|
| -6 ... -24 | Open, Close, Expunge, reserved | standard |
| -30 ... -72 | reserved | not used by the programs we have to serve; return 0 until a need is shown |
| -78 | board type | no arguments, result in d0: 0 = no PowerPC card (the original `ppc.library` then does not start), 1 = CyberStorm PPC style, 2 or 4 = Blizzard PPC style (register block at F60000) |

Board type to return in compatibility mode: **2** (Blizzard PPC style); which of 2 and 4 fits best
is open and will be settled by test with the original libraries in the emulator. In native mode the
function returns 0, so an original `ppc.library` found by accident does not start on a card it does
not know.

Open: the functions between -30 and -72 of the Phase5 library are not known to us in detail; only
what callers we must serve actually use will be provided.

## Start-up work

1. Detect the processor; leave at once on anything but a 68060 (`68040.library` companion likewise).
2. Set the exec processor flags, enable the caches as the card allows, move the vector base to Fast RAM.
3. Install handlers for the instructions the FPGA core traps like a real 68060 (core read-me):
   vector 61 unimplemented integer instruction (MOVEP, CAS2, CHK2/CMP2, 64-bit multiply/divide,
   misaligned CAS), vector 11 unimplemented floating point instruction (transcendental functions,
   FMOVECR, FScc/FDBcc/FTRAPcc), vector 55 unsupported data type (packed decimal, denormal,
   unnormal), vector 60 unimplemented effective address. Handlers = Motorola's M68060 Software
   Package with the call-out glue written here.
4. Patch the exec cache functions for the 68060.

## Build

m68k-amigaos GCC through the project's CMake entry; result goes to `amigaos3/Libs` and later into the
card firmware as a resident module.
