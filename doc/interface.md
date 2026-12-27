# Interface plan

## Library functions

The Phase5 library has 27 functions. Nothing public describes them; the list below is the call interface as
read from the 46.15 library (static analysis for interoperability, cleared by the user) and then checked by
calling the functions under the original and under this library (`lib060test` of the SpeedUP project, same
output). Names are ours. "Result" is d0.

| offset | name (ours) | arguments | what it does | state here |
|---|---|---|---|---|
| -6 ... -24 | Open, Close, Expunge, reserved | | standard | done |
| -30 | fill dummy page | d0 value | all longs of the dummy page become the value; result: first long before | done, compared |
| -36 | unmapped mode | d0.w | 0: unclaimed addresses go to the dummy page, else they fault; result: descriptor before | done, not run |
| -42 | dummy page | | result: its address | done, compared |
| -48 | page 0 mode | d0 | 0 the copy in RAM, 1 faults, 2 the dummy page; result: descriptor before | 0 and 2 done, 1 refused (no fault handler here), not run |
| -54 | write protect | a1 address, d0 length, d1.w on/off | result: descriptor of the last page before | done, compared |
| -60 | ROM address | a0 512 KiB image | the Kickstart range shows the image, write protected; result 1/0 | done, not run |
| -66 | flush at | a0 address | pushes the data cache there, flushes the translation cache | done as full flush |
| -72 | cache mode | a1, d0, d1 mode bits 00/20/40/60 | result: descriptor of the last page before | done, compared |
| -78 | board type | | see below | done, compared |
| -84 | window make | d0 length | tables for a window at 10000000; result 10000000 or 0 | done, compared |
| -90 | window drop | a0 start, d0 window length | from a0 to the end of the window unclaimed again | done, compared |
| -96 | window point | a1 memory, d0 length | the window shows that memory, not cached; result 0 if it did already | done, compared |
| -102 | test modified | a0, d0, a1 hook | were pages written to; clears the marks | marks only, the hook is not called (its arguments could not be told) |
| -108 | page bits | a1, d0, d1 low 12 descriptor bits | result: descriptor of the last page before | done, compared |
| -114, -120 | | as exec CachePreDMA / CachePostDMA, a6 = ExecBase | the original's replacements of those | give the address back (data cache is off here) |
| -126 | remap | a0 virtual, d0 length, a1 physical, d1 step, d2 flags, a2 buffer | pages go to other memory, buffer keeps the bits to put back | done from the analysis alone, not run |
| -132 | flush | | caches pushed, translation cache flushed | done, compared (comes back) |
| -138 | flush, supervisor | | the same for a caller in supervisor mode | done, not run |
| -144 | bridge id | | -1 on the emulated BlizzardPPC with PCI bridge | -1 in the Phase5 presentation, else 0; meaning of other values unknown |
| -150 | FPU exception forwarding | d0 new value | result: value before (starts as -1) | value kept only; the handlers here always pass exceptions on |
| -156 | DMA node | d0 lower, d1 upper address | node with one counter word per page; result: node | done, compared (page span as the original) |
| -162 | free DMA node | a0 node | | done |

Not known: whether any program reads fields of the original's library base or its private tables directly.
This library does not copy those layouts.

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

7. Address translation (`src/mmu060.c`, `src/mmu060sup.S`): three table levels, 4 KiB pages, translation
   control 8008, the transparent translation registers Kickstart set are cleared. Unclaimed addresses all go
   to one dummy page. Claimed: exec's memory list (chip memory not cached, other memory copyback), the
   expansion boards (not cached, serialized), fixed ranges of the A1200 and of the card, Kickstart, page 0
   (moved to a copy in Fast RAM). exec AddMemList and expansion AddConfigDev are replaced so that later memory
   and boards get into the tables; exec ColdReboot is replaced to switch translation off first.

### Compared with the Phase5 library (same emulated machine, MMU emulation and 68060 traps on, 2026-12-28)

Same: processor configuration register, translation control, the results of all trapped instructions tried,
FPU registers kept across task switches, board type, the extension functions marked "compared" above, the
address map outside the card's RAM (`mmudump` of the SpeedUP project) except the points below.

Different, on purpose or open:

| what | Phase5 | here | |
|---|---|---|---|
| cache control register | A0808000: data cache, store buffer, branch cache, instruction cache | 0080A000: branch and instruction cache | **open** - the cache modes are in the tables as the original has them, but the emulator used does not model the data cache, so switching it on would be untested; it also needs the DMA pair (-114/-120 as CachePreDMA/CachePostDMA) and a CacheControl for the 68060 |
| map: inside the card's RAM | several ranges not cached or write protected, the top 512 KiB mapped write protected | only the library's own tables not cached | those ranges belong to other parts of the Phase5 firmware (PowerPC side); to be set by our PowerPC libraries through the functions above when they need them |
| map: FFFF8000-FFFFFFFF | 32 KiB of RAM | unclaimed | what the original uses it for is not known |
| map: D0000000-D000FFFF | unclaimed | not cached | the SpeedUP card's register page |
| map: E00000-EFFFFF | only the boards found there | all of it, not cached | board configuration space; the emulator used has its boot ROM there in one machine set-up and nothing lists it |
| vector 2 (access error), 48 (branch on unordered) | own handlers | Kickstart's | the original's access error handler clears the branch cache on a branch prediction error; 48 is not an entry of Motorola's package |
| exec functions replaced | Supervisor, Switch, SetIntVector, AddIntServer, AddTask, AddLibrary, AddDevice, AddResource (cache clear around them), AddMemList, CacheControl, ColdReboot, CachePreDMA, CachePostDMA; also expansion AddConfigDev, input.device BeginIO, two 64 bit multiplies of utility.library | Switch, AddMemList, ColdReboot, expansion AddConfigDev | CacheControl and the DMA pair belong to the data cache point; the others are open |
| exec processor flags | 80FF | 00FF | bit 15 is `AFF_PRIVATE` of `exec/execbase.h`. Kickstart's exec sets it itself when it starts with an FPU and then builds the context of a new task in the form its own FPU task switch expects; the original keeps that form (its AddTask adds an empty FPU frame). The task switch here keeps the form without FPU (FPU part above the registers), so the bit must stay clear with it. Following the original would mean replacing AddTask as well - open, no program is known to read the bit. |

## Build

CMake, see `README.md`. In the SpeedUP project the directory is a subdirectory of the main build; the libraries
are not in the released card ROM image until the open points above are decided.
