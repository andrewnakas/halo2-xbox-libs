# How the libraries are proven

To use a library, start with [NATIVE.md](NATIVE.md). To test a change, run that library first, then the whole suite. Some libraries share files.
A *run* is a small program with a simulated server or gamepad, for example, or a group of cases with invented inputs.
A *planted fault* is a deliberate change to a copy of a library. [NATIVE_FAULTS.md](NATIVE_FAULTS.md) lists the changes the tests miss.

- [Without the game](#without-the-game), [with the game](#what-to-type), [adding a run](#a-run-of-your-own) and [optional builds](#builds-that-only-run-if-asked)
- [Two made-up consoles](#two-made-up-consoles) and [how to recognize rounding](#is-it-rounding)
- [What no run reaches](#what-no-run-reaches) and [what was compared](#what-was-compared), library by library

## Without the game

On 64-bit x86 Linux you can run native programs and check their results without an emulator or game files.
Use Python 3.10 or later, clang, binutils and the C and C++ libraries. On Ubuntu install `clang binutils g++`. Add `g++-multilib` for 32 bits.

```
python3 native/run_tests.py --without-the-game
python3 native/run_tests.py --without-the-game xnet gamepads dsound
python3 native/run_tests.py --without-the-game values --on x86-64-clang
```

The first command tries every library. To narrow the list, give whole library names. Use `--random-faults` to [measure which changes
these checks catch](NATIVE_FAULTS.md#without-the-game) with 64-bit clang. For ordinary checks, repeat `--on` for several builds.
Choose from `x86-64-clang`, `x86-64-gcc`, `x86-32-clang` and `x86-32-gcc`.
The runner looks for the file named by `RETAIL_XBE` or, if unset, `default.xbe` one folder above the checkout. If the file is missing,
these checks are the default with no arguments, library names or `--on`. Use `--without-the-game` to ignore an existing file.

By default [the runner](../native/without_the_game.py) requires 64-bit clang. It also uses gcc and 32-bit builds where available.
It compares packet logs across builds and picks one build for slower tests. PASS and FAIL list the builds and checks. SKIP gives the reason.
The command exits with 1 if a build or check fails or no requested build can run. Skips alone give 0.

| Library | What the tests check |
| --- | --- |
| values | The reader and layout checker give the expected results and messages for invented files. |
| zlib, libcmt | Python and native zlib unpack each other's streams. C tests check formatting, scanning, strings, buffered I/O, rounding, exceptions and sorting. |
| xnet, xonline | Simulated peers check leases, DNS, TCP windows and timeouts. Cabinet tests check frame lengths, file size, digest and short blocks. |
| gamepads, dsound | Four ports report button pressure, motor speeds and replacements. Sound checks cover levels and sample counts. |
| pc, pc_runs | The example tests cover saved files, sound and messages. Each selected `pc_runs` test checks an output line and the exit code. With a 32-bit reference and a second build it also compares logs and files. |
| xpp, voice | Simulated USB devices, headsets and codecs test drivers, chat and voice mail. The 64-bit tests link a 32-bit program for record layouts. They never run it. |
| xapilib, crt, other, xonlines, pc_steps | These need a runnable 32-bit build. They check files, memory, settings, threads and cable status. Some runs compare the PC and simulated kernels. |

A [temporary file](../native/tests/sample_values.py) supplies drive names, heap sizes and sound formats. Only tests with the game can
verify its tables and compare results with its code. The runner always skips six targets in this mode. The decoders in bink, wmadec and xvoice need tables
and reference output. Graphics startup in d3d8 and title needs game data. The initializers test reads the order of constructors from the game.

`python3 docs/check_second_compiler.py src/dsound --show new` [checks syntax and lists new warnings](SECOND_COMPILER.md) without running the library.

## What to type

For comparisons with the game, follow [the setup instructions](NATIVE.md#what-to-type). Unicorn runs the original code from your executable.
The native library runs in a separate program. Both get the same calls. Each test decides [which results to compare](#what-was-compared).

```
python native/run_tests.py                       # all, in seven minutes, the first time in nine, with building; for Windows, too, if Wine is there
python native/run_tests.py zlib secure           # zlib and runs with secure in the name. Several commands can run side by side
python native/run_tests.py bink --on x86-32-gcc  # one build
python native/run_tests.py --asked               # the builds that only run if somebody asks: see below
python native/run_tests.py --faults zlib         # puts faults into copies of the library, one after the other, and says which tests find each
python native/run_tests.py --random-faults zlib  # the same with faults that a program thinks of: see NATIVE_FAULTS.md
python native/run_tests.py --reach zlib          # says how many functions of the original have run meanwhile, and names the others
```

Libraries whose tests omit executable data report that after their runs. ARM builds need clang, `lld`, `qemu-user` and the ARM C and C++
libraries (`libstdc++-13-dev-armhf-cross` and `libstdc++-13-dev-arm64-cross` for gcc 13). [Windows](NATIVE_WINDOWS.md) needs clang, MinGW and Wine.
Unavailable builds get a NOT RUN line with a reason. Exit status 1 means a result exceeds tolerance, clang reports an
[unlisted finding](#builds-that-only-run-if-asked), or the original or either 32-bit x86 build could not run.

## A run of your own

| You look for | Go to |
| --- | --- |
| how a library is compared | `test_<library>.py` in `native/<library>/tests`. [run_tests.py](../native/run_tests.py) runs it, and what several tests need is in [native/tests](../native/tests/beside.py) |
| how to add a case or a run | the first lines of [beside.py](../native/tests/beside.py) for a library that only calculates and for the sound, of [runs.py](../native/system/tests/runs.py) for one on `native/system`, of [consoles.py](../native/xnet/tests/consoles.py) for the network. Then `python native/run_tests.py zlib.name` runs it alone |
| the console that compares each step | [native/system](../native/system/console/console.h), and the side of the test in [runs.py](../native/system/tests/runs.py) there |

## Builds that only run if asked

```
python native/run_tests.py --asked               # all of them: a quarter of an hour, the first time up to twice as long
python native/run_tests.py --asked xvoice bink   # for some libraries
```

These find faults of other kinds than the usual builds, and take longer. The command says first how long, then a line for each library and each row of this
table, and last in one line whether all is well. In all of them the results are as near to the original as in the usual builds.

| Row | What it is good for |
| --- | --- |
| other builds: `x86-64-gcc`, `x86-64-windows-gcc` | gcc with 64 bits, for Linux and that of MinGW for Windows. It gives other code than clang, and is as strict about types |
| other builds: `arm32-clang` for d3d8, initializers, xpp, voice and title | an ARM with 32 bits, where a float and a number of 64 bits take another way into a function than the console's. The addresses of the console go beyond 3 gigabytes, so it takes the emulator or a Linux with 64 bits |
| `-O0` and `-O3` | without optimization and with the most of it, by clang and gcc for x86 with 32 and with 64 bits: whoever counts on what a compiler does by chance shows here |
| each calculation | clang looks at each calculation (`-fsanitize=undefined`) with 32 bits, also in the libraries that only run with 32 bits |
| both checks | clang looks at each calculation and at each access to memory (`-fsanitize=address`), with 64 bits |

A single one runs with `--on` and `--option`, such as `python native/run_tests.py xnet --on x86-64-gcc`, or with `--option=-O3` for all usual builds.

**The checks of clang** are also part of the usual run for bink, libcmt, xpp and xvoice, where they have found what no other build shows and take a few
seconds. What they name counts as a failure, with the function and the line, unless it stands in [known_findings.py](../native/tests/known_findings.py) with
the reason why it stays. Those are three places of the original, and a comment in the source says what comes of each. Two things these checks do not see:

- What the sources do on purpose and the [options](NATIVE.md#how-it-is-built) allow is left out. `UNDEFINED` in [run_tests.py](../native/run_tests.py) names it.
  Most of it are methods that are called without an object: they ask for that themselves.
- They watch variables and the stack, and not whether a library stays inside of a block that the console has given it: for that the consoles have
  [guards](../native/console/memory.cpp) of their own.

**What a source has to do for its bytes, and must not do for a compiler of today:** in six places the original shifts by -1 or by 32, or reads behind the end
of a variable. The language gives that no meaning, and the bytes ask for it. The copies of the sources have a line with a meaning there:
[instead](../native/instead/README.md) names them.

## Two made-up consoles

- **[native/console](../native/console/kernel.h)** supplies a C++ kernel for programs and ports. The network, online and sound libraries use it.
  The [sample title](NATIVE_TITLE.md) adds graphics. Tests compare packets, results, files and chip commands. On 32-bit builds each program
  note triggers a [comparison](../native/xnet/console/kept_memory.cpp) of changed words in network and online allocations since the last note.
- **[native/system](../native/system/console/console.h) is for comparing each step.** The Python test supplies the kernel and chips to both builds.
  It logs kernel calls, arguments, registers and changes to memory. [USB and voice](#the-base-library-the-c-library-usb-voices-the-heap)
  filter those logs for 64-bit comparisons. The graphics and base libraries also use this console. It runs only inside a test.

In both the threads take turns, and the clock only goes on when it is told to, so that each run is the same again.

## Is it rounding?

`python native/run_tests.py --rounding xvoice wmadec` compares the original at [two precisions](NATIVE.md#rounding).
Rounding to 24 bits can change the same packet bytes as the native build. Movie pictures match at both precisions and across builds.

## What no run reaches

The sample comparison reached 4,683 of 5,057 functions. The current [exclusion list](../native/tests/not_reached.py) leaves
4,684 in scope. Of the 373 exclusions, 188 cover game objects and physics records, 128 involve C++ exceptions and 13 require
missing music tables in the speech codec. Most of the other 44 have no caller here. `--reach` lists unexpected gaps and exits
with 1 if an excluded function runs.

A call can skip branches. The sample missed about 66,000 of 923,000 code bytes, at most 1,500 in functions the game calls directly.

| Library | Bytes | What no run takes |
| --- | --- | --- |
| xvoice | 15,700 | In the codec for speech, a third is music and other functions that no run reaches. The rest are ways that no caller here asks for, such as a search through all pitch lags or transforms of other lengths; ways for settings that none of the seven formats has; and those for a processor without SSE |
| xonline | 14,500 | Requests that fail at one more step, as when a packet cannot even be sent; what ticket servers and home routers may leave out; a program for test servers; a task that ends while a file is at work; a flag for very long matches in packed files, which nothing sets |
| libcmt | 7,800 | Half are functions that no run reaches. The others are for a program with a language of its own, for streams that this one never opens in that way, and for settings of the coprocessor that nobody makes |
| xnet | 4,200 | Forms of messages that the standards for PPP and DHCP allow and a usual server does not send; the code that a logon server brings along; a second lack of memory after the first |
| other | 4,100 | Settings of the heap that neither the game nor the network code uses, and stops for a caller that breaks its rules |
| wmadec | 1,900 | Very long names in the header; transforms of lengths that no block has; weights below the smallest one in the tables; and reads that fail in the middle of a packet |
| dsound | 1,800 | What no public call can set: a curve for the distance, a cone, the speed of sound; and a new format for a voice that plays |
| d3d8 | 2,400 | A second channel of the chip, which this program does not have; errors in the list of commands; tiles that the game does not ask for; numbers from 2^31 on |
| bink | 2,400 | Settings for the next film that no function here makes, such as a file of the caller's own or a rate; lengths of the transform that no film has; ways of two threads that meet at the same moment |
| xapilib | 2,100 | Two free blocks side by side, which the heap always joins at once; corrections for two old versions of the kernel; a content file with a longer head than any |
| xpp | 2,700 | Functions that no run reaches; keyboards and mice, which this program does not ask for; faults of a hub in the middle of another fault |
| initializers, zlib, xonlines, imports | 6,400 | Mostly functions that no run reaches; and in zlib a dictionary that both sides have beforehand, one kind of a break in the packed data, and answers to data that are not good |

## What was compared

### zlib

483 cases: texts, numbers and noise up to 70 KB, packed at each level, with too little room, too; and packed data unpacked, whole, cut
off, altered, or with a head that is not good. In 80 of them the functions of zlib itself pack and unpack piece by piece, with all flushes, windows and strategies, which these two
entries never ask for. Every byte and every result is equal in all builds.

### bink

All variables that come from the executable or are calculated, and 411 cases. 144 of them have films that
[film_stream.py](../native/bink/tests/film_stream.py) makes up: versions f to i of the format, all types of blocks, transparency, sound of both kinds; copied
to surfaces of all nine pixel formats in all sizes, in parts, upside down, and with a clock that is late. In 24 of these the film is played to its end as a
game does it: the sound begins when the output is full, each picture waits until it is due, and the last one stays as long as the others. In some the sound
runs dry, because it comes too late or the computer is too slow. 144 cases go through all converters, one after the other. In 24 the helper threads read the
film ahead and hand over its sound: a turn of a thread is a call of its function there, so the two sides take the same turns. 30 open films in other ways,
such as from a file that is open already or with little memory, and 22 run the transform of the sound for each length. In 30 the game or the drive is late by
seconds or minutes, the drive gives less than the player wants from some place on, or the game changes the sound system meanwhile. 8 go from the narrowest
film to the widest, and in 9 two kinds of films are open at the same time. All pictures, masks, surfaces and times are equal. No sample of the sound is off
by more than 1 of 65,536 steps. The first 150 frames of three films of the game gave the same result.

**Not compared:** copies with `k_movie_no_mmx`, for which the original chooses no converter.

### wmadec

All variables that come from the executable or are calculated, and 241 cases. 60 are files that
[sound_stream.py](../native/wmadec/tests/sound_stream.py) makes up: versions 1 and 2, one and two channels, 8,000 to 48,000 samples a second, weights from
exponents and from filters, noise, frames of one to fifteen blocks, one or several or compressed payloads in a packet, jumps to another time. The texts, the
format and the number of samples are equal. Of 1.8 million samples gcc has none that is off by more than 1 of 65,536 steps, and clang 267, by 5 at most:
[rounding](NATIVE.md#rounding).

32 are files as other encoders make them: fields of other lengths in the packets, a superframe that got lost, superframes without a head that are full to the
last bit, very few bytes a second, and names with long values in the header. Of 1.5 million samples clang has 85 there that are 2 steps off, and gcc 7.

The other cases run what no title can reach. 32 change an object that is open: it reads from the disk, or queues the buffers for a thread and jumps while that
is at work, or has any number of samples written, not only a multiple of 16. gcc and clang have a few samples there that are 2 steps off. And 16 read a header
with protection from a ring in memory: what the parser keeps of it is equal.

16 cases read files that end within their header, and 25 call functions by themselves, with made-up numbers: among them the transform for a processor without
SSE, which the decoder never chooses here, and what each function does without a stream or a decoder. In 60 a file is opened while one request for memory after
the other is refused.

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

- The decoders: with gcc no sample is off by more than 2 of 65,536 steps. With clang 2,521 of 826,555 are, by 281 at most: one value was rounded another way,
  and the voice is built upon it. After such a stretch the two agree again. Mails with less than 16,000 samples a second have none.
- The encoders search for the best of many ways to pack a sound, and where two are nearly equal the last bit of a sum decides. So of the 8,960 bytes that the
  chat encoder makes of short pieces 24 are others than in the original (gcc: 35), and of the 34,690 of the speech encoder 423 (gcc: 413). Of the 47,341 bytes
  for the other sounds only 24 are (gcc: 18): these sounds are chosen so that no two ways are nearly equal, and so a fault in a single decision is seen.
- The speech encoder looks more than three seconds ahead, so only with the three long pieces, as with a longer voice mail, it writes packets while speech
  still comes in. Of their 15,317 bytes 12,402 are equal (gcc: 12,183): a few packets after a different choice the two agree again.

### libcmt: printing, reading, mathematics

All variables that come from the executable or are calculated, and 5,864 cases. 2,625 conversions of `printf` with random flags, widths,
precisions, sizes and arguments, into buffers that are sometimes too small, by seven functions: three of them take a list of arguments, as the game prints
nearly all of its texts; 1,500 texts read with one to four conversions of `scanf`; 141 cases with forms of both that are rare; whole numbers; 1,200 rows of
calls of the functions for strings; 60 arrays that are sorted, with every question that `qsort` asks; 600 changes of the control word, which says how the
coprocessor rounds; 7,200 results of the mathematics with their errors; and individual tests of 28 functions
for `printf`, `scanf` and special values. Each gets 250 calls plus inputs near comparison limits where possible.
Text and scan results agree on all processors. Math results agree on x86. On 64-bit ARM, 24 of the 7,200 results differ in their last place. On ARM with 32 bits a `long double` has no more bits than a `double`: a quarter of the
results differ, by up to 482 in the last place, and what is above 8.9e307 becomes infinite.

A program can ask that an error of the mathematics raises an exception, and 60 cases do. Its handler gives another result, and asks for more exceptions,
another way to round and another precision: what comes of that is equal, but for one of 1,800 results that is off in its last place. There is one
difference, on purpose: if a program wants an exception for each result that is merely *inexact*, that is, rounded, `sinh`, `cosh`, `tanh`, `exp` and `pow`
raise none here. In the original they are assembly and look at the coprocessor; [math_exits.c](../in_c/libcmt/math_exits.c) says why their C versions
cannot. The game never asks for it.

### initializers

The tests run each startup calculation twice and compare every byte written. The second run replaces initially zero values.
GCC uses fewer bits for `float` constants. Only `k_sound_delay_per_unit` changes.
[header_constants.cpp](../native/initializers/instead/header_constants.cpp) shows the replacement.

### xnet, the network

Runs pair two originals, two copies of each build and mixed pairs. Mixed pairs use the original with 32-bit x86 clang or a 64-bit build.
Tests use clang and gcc on 32-bit x86, plus clang on 64-bit x86, both ARM sizes and both Windows sizes.
Packets, results and times agree, including runs with the chip.
In the emulator the network library is the one of the executable. Under it is the same kernel, built from the same files. So a difference is a fault of
a C version, a fault of a source that its bytes have hidden, or a missing compiler option. What our kernel does wrong can be the same on both sides; so
each run also looks at the results themselves, and `kernel_ciphers` at the ciphers.

The tests reach 442 of 444 functions in `src/xnet`. The following remain outside the comparison.

- the challenge of the logon server that brings code of its own along (`run_server_code`);
- `s_packet_list::free_all`, which frees packets without a word to their owners. Its two callers are the end of the network and of the list of neighbors, and
  by then all packets have been given back;
- damaged messages: the runs lose, delay, double and reorder packets, but change none;
- a real ARM: these programs ran in the emulator qemu;
- a real network, and a real console on the other side.

These runs are not on the [page of the library](NATIVE_NETWORK.md#what-goes-over-the-cable), which goes through the others one by one:

| Run | What it shows |
| --- | --- |
| `tested_address` | Tests the address of the settings: is it free, is the router there? Only then it answers a ping. |
| `ppp_plain_password`, `ppp_wrong_plain_password`, `ppp_offers` | The password as it is, with losses; a password that is refused; only the list of servers |
| `split` | Datagrams with a part that everybody can read |
| `many_packets` | Datagrams whose numbers pass 65,536, and up to 64 of them lost in a row |
| `waits`, `options` | All ways to wait for a datagram, or not to wait; all options of a socket |
| `probes` | Measures the way to the other console: small packets in pairs, and the time between them when they arrive |
| `search` | Asks three targets at once, as a game does that looks for others: one that answers, an address where nobody is, and a console that does not know the key. First for their data only, then with eight pairs. The first one has answered in the next picture, with the pairs after 0.6 seconds; the others are given up when all tries were in vain, here after 5 seconds. With the data only there are no times: both are 65,535 |
| `direct_server` | A channel to a server whose key the program has |
| `informed`, `long_stream`, `cable_of_the_chip`, `rare_moments_of_the_chip` | These consoles have the made-up network chip in the place of the driver, and the library drives it itself |
| `leftovers` | Calls that no other run makes: a port that the home router passes on, two sockets with one port, `select` with three |
| `calculations` | Calls what only computes, thousands of times with made-up inputs: names, options, checksums, digests, ciphers, keys, routes |
| `kernel_ciphers` | The ciphers of our kernel, against published examples and Python |
| `nobody_lends`, `lease_...`, `renewal_refused`, `tested_address_...`, `informed_by_nobody` | Trouble with the address: the DHCP server is silent or refuses, or another machine has the address by now |
| `lease_odd_offers`, `lease_options_in_the_file`, `lease_options_in_the_name`, `impossible_settings`, `impossible_leases` | An offer of an address that no machine can have; options in the fields for a file, for the server's own name, or for both; settings and a stored lease in which something cannot be |
| `ppp_opens_late`, `ppp_bargains`, `ppp_same_number`, `ppp_gives_no_address`, and the other runs `ppp_...` | Trouble with the PPP server: it is late, does not know what the console wants, or gives no address. In `ppp_odd_offers` its first offers lack something, and a relay stands between the two |
| `router_is_silent`, `router_with_many_ports`, `no_router` | The test of the home router without a logon, with three of its four results. The fourth, a router through which an echo comes, is in `online` |
| `network_without_memory`, `full_tables` | Trouble at home: memory for only a part of the network, one piece more each time; all sockets, keys and channels in use |
| `calls_too_early`, `probes_in_vain`, `connects_in_vain` | Calls before the network is started, consoles that do not answer, and streams to places that cannot be |

The runs with trouble are in [trouble_runs.py](../native/xnet/tests/trouble_runs.py), all others in [test_xnet.py](../native/xnet/tests/test_xnet.py).

### xonline, the online service

[NATIVE_ONLINE.md](NATIVE_ONLINE.md) has the runs by subject. All 964 functions of the library and of `src/xonlines` run in the original while these tests
go on (`run_tests.py --reach xonline`). For some of them there is no public call in this library, so the program of a test starts them:
[listed_packages](NATIVE_ONLINE.md#packages-from-a-list-of-servers), `ticket_messages`, the end of `statistics_with_a_file`, and `single_calls`, which has
the rest: searches through folders, answers in parts, and a few calls about the files in which the library keeps things.

Many runs are there for evenings on which something goes wrong. The programs are mostly the same:

| Runs | What goes wrong |
| --- | --- |
| `..._in_trouble` | Packets are lost, late or doubled, and each server refuses, is late or says nothing once |
| `..._without_memory`, `..._on_a_bad_disk`, `folder_and_a_slow_disk` | One request for memory or one to the disk is refused, each time another one; the disk is slow |
| `..._with_bad_services` | A service refuses one request, or answers it after 25 seconds or never, each time another one |
| `clock_is_never_right`, `clock_is_never_right_for_the_services` | A ticket server says that the clock is wrong, however often the console sets it |
| `next_evening`, `saved_tickets_are_over`, `account_is_outdated`, `console_is_unknown`, `ticket_is_not_taken` | Tickets of the last logon are old, over, or not taken; a ticket server refuses the player, the console or both |
| `ticket_servers_are_not_known`, `name_server_is_silent`, `services_are_deaf`, `presence_refuses`, `connection_ends_before_the_lists`, `messages_without_presence` | One server is out of order while the others work |
| `second_player_...`, `changing_players` | A second player joins, and the logon of the first one has to go on whatever happens |
| `messages_change_unseen`, `many_messages`, `full_box`, `messages_run_out`, `invited_before` | The list of messages changes without a notice, all at once, beyond its length, or before anybody looks |
| `too_early` | The game calls the library before it has started it |

That each function runs does not mean that each of its branches does. The runs do not show, on purpose or for lack of a counterpart:

- the update itself after `XOnlineTitleUpdate`: that is another program, which the console starts after it has begun anew;
- damaged answers. Servers refuse, are late, are silent, or break off, but what they say is well-formed;
- a real service. Where a made-up server and the library agree only because one was written from the comments of the other, nobody notices here.

### d3d8, graphics

Each run makes a repeatable sequence of random calls. After each call the tests compare the commands, registers, kernel calls, result,
library variables and memory of the library and game. At the end they also compare the memory that the chip can read.
The tests reach 225 of 226 functions. Only the last digits of calculated floats differ.

**[Rounding](NATIVE.md#rounding)** affects matrices, fog, points, lights and highlights. The largest differences are one part in a million
of the largest nearby value and, for gcc inverse matrices, one in 13,000. The limits are one in a million and one in 10,000.

**The link.** The original compiler optimized across files. [one_by_one.py](../native/d3d8/tests/one_by_one.py) builds each file
separately with that compiler. All results still match the original bit for bit.

```
python native/d3d8/tests/one_by_one.py           # needs the old compiler, see README.md
python native/run_tests.py --faults d3d8         # puts 31 faults into copies of the library; the runs find each
```

**Around the original.** Some functions that the game calls have no code of their own in the executable, because the compiler put them into the game's
functions: those of [inlined.cpp](../src/d3d8/inlined.cpp) and [palette.cpp](../src/d3d8/palette.cpp). For the comparison clang builds them, around the
original.

**Not compared:**

- what the chip draws. Nothing here draws, and what a method does in the chip is known from public documents, not from this library;
- one function, `d3d_end_mmx_and_stop`: nothing calls it, and behind the stop it has no way back to a caller;
- a device for which the memory ends at its third piece: the original does not come to an end there. `no_device` lets the memory end at each other one;
- real time. The chip here goes on when the library looks at it, so that each run is the same on every computer.

### dsound, sound

[program.cpp](../native/dsound/program.cpp) makes the calls. It is built twice: with the native library, and for the emulator around the
original, which gets the same calls from the same code and writes into the same chip. The rows of calls are random but the same each time. They have

- buffers and streams of all formats, with volume, pitch, filters, oscillators, envelopes, mix bins, loops, pauses, positions, packets that come back, and
  voices that play into a buffer;
- a listener and sounds that move, and changes that wait for each other; effects and their parameters; groups that start together;
- the sound of movies ([sound_output.c](../src/bink/sound_output.c)), also without a sound card;
- what goes wrong: images of effects that are not good, no memory left, more samples than the 8 MB that the chip can see at once, voices that do not stop or
  go on after their release, errors of the chip's processors, a console that shuts down;
- `streams_in_space`, which calls the library as the game does for most of its sounds: a sound comes in packets and plays into a buffer in space, which has
  the place, the walls and a filter; in each picture all places change at once; and a sound ends with the release of its envelope.

They run 484 of the 492 functions of the library. The other eight are such as the compiler makes by itself, for deleting an object by a pointer to its base
class. For three things there is no public call, so that the program goes into the library: events that are set when a buffer passes a place
(`told_at_places`), and an output that leaves the work of its interrupt for later or begins in the middle of a block (`output_in_two_steps`).

After each call the tests check the following on 32-bit builds.

- They compare register writes to the chip and codec in order, including the size of each write. Order matters.
  `VOICE` selects the voice for later writes. If it starts before the volume changes, it starts at the old volume.
- They compare effect states number by number. Checksums cover shared memory, including voice registers, page tables, stream data and notifications.
- They check return values, completed packets and their status, memory use, page and event counts, and time.

**On 64-bit builds** the tests drop address writes and keep only the call number for `caps`. From each memory block they keep only the call
number and time. This drops the checksums, allocation, page and event counts. They skip `no_memory` because larger objects exhaust memory sooner.
See [test_dsound.py](../native/dsound/tests/test_dsound.py).

The tune allows one step per 16-bit sample. When run directly, `tune`, `dsound` and `in_a_program` load tables from `default.xbe`.
[Without the game](#without-the-game), the runner supplies tables for `in_a_program` alone. Both modes use
[sound_output.py](../native/tests/sound_output.py) for expected levels and sample count.

Both sides use the same simulated chip. In [chip_rules.py](../native/dsound/tests/chip_rules.py), ten cases from `rule_of_the_taps`
to `rule_of_the_mix_bins` write registers directly and compare bins with hand calculations based on
[console measurements](NATIVE_SOUND.md#what-was-measured-on-a-console). Three more check simulation assumptions.
`what_comes_back` checks effects after one frame, `phases_of_the_envelope` checks levels and `compressed_samples` checks the public format.

If something differs, the test names the row, the call and the first other write:

```
x86-32-clang   DIFFERS: writes: 65 of 628 calls differ; speakers 0, 26 calls, call 2 (create_device), write 181 of 298:
               the original writes VOICE_VOLUMES_0 = 0x18001800, the native library VOICE_VOLUMES_0 = 0x17cc17cc
```

**Not compared,** because the original itself has no fixed value there: the bits of register 0x3ff10 but for two, and the entries 14 to 16 of the
encoder's table. Both get what happens to lie on the stack. The programs of the two processors are left out of the sources; numbers stand for them on
both sides.

**One difference is on purpose.** Three variables of the original share one address, as a remark at `c_hardware::init_ring_registers` says. So after a
call of `XAudioSetEffectData` it writes another number into register 0x2008 when the encoder is started again after an error. The native library has
three variables and always writes the right number. No row of the tests has both.

### The base library, the C library, USB, voices, the heap

Each run plays a small game on a simulated console. The tests compare the logs step by step. With 32 bits they check kernel calls and arguments,
chip commands, results, time and changes to library, game and kernel memory.

**With 64 bits** [USB](../native/xpp/tests/test_xpp.py) and the [voice engine](../native/voice/tests/test_voice.py) compare filtered logs.
They omit private memory, the driver's part of each feedback record and five kinds of memory calls. Some sizes and addresses also drop out.
[The 64-bit guide](NATIVE_64_BITS.md#one-idea) gives the details.

The first count includes every registered run. The last two columns give runs and steps in a sample comparison with the game.

| Library | Registered runs | Sample runs | Sample steps |
| --- | ---: | ---: | ---: |
| [USB](../native/xpp/tests/test_xpp.py) | 30 | 29 | 449,939 |
| [Base library](../native/xapilib/tests/test_xapilib.py) | 61 | 61 | 125,957 |
| [C runtime](../native/crt/tests/test_crt.py) | 32 | 31 | 58,053 |
| [Voice engine](../native/voice/tests/test_voice.py) | 19 | 18 | 853,945 |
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

`heap_without_memory` and runs ending in `refused` test failures one call or allocation at a time. See `refuse_each_in_turn`
and `run_out_of_memory` in [runs.py](../native/system/tests/runs.py). In `an_order_is_refused` a USB device refuses each order once.
Voice tests cover missing memory or listeners, duplicate or late packets and infrequent calls.

**Not compared:**

- what a disk, a real gamepad or a headset does. The made-up ones do what the libraries need, in an order that is the same each time;
- two things at the same moment: the console has one processor, and threads change only where the kernel lets them;
- what the libraries do when their own records are damaged;
- `printf` with all its forms in the runs of `crt`: the tests of `libcmt` have the same sources, and 2,625 formats for them;
- the voice engine together with its codecs. The tests answer for the codecs, because their rounding would hide the rest. One run has the real ones, and only
  checks on each side that the voice of the other player comes out of the headphone;
- the game's objects in [src/initializers](../src/initializers/README.md), whose constructors only write constants or addresses. Reading them shows as much;
- the remote control for films, the second kind of input device of [src/xpp](../src/xpp/README.md);
- real time.

### The title

The title runs beside the original in each of its builds: with 32 bits by clang and by gcc, with 64 bits on an x86 and on an ARM, and on Windows with
both. And it runs with one console of a build and one with the original's code, which works in an emulator. Each time the clock, both chips, the cable
and the answers of the servers are the same. All that leaves the libraries is compared, with the moment at which it leaves:

| What | In one run of 600 pictures, on two consoles |
| --- | --- |
| The graphics chip | 39,788 commands with 61,236 values, and 20,616 writes into registers |
| The sound chip | 4,693 writes into registers, and a check sum over the 968,960 samples that the mixer makes of them |
| The network | 254 packets |
| The title | 42 notes: results of calls, and the memory that is still in use at the end |

Everything is equal, but for one thing with 64 bits: the sound library keeps its voices and samples behind its objects, and these are longer there. So the
addresses that it gives the sound chip are others, and the comparison leaves them out. [test_title.py](../native/title/tests/test_title.py) also says what has
to come out, and `python native/run_tests.py --faults title` puts six faults into the four libraries, one after the other. The run finds each.

**Not tried:** an ARM outside of the emulator qemu; a chip or a network card with a thread of its own; films, music and voices in the same
program; and more than two consoles.

### The kernel for a PC

```
python native/run_tests.py pc                    # the example and the duet: about a minute
python native/run_tests.py pc_steps              # the kernel beside the made-up one: half a minute
python native/run_tests.py pc_runs               # each processor beside the x86 with 32 bits: some seconds
python native/run_tests.py --faults pc pc_steps pc_runs         # 53 planted faults, and what finds each: about four minutes
python native/run_tests.py pc pc_runs --on x86-64-windows       # both under Wine
python native/run_tests.py pc pc_steps --on x86-32-windows
```

The first and third commands need the example's setup. The others need the [library test setup](NATIVE.md#what-to-type).
Missing compilers or emulators give NOT RUN with a reason. On a busy PC, retry late ARM runs alone. `pc` uses wall time.

**The example** ([test_pc.py](../native/pc/tests/test_pc.py)) runs each build alone, paired, paired with 32-bit x86 and with repeated 0.1 s pauses.
Checks cover waits, saved games, loopback sockets, resource cleanup and WAV output. The tone stays within 0.1% of 440.01 Hz and level 16,384
even when pauses exceed the chip's 43 ms buffer. Tests build the [documented examples](NATIVE_PC.md) and check their output.
Only a manual C test covers the last row, starting a thread through Windows.

**The duet** checks that each copy plays the other's notes in every build. On Linux a stand-in for `aplay` writes a file.
On Windows the tests use a [substitute speaker](../native/pc/tests/duet/loudspeaker_on_windows.cpp). The Windows output ran only without a sound device.

**The kernel** ([test_pc_steps.py](../native/pc/tests/test_pc_steps.py)) replays runs of `xapilib`, `crt`, `other` and `xonlines` on both kernels.
Of the 116 registered runs for those four libraries, 88 run on both kernels. The other 28 need the simulated console.
The [counts](#the-base-library-the-c-library-usb-voices-the-heap) use Linux selections. Each call must match in result, game memory,
callbacks and elapsed time. File times and free space depend on the PC. Handles, addresses and thread IDs must map consistently.

A full disk, slow disk, refused requests and long paths can require simulation. Other runs need the game or modify variables
at fixed addresses. [test_pc_steps.py](../native/pc/tests/test_pc_steps.py) gives each reason in `NOT_ON_A_PC`.

`NOT_COMPARED` runs check their own results but allow reordered steps. In `xapilib.thread_of_its_own` the PC runs the higher-priority
thread first. The simulated kernel alternates. In `other.many_pages` and `other.two_heaps` traversal follows page addresses, which differ.
Windows skips `other` because the test cannot call the heap methods there.

[own_runs.py](../native/pc/tests/own_runs.py) adds 36 PC-only runs for drive boundaries, discs, links, file rights, sharing, deletion,
directory cleanup, partition sizes, disk limits, handles, thread priority, waits, timers, clocks, system load, memory limits,
shrinking blocks, program exit, persistent state and logging.

**Each processor** ([test_pc_runs.py](../native/pc/tests/test_pc_runs.py)): the runs above share the memory of the game with the test, at addresses of 32
bits, so they stay with the x86 that has these, on Linux and on Windows. A [program](../native/pc/tests/runs/runs.h) compares the builds across processors. It covers files,
folders, saved games, signatures, content and its signature files, threads, locks, pages, 5,700 random steps with the two heaps, streams and texts of the C
library and its mathematics, a tone, and the network. It says in words what comes of each step. These 6,200 lines, and all files that are left, have to be
those of the build for an x86 with 32 bits. Among them are each packet that the network library sends, with the same key for its random numbers, and each
sample of the tone; only that of gcc may be one step apart. One file is left out: in it the network library keeps a seed for its random numbers, which is
another one each time.

### Windows

All runs of the libraries that are built, and of the title. In none of them the Windows program is further from the original than that for Linux
by the same compiler, and what differs is the same: [rounding](NATIVE.md#rounding).
