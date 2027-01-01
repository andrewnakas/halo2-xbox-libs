# Reading the source

This is the source of the libraries inside the Xbox game Halo 2, such as Direct3D, sound and the network; the [README](../README.md) says what
it is for and how to build it. It gives the same machine code as the executable that was sold, which is called *retail* or *the original* here.
This page says where things are, what names and comments mean, and why some lines look odd. The *title* in many comments is the program that
uses the library, here the game.

## Where to start

Start with [the question index](README.md). It points to the function that decides each question and to the library's
`src/<library>/README.md`. That page explains the library and lists its files.

Each library has a folder in `src/`. All except `imports` and `zlib` have headers in `include/`. Read the opening comment
in the header for common terms. Then open the source file named below. Its first lines tell you where to begin.

Look up a file by subject in `docs/files/<library>.txt`. The numbers give function addresses or ranges of addresses. Look up an address
in `docs/words/<library>.txt` for the function name and what it does. Several names can share one address. The lists use one name per
address and shorten `operator new` and `operator delete` to `new` and `delete`. Use `@symbol` to find names beginning with
`??` or `_$`.

For xvoice, use `xvoice_engine.txt` for the engine and chat, and `xvoice_speech.txt` for voice mail compression. The lists for three libraries continue
in separate files. See [Bink support files](files/bink_parts.txt), [heap objects](words/other_objects.txt) and the zlib
[files](files/zlib_orig.txt) and [functions](words/zlib_orig.txt) in `orig/`.

To see in one file how the source reads, take [src/xpp/usb_hub.cpp](../src/xpp/usb_hub.cpp), the driver of USB hubs.

`src/` has 5,057 functions. The 5,687 of the [README](../README.md) are those that `./xl all` counts: 649 of them are compiled from the sources of
[halo2-decompiled](https://github.com/kirklandsig/halo2-decompiled), and 19 of `src/` are missing in it, because that project counts them as its own: 11 of
zlib, and 8 in `register_objects.cpp`.

Of the 308 assembly functions in `src/`, 268 also have C versions in `in_c/` for reading and porting. [IN_C.md](IN_C.md) explains why the other 40
need assembly, for example to jump to the kernel.

[NATIVE.md](NATIVE.md#what-to-type) shows how to build a library on a PC. The builder adapts copies of the sources. [Its table](NATIVE.md#what-runs)
lists the supported parts and targets. The kernel jumps in `imports` have no native target. [NATIVE_TITLE.md](NATIVE_TITLE.md) shows a program
that uses four libraries. To check the sources with clang without the game, see [SECOND_COMPILER.md](SECOND_COMPILER.md).

### What a game sees of the console

- **[src/xapilib](../src/xapilib)**, the base library: what the game calls instead of Windows. Files, threads, the heap, memory, the start of
  the program, installed content, saved games. Most functions are a thin layer over the kernel. Begin with `file_io.cpp`; a program starts in
  `startup.cpp`. Headers: `xapi_lib.h`, and `xapi_heap.h` for the heap.
- **[src/libcmt](../src/libcmt)**, the C runtime: `malloc`, `printf`, files, strings, mathematics, and the machinery of C++ exceptions. Begin with
  `heap.cpp`; exceptions begin in `exception_objects.cpp`. Headers: `crt_lib.h` first, then the other `crt_*.h` by subject.
- **[src/imports](../src/imports)**, the jumps to the functions of the kernel, one instruction each. The one file, `kernel_imports.asm`, says for each what the
  kernel's function does.

### Picture and sound

- **[src/d3d8](../src/d3d8)**, Direct3D 8 together with the driver of the graphics chip. The library writes commands into a ring in memory, the
  push buffer, and the chip reads them there. Begin with `push_buffer.cpp`, then `swap_and_clear.cpp`; the driver begins in `miniport.cpp`.
  Headers: `d3d8_lib.h`, and `d3d8_miniport.h` for the driver.
- **[src/dsound](../src/dsound)**, DirectSound together with the driver of the audio chip: buffers and streams, the voices of the chip that play
  them, 3-D sound, effects. Begin with `device.cpp`, then `buffer.cpp`; the chip's side begins in `processor.cpp`. Headers: `dsound_lib.h`, which
  includes the others.
- **[src/wmadec](../src/wmadec)**, the decoder for Windows Media Audio. Begin with `audio_file.cpp`; the decoding itself is in `decoder.c`. Header:
  `wmadec_lib.h`.
- **[src/bink](../src/bink)**, the Bink movie player: reads a movie ahead, decodes picture and sound, copies the picture to a surface. Begin with
  `movie.c`. Header: `bink_lib.h`.

### Players and the network

- **[src/xpp](../src/xpp)**, USB and all that is plugged in: gamepads, memory units, headsets. Begin with `usb_nodes.cpp`, through which every request
  goes; for a single kind of device with `input_devices.cpp`, `memory_unit.cpp` or `headset.cpp`. Header: `xpp_lib.h`.
- **[src/xnet](../src/xnet)**, the network: everything from the chip up to the sockets, that is Ethernet, IP, TCP, UDP and the encrypted channels
  between consoles. Begin with `stack.cpp` and `network_entries.cpp`; a packet that comes in begins in `output.cpp`. Header: `xnet.h`.
- **[src/xonline](../src/xonline)**, the client of the online service: logon, friends, messages, teams, matchmaking, statistics, files. All work is
  done by tasks, which the game calls again and again until they end. Begin with `api.cpp` and `task.cpp`, then `logon_start.cpp`. Headers:
  `xonline_lib.h`; `xonline_asn1.h` for the tickets, `xonline_cache.h` for the cache files.
- **[src/xonlines](../src/xonlines)**, two files: `signature_file.cpp` writes signature files, which say what the other files of a folder have to
  look like, and `network_cable.cpp` tells the state of the network cable. Headers: `signatures.h`, and `xapi_lib.h`, which has the records of a
  signature file.
- **[src/xvoice](../src/xvoice)**, voice between players, in four parts. The engine carries the voices between headsets and network: begin with
  `voice_engine.cpp`, header `xhv_lib.h`. The chat codec packs 20 ms of speech into 8 bytes: `chat_codec.c`, header `chat_codec.h`. The speech
  codec is for voice mail: `speech_encoder.c` and `speech_decoder.c`, headers `wmav_lib.h` and, for its functions, `wmav_functions.h`. Intel's
  Fourier transforms and vector functions, which the chat codec calls, are assembly: `fft_real.asm`, header `ipps_lib.h`.

### The rest

- **[src/initializers](../src/initializers)**, the start-up and exit functions that the compiler makes for the game's global objects and constants.
  Begin with `game_constants.cpp` for the constants and `game_objects.cpp` for the objects. How the physics library describes its classes and their
  settings is in `havok_classes.cpp`. Header: `initializers_lib.h`.
- **[src/other](../src/other)**, mostly a heap library (`heap_*`), which the game uses for its network code: begin with `heap_front_end.cpp`, header
  `other_lib.h`. Also the end of the physics library's code (`havok_default_filter.cpp`) and two functions that only hand over (`forwarding.cpp`).
- **[src/zlib](../src/zlib)**, zlib 1.1.4, unchanged, in `orig/`. `one_call.cpp` has the two entries that the game calls.

### Headers that several libraries share

| Header | What is in it |
| --- | --- |
| `win32_values.h`, `win32_functions.h`, `overlapped.h` | numbers, functions and a record of Win32, under their public names |
| `kernel_functions.h`, `cipher_sizes.h`, `md5.h` | digests and ciphers, and how long their keys are |
| `key_exchange.h` | the public numbers of the key exchange between consoles, for the network and the online library |
| `signatures.h` | the kinds of signature, and the functions that write signature files |
| `network_values.h` | numbers with which the network and the online library talk to each other, among them the services of the online service |
| `network_functions.h` | the public functions of the network library, for the title and the online library: the sockets, addresses, probes, settings on the disk |
| `network_records.h` | the records that the network library shares with a program and with the online library |
| `console_records.h` | the header of the running program, and the kernel's record of the processor |
| `title_memory.h` | the functions of the game from which the libraries take their memory |
| `device_types.h` | the kinds of USB devices, as a title names them |
| `critical_sections.h` | a lock that is free from the start of the program |
| `guid.h` | the number by which Windows and its files name a kind of thing, for the sound library, the audio decoder and the online library |
| `voice_modes.h` | the modes of the voice engine, for the voice library and the game |
| `speech_codec_values.h` | what the speech codec says to the voice engine, which keeps voice mails with it |
| `controller_ports.h` | the ports for controllers, and the sockets of a gamepad, by number |
| `media_objects.h` | what sound streams, headsets and the audio decoder have in common, and what the voice library needs of the sound library |
| `short_addresses.h` | words for the places where an address has to fit into 32 bits, because a chip or a file has it, or a program as a handle: for the network, the online, the sound, the graphics and the USB library, and the voice engine |
| `atomic_numbers.h` | counting in one instruction, for numbers that a thread and an interrupt change |
| `xl.h`, `layout_checks.h`, `placement_new.h` | short names of types, `MIN` and `MAX`; the check of record sizes; `new` in memory that is there already |
| `xboxkrnl/` | the public header of the kernel, from nxdk |

### Where the values of the tables are

Most tables and initial values are declared here. The executable holds the numbers. At startup a native program
[reads them](NATIVE.md#what-comes-from-your-executable) or calculates them when a formula reproduces every bit.
Look for names, addresses and sizes in `native/<library>/from_executable.c` or `from_executable.cpp`.
Keys, the first values of ciphers, a secret number of the C
runtime and the programs for the two signal processors of the audio chip are on no list: the source declares them and says `left out on purpose`.

Look up variable addresses in [globals.csv](../config/globals.csv). Some variables local to one function have only a `// @symbol` line.

### Finding one thing

To find a function by its address, search for `@retail 0x40e92b`, or look it up in [RENAMES.tsv](RENAMES.tsv), which also has the file it
stood in before the files were sorted by subject. A dash means it had no separate entry. Fields and parameters have no retail address. Look for
`record.member` or `function.parameter` at `0x000000`.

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
| `g_<address>` | a global whose purpose is unclear |
| `data_<address>` | a global of Direct3D that the title uses, too, and that a linker knows by its address only; `d3d8_lib.h` gives it a name for the sources here |
| `field_1c`, `unknown_20` | a member whose purpose is unclear. The number gives its byte offset in hex. The comment says what is known. |
| `unused_40` | the libraries never use the value at this offset or call this virtual method. They may still initialize the field or copy the record. |
| `reserved_22` | the library writes a fixed value here. The comment gives the value. |
| `format_field_24` | a copy of `field_24` of another record, here of the format |
| `pad_3a` | a gap at that offset: it only brings the next member, or the end of the record, to a multiple of its size |

| Comment | What it means |
| --- | --- |
| `// @retail 0x40e92b` | the function below is the one at this address of the retail executable |
| `// @symbol ??1c_stream@@UAE@XZ 0x3a1234` | the same for what has no plain name: constructors, destructors, operators, tables of virtual functions |
| `// @asm 0x342966` | this function was hand-written assembly in retail too (with `intel` after the address: made by another compiler) |
| `// @flags /O1 /Oi` | compiler options of this file |
| `// @ltcg`, `// @with FILE`, `// @nopin` | this file is linked with those files, and the linker makes the machine code of all of them at once (`tools/ltcg.py`) |
| `// 0x14` after a member | its byte offset, with addresses of 32 bits; `tools/layout.py check` compares it with the compiler's |

`CHECK_SIZE(s_name, 0x1c);` stops compilation if the record has another size.

## Why the code looks the way it does

Reordering two statements or combining two variables can change the machine code even if the function does the same.
[STEERED.md](STEERED.md) lists the places that are worded only for the compiler (such as `0 == data`, where a constant stands first),
[IDIOMS.md](IDIOMS.md) what the compiler makes of which spelling. Mistakes of the original stay in, with a remark;
[AS_IN_THE_ORIGINAL.md](AS_IN_THE_ORIGINAL.md) has all these remarks together. They come from reading the code; hardly any was tried out.

Here and there a variable is declared on one line and gets its first value on the next. A `goto` above jumps past it there, and compilers of today
do not allow a jump past a declaration that gives a value.
