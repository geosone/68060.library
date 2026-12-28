# Interface plan

## Library functions

The Phase5 library has 27 functions (up to -162). Nothing public describes them; the list below is the call interface as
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
| -114, -120 | | as exec CachePreDMA / CachePostDMA, a6 = ExecBase | the original's replacements of those | data cache pushed and emptied before and after a transfer; the original's per-page counters (cache mode switched for buffers that do not start or end on a cache line) are not done; untested, the emulator has no data cache |
| -126 | remap | a0 virtual, d0 length, a1 physical, d1 step, d2 flags, a2 buffer | pages go to other memory, buffer keeps the bits to put back | done from the analysis alone, not run |
| -132 | flush | | caches pushed, translation cache flushed | done, compared (comes back) |
| -138 | flush, supervisor | | the same for a caller in supervisor mode | done, not run |
| -144 | bridge id | | -1 on the emulated BlizzardPPC with PCI bridge | -1 in the Phase5 presentation, else 0; meaning of other values unknown |
| -150 | FPU exception forwarding | d0 new value | result: value before (starts as -1) | done: 0 drops enabled FPU exceptions, else they go to the handler before; value compared, effect not run |
| -156 | DMA node | d0 lower, d1 upper address | node with one counter word per page; result: node | done, compared (page span as the original) |
| -162 | free DMA node | a0 node | | done |
| -168 ... -216 | reserved | | | return 0 |
| -222 | FPUControl | d0 flags, d1 mask | not a Phase5 function: the one documented function of the `68060.library` that comes with AmigaOS 3.2 (MuManual); a set bit disables that FPU exception; result: settings before | done, not run |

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

8. Caches: exec CacheControl is replaced by one for the 68060 (exec's own writes a 68040 value and loses the
   branch cache - seen with SetPatch of AmigaOS 3.2 and 3.1, which both switch the data cache on through it),
   CachePreDMA/CachePostDMA push the data cache; the register gets store buffer on and data cache on.
9. Small things a 68060 needs (`src/patch060.S`): a Supervisor() call with the classic three-instruction FPU
   reset is left out (its frestore would take a 68060 frame from the stack); the access error entry empties
   the branch cache on a branch prediction error; caches are cleared before SetIntVector, AddIntServer,
   AddLibrary, AddDevice, AddResource, AddTask.

The `68040.library` files of AmigaOS 3.0 (37.10), 3.1 (37.30) and 3.9 (44.2) replace ten exec functions:
CachePreDMA, CachePostDMA, CacheControl, AddLibrary, AddDevice, AddResource, AddTask, AddIntServer,
SetIntVector and (conditionally) Supervisor - all of them are replaced here too. The disks of AmigaOS 2.04 and
2.1 carry no processor library. The `68060.library` of AmigaOS 3.2 adds FPUControl (-222, see above).

From the update packages (read-me and release note texts, 2026-12-28) - open points for this library:

- SetPatch of AmigaOS 3.2 loads `680x0.library` first and, if that is in memory already, starts no processor
  library itself; on a 68040/68060 it removes mathematics libraries older than V45 from memory so that they
  look for the FPU again, and notes that the processor library should do this. This library does not do it.
  Compared (`mathtest` of the SpeedUP project, Kickstart 3.2 and 3.1, before and after SetPatch): the
  mathematics libraries give the same results under the Phase5 library and under this one, and the ROM single
  precision library is set up the same way under both - so the original does not restart them either. Open
  only as a possible speed gain.
- The same notes: without a `68060.library` SetPatch repairs the two 64 bit multiplies of utility.library V40.
  Done here (`src/patch060.S`): for a utility.library before V45 the two functions are replaced by ones that
  do not trap. Same results as under the original.
- The AmigaOS 3.9 "ROM Update" (BoingBag 2) brings a newer exec that is put in over a reset. This library has
  not been run on it. The BoingBags carry no processor library and no SetPatch as files of their own.
- The update packages of AmigaOS 3.2 (3.2.1, 3.2.2, 3.2.3, hotfix) carry no new processor library; their
  SetPatch notes are the source of the first two points.

Runs with a real system start (emulator, MMU emulation and traps on, 2026-12-28): Kickstart 3.2 (47.111) with
SetPatch 47.4 of Workbench 3.2 and Kickstart 3.1 (40.68) with SetPatch 40.16 of Workbench 3.1, each under the
Phase5 firmware and under this library: the same output in all tests except the processor flag below.

### Compared with the Phase5 library (same emulated machine, MMU emulation and 68060 traps on, 2026-12-28)

Same: processor configuration register, translation control, the results of all trapped instructions tried,
FPU registers kept across task switches, board type, the extension functions marked "compared" above, the
address map outside the card's RAM (`mmudump` of the SpeedUP project) except the points below.

Different, on purpose or open:

| what | Phase5 | here | |
|---|---|---|---|
| cache control register | A0808000 | A0808000 | same now: data cache, store buffer, branch cache, instruction cache. The cache modes are in the tables as the original has them. **Untested in effect**: the emulator used does not model the data cache. |
| map: inside the card's RAM | several ranges not cached or write protected, the top 512 KiB mapped write protected | the library's own tables not cached; the 512 KiB above the card's memory header mapped, not cached, writable | the Phase5 library maps the top 512 KiB writable as well; the write protection and the other ranges are the work of the Phase5 `ppc.library` afterwards |
| map: FFFF8000-FFFFFFFF | 32 KiB of RAM | 32 KiB of RAM | what the original uses it for is not known |
| map: D0000000-D000FFFF | unclaimed | not cached | the SpeedUP card's register page |
| map: E00000-EFFFFF | only the boards found there | all of it, not cached | board configuration space; the emulator used has its boot ROM there in one machine set-up and nothing lists it |
| vector 48 (branch on unordered) | own handler | Kickstart's | not an entry of Motorola's package |
| exec functions replaced | Supervisor, Switch, SetIntVector, AddIntServer, AddTask, AddLibrary, AddDevice, AddResource, AddMemList, CacheControl, ColdReboot, CachePreDMA, CachePostDMA; also expansion AddConfigDev, input.device BeginIO, two 64 bit multiplies of utility.library | all of the exec ones (AddTask with the cache clear only, see the processor flag point); expansion AddConfigDev; the two utility multiplies | BeginIO (cache clear when an input handler is added) is open |
| exec processor flags | 80FF | 00FF | bit 15 is `AFF_PRIVATE` of `exec/execbase.h`. Kickstart's exec sets it itself when it starts with an FPU and then builds the context of a new task in the form its own FPU task switch expects; the original keeps that form (its AddTask adds an empty FPU frame). The task switch here keeps the form without FPU (FPU part above the registers), so the bit must stay clear with it. Following the original would mean replacing AddTask as well - open, no program is known to read the bit. |

### Real callers (2026-12-28, emulator, MMU emulation and 68060 traps on)

Calls to the library were counted with `libcount` of the SpeedUP project (a counting stub before every
function; calls made before it is started, direct jumps and reads of the library base are not seen).

| Caller (run unchanged) | Phase5 firmware ROM, Phase5 library | SpeedUP card ROM, this library |
|---|---|---|
| WarpOS `powerpc.library` 16.1 from disk: own test with `RunPPC`, the tools `showinfo`, `showHALinfo`, `stat`, `showtasks`, Aminet `measurecontextwos` (2000 task switches) | works; no library function called | works, same output; no library function called |
| PowerUP: `PPCInfos`, Phase5 examples through `PPCLoad`, Aminet `measurecontextpup` | works (the `ppc.library` of the ROM, started before counting); no library function called | see below |
| Phase5 `ppc.library` 46.31 from disk, loaded in the background with Aminet `loadppclib`, then `PPCInfos`, the examples `memory.elf` and `callm68ksync.elf` through `PPCLoad`, Aminet `measurecontextpup` (2000 task switches) | baseline: the ROM's `ppc.library` removed with BPPCFix. All work. Calls: -78 twice, -144 twice, -108 eight times | all work, same output. Calls: -78 four times, -144 four times, -108 fourteen times |

The -108 calls of `ppc.library` (a1 address, d0 length, d1 low descriptor bits), the same on both sides apart
from addresses: 64 KiB at the first page above the card's memory header $41; two areas of its own $45;
512 KiB above the memory header $45; 4 MiB of card RAM (the PowerPC page table) $45; FFF02000 length 7E000
$45; two areas of 8 KiB $41. So the write protection of the range above the memory header and of FFF02000
is set by `ppc.library` through -108 (observed), not by the processor library. The address maps after the
load agree in these ranges. The Phase5 library calls its own -132 from inside -108; this one does not go
through the vector for that.

Open here:
- On the SpeedUP card ROM the library goes through its first four -108 calls, takes two of them back
  ($21) and then does the whole sequence again, where the baseline does it once. Why the first pass is
  given up is not known. When `loadppclib` is run in the foreground the shell that ran it does not get
  further (other tasks keep running); in the background, with a wait after it, everything works.
- The 4 MiB PowerPC page table lies at 7F000000 here and at 7F800000 in the baseline.

What the original WarpOS does instead of calling the library (static look at `powerpc.library` 16.1): it
reads the translation control and root pointer registers, walks the three table levels itself and writes
page descriptors (address + $41) straight into the page table, for the first page above the card's memory
header and for F60000, then flushes the translation cache. So the table layout (7/7/6 bits, real page
descriptors for these two addresses, the range above the memory header mapped) is part of the interface.
Observed: after the WarpOS start under the Phase5 firmware exactly that first page has lost its write
protection. Before the range above the memory header was mapped the open of that library never came back.

A comparison "SpeedUP card ROM with the Phase5 library" is not possible: the Phase5 library exists only
inside the firmware ROM, not as a load file.

## Build

CMake, see `README.md`. In the SpeedUP project the directory is a subdirectory of the main build; the libraries
are not in the released card ROM image until the open points above are decided.
