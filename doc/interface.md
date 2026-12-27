# Interface plan

## Library functions

| offset | name (ours) | purpose |
|---|---|---|
| -6 ... -24 | Open, Close, Expunge, reserved | standard |
| -30 ... -72 | reserved | return 0 until a need is shown |
| -78 | board type | no arguments, result in d0, see below |
| -84 ... -162 | reserved | the Phase5 library has 27 functions (up to -162); only what callers we must serve actually use will be provided |

Board type values of the Phase5 `68060.library` (interoperability fact from static analysis of 46.15):

| value | meaning |
|---|---|
| 0 | no PowerPC card - the original `ppc.library` then does not start |
| 1 | card answering at FFF10002 without one of the identification modules below |
| 2 | CyberStorm PPC (resident module `CyberstormPPC.IDTag` present) |
| 3 | CyberStorm MK3 (`CyberstormMK3.IDTag`) |
| 4 | Blizzard PPC (`BlizzardPPC.IDTag`) |

Our library returns **4** in compatibility mode and **0** in native mode (so an original `ppc.library`
found by accident does not start on a card it does not know). Whether other original software looks
for the `BlizzardPPC.IDTag` module itself is open; if so the card firmware has to carry a module of
that name in compatibility mode.

The Phase5 `68040.library` 46.7 has only the four standard functions, no board-type function; our
companion needs none either.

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

m68k-amigaos GCC through the project's CMake entry; result goes to `binaries/amigaos3/Libs` and later into the
card firmware as a resident module.
