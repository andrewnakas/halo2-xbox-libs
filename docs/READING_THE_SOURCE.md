# Reading the source

## Where to start

Each library has a folder in `src/` and a header in `include/`. The head of the header explains the words that all files of the library use;
the first lines of each file say what is in it and where to begin. `docs/files/<library>.txt` lists the files with their subjects.

| Folder | What it is | Header |
| --- | --- | --- |
| [src/xapilib](../src/xapilib) | what the game calls instead of Windows: files, threads, heap, start-up, content | `xapi_lib.h`, `xapi_heap.h` |
| [src/libcmt](../src/libcmt) | the C runtime with C++ exceptions | `crt_*.h` |
| [src/d3d8](../src/d3d8) | Direct3D 8 with the driver of the graphics chip | `d3d8_lib.h`, `d3d8_miniport.h` |
| [src/dsound](../src/dsound) | DirectSound with the driver of the audio chip | `dsound_*.h` |
| [src/wmadec](../src/wmadec) | the Windows Media Audio decoder | `wmadec_lib.h` |
| [src/xvoice](../src/xvoice) | voice: the engine, the chat codec (`chat_*`), the speech codec (`speech_*`), Intel's transforms (`fft_*`, `vector_*`) | `xhv_lib.h`, `chat_codec.h`, `wmav_lib.h`, `ipps_lib.h` |
| [src/xpp](../src/xpp) | USB, controllers, memory units, the headset | `xpp_lib.h` |
| [src/xnet](../src/xnet) | the network: Ethernet, IP, TCP, UDP, sockets, keys | `xnet.h` |
| [src/xonline](../src/xonline) | the client of the online service: sign-in, friends, matchmaking, messages, statistics, storage | `xonline_lib.h`, `xonline_*.h` |
| [src/xonlines](../src/xonlines) | the signature file of downloaded content | |
| [src/bink](../src/bink) | the Bink video player | `bink_lib.h` |
| [src/initializers](../src/initializers) | the game's start-up and exit functions: one for each global object or constant | `initializers_lib.h` |
| [src/zlib](../src/zlib) | zlib 1.1.4, unchanged, in `orig/`; `one_call.cpp` has the two entries that the game calls | `orig/zlib.h` |
| [src/other](../src/other) | a heap library (`heap_*`), the end of the physics library's code, two functions that hand over | `other_lib.h` |
| [src/imports](../src/imports) | the jumps to the functions of the kernel | |

To find a function by its address, search for `@retail 0x40e92b`, or look it up in [RENAMES.tsv](RENAMES.tsv), which also has the file it
stood in before 2026-12-27. Named globals are in [config/globals.csv](../config/globals.csv).

The names were chosen here from what the code does, or are public ones. They are not the original developers' names, except where a public
interface has them (`CreateFileA`, `XNetStartup`). [PROVENANCE.md](../PROVENANCE.md) has the rules.

## What the names say

The forms are those of [halo2-decompiled](https://github.com/kirklandsig/halo2-decompiled/blob/main/docs/READING_THE_SOURCE.md).

| Spelling | What it is |
| --- | --- |
| `s_name`, `c_name`, `u_name`, `e_name` | a struct, a class, a union, an enum |
| `k_name` | a constant |
| `_name` in an enum | one of its values |
| `NAME` | a constant of a public document (Win32, NT, the chip's registers), or a macro that stands for code |
| `g_name` | a global variable |
| `g_<address>`, `function_<address>` | a global or a function whose purpose is unclear |
| `field_1c`, `unknown_48` | a member of unclear purpose at that byte offset in hex |

| Comment | What it means |
| --- | --- |
| `// @retail 0x40e92b` | the function below is the one at this address of the retail executable |
| `// @symbol ??1c_stream@@UAE@XZ 0x3a1234` | the same for what has no plain name: constructors, destructors, operators, tables of virtual functions |
| `// @asm 0x342966` | this function was hand-written assembly in retail too (with `intel` behind it: made by another compiler) |
| `// @flags /O1 /Oi` | compiler options of this file |
| `// 0x14` behind a member | its byte offset; `tools/layout.py check` compares it with the compiler's |

`CHECK_SIZE(s_name, 0x1c);` stops compilation if the record has another size.

## Why the code looks the way it does

It has to give the same machine code as retail. Reordering two statements or combining two variables can change that even if the function does
the same. [STEERED.md](STEERED.md) lists the places that are worded only for the compiler, [IDIOMS.md](IDIOMS.md) what the compiler makes of
which spelling. Mistakes of the original stay in, with a remark. The remarks come from reading the code; nobody has tried them out.
