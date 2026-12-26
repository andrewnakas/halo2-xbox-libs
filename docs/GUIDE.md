# Library lane guide

Goal: C/C++ source for the library code of a retail executable (the Xbox SDK libraries and Bink inside Halo 2),
written from the retail machine code alone, that VC 7.1 compiles to exactly the retail bytes. The referee compares every
byte and every relocation target; nothing else counts.

Work in `/work/xlib` (`cd` there first). `./xl` is the only tool you need:

| command | what |
|---|---|
| `./xl plan xonline` | a library cut into source files (start, end, functions, bytes) |
| `./xl range A B` | listing of all functions from A up to B (hex, no 0x). Read ~5000 bytes at a time |
| `./xl dis VA...` | listing of single functions |
| `./xl check FILE [VA...]` | compile (40 ms) and compare; wrong rows side by side, retail left, ours right |
| `./xl q FILE` | same, one line per function that does not match |
| `./xl asm FILE VA` | our code of one function |
| `./xl lib src/DIR` | what is matched, near and not written in a folder |
| `./xl like VA` / `./xl grep 'REGEX'` | matched functions with similar code or a given instruction pattern, to copy the spelling |

Reading the listing: `pN` = the callee pops N bytes (stdcall/thiscall; `p0` = cdecl or no arguments), `ecx` = it reads ecx
on entry (a C++ member, or fastcall with `ecx+edx`). `data_48480c` = a global, with its string/float after `;`.
`[__imp__X@n]` = a kernel import: `#include <xboxkrnl/xboxkrnl.h>` declares all of them (public CC0 header).

## Files
- One source per chunk of `./xl plan`: `src/<library>/<start address>.cpp`, first a line saying what the code does, then
  `// @flags /O1` (or what fits the library), `#include "xl.h"` (types, HRESULT macros, xuid_t, try_lock). `.c` files work too.
- Structures shared by several files of a library go to `include/<library>.h`. Only the lane that owns the library edits it.
- **Names carry the retail address**: functions `function_3b065b`, data `data_48480c`, members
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
- Prefer structs with named or `field_1c` members over raw offset casts; a raw cast is fine where the type is unknown.
- Keep going: write the whole chunk in one pass, check, fix. At most ~5 checks on one stubborn function; leave it in the file
  as it stands (it is recorded as near), note the reason in one comment line only if you know it, go on. Breadth first.
- Do not commit, do not edit tools/ or config/, do not run anything else heavy. Other lanes work in other folders.
- Do not print big things twice. Prefer `./xl q` after the first check, and `./xl check FILE VA` for the one you work on.

## What the compiler does (VC 7.1, /O1)
Everything here was measured. Add new facts (one line each, with an example address) to `docs/IDIOMS.md`; read it first.
