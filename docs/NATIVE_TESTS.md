# Testing the native libraries

## Without the game

Run these commands from the checkout on 64-bit x86 Linux. The first tries every library.
The second lists uncalled functions in eight libraries and groups them by likely reason.

```sh
python3 native/run_tests.py --without-the-game
python3 native/run_tests.py --without-the-game --reach
```

**PASS** and **FAIL** name the builds and checks. **SKIP** gives the reason. A failed build or check, or no usable requested build,
gives exit status 1. Skips alone give 0. The tests use [sample data](../native/tests/sample_values.py) for drive names, heap sizes
and media formats. They need no game file or emulator.

Use Python 3.10 or later, clang, binutils and the C and C++ libraries. On Ubuntu install `clang binutils g++`.
Add `g++-multilib` for 32 bits. Coverage and [`--random-faults`](NATIVE_FAULTS.md#without-the-game) also need `llvm-profdata` and `llvm-cov`.

Test a changed library first, then the whole suite. Libraries share files. Give full names or use `whole` alone for all libraries.

```sh
python3 native/run_tests.py --without-the-game bink wmadec xvoice
python3 native/run_tests.py --without-the-game --reach bink wmadec xvoice
python3 native/run_tests.py --without-the-game xnet gamepads dsound
python3 native/run_tests.py --without-the-game values --on x86-64-clang
```

[The runner](../native/without_the_game.py) requires 64-bit clang by default. It also uses GCC and 32-bit builds when available,
compares packet logs across builds and selects one build for slower tests. Repeat `--on` to choose among `x86-64-clang`,
`x86-64-gcc`, `x86-32-clang` and `x86-32-gcc`.

The runner looks for the file named by `RETAIL_XBE` or, if unset, `default.xbe` one folder above the checkout.
If the file is missing, these checks run by default with no arguments, library names or `--on`. Use `--without-the-game` to ignore an existing file.
[Comparisons with the game](#what-to-type) check its tables and run its code. See [NATIVE.md](NATIVE.md) to use a library.

### What coverage counts

`--reach` uses 64-bit clang. You can mix names from both groups. A [fault search](NATIVE_FAULTS.md#without-the-game) checks
the changed expression in the named program. A run can enter a function and miss that branch.

- [bink, wmadec and xvoice](../native/tests/media_reach.py) count compiled definitions from `src/` and `in_c/` once per file and name.
  These include support routines and unused transforms. Headers and test drivers stay out. The Bink sound device belongs to `dsound`
  and the voice engine to `voice`.
- [d3d8, other, xapilib, crt and initializers](../native/tests/own_reach.py) count source bodies with addresses and inline graphics calls.
  System counts include the PC examples and runs. The CRT also counts shared C library calls. Protected operations, content and title updates stay out.
  With clang 18.1.3 these five groups leave 143 of 1,159 functions uncalled. The total includes 44 inline graphics calls.

### What the programs check

| Library | Checks |
| --- | --- |
| values | The reader and layout checker use invented files to test section addresses, record spacing, repeated reads and error messages. |
| [bink](../native/bink/tests/own_bink.py) | [Packed movies](../native/bink/tests/movie_stream.py) use invented codes, a row scan and a constant transform term. Tests check planes, color, cropped and inverted surfaces, file and sound workers, and stereo tones. |
| [wmadec](../native/wmadec/tests/own_wmadec.py) | [ASF packets](../native/wmadec/tests/packet_stream.py) carry silent blocks and unit coefficients in a two-bit alphabet. Tests check PCM, sample counts, seeks, ring reads and queue capacity. |
| [xvoice](../native/xvoice/tests/own_xvoice.py) | [Chat and voice mail](../native/xvoice/tests/chat_stream.py) use [invented tables](../native/tests/media_tables.py). Tests check packing and unpacking 64-bit chat frames, robot pitch, gains, mode codes, spectral indices, packet numbers, lengths and silence. Trained speech modes need the game tables. |
| zlib, libcmt | [Hand-built blocks](../native/zlib/tests/own_streams.py) check RFC 1950 and 1951. Python and native zlib unpack each other's streams. C tests cover formatting, scanning, strings, buffered I/O, rounding, exceptions and sorting. |
| xnet, xonline | Simulated peers check leases, DNS, TCP windows and timeouts. [Cabinet tests](../native/xonline/tests/test_cabinets.py) check short blocks, frame lengths, saved distances, literal codes, file size and digest. |
| gamepads, dsound | Four ports report button pressure, motor speeds and replacements. Sound checks cover levels and sample counts. |
| pc, pc_runs | The example tests cover saved files, sound and messages. Each selected `pc_runs` test checks an output line and the exit code. With a 32-bit reference and a second build it also compares logs and files. |
| xpp, voice | Simulated devices test hub removal, chat and voice mail. The [voice engine tests](../native/voice/tests/made_up_codecs.py) store peak levels in place of speech codes. A gamepad uses a test report until polling succeeds after a stall. The 64-bit tests link a 32-bit program for record layouts. They never run it. |
| d3d8 | A prepared device writes [triangle commands](../native/tests/own_picture.py). Tests compare words for clears, clipping, colors, indices and matrices. They check fog, lighting, shaders, [texture levels and pixel counts](../native/d3d8/tests/resources.cpp). Startup and state presets need game tables. |
| other | [Heap tests](../native/other/tests/rules.cpp) check that live blocks stay separate and retain data across moves, shared pages, short batches and table growth. Trimming and cleanup return memory. |
| xapilib | Compare Win32 results, drive letters, [save names and metadata](../native/tests/own_system.py) with disk contents. Check Unicode, leap days, waits, page counts and heap growth. Skip content that needs game data. |
| crt | [Binary and text streams](../native/crt/tests/rules.cpp), 40 open streams, field widths, partial reads, flushing, positions, thread state, allocation retries and exit callbacks. Full character and error tables need the executable. |
| initializers | Angles, geometry, masks, callbacks and [physics descriptors](../native/initializers/tests/physics.cpp). The test numbers four sample records twice and checks that the other fields stay intact. Constructor order needs the game. |
| xonlines, pc_steps | A runnable 32-bit build checks cable status and compares PC and simulated kernels. The 32-bit runs for xapilib, crt and other also check memory, settings and threads. |
| title | Always skipped here. Graphics and online startup need game data. |

The voice tests divide the bits among fields. The codec fixes the totals.
[Mode codes](../src/xvoice/speech_modes.c) grow in pairs of bits. The [tree reader](../src/xvoice/speech_bits.c) starts with two.
For spectra of order 10 and 16, [the decoder](../src/xvoice/speech_decoder_setup.c) reserves 24 and 34 bits per frame.
[Joint coding](../src/xvoice/speech_encode_frames.c) takes 48 and 60 bits for three frames.

For [syntax and new warnings](SECOND_COMPILER.md) alone, use `python3 docs/check_second_compiler.py src/dsound --show new`.

## What to type

For comparisons with the game, [set up the executable](NATIVE.md#what-to-type). Unicorn runs the original code.
A separate native program gets the same calls. Each test chooses [what to compare](#what-was-compared).
A *run* can be a small program with a simulated server or gamepad, or a set of cases with invented inputs.

```sh
python native/run_tests.py                       # usual builds, including Windows with Wine. About 7 minutes, 9 the first time
python native/run_tests.py zlib secure           # zlib and runs with secure in the name
python native/run_tests.py bink --on x86-32-gcc  # one build
python native/run_tests.py --faults zlib         # which tests catch each deliberate change to a copy?
python native/run_tests.py --random-faults zlib  # sample changes chosen by the runner
python native/run_tests.py --reach zlib          # count original functions entered and list the rest
```

Several commands can run together. See [optional builds](#builds-that-only-run-if-asked), [fault results](NATIVE_FAULTS.md)
and [coverage gaps](#what-no-run-reaches). To [add a run](#a-run-of-your-own), check which of the
[two consoles](#two-made-up-consoles) it needs and how to [recognize rounding](#is-it-rounding).

ARM needs clang, `lld`, `qemu-user` and ARM C and C++ libraries (`libstdc++-13-dev-armhf-cross` and `libstdc++-13-dev-arm64-cross`
for GCC 13). [Windows](NATIVE_WINDOWS.md) needs clang, MinGW and Wine. Missing builds get **NOT RUN** and a reason for each word size.
The runner exits with 1 for a difference outside the limits below, an unlisted clang finding or a missing required comparison
(the original and both 32-bit x86 builds).

## A run of your own

Start with `test_<library>.py` in `native/<library>/tests`. [run_tests.py](../native/run_tests.py) runs it.
See the opening comments in these files to add a case or run. Use `python native/run_tests.py zlib.name` to run one alone.

- [beside.py](../native/tests/beside.py) in `native/tests` covers calculations and sound.
- [runs.py](../native/system/tests/runs.py) compares each step on [native/system](../native/system/console/console.h).
- [consoles.py](../native/xnet/tests/consoles.py) compares network runs.

## Builds that only run if asked

```sh
python native/run_tests.py --asked               # about 15 minutes, up to twice that the first time
python native/run_tests.py --asked xvoice bink   # selected libraries
```

The runner prints a time estimate, a line per library and row, then a summary. These builds catch different errors
and meet the usual comparison limits.

| Build | What it checks |
| --- | --- |
| `x86-64-gcc`, `x86-64-windows-gcc` | Linux GCC and MinGW generate different code from clang with equally strict type checks. |
| `arm32-clang` for d3d8, initializers, xpp, voice and title | ARM passes floats and 64-bit arguments differently. Console addresses exceed 3 GB, so use an emulator or 64-bit Linux. |
| `-O0` and `-O3` | Clang and GCC on 32-bit and 64-bit x86 expose assumptions about optimization. |
| Each calculation | 32-bit clang checks undefined behavior (`-fsanitize=undefined`), including in 32-bit-only libraries. |
| Both checks | 64-bit clang also checks memory accesses (`-fsanitize=address`). |

Select a build with `--on` and flags with `--option`. Try `python native/run_tests.py xnet --on x86-64-gcc` or add
`--option=-O3` to the usual builds.

The regular suite includes clang checks for bink, libcmt, xpp and xvoice. They take seconds and catch otherwise unseen faults.
Failures name the function and line. [known_findings.py](../native/tests/known_findings.py) explains three exceptions in the original.
Source comments describe each effect.

- `UNDEFINED` in [run_tests.py](../native/run_tests.py) excludes deliberate behavior allowed by the [build options](NATIVE.md#how-it-is-built).
  Most examples are methods that test for a missing object themselves.
- Clang watches variables and the stack. The consoles supply [guards](../native/console/memory.cpp) for individual allocations.

Six places need specific spellings to match the original bytes. They shift by -1 or 32 or read past a variable.
The [native replacements](../native/instead/README.md) give these operations defined behavior.

## Two made-up consoles

Both schedule threads in turns and advance the clock on request to make runs repeatable.

- [native/console](../native/console/kernel.h) links a C++ kernel into complete programs. A port can start here.
  Network, online and sound tests and [a title](NATIVE_TITLE.md) that also uses graphics compare packets, results, files and chip commands.
  At each program note, 32-bit tests [compare changed words](../native/xnet/console/kept_memory.cpp) in network and online allocations.
- [native/system](../native/system/console/console.h) runs only inside tests. Python supplies both builds with a kernel and chips.
  Graphics, base, [USB and voice tests](#the-base-library-the-c-library-usb-voices-the-heap) log kernel calls, arguments,
  registers and memory changes. USB and voice filter 64-bit logs.

## Is it rounding?

```sh
python native/run_tests.py --rounding xvoice wmadec
```

`--rounding` compares the original with itself using 24-bit and 53-bit coprocessor rounding.
[Rounding](NATIVE.md#rounding) affects the same kinds of results as native builds, sometimes the same packet byte.
Where it changes nothing, such as movie pictures, the native results match.

## What no run reaches

With the game, `--reach` counts 4,684 of 5,057 functions. [not_reached.py](../native/tests/not_reached.py) explains the other 373.
Of these, 128 handle compiler-specific C++ exceptions and cleanup. Another 13 handle music in the speech codec without tables in this game.
Most of the remaining 45 have no caller here. The runner lists unexpected gaps and exits with 1 if a listed function runs.

About 66,000 of 923,000 machine code bytes lie on untested paths, including branches in functions that run.
At most 1,500 of these bytes belong to functions the game calls directly.

| Library | Bytes | Untested paths |
| --- | ---: | --- |
| xvoice | 15,700 | In the speech codec, a third covers music and other uncalled functions. Other gaps include full pitch searches, alternate transform lengths, settings outside the seven formats and processors without SSE. |
| xonline | 14,500 | Further failures such as unsent packets, optional ticket server and router data, test servers, tasks ending during file operations and an unset flag for very long compressed matches |
| libcmt | 7,800 | Half in uncalled functions. The rest cover custom locales, unused stream modes and coprocessor settings. |
| xnet | 4,200 | Unusual legal PPP and DHCP messages, server-supplied code and a second allocation failure |
| other | 4,100 | Heap settings unused by the game and network, and stops for caller errors |
| wmadec | 1,900 | Long header names, unused transform lengths, weights below the table minimum and mid-packet read failures |
| dsound | 1,800 | Distance curves, cones, speed of sound and format changes during playback without public setters |
| d3d8 | 2,400 | A second chip channel, command list errors, unused tiles and numbers from 2^31 up |
| bink | 2,400 | Unset movie options such as caller files or rates, unused transform lengths and simultaneous thread actions |
| xapilib | 2,100 | Adjacent free blocks that normally merge immediately, two older kernel versions and longer content headers |
| xpp | 1,900 | Unused keyboard and mouse support and overlapping hub failures |
| initializers, zlib, xonlines, imports | 6,400 | Uncalled functions, preset zlib dictionaries, one kind of stream break and invalid input responses |

## What was compared

### zlib

All bytes and results match across builds in 483 cases. They compress text, numbers and noise up to 70 KB at every level,
including short output buffers. They unpack complete, truncated and altered streams and test invalid headers.
In 80 cases direct zlib calls process chunks with all flush modes, windows and strategies beyond the two game entries.

### bink

Tests check all loaded and calculated variables and 411 cases.

- 144 [generated movies](../native/bink/tests/film_stream.py) cover versions f through i, every block type, transparency,
  both audio formats, all nine surface formats, sizes, partial and inverted copies and a late clock.
  In 24 full playbacks, sound starts when output fills. Each picture waits its turn, including the last.
  Late audio or a slow computer sometimes empties the buffer.
- 144 cases exercise every converter in order. In 24 cases helper threads read ahead and deliver sound.
  One function call per turn keeps both sides in step.
- 30 cases vary how movies open, including open files and low memory. Another 22 test every sound transform length.
- 30 cases delay game or drive by seconds or minutes, shorten reads from some point on or switch sound systems during playback.
  Eight span the narrowest to widest movie and nine open two kinds together.

Pictures, masks, surfaces and times match. Audio differs by at most one of 65,536 steps.
The first 150 frames of three game movies agree to the same limits. The original selects no converter for
`k_movie_no_mmx`, so those copies stay out.

### wmadec

Tests check all loaded and calculated variables and 241 cases. Text, format and sample counts match.

- 60 [generated files](../native/wmadec/tests/sound_stream.py) cover versions 1 and 2, one and two channels, 8,000 to 48,000 samples
  per second, exponent and filter weights, noise, one to fifteen blocks per frame, single, multiple and compressed payloads and seeks.
  Of 1.8 million samples, GCC differs by at most one of 65,536 steps. With clang 267 exceed one step, at most five from [rounding](NATIVE.md#rounding).
- 32 files mimic other encoders with different packet field lengths, missing superframes, full headerless superframes,
  low byte rates and long header values. Of 1.5 million samples, 85 differ by two steps with clang and seven with GCC.

The remaining cases exercise paths outside normal title calls. In 32, an open object reads from disk, seeks while a worker queues buffers
or writes arbitrary sample counts including nonmultiples of 16. Both compilers differ by two steps on a few samples.
In 16, the parser keeps the same fields from a protected header in a ring buffer. Another 16 files end inside the header.
Direct calls in 25 cases use invented values, including the unused non-SSE transform and calls without a stream or decoder.
In 60 cases each allocation fails in turn as a file opens.

### xvoice, the codecs

The tests check every variable read from the executable or calculated at startup. They use 213 cases of synthetic speech.
They encode every format with and without a disguise, including one beyond the highest settings. The decoder gets lost, duplicate
and truncated packets and packets with a few or many bits changed. One test feeds it voice mail in pieces as the engine does.
It rejects a music packet. Three pieces last 4.2 seconds. Another 39 cases cover clicks, tones, voices that pause or swell and soft sounds in silence.

Twenty cases call functions unused with the voice engine's settings. Another 186 test nearly all other functions individually.
Each gets at least a dozen invented inputs. Where possible, the tests also try values near limits in the source.
A small error often leaves the encoded packet unchanged. In 13 cases the 32-bit tests compare codec memory and reuse the decoder.
During codec creation, 84 cases refuse an allocation. The chat codec rejects arguments in 48 cases.
Seven cases give the speech codec a format with one error at a time. Results agree except for [rounding](NATIVE.md#rounding).

With GCC every decoded sample is within 2 of 65,536 steps. With clang, 2,521 of 826,555 samples differ by more than two steps,
at most 281. Reconstruction builds on a rounded value until the decoders agree again.
Mail below 16,000 samples per second stays within two steps.

Encoders choose among many shapes. The last bit of a sum can break a tie.
The other sounds below avoid close choices to expose individual mistakes.

| Encoded input | Bytes | Different with clang | Different with GCC |
| --- | ---: | ---: | ---: |
| Short chat | 8,960 | 24 | 35 |
| Short speech | 34,690 | 423 | 413 |
| Other sounds | 47,341 | 24 | 18 |

The speech encoder looks ahead more than three seconds. Only the three long pieces produce packets while input continues,
as in longer voice mail. Of 15,317 bytes, 12,402 match with clang and 12,183 with GCC. The encoders agree again within a few packets.

### libcmt: printing, reading, mathematics

Tests check every loaded and calculated variable and 5,864 cases.

- Seven functions handle 2,625 `printf` conversions with random flags, widths, precisions, sizes and arguments,
  sometimes in small buffers. Three take argument lists as most game text does.
  Tests read 1,500 texts with one to four `scanf` conversions and try 141 rare input and output forms.
- Other cases cover integers, 1,200 sequences of string calls, every `qsort` comparison on 60 arrays,
  600 rounding control changes and 7,200 math results with errors.
  Each of 28 format, scan and special-value functions gets 250 calls plus inputs near comparison limits where possible.

Text and scan results match everywhere. Math matches on x86. On 64-bit ARM, 24 results differ in the last place.
On 32-bit ARM, `long double` has the precision of `double`. A quarter differ by up to 482 in the last place.
Values above 8.9e307 become infinite.

In 60 cases a math exception handler substitutes a result and changes enabled exceptions, rounding and precision.
Only one of 1,800 results differs in the last place. For inexact results alone, native `sinh`, `cosh`, `tanh`, `exp` and `pow`
omit exceptions. [math_exits.c](../in_c/libcmt/math_exits.c) explains why C cannot reproduce the original assembly's coprocessor check.
The game never requests it.

### initializers

Tests compare every startup and shutdown function and every byte written. Startup repeats with different initial values in normally
zeroed variables. GCC uses fewer bits for `float` constants. Only `k_sound_delay_per_unit` needs a
[different expression](../native/initializers/instead/header_constants.cpp).

### xnet, the network

Each run pairs two originals, two copies of each build, then the original with 32-bit x86 clang or a 64-bit build.
Builds include 32-bit x86 clang and GCC, 64-bit x86 clang and 32-bit and 64-bit clang for ARM and Windows.
Packets, results and times match, including chip runs.

The emulator runs the original library over the same kernel sources. Differences can expose a C translation error,
a source error hidden by the original bytes or a missing compiler flag. Shared kernel mistakes can pass,
so each run checks results independently and `kernel_ciphers` checks the ciphers.

Tests enter 442 of 444 functions in `src/xnet`. The two exceptions are `run_server_code` for server-supplied challenges and
`s_packet_list::free_all` for silently freeing packets. All packets have returned by network or neighbor list shutdown.
Tests lose, delay, duplicate and reorder packets but leave contents intact. ARM runs under QEMU.
Neither the network nor the peer console is real.

These runs supplement the [network guide](NATIVE_NETWORK.md#what-goes-over-the-cable).

| Run | What it checks |
| --- | --- |
| `tested_address` | Ping replies wait for a free configured address and a router. |
| `ppp_plain_password`, `ppp_wrong_plain_password`, `ppp_offers` | Plain password with losses, refusal and server list alone |
| `split` | Datagrams with a public part |
| `many_packets` | Datagram numbers crossing 65,536 and up to 64 consecutive losses |
| `waits`, `options` | Every datagram wait mode and socket option |
| `probes` | Arrival spacing of small packet pairs |
| `search` | Query a responsive peer, an empty address and a peer without the key. Ask for data alone, then eight pairs. Replies take one frame or 0.6 seconds with pairs. Retries end at 5 seconds here, 8 by default. Both times read 65,535 for data alone. |
| `direct_server` | A channel to a server whose key the program has |
| `informed`, `long_stream`, `cable_of_the_chip`, `rare_moments_of_the_chip` | The library drives a simulated chip directly. |
| `leftovers` | Router forwarding, two sockets on one port and `select` with three sockets |
| `calculations` | Thousands of invented inputs for names, options, checksums, digests, ciphers, keys and routes |
| `kernel_ciphers` | Kernel ciphers against published examples and Python |
| `nobody_lends`, `lease_...`, `renewal_refused`, `tested_address_...`, `informed_by_nobody` | Silent or refusing DHCP server, address already taken |
| `lease_odd_offers`, `lease_options_in_the_file`, `lease_options_in_the_name`, `impossible_settings`, `impossible_leases` | Impossible addresses, settings or stored leases. Options in the file field, server name or both. |
| `ppp_opens_late`, `ppp_bargains`, `ppp_same_number`, `ppp_gives_no_address` and other `ppp_...` | Late servers, unknown requests or missing addresses. `ppp_odd_offers` includes incomplete first offers and a relay. |
| `router_is_silent`, `router_with_many_ports`, `no_router` | Three router test results without logon. `online` covers the fourth, an echo through the router. |
| `network_without_memory`, `full_tables` | One more allocation each time, or all sockets, keys and channels occupied |
| `calls_too_early`, `probes_in_vain`, `connects_in_vain` | Calls before startup, silent peers and streams to impossible destinations |

See [trouble_runs.py](../native/xnet/tests/trouble_runs.py) for failures and [test_xnet.py](../native/xnet/tests/test_xnet.py) for the rest.

### xonline, the online service

`run_tests.py --reach xonline` reports all 964 original functions across this library and `src/xonlines`.
[NATIVE_ONLINE.md](NATIVE_ONLINE.md) groups runs by subject.
[listed_packages](NATIVE_ONLINE.md#packages-from-a-list-of-servers), `ticket_messages`, the end of `statistics_with_a_file`
and `single_calls` enter functions without public callers. The last covers folder searches, partial replies and file operations.
Most failure cases reuse these programs.

| Runs | What goes wrong |
| --- | --- |
| `..._in_trouble` | Packets are lost, late or doubled, and each server refuses, is late or says nothing once |
| `..._without_memory`, `..._on_a_bad_disk`, `folder_and_a_slow_disk` | Each allocation or disk request fails in turn. Another case slows the disk. |
| `..._with_bad_services` | A service refuses one request, or answers it after 25 seconds or never, each time another one |
| `clock_is_never_right`, `clock_is_never_right_for_the_services` | A ticket server says that the clock is wrong, however often the console sets it |
| `next_evening`, `saved_tickets_are_over`, `account_is_outdated`, `console_is_unknown`, `ticket_is_not_taken` | Earlier tickets are stale, expired or rejected. A ticket server refuses the player, the console or both. |
| `ticket_servers_are_not_known`, `name_server_is_silent`, `services_are_deaf`, `presence_refuses`, `connection_ends_before_the_lists`, `messages_without_presence` | One server is out of order while the others work |
| `second_player_...`, `changing_players` | A second player joins, and the logon of the first one has to go on whatever happens |
| `messages_change_unseen`, `many_messages`, `full_box`, `messages_run_out`, `invited_before` | The list of messages changes without a notice, all at once, beyond its length, or before anybody looks |
| `too_early` | The game calls the library before it has started it |

The update after `XOnlineTitleUpdate` runs in another program after reboot. Tests omit that program, malformed replies and real services.
Servers can refuse, delay, stay silent or disconnect. A simulated server based on library comments can share a library mistake.

### d3d8, graphics

Repeatable random calls reach 225 of 226 original functions. After each call, tests compare commands, registers, kernel calls,
results, library variables and library and game memory. At the end they compare chip-visible memory too.

Only [floating-point rounding](NATIVE.md#rounding) differs, in matrices, fog, points, lights and highlights.
Differences reach one part per million of the largest nearby value, or one in 13,000 for GCC inverse matrices.
Tests allow one in a million and one in 10,000 respectively.

The original compiler optimized all files together at link time. [one_by_one.py](../native/d3d8/tests/one_by_one.py)
compiles each separately with that compiler. Results still match the original bit for bit.

```sh
python native/d3d8/tests/one_by_one.py           # needs the old compiler, see README.md
python native/run_tests.py --faults d3d8         # the tests catch all 31 planted faults
```

The compiler folded [inlined.cpp](../src/d3d8/inlined.cpp) and [palette.cpp](../src/d3d8/palette.cpp) calls into game functions.
Clang supplies them around the original for comparison.

The tests omit rendered pictures and real time. Public documents describe chip methods. The simulation advances on reads.
Nothing calls `d3d_end_mmx_and_stop`, which cannot return after stopping.
`no_device` fails each allocation except the third, where the original never finishes.

### dsound, sound

[program.cpp](../native/dsound/program.cpp) sends the same repeatable random calls through the native and emulated original libraries
to the same simulated chip. The calls cover 484 of 492 functions. The other eight are compiler-generated functions such as
deletion through a base class pointer.

- Buffers and streams use all formats, volume, pitch, filters, oscillators, envelopes, mix bins, loops, pauses,
  positions, returned packets and voices playing into buffers.
- Runs move listeners and sources, defer changes, set effects and parameters, start groups together and play
  [movie sound](../src/bink/sound_output.c) with and without a sound card.
- Failure cases cover invalid effect images, memory exhaustion, samples beyond the chip's 8 MB window, voices that fail
  to stop or continue after release, chip processor errors and shutdown.
- `streams_in_space` models most game sounds. Packets feed a positioned buffer with walls and a filter.
  Positions change together each frame. Envelope release ends playback.
- Direct calls cover three operations without public entries. `told_at_places` signals events at buffer positions.
  `output_in_two_steps` defers interrupt work or starts partway through a block.

After each 32-bit call, tests compare chip and codec writes in order and by size. `VOICE` selects the target for later writes.
Starting playback before setting volume uses the old volume. Tests compare each effect value and checksums of shared memory,
including voice registers, page tables, stream data and notifications. They check results, completed packets and status,
memory use, page and event counts and time.

[64-bit tests](../native/dsound/tests/test_dsound.py) omit address register writes and `caps` results.
Memory logs retain only call number and time, dropping checksums and allocation, page and event counts.
Larger objects exhaust memory sooner, so `no_memory` stays out.

The tune may differ by one step per 16-bit sample. All three standalone programs read tables from `default.xbe` at startup.
[Without the game](#without-the-game), only `in_a_program` runs with sample tables.
[The test](../native/tests/sound_output.py) supplies expected levels and sample count in both modes.

Both builds share the chip, so [chip_rules.py](../native/dsound/tests/chip_rules.py) tests it separately.
Ten cases from `rule_of_the_taps` to `rule_of_the_mix_bins` write registers directly and compare mix bins with hand calculations
from [console measurements](NATIVE_SOUND.md#what-was-measured-on-a-console).
Three check the model alone without measurements. `what_comes_back` checks effects one frame later,
`phases_of_the_envelope` checks envelopes and `compressed_samples` checks the public format.

A difference names the sequence, call and first differing write.

```
x86-32-clang   DIFFERS: writes: 65 of 628 calls differ; speakers 0, 26 calls, call 2 (create_device), write 181 of 298:
               the original writes VOICE_VOLUMES_0 = 0x18001800, the native library VOICE_VOLUMES_0 = 0x17cc17cc
```

Stack contents determine all but two bits of register 0x3ff10 and encoder table entries 14 to 16.
Tests ignore those values. Numbers stand in for the two omitted processor programs on both sides.

Three original variables share an address at `c_hardware::init_ring_registers`. After `XAudioSetEffectData`,
restarting the encoder after an error changes the write to register 0x2008. Native code keeps separate variables
and writes the intended value. No run combines those calls.

### The base library, the C library, USB, voices, the heap

Each run plays a small game on a simulated console. The tests compare the logs step by step. With 32 bits they check kernel calls and arguments,
chip commands, results, time and changes to library, game and kernel memory.

**With 64 bits** [USB](../native/xpp/tests/test_xpp.py) and the [voice engine](../native/voice/tests/test_voice.py) compare filtered logs.
They omit private memory, the driver's part of each feedback record and five kinds of memory calls. Some sizes and addresses also drop out.
[The 64-bit guide](NATIVE_64_BITS.md#one-idea) gives the details.

The first count includes every registered run. The last two columns give runs and steps in a sample comparison with the game.

| Library | Registered runs | Sample runs | Sample steps |
| --- | ---: | ---: | ---: |
| [USB](../native/xpp/tests/test_xpp.py) | 33 | 29 | 449,939 |
| [Base library](../native/xapilib/tests/test_xapilib.py) | 61 | 61 | 125,957 |
| [C runtime](../native/crt/tests/test_crt.py) | 32 | 31 | 58,053 |
| [Voice engine](../native/voice/tests/test_voice.py) | 20 | 18 | 853,945 |
| [Heap](../native/other/tests/test_other.py) | 15 | 14 | 82,963 |
| [xonlines](../native/xonlines/tests/test_xonlines.py) | 8 | 8 | 8,486 |
| [Startup calculations](../native/initializers/tests/test_initializers.py) | 2 | 1 | 634 |

To count registrations without playing the runs, install the test packages and set `RETAIL_XBE`. Loading the tests reads that file.
The last two lines separate shared runs from PC-only runs.

```sh
PYTHONPATH=native python - <<'PY'
import run_tests
from test_pc_steps import LIBRARIES, OWN, TESTS
counts = {}
for name in (*LIBRARIES, 'xpp', 'voice', 'initializers', 'd3d8', 'pc_runs'):
    counts[name] = len(run_tests.tests_of(name).TESTS.parts)
    print(name, counts[name])
own = sum(run.startswith(OWN + '.') for run in TESTS.parts)
print('On both kernels', len(TESTS.parts) - own, 'of', sum(counts[name] for name in LIBRARIES))
print('PC only', own)
PY
```

For step counts, run one library, for example `python native/run_tests.py xpp`. Each row gives the steps in that run. The last line gives
the total. [NATIVE.md](NATIVE.md#what-runs) gives the number of functions reached.

`heap_without_memory` and runs ending in “refused” use `refuse_each_in_turn` and `run_out_of_memory` in
[runs.py](../native/system/tests/runs.py). The kernel refuses successive calls or allows one more allocation each time.
In `an_order_is_refused` a device refuses each USB order once. Voice cases include no memory, no listener,
duplicate or late packets and infrequent title calls.

These comparisons omit real disks, pads, headsets, elapsed wall time, simultaneous events and damaged library records.
Simulated devices follow a fixed order. One processor switches threads only when the kernel allows it.
[libcmt](#libcmt-printing-reading-mathematics) covers the full `printf` range for shared CRT sources.
Voice tests usually substitute codecs so rounding cannot hide other differences.
One run uses real codecs and checks only that each side hears the other player in the headphones.

### The title

Each build runs beside the original and pairs one native console with one emulated original.
Builds include 32-bit clang and GCC, 64-bit x86 and ARM, and both Windows word sizes.
The clock, both chips, cable and server replies are identical. Tests compare outputs and their times.

| Output | One run of 600 frames on two consoles |
| --- | --- |
| Graphics chip | 39,788 commands with 61,236 values and 20,616 register writes |
| Sound chip | 4,693 register writes and a checksum over 968,960 mixer samples |
| Network | 254 packets |
| Title | 42 notes covering call results and memory still in use at exit |

All compared values match. Larger 64-bit objects move the voices and samples stored after them,
so tests omit their sound chip addresses. [test_title.py](../native/title/tests/test_title.py) also checks expected output.
`python native/run_tests.py --faults title` catches all six changes planted individually in the four libraries.

Tests omit physical ARM hardware, independent chip or network card threads, movies, music and voice in the same program,
and more than two consoles.

### The kernel for a PC

```
python native/run_tests.py pc                    # example and duet in about a minute
python native/run_tests.py pc_steps              # compare kernels in half a minute
python native/run_tests.py pc_runs               # compare processors with 32-bit x86 in seconds
python native/run_tests.py --faults pc pc_steps pc_runs         # check what catches 53 planted faults in about four minutes
python native/run_tests.py pc pc_runs --on x86-64-windows       # both under Wine
python native/run_tests.py pc pc_steps --on x86-32-windows
```

`pc` and `pc_runs` need the example setup. Library runs need [their own prerequisites](NATIVE.md#what-to-type).
Missing compilers or emulators give **NOT RUN** with a reason. `pc` uses the host clock.
If ARM emulation runs late on a busy machine, retry alone.

**[The example](../native/pc/tests/test_pc.py)** runs in every build, alone, paired with itself or a 32-bit x86 build,
and alone with repeated pauses of a tenth of a second. Tests check wait times, saved data, both socket ends at 127.0.0.1
and the WAV tone at 440.01 Hz with level 16,384 within 0.1 percent. This holds even after delays longer than
the chip's 43 milliseconds of playback history. Resources return to their initial levels at exit.

Tests also extract, build and check the [NATIVE_PC.md](NATIVE_PC.md) program and follow its commands for existing programs
through all but the last table row. That row has only a manual C test starting a thread with Windows functions.

**The duet** checks that each copy plays the other's notes in every build. No sound leaves the PC.
Linux substitutes an `aplay` that writes a file. Windows uses a [test speaker](../native/pc/tests/duet/loudspeaker_on_windows.cpp).
The Windows speaker itself was tried only without a sound device.

**[Kernel comparisons](../native/pc/tests/test_pc_steps.py)** replay 88 of 116 registered `xapilib`, `crt`, `other` and `xonlines`
runs on both kernels. The other 28 need the simulated console. See [Linux sample counts](#the-base-library-the-c-library-usb-voices-the-heap).
After each game call, results, game memory, callbacks and elapsed time must match. Handles, addresses and thread numbers
may differ but must map consistently. File times and free space belong to the PC and stay out.

`NOT_ON_A_PC` explains exclusions. Runs may need a full or slow disk, refused requests, paths too long for the PC,
the game program or library variables at different addresses. Windows omits `other` because the test cannot call its heap methods.

`NOT_COMPARED` runs check their own results and allow different step orders. In `xapilib.thread_of_its_own` the PC favors
the higher priority thread while the simulation alternates. `other.many_pages` and `other.two_heaps` follow page addresses,
which differ between kernels.

[PC-only runs](../native/pc/tests/own_runs.py) check drive boundaries, disc access, owner links, file permissions, sharing,
deletion, emptying, partition sizes, files larger than the disk and duplicate or closed handles. Others cover scheduling,
multiple waits, timers, pauses, the fast counter, dates, busy hosts, allocation failure, shrinking blocks, shutdown,
state left for the next program and logging.

**[Processor comparisons](../native/pc/tests/test_pc_runs.py)** use a [separate program](../native/pc/tests/runs/runs.h).
Step comparisons share game memory at 32-bit addresses and require 32-bit x86 on Linux or Windows.
The separate program covers files, folders, saves, signatures, content and its signature files, threads, locks, pages,
5,700 random steps across both heaps, C streams, text and math, a tone and networking.

All 6,200 log lines and output files must match 32-bit x86. Checks include every network packet with the same random input
and every tone sample, allowing GCC one step. The network seed file varies each run and stays out.

### Windows

Tests cover every built library and the title. For a given compiler, Windows differs from the original in the same places as Linux
and by no more. See [rounding](NATIVE.md#rounding).
