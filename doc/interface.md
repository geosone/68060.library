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

## Start-up work (as built, `src/lib68060.c`)

1. Leave at once on anything but a 68060: exec must show at least a 68040 (that is how Kickstart sees a
   68060), then the processor configuration register is read with the illegal instruction vector guarded.
2. Processor configuration register: superscalar dispatch on, FPU on (Kickstart leaves the FPU off).
   Result 04300101, as the Phase5 library leaves it.
3. Vector table copied into Fast RAM, vector base register set to it.
4. Vectors to Motorola's package (`src/sp060.S`): 61 unimplemented integer instruction; with an FPU also
   11 F-line (unimplemented floating point instruction), 49-54 floating point exceptions, 55 unsupported data
   type, 60 unimplemented effective address. What the vectors had before is kept; the package's exits for
   "real" exceptions (enabled floating point exceptions, F-line that is no FPU instruction, trace, access
   error, chk, divide by zero, ftrapcc) go there.
5. Branch cache on (cleared first).
6. With an FPU: exec's task switch (library offset -54) and its launch pointer are replaced
   (`src/switch060.S`), because exec was started without FPU and its own FPU variant reads the 68040's state
   frame format. Then exec's processor flags get the 68060 and FPU bits.

### Compared with the Phase5 library (same emulated machine, 2026-12-27)

Same: processor configuration register, the results of all trapped instructions tried, FPU registers kept
across task switches, board type.

Different, on purpose or open:

| what | Phase5 | here | |
|---|---|---|---|
| cache control register | A0808000: data cache, store buffer, branch cache, instruction cache | 0080A000: branch and instruction cache | **open** - the data cache needs every I/O range marked non-cacheable; Kickstart's transparent translation makes everything above 16 MiB cacheable, which includes the card's registers and the PCI windows. The emulator used does not model the data cache, so a run there would prove nothing. |
| MMU | on (translation control 8008, tables in RAM), transparent translation off | off, Kickstart's transparent translation left | **open**, belongs to the cache point above |
| vector 2 (access error), 48 (branch on unordered) | own handlers | Kickstart's | 2 belongs to the MMU; 48 is not an entry of Motorola's package |
| exec functions replaced | Supervisor, Switch, SetIntVector, AddIntServer, AddTask, AddLibrary, AddDevice, AddResource, AddMemList, CacheControl, ColdReboot, CachePreDMA, CachePostDMA | Switch | which of those the 68060 library replaces and which the PowerPC library is not known; CacheControl would need a 68060 version once the data cache is used (exec's writes the whole register and so switches the branch cache off) |
| exec processor flags | 80FF | 00FF | bit 15 is `AFF_PRIVATE` of `exec/execbase.h`. Kickstart's exec sets it itself when it starts with an FPU and then builds the context of a new task in the form its own FPU task switch expects. The task switch here keeps the form without FPU (FPU part above the registers), so the bit must stay clear with it. Following the original here would mean replacing AddTask as well - open, no program is known to read the bit. |

## Build

CMake, see `README.md`. In the SpeedUP project the directory is a subdirectory of the main build; the libraries
are not in the released card ROM image until the open points above are decided.
