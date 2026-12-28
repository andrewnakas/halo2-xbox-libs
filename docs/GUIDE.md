# Library lane guide

Goal: C/C++ source for the library code of a retail executable (the Xbox SDK libraries and Bink inside Halo 2),
written from the retail machine code alone, that VC 7.1 compiles to exactly the retail bytes. The referee compares every
byte and every relocation target; nothing else counts.

Work in the top folder of this repository. `./xl` is the tool for nearly everything. All commands run with this repository, the executable
and the compiler, except `trace` and `whatif`: they need a tracing build of the workbench that is not part of the repository.

| command | what |
|---|---|
| `./xl plan xonline` | a library cut into source files (start, end, functions, bytes) |
| `./xl range A B` | listing of all functions from A up to B (hex, no 0x). Read ~5000 bytes at a time |
| `./xl dis VA...` | listing of single functions |
| `./xl check FILE [VA...]` | compile (40 ms) and compare; wrong rows side by side, retail left, ours right |
| `./xl q FILE` | same, one line per function that does not match |
| `./xl asm FILE VA` | our code of one function |
| `./xl lib src/DIR` | what is matched, near and not written in a folder |
| `./xl search FILE VA [MINUTES] [JOBS]` | random small rewrites of one near function (about 70 variants a second), no tokens. Run it in the background (2 jobs by default, about 18 lanes share 12 cores) for 5 minutes when < 15 rows are wrong, go on with other work, read its last lines later; a better version stands in build/search_VA.cpp |
| `./xl var FILE VA SPEC [N] [JOBS]` | your own variants, 16 per compile: SPEC is a Python file with `SLOTS=[(old_text,[new_1,new_2..]),..]`; all combinations, the N best distinct results. The fastest way to test ideas |
| `./xl asmdraft OUT.asm VA...` | MASM draft of functions that are hand-written assembly (or another compiler's output) in retail; never for code this compiler made |
| `./xl trace FILE VA [--split] [--order] [--frame] [-v]` | what the compiler decided for a function: register priorities and ties, splits, instruction order, frame slots. For a stubborn register swap it tells which value needs one use more or less |
| `./xl whatif FILE VA [--kind ready,height\|prio,pick,cut] [--depth 2]` | for a function a few rows short: changes the compiler's own decisions one at a time (rank of a value, register picked, split, priority of an instruction in the scheduler) and prints which one gives retail's bytes (MATCH). No tokens, 1-3 minutes, results are kept. Order or place of an instruction: `--kind ready,height`; registers: `--kind prio,pick`. Then look at that decision: `./xl trace FILE VA --order -v` (scheduler: height + successors of each node, with its edges), `--split` (rank of each value and the register it got), `--frame` (stack slots with their reference counts); `--cfg CFG` applies the found decision. `--force CFG` shows the code with it, `--legal CFG` tries source changes against it. The answer is a property of the source, not a source: "this value needs a rank of 3 less" = one more block it only lives through (380327: `if (a) x = p; else if (b) x = p;` instead of `a \|\| b`), "this store has one edge too many" = the pointer in question does not escape, i.e. a callee's body is visible (4093b3), "this slot is made too early" = one use more or less in the source (3db524: the tail written in both arms). No MATCH from any single decision = the flow graph or the set of values differs, look there |
| `./xl like VA` / `./xl grep 'REGEX'` | matched functions with similar code or a given instruction pattern, to copy the spelling |

Ready scripts for stubborn functions (run with `../.venv/bin/python`, from `tools/`):
- `from var import run; run('../src/x/y.cpp', 0x3a174c, [(old_text, [new_1, new_2]), ...])`: the combinations of the replacements, sorted by
  wrong rows (`write=True` keeps the best). At most 200 are tried, the original among them; of more it takes a random sample (`limit=`). Write a few lines with your ideas instead of trying them one by one.
- `lane/evolve.py GEN.py SECONDS [JOBS]`: hill climbing over whole bodies written by a generator `gen(R)`, where `R([a, b, c])` picks one spelling
  (examples g_bc9e.py, g_93b3.py). For functions with many independent choices this beats everything else.
- `order.py FILE VA`: which pieces of retail stand where in ours (block order problems). `gram.py FILE VA`: distance that ignores block order.
- `flip.py FILE VA SECONDS SEED`: tries `break` / `goto done` / fall-through at every exit of a task state machine.

Reading the listing: `pN` = the callee pops N bytes (stdcall/thiscall; `p0` = cdecl or no arguments), `ecx` = it reads ecx
on entry (a C++ member, or fastcall with `ecx+edx`). `data_48480c` = a global, with its string/float after `;`.
`[__imp__X@n]` = a kernel import: `#include <xboxkrnl/xboxkrnl.h>` declares all of them (public CC0 header).

## Files
- One source per chunk of `./xl plan`: `src/<library>/<start address>.cpp`, first a line saying what the code does, then
  `// @flags /O1 /Oi` (or what fits the library; find out with 3-4 small functions first, and see the table below), `#include "xl.h"` (types, HRESULT macros, xuid_t, try_lock). `.c` files work too.
- Structures shared by several files of a library go to `include/<library>.h`. Only the lane that owns the library edits it.
- **Names carry the retail address** until they get a real name (then see the last chapter): functions `function_3b065b`, data `g_48480c` (the listing says `data_48480c`; both are understood), members
  `c_client::function_3b0670`. The referee resolves relocations through that suffix. A better name is fine if the suffix
  stays: `close_task_3b0670`. Functions that already have a name in the listing (libcmt, xapilib, xvoice) use exactly that
  (decorated) name: write the class/namespace so that it comes out.
- Constructors, destructors, operators, vtables have no suffix: add a line `// @symbol ??1c_stream@@UAE@XZ 0x3a1234`
  (`??_7c_stream@@6B@` for a vtable), in the source or the header.
- Strings and float constants are written as literals (compared by content).

## Rules
- Write from the listing. Never copy or recall Microsoft SDK/CRT/Bink source, headers or PDB names; public Win32 and
  kernel API names are fine for the functions that are imported or already named. Describe what code does.
- No `_emit`, no `db`, no naked/inline-assembly copy of code a compiler made. Real hand-written assembly in retail (string
  and 64-bit helpers of libcmt, MMX/SSE kernels) may be written as assembly: mark it `// @asm 0xVA` above the function.
- `db` for an instruction is allowed in one case only: an encoding that no assembler here writes, inside a macro that says so (prefetch_near in
  src/xnet/checksum.asm); ask the coordinator first.
- Code of another compiler (Intel's: `mov ebx,esp; and esp,-16` frames, its own fillers) cannot come from any source here: write it as MASM and
  mark it `; @asm 0xVA intel`, with the evidence in the file's head comment. It is counted apart from hand-written assembly.
- Prefer structs with named or `field_1c` members over raw offset casts; a raw cast is fine where the type is unknown.
- Every function matters: a chunk is done when all of its functions match. Write the whole chunk in one pass, check, fix. When a
  function resists after ~8 different ideas, generate variants with a small script (your scratch copies are `src/<lib>/w_*.cpp`,
  they are ignored by the tools; delete them at the end) and try 20-60 combinations; then leave it in the file as it stands
  (it is recorded as near) and go on. Breadth first, stubborn ones at the end.
- A pure register or operand-order difference usually comes from something EARLIER in the function (a variable shared or not between
  loops, a condition written the other way round, a value named or not), not from the row that differs.
- Retail calls a function that our compiler inlines: it was in another source file. Put it into a second file
  (`<start>_b.cpp`), or put `#pragma auto_inline(off)` at the top of the file if the library inlines nothing by itself.
  `__declspec(noinline)` is a last resort. The other way round (retail has the body inline) write an `inline` helper.
- Leave out a type or name you are unsure about; call it by offset. No comments about your attempts in the source.
- Scratch files: make your own subfolder `build/lane_<your name>/`, never use shared names.
- Before respelling a stubborn function: is the body of a callee (or caller) visible in retail's source file? Paste neighbouring files
  together into one `w_*.cpp` and check that; library source files are often larger than our chunks (37c825 fell that way at once).
- While several lanes match functions at the same time (naming and pull requests: see the last chapter): do not commit, do not edit tools/ or config/, do not run anything else heavy. Other lanes work in other folders.
- Do not print big things twice. Prefer `./xl q` after the first check, and `./xl check FILE VA` for the one you work on.

## Libraries and flags known so far
When you find the flags of a library, or of a part of it, correct its paragraph.

**xonline** `/O1 /Oi`, C++; one client object `c_client`, shared records and constants in `xonline_lib.h`, `xonline_asn1.h`,
`xonline_cache.h`; `docs/files/xonline.txt` says which functions must see each other (also its ASN.1 coder 3c9fe2..3cc048 and its LZX
unpacker 3cc049..3ccfd3, each one source whose functions see each other; and xonlines, 36c47d..36d1d6).

**dsound** `/O1 /Oi /Ob1` (only what is marked `inline` or written in a class is inlined; its files are parts of one source, so small
functions of other files must be visible, see `dsound_lib.h`). `audio_decoder.c` is the exception: C, over `wmadec_lib.h`.

**xnet** `/O1 /Oi /Ob1`, C++; one stack object with members (`xnet.h`: sockets, packets, timers, lists, error helpers), its public functions
are `__stdcall`; only what is marked inline is inlined, the helpers of the header are `__forceinline`.

**wmadec** `/O1 /Oi /Ob1`; the file object (`audio_file.cpp`) is C++, the rest is written as C, both languages give the same code there;
shared structures and a list of words in `wmadec_lib.h`; `docs/files/wmadec.txt` says which functions must see each other.

**xapilib** `/O1 /Oi` (checked on all of it, 2d07f2..2d6fc0 and 330310..3321bd; `/Ob1`, `/G6`, `/Gy`, `/GX` change nothing there; C and C++
give the same code), all functions `extern "C"` and `__stdcall`; `xapi_lib.h` has the executable's header, the processor block behind `fs`,
content structures, the prototypes and a list of words, `xapi_heap.h` the heap. `docs/files/xapilib.txt` says which functions must or must
not see each other: RtlReAllocateHeap needs the body of RtlpGetExtraStuffPointer in front of it, XMemFreeDefault must not see
`physical_memory_free`, and XQueryValue must not be seen by its callers.

**xapi** `/O1`-like code (not yet checked for more).

**xvoice** C++ part (332706..337550) `/O1 /Oi`, complete, classes in `xhv_lib.h`; from 337550 on C (`.c` files, no `xl.h`), one flag set for
each codec: the low-rate codec of the chat (337550..337ecd, 33bf10..33d3e4, 357960..358b41; functions start at multiples of 16, header
`chat_codec.h`, files `chat_*.c`) `/O2`; the codec "wmav" (337ece..33bf08 and 33d3e5 on; functions packed, header `wmav_lib.h`) `/O1
/Oi`. Neither has `/QIfist` (`__ftol2` is called) or `/arch:SSE` where checked. Checked up to 341c65: all of it is C but the four memory
functions 33e0eb..33e162 (`speech_memory.cpp`); the pitch search 33e42e has SSE and x87 `__asm` blocks inside a C function. The head of `wmav_lib.h` explains
the codec and its words, `docs/files/xvoice_speech.txt` says what stands in which `speech_*.c`. Which functions see each other matters in three
places: search_write_windows needs epoch_quantize in front of it, search_warp_residual (`speech_residual_shift.c`) must not see all of its
helpers, and speech_encoder_set_up must not see encoder_clear_music_functions. In the chat codec pitch_find must not see voicing_of_pitch and spectrum_compress, and
pitch_refine_in_spectrum not pitch_search; `docs/files/xvoice_engine.txt` lists these files, those of the engine and Intel's functions (`fft_*.asm`,
`vector_*.asm`). Files of the chat codec that fill or copy
a local array need `/O2 /QIf`: without `/QIf` our compiler aligns the stack (`and esp, -8`) as soon as a block of constant size in a local
array is filled or copied, retail never does (33c400, 34a740, 3581f0; it changes nothing in the other files of that codec, so all of them may carry
it).

**bink** C (`.c` files, no `xl.h`: include `bink_lib.h`, whose head explains the player and its words; `bink_bits.h` reads bit streams), plain
`/O2`, plus `/QIfist` where a float becomes an integer by `fistp` (`movie.c`, `track_decoder.c`, `sound_output.c`). Its `static` functions take
arguments in registers when all their callers are in the same source; therefore some files include others (`picture_decoder.c`, `convert.c`,
`convert_all.c`), and `docs/files/bink.txt` says which functions must see each other. A function that stands in an included file is checked in
both. The hand-written MMX code is in `.asm` files; `orig/` is a public FFT package and stays as it is.

**d3d8 and zlib** link-time code generation, see tools/ltcg.py. d3d8: `/O2 /Ob1 /Gz`, the driver of the graphics chip (`miniport.cpp`,
`video_mode.cpp`, `chip_setup.cpp`; not `interrupts.cpp`) `/O1 /Oi /Ob1 /Gz`; one link, main file `src/d3d8/d3d8.cpp`. The head of `d3d8_lib.h`
explains the library and its words, `d3d8_miniport.h` the chip, `docs/files/d3d8.txt` the files. Its functions count when they match in the link
with the whole game: `tools/gamelink.py link` through memgate (3-8 minutes, list in `config/gamelink_matched.csv`); the small link gives the
same code, so work there: `tools/ltvar.py` (variants), `tools/lttrace.py` (registers and frame slots of one function, with reasons),
`tools/ltsearch.py` (random rewrites). The files' order in `d3d8.cpp`, and the order of functions and declarations, are part of
the result (`palette.cpp` last): do not move any. Functions and data that the game calls or uses keep their upstream names in the object files
(`#define g_device data_404fe0` and the like), or `gamelink.py` does not find them.

**other** the heap library (329d20..330310) `/O2 /GX`, C++, `heap_cache.cpp` `/arch:SSE` too; classes and a list of words in `other_lib.h`,
files in `docs/files/other.txt`. The end of the physics library's code (372ba0..372c4a) has the same flags. zlib (`src/zlib/one_call.cpp`,
which links `orig/`): `/O2 /Gz /arch:SSE /d2inlT40`.

**libcmt** `/O1` without `/Oi` (`#pragma intrinsic(memcpy)` or `(strlen, strcpy)` in the few files that have them inline); files with C++
classes also need `/GX`; qsort `/O2`; helpers that change frames `#pragma optimize("g", off)`. Shared: `crt_lib.h` (thread data, locks,
errors), `crt_files.h` (streams, file handles), `crt_format.h`, `crt_float.h` (numbers and text), `crt_math.h`, `crt_eh.h` and
`crt_exception.h` (exceptions). `docs/files/libcmt.txt` says which functions must not see each other. Its hand-written code is naked inline
assembly, or an `.asm` file for `ml.exe` where that cannot give the bytes (jump tables, `cmp al, dl` as `38 /r`).

**xpp** (4086c0..4117c0: USB host stack, host controller, input devices, memory units): `/O1 /Oi /Ob1`, C++, structures in `xpp_lib.h`. Only
what is marked inline is inlined; the nodes of the device tree are a class with `__thiscall` members, almost everything else is `__stdcall`,
small helpers `__fastcall`. Most small functions were in other source files than their callers (see the note on ecx/edx in IDIOMS); these
stand in `usb_tree.cpp`, `ohci_pool.cpp` and `memory_unit_helpers.cpp`.

## What the compiler does (VC 7.1, /O1)
Everything here was measured. Add new facts (one line each, with an example address) to `docs/IDIOMS.md`; read it first.

## Names, comments, files by subject
After the match a library is made readable; `src/xpp` is the example. The forms are those of halo2-decompiled (see CONTRIBUTING.md).
1. Read the whole library. Write `docs/words/<library>.txt`: a name and a sentence for each function, names for globals and record fields.
   `python tools/words.py apply docs/words/<library>.txt` puts them in everywhere: the plain name, `// @retail 0x..` above the definition, `g_`
   in front of a global and its row in `config/globals.csv`. A field is found by its record (the compiler says where it is used), so equal
   field names of other records are safe. `python tools/words.py stat` counts what is left. A list that exchanges two names must run only once.
   Later the source is the truth: after changing a name or a comment there, `python tools/words.py take` brings the lists up to date (`take --check` only counts).
   Say "as in the original" where the code does what a reader would not expect; `python tools/oddities.py write` collects these places in docs/AS_IN_THE_ORIGINAL.md.
2. A name says what the code does. What the code does not show stays `field_1c`, or gets a neutral name with a remark. No names from the
   development kit, its symbols or leaked source; public Win32, NT, USB, OHCI and SCSI names are fine.
3. Bare numbers with a meaning (status codes, commands, types) become constants in the library's header: `k_name`, in an enum `_name`
   (`tools/style.py`). `tools/layout.py write` adds `CHECK_SIZE` to the records and checks the offsets in the comments.
4. `docs/files/<library>.txt` says which functions go into which file; `tools/resort.py` writes the new files to a folder of their own (it reads
   `.cpp` files only; sort a C library by hand). Check them
   there: a function may need another one in its file, or must not see it. Say so in the file.
5. A place that is worded only for the compiler gets a remark in the source, and its line in `docs/STEERED.md`.
6. Read the names once more against the code: a wrong name matches too.
7. `./xl lib src/<library>` after each step, `./xl all` at the end: nothing may be lost.
