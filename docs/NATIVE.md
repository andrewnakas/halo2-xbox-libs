# The libraries on a PC of today

[The native builder](../native/build.py) adapts copies of the [library sources](#what-runs) for current compilers.
It supplies a small kernel, simulated chips, servers and gamepads.

## Four programs without the game

Start in the checkout root on 64-bit x86 Linux. You need Python 3.10 or later, clang, binutils and the C and C++ libraries.
On Ubuntu the compiler packages are `clang binutils g++`. No Python packages, 32-bit libraries or game files are needed.

Copy [the examples](examples) to a new folder. Stay in the checkout root. Each command builds and runs the copy beside
[run.py](examples/run.py). Edit the C++ file and repeat its command.

```
mkdir -p build/newcomer
cp docs/examples/*.cpp docs/examples/run.py build/newcomer/
python3 build/newcomer/run.py zlib < README.md > build/newcomer/packed.z
python3 build/newcomer/run.py zlib -d < build/newcomer/packed.z > build/newcomer/plain
cmp README.md build/newcomer/plain
python3 build/newcomer/run.py gamepads
python3 build/newcomer/run.py dsound > build/newcomer/tones.raw
python3 build/newcomer/run.py xnet
```

**Pack a file with zlib.** [file.cpp](examples/file.cpp) reads up to 1 MiB of plain data. It allows an extra 0.1% plus 12 bytes for packing.
`-d` unpacks the stream. A silent `cmp` means every byte came back. To [link it yourself](#what-to-type), use `-I native/zlib`
and include [one_call.h](../native/zlib/one_call.h) from any folder. The game's [two calls](#zlib) take extra arguments.

**Read a gamepad with XPP.** [program.cpp](examples/program.cpp) prints `A 200, left stick x -4000`. The first number is button pressure.
Build `gamepads` to get XPP with the simulated USB controller and kernel. The header gives the types. Declare the four game calls as shown.
`gamepad_press` supplies the input. `XInputGetState` reads the driver's latest report.
If you see `somebody waits who must not`, use `gamepads_wait_for` to open and close on a console thread.
Advance time after plugging in and again after pressing a button. [The report](NATIVE_SYSTEM.md#gamepads) gives the button order.

**Mix two tones with DirectSound.** [tune.cpp](examples/tune.cpp) loops two buffers at 400 and 600 Hz. Give each buffer its size in bytes
so the library allocates memory the chip can read. Set `g_chip.mixes` to 1 to produce samples.
Save `g_chip.frames` after startup. Every 10 ms, read the new frames from
the [circular buffer](../native/dsound/include/chip.h), starting one past the saved count.
The raw file holds one second of stereo sound at 48,000 Hz (192,000 bytes). Each pair of signed 16-bit samples is little-endian, left first.
If the program asks for `default.xbe`, use the command above. It sets `RETAIL_XBE` for this run to a temporary file of
[sample tables](../native/tests/sample_values.py). The [seven-second tune](NATIVE_SOUND.md#what-to-type) needs the game.

**Send a UDP datagram with XNet.** [more_programs.cpp](examples/more_programs.cpp) runs twice. The [socket helpers](../native/xnet/programs/programs.cpp)
give each console a fixed address. `first()` picks the sender. The second console receives the message on port 5000.
Expect `'hello' from port 5000`. The [console](../native/xnet/console/main.cpp) owns `main` and waits for binary orders on standard input.
The `cable` function in [run.py](examples/run.py) starts both copies and advances their shared clock. It selects the name in `g_more_programs`.
Keep the two file functions at the end or the linker will ask for `close_file` and `transfer_file`.
If the receiver reports 10060, it timed out. Let the sender finish address resolution before shutting down.

**Build your own program.** [run.py](examples/run.py) puts its builds under `build/native/examples`. For the last three programs it
passes a source file to the builder just as `--own` does. Keep its file name so it replaces the supplied source. A different name
adds a file and can give two definitions of `main`. The builder includes [message.h](../native/tests/message.h) in its search path
for `give_up` (report an error and exit) and `put_bytes` (write to standard output).
These commands build the gamepad program directly with the supplied kernel and linker script.

```
python3 native/build.py gamepads --for x86-64 --own=build/newcomer/program.cpp
build/native/x86-64-clang-own/gamepads
```

The [checks without the game](NATIVE_TESTS.md#without-the-game) build the copies in `docs/examples` with 64-bit clang and check their output.
Here is the command for just these four libraries and their examples.

```
python3 native/run_tests.py --without-the-game zlib gamepads dsound xnet --on x86-64-clang
```

## Comparing with the game

An emulator runs the original code from your `default.xbe`. The native library gets the same calls. The tests compare
results, files, packets, timing and chip commands. [NATIVE_TESTS.md](NATIVE_TESTS.md#what-was-compared) lists the omissions and rounding limits.
In the public sample the tests reached 4,683 of 5,057 functions and caught 487 faults planted one at a time.
The [current list](NATIVE_TESTS.md#what-no-run-reaches) puts 4,684 functions in scope. The suite registers 501 planted faults.

**Limits of the comparison**

- The sample missed 374 functions and about 66,000 of 923,000 bytes of code. Most missed functions construct game objects or handle C++ exceptions.
- The tests simulate chips and servers. They draw no pictures and use no real console or service.
- ARM tests use QEMU. Windows programs run under Wine.

The default build and `--show` run a 32-bit x86 trial. For comparisons, start here.

```
python3 -m venv build/python
. build/python/bin/activate                      # repeat in each new shell
pip install -r requirements.txt
python native/build.py zlib values               # two small libraries. It says where they are
export RETAIL_XBE=/path/to/default.xbe
build/native/x86-32-clang/executable_check       # checks the file layout
python native/run_tests.py zlib bink             # 895 cases beside the original, in a minute or two
python native/run_tests.py --faults zlib         # four mistakes and what finds each
```

**Follow one zlib case.** In [build.py](../native/build.py), `main` checks the target and calls `build`. The zlib row of `LIBRARIES`
selects the sources for `libzlib.a`. The test program [program.cpp](../native/zlib/program.cpp) reads requests from standard input.
[run_tests.py](../native/run_tests.py) builds the program it needs and sends those requests.

- Without the game, `python3 native/run_tests.py --without-the-game zlib --on x86-64-clang` prints one line.
  Follow `checks` in [without_the_game.py](../native/without_the_game.py) to `compression` in [own_answers.py](../native/tests/own_answers.py).
  Python unpacks the program's output and vice versa.
  [own_streams.py](../native/zlib/tests/own_streams.py) checks block formats, short buffers, errors and flushes.
- With the game, follow `packing` in [test_zlib.py](../native/zlib/tests/test_zlib.py). The emulator supplies the expected status,
  length, entire output buffer and allocation count. [beside.py](../native/tests/beside.py) compares each field.

Both sides of a device test use the same simulated hardware. It can hide a difference. The sound chip keeps only bits 0 and 3
of register 0x3ff10 before it logs a write.

## What you can do with them

- **Use a library in a program of your own.** One command builds it, and [a small program](#what-to-type) shows how to link it. You do not need the old
  compiler. Most libraries read their tables from [your own copy of the game](#what-comes-from-your-executable) when your program starts.
- **Run a program of your own** on the files, the threads, the clock and the network of your PC, as a title runs on the console:
  [NATIVE_PC.md](NATIVE_PC.md) says how, and has [a small program](NATIVE_PC.md#sound-and-network-together) to copy that uses the sound and the network
  library together.
- **Watch a library at work.** One command prints in words what a library says over the network, to a server, to a chip or to a gamepad.
- **See that it is right.** [NATIVE_TESTS.md](NATIVE_TESTS.md) shows what each test compares with the original.

| Page | For whom |
| --- | --- |
| this one | who wants to use a library elsewhere: what to type, [what runs where](#what-runs), [how it is built](#how-it-is-built), and for the smaller libraries what your program has to give |
| [NATIVE_PC.md](NATIVE_PC.md) | who writes a program of their own for a PC |
| [NATIVE_TITLE.md](NATIVE_TITLE.md) | who writes one that uses the graphics, the sound, the network and the online library together |
| [NATIVE_WINDOWS.md](NATIVE_WINDOWS.md) | who wants programs for Windows |
| [NATIVE_GAME.md](NATIVE_GAME.md) | who ports a game: which calls this one makes, how often and with which values, what the libraries make of them, and what goes wrong in a port that guesses |
| [NATIVE_SYSTEM.md](NATIVE_SYSTEM.md) | who ports a game: what it asks of the console in place of Windows, from files and threads to gamepads and voices |
| [NATIVE_GRAPHICS.md](NATIVE_GRAPHICS.md), [NATIVE_SOUND.md](NATIVE_SOUND.md), [NATIVE_NETWORK.md](NATIVE_NETWORK.md), [NATIVE_ONLINE.md](NATIVE_ONLINE.md) | who writes one of these layers anew, or something below it: what the library tells the chip, the cable or the servers, call by call |
| [NATIVE_64_BITS.md](NATIVE_64_BITS.md) | who brings one more library to 64 bits |
| [NATIVE_TESTS.md](NATIVE_TESTS.md) | who tests or changes a library here: how it is compared with the original, what each run shows, and what nothing has reached |
| [NATIVE_FAULTS.md](NATIVE_FAULTS.md) | who changes a library and relies on its tests: which mistakes they notice, and which not |

Who looks for a certain file finds the way to it [further down](#what-is-where-in-native).

## What runs

| Library | What it does | Functions in scope | On | Beside the original |
| --- | --- | --- | --- | --- |
| [zlib](#zlib) | packs and unpacks data | 51 of 51 | all | every byte equal |
| [libcmt](#libcmt-printing-reading-mathematics) | printing, reading, texts, sorting and mathematics of the C library | 321 of 395, with `crt` | all | every byte equal; on ARM the last places of the mathematics are not |
| [bink](#bink-films) | films: pictures and their sound | 285 of 286 | all | every byte of the pictures equal, the sound at most 1 of 65,536 steps off |
| [wmadec](#wmadec-music) | music | 136 of 136 | all | some samples differ by 2 steps with gcc and up to 5 with clang |
| [xvoice](#xvoice-voices), the codecs | pack voices and unpack them | 848 of 862, with `voice` | all | the same but for rounding, which can change what an encoder chooses |
| [initializers](#initializers-what-runs-before-the-game), a part | constants and tables that are calculated before the game runs | 309 of 497, including two in `other` | 64 | everything equal |
| [d3d8](NATIVE_GRAPHICS.md) | graphics: a made-up chip notes what it is told, and draws nothing | 225 of 226 | 64 | every word equal, but for the last digits of calculated floats |
| [dsound](NATIVE_SOUND.md) | buffers, streams and 3-D sound on a simulated chip with a small mixer | 484 of 492 | all | logged writes agree after [filtering](NATIVE_TESTS.md#dsound-sound). A few reverb values differ by one step with gcc |
| [xnet](NATIVE_NETWORK.md) | the network, from the chip up to the sockets: two consoles talk on a made-up cable | 442 of 444 | all | every packet equal, and its time |
| [xonline](NATIVE_ONLINE.md) | the online service: signing in, friends, matches, statistics, files, messages, teams, against made-up servers | 945 of 945 | all | every packet, result and file equal |
| [xapilib](NATIVE_SYSTEM.md) | what the game calls instead of Windows: files, threads, memory, time, settings, saved games | 210 of 213 | 32; on a PC's kernel all | everything equal |
| [libcmt](NATIVE_SYSTEM.md#the-c-library), the rest: `crt` | files and streams, the heap, the data of each thread, the start and the end of a program | counted with `libcmt` | 32; on a PC's kernel all | everything equal |
| [xpp](NATIVE_SYSTEM.md#gamepads) | gamepads, memory units and headsets on USB | 256 of 263 | 64 | equal after [filtering the 64-bit logs](NATIVE_64_BITS.md#one-idea) |
| [xvoice](NATIVE_SYSTEM.md#voices), the `voice` engine | carries voices between headsets and the network, records mail | counted with the codecs | 64 | equal after the same filtering as USB and removal of allocation sizes |
| [other](NATIVE_SYSTEM.md#the-heap-for-the-network-code-and-the-cable) | a heap for the game's network code | 147 of 213 | 32; on a PC's kernel all | everything equal |
| [xonlines](NATIVE_SYSTEM.md#the-heap-for-the-network-code-and-the-cable) | the state of the network cable; files with signatures | 19 of 19 | 32; on a PC's kernel all | everything equal |

- **Functions in scope** counts the entries outside the exclusion list. Use `python native/run_tests.py --reach` to measure coverage
  and check the [exclusions](NATIVE_TESTS.md#what-no-run-reaches). The native library gets the same calls.
- **On** lists Linux targets. Every row runs on 32-bit x86 with clang and gcc. *all* adds 64-bit x86 and both ARM sizes with clang.
  *64* adds the same targets, but 32-bit ARM runs only [on request](NATIVE_TESTS.md#builds-that-only-run-if-asked).
  *32* needs 32-bit x86 for the standalone comparison. The [PC kernel](NATIVE_PC.md#with-64-bits-and-for-an-arm) also runs those libraries on
  the other targets. The builder offers gcc only on x86. See also [Windows](NATIVE_WINDOWS.md) and [64-bit addresses](#with-64-bits).
- All targets are little-endian. [values.c](../native/values/values.c) rejects other byte orders at compile time.
- **Beside the original**: [NATIVE_TESTS.md](NATIVE_TESTS.md#what-was-compared) says what was compared for each library, and what was not.

[src/imports](../src/imports) contains only kernel jumps and has no native target. No tests ran on a Mac.

## What comes from your executable

Some libraries declare tables whose values are in the game. At startup the program reads those values from your `default.xbe` and closes it.
Set `RETAIL_XBE` to the path of that file. The table applies to programs you run directly. The [two tones](#four-programs-without-the-game) and
[selected tests](NATIVE_TESTS.md#without-the-game) use sample tables.

| When it runs, it needs the executable | It does without |
| --- | --- |
| bink, wmadec, xvoice and voice, d3d8, dsound, xonline, crt; xapilib for the names of drives and folders, and with it other and xonlines; of libcmt what prints, reads and calculates; the title, and [a program on the kernel for a PC](NATIVE_PC.md) | zlib, xnet, xpp, initializers; of libcmt the functions for strings and `qsort` |

If the library needs these tables, load them before its first call.

```cpp
extern "C" const char *values_read(const char *path);         // native/values/values.h

const char *wrong = values_read("/path/to/default.xbe");      // 0 for the path: RETAIL_XBE says where it is
if (wrong)
	puts(wrong);                                              // a sentence that tells the user what to do, such as that the path is that of a folder
```

`python native/build.py values` builds `executable_check`. It checks the header, six section starts and whether the file reaches the end of each
section. Other files can pass. To verify the edition, compare the file's SHA-256 with the one in the [README](../README.md).
`values_read` also reads the tables your program requests. On failure `values_read_or_end()` prints the message and exits with 2.

- **What is read** stands in `native/<library>/from_executable.c` or `from_executable.cpp`: the name of each variable, how many numbers it has, of which kind, and at which
  address. [values.h](../native/values/values.h) explains the form.
- **What is calculated** stands in `native/<library>/variables.c`: windows, sines, masks and the classes of characters follow from a formula, and come out as in
  the original to the last bit. Beside them stand the variables that begin empty, the tables of functions, and numbers of public standards, such as those of UTF-8.
- **Test settings** include [network timeouts and retries](../native/xnet/include/start_parameters.h), the gamepad polling interval
  and [gamepad and headset identifiers](../native/xpp/variables.cpp). The tests pass the same values to the original.
- **What nobody gets** are keys, the start values of ciphers, a secret number of the C library, and the programs of the two processors in the sound chip. The sources
  leave these out on purpose, and no list has them. Where a library asks for one, the made-up consoles have something else in its place.

The `values` runs in individual libraries check their tables against the original. To test the reader alone with invented files, run
`python3 native/run_tests.py --without-the-game values`. For 64-bit x86 with clang alone, add `--on x86-64-clang`.

## What to type

To start with a working program, [copy one of the four examples](#four-programs-without-the-game).
To link zlib directly, build the archive first.

On Linux the builder takes Python 3.9 or later and clang or gcc. The builds here used clang 18.1.3 and gcc 13.3. Set `CLANG` or `GCC` to use another version.
Building needs no game file. [This table](#what-comes-from-your-executable) says when you need one to run a program.

```
python3 native/build.py zlib --for x86-64
```

Other targets include `arm32`, `arm64`, `x86-64-windows` and `x86-32-windows`. Without `--for`, both `python3 native/build.py zlib` and
`python3 native/build.py xnet --with gcc` target 32-bit x86. Install `g++-multilib` on Debian or Ubuntu for 32-bit support.
Even the 64-bit XPP test build links a 32-bit program to read its record layouts. It never runs that program.
The [gamepad example](#four-programs-without-the-game) skips that build.

Link your program with `libzlib.a`. The `zlib` beside it is a test driver. The printed paths can omit dependencies. Follow `needs` in
[build.py](../native/build.py) and link each archive before the ones it needs. For example, `dsound` needs `bink`, which needs `values`.

This program packs a string and checks that it gets every byte back, including the final zero. Keep the original size for the output buffer.

```cpp
// build/hello.cpp
#include <stdio.h>
#include <string.h>
#include "../native/zlib/one_call.h"

int main()
{
	const char text[] = "Again and again and again and again and again.";
	Bytef packed[100], plain[sizeof text];
	uLongf size = sizeof packed, got = sizeof plain;

	if (compress2(packed, &size, (const Bytef *)text, sizeof text, 9, 0, 0, 0) != Z_OK)
		return 1;
	if (uncompress(plain, &got, packed, size, 0, 0, 0) != Z_OK)
		return 2;
	if (got != sizeof text || memcmp(plain, text, sizeof text))
		return 3;
	printf("%zu -> %lu -> %lu bytes\n", sizeof text, size, got);
	return 0;
}
```

Link and run the 64-bit example.

```
clang -m64 build/hello.cpp build/native/x86-64-clang/libzlib.a -o build/hello
build/hello                                      # 47 -> 23 -> 47 bytes
```

For the default build, link with `clang -m32 build/hello.cpp build/native/x86-32-clang/libzlib.a -o build/hello`.

A program that also reads headers of `include/` takes the copies that `build.py` has made for the compilers of today, and what these compilers do not
know by themselves: `-fshort-wchar -fms-extensions -include native/port.h -I build/native/sources/<library>/include`, and `-malign-double` for the
libraries that [the table of options](#how-it-is-built) names. [The voices](#xvoice-voices) have such a program. A library that calculates needs `-lm` at the
end of the command. For programs that need a simulated chip, [use the supplied console](#four-programs-without-the-game).

With 32-bit x86 support you can also [watch the network](NATIVE_NETWORK.md) packet by packet without the game.

```
python3 native/run_tests.py --show lease        # how a console gets its address
python3 native/run_tests.py --show stream        # two consoles on a simulated cable
```

Those of the other libraries need the executable, the packages of Python in requirements.txt, and `lld`. These show how a gamepad is
found, and word by word, what the graphics chip is told for one triangle. [The page on the title](NATIVE_TITLE.md) shows four libraries at once:

```
python native/run_tests.py --show one_pad
python native/run_tests.py --show triangle
```

`--show` needs the exact name of one run. Once the tests load and the 32-bit clang trial passes, `python native/run_tests.py --show xnet`
lists the choices in an error message and exits with 1.

## What is where in native/

| You look for | Go to |
| --- | --- |
| what a library takes from your executable | `native/<library>/from_executable.c` or `.cpp`; [native/values](../native/values/values.h) reads it |
| how a library is built | its row in `LIBRARIES` of [build.py](../native/build.py); `class Library` in front of them says what each word of a row means |
| how a library is compared, and how to add a run | [NATIVE_TESTS.md](NATIVE_TESTS.md#a-run-of-your-own) |
| whether anybody would notice a mistake of yours | [NATIVE_FAULTS.md](NATIVE_FAULTS.md) |
| a program that calls a library as a game does | `program.c`, `program.cpp` or `programs/` in `native/<library>/` |
| what a port has to write | `native/<library>/console` for one library. `build.py dsound --own=my/chip.c` builds with your file in the place of the one there that has its name. The functions of the kernel stand in a list in [kernel.cpp](../native/system/console/kernel.cpp) of `native/system` |
| the console on which whole programs run | [native/console](../native/console/kernel.h). There is [another one](NATIVE_TESTS.md#two-made-up-consoles) for tests alone |
| the kernel on the PC's own files, threads and clock | [native/pc](../native/pc/parts.h) |
| a small program on it, to copy | [native/pc/duet](../native/pc/duet/duet.h) |
| the program that uses four libraries at once | [native/title](../native/title/programs/title.h) |
| what stands for assembly, and for a header of the console | [native/instead](../native/instead/README.md), [native/include](../native/include), and the folders with these names in `native/<library>` |
| how a library comes to 64 bits | [NATIVE_64_BITS.md](NATIVE_64_BITS.md): [addresses.py](../native/addresses.py) lists the places in its sources, and [layouts.py](../native/layouts.py) asks the compiler where the members of a record lie |

Where a row leads to a header, its first lines say what each of the files beside it is for.

## How it is built

`native/build.py` adapts copies in `build/native/sources`. For example, `prepare` rewrites method pointers and adds `chip_wait()` to empty sound
loops. The retail build uses the original sources.

- Functions that are assembly as a whole come from [in_c](IN_C.md). For other assembly the folders `instead` have C;
  [their page](../native/instead/README.md) explains the form of these files.
- The compiler reads [native/port.h](../native/port.h) first except for sources in `in_c/`. It defines old compiler keywords.
  `__try` catches nothing, so `__except` never runs. It maps `memcpy` to `memmove` because some copies overlap. zlib keeps the host memory functions.
- What only one library needs is in its own folder, `native/<library>/`. The folders and files there have the same names for all libraries:

| In `native/<library>/` | What it is |
| --- | --- |
| `include/`, `instead/` | headers in place of those of the console or of the old compiler; C in place of assembly |
| `variables.c`, `from_executable.c` | the variables that the sources only declare: what begins empty or is calculated, and what [your executable](#what-comes-from-your-executable) has |
| other `.c` and `.cpp` files, such as `rest.cpp` | what no source gives: they are built into the library |
| `alone/`, only of libcmt | what it asks of `crt`, for a program without that: an [archive of its own](#libcmt-printing-reading-mathematics) |
| `console/` | what the library needs of the console besides the kernel: the chip, the disk, the settings, functions of other libraries. This is what a port replaces |
| `program.c`, `program.cpp` or `programs/` | examples of the calls a game makes. For sound start with `tune.cpp`. For graphics see [device_runs.py](../native/d3d8/tests/device_runs.py) |
| files that begin with `program_` | belong to that program: `program_calls.cpp` lists the functions that a test calls by themselves |
| `tests/` | what `run_tests.py` runs |

A file whose name ends in `_on_linux` or `_on_windows` is only built for that system.

If you build a library in your own way, take these options along. Without them the code is wrong, not only slower:

| Option | Why |
| --- | --- |
| `-fshort-wchar` | a wide character has 16 bits |
| `-std=gnu99` (zlib) | its functions are written in the oldest form of C, which the newest one does not have any more. All other sources go through with C23 and C++23, too |
| `-fsigned-char` | `char` has a sign; on ARM it would have none |
| `-fno-strict-aliasing` | the same memory is read as more than one type, such as a float and a number |
| `-fwrapv` | numbers with a sign start over when they grow too large |
| `-fno-delete-null-pointer-checks` | `if (this == 0)` is a real question: many functions of the network ask so whether it is started, and crash without this |
| `-fno-lifetime-dse` (gcc) | the network's `operator new` gives memory full of zeros, and the constructor counts on them; for gcc a new object has no value before its constructor |
| `-malign-double` (dsound, xnet, and all with *32* or *64* in the table above) | the old compiler puts numbers of 64 bits at multiples of 8, these two on Linux with 32 bits at multiples of 4; `CHECK_SIZE` finds the records that change |
| `-U_FORTIFY_SOURCE` | some records end with an array of one element that stands for any number. With this macro, which some Linux systems set by themselves, the program stops when a function writes behind the first |
| `-ffp-contract=off` | no multiplication and addition in one step, which leaves out a rounding |
| `-fmax-type-align=1` (clang) | on ARM numbers may stand at any address |
| `-fc++-abi=itanium` (clang, for an ARM with 32 bits) | in front of an array of objects with a destructor stands only its length. The rules of this processor want the size of an object there as well, and then each object lies further back than on the console |
| `-ffp-eval-method=double` (clang), `-mfpmath=387 -fno-tree-pre -fno-tree-vectorize` (gcc) | for `src/`, not for `in_c/`: expressions keep 53 bits, see [Rounding](#rounding). In a loop that works on several numbers at once gcc keeps only 24, and with `-O3` the speech codec then has other voices |

Where `long` has 64 bits, `port.h` maps it to a 32-bit `int`. zlib sets `k_long_as_it_is` to keep the host type.
On an x86 every thread that calculates calls `round_as_the_console` of
[rounding.h](../native/include/rounding.h) first: it tells the coprocessor how many bits a result has. For gcc these are 53, and for clang all 64, because
clang only takes it for the mathematics of the C library.

Two rules of the compilers of today are not those of the old one, and no option changes them. The copies of the sources have something else there:

- An array of objects with a destructor has its length in front. The old compiler takes 4 bytes for it, clang and gcc 8 if the objects hold numbers of
  64 bits.
- A base class without members takes no room. The old compiler gives it a byte, and what comes after it lies further back.

## zlib

The build includes the parts of [zlib](../src/zlib/README.md) in the game. Use [one_call.h](../native/zlib/one_call.h) in place of zlib.h.
The [wrappers](../src/zlib/one_call.cpp) take three extra arguments for
allocation, release and their context. Pass three zeros for `calloc` and `free`.

For each call keep the input length and output capacity within `UINT_MAX` bytes. Both become `uInt` even where `uLongf` has 64 bits.
Each length passed by address starts as a capacity. On success `compress2` writes the packed size there, and `uncompress` writes the
unpacked size. The [example](#what-to-type) passes only the packed bytes to `uncompress`.

## bink: films

**Built:** all of [src/bink](../src/bink/README.md) but `sound_output.c`, which plays through the sound library of the console and is
[built with that one](NATIVE_SOUND.md).

**A port gives**, see [program.c](../native/bink/program.c):

- the file: `CreateFileA`, `ReadFile`, `SetFilePointer`, `CloseHandle`; or the film is in memory, with four bytes after it that can be read;
- the clock: `QueryPerformanceFrequency`, `QueryPerformanceCounter`, `GetTickCount`; and `read_time_stamp`, any fast counter, with which the player
  finds out which of two ways to convert is faster;
- a place for the sound: a function for `movie_set_sound_system`, which gives one that fills in the functions and a few numbers of an `s_track`, as
  `output_open` does there. `sound_output_system`, which the player takes otherwise, may return 0, or comes from `libdsound.a`;
- threads, mutexes and events, but only for the two helper threads. None is made if the output sets `no_feeder`, and the film is in memory or opened
  with `k_movie_no_reader`.

Or the [kernel for a PC](NATIVE_PC.md) gives all of it, with a clock that runs, and the film has its sound. This program writes the first picture of a film
into a file:

```cpp
// my/film.cpp
#include <stdio.h>
#include "pc.h"
#include "bink_lib.h"
#include "title_memory.h"

extern "C"
{
	void movie_set_memory_functions(allocate_block allocate, free_block release);
	s_movie *movie_open(const char *name, u32 flags);
	s32 movie_decode_frame(s_movie *movie);
	s32 movie_copy(s_movie *movie, u8 *to, s32 pitch, u32 to_height, u32 x, u32 y, u32 flags);
}

s_own_title g_own_title = { 0x12340002, "Film" };              // names the folders of your drives T: and U:

// The sound chip reads the sound of the film where the player has put it, and it only sees memory of this kind.
static void *take(u32 size) { return XMemAlloc(size, k_attribute_physical); }
static void give_back(void *block) { XMemFree(block, k_attribute_physical); }

int title_main(int, char **, char **)
{
	movie_set_memory_functions(take, give_back);
	s_movie *movie = movie_open("D:\\film.bik", 0);
	FILE *file = fopen("build/film.ppm", "wb");                    // a form that most image programs open
	if (movie == 0 || file == 0)
	{
		puts("D:\\film.bik is no film, or build/film.ppm cannot be written");
		program_ends(1);
	}

	const u32 count = movie->width * movie->height;
	u8 *pixels = new u8[count * 4];                                // blue, green, red, and a byte that is not used
	movie_decode_frame(movie);                                     // the picture, and its sound
	movie_copy(movie, pixels, movie->width * 4, movie->height, 0, 0, k_surface_32 | k_movie_copy_all);
	fprintf(file, "P6 %d %d 255\n", (int)movie->width, (int)movie->height);
	for (u32 i = 0; i < count * 4; i += 4)
		fprintf(file, "%c%c%c", pixels[i + 2], pixels[i + 1], pixels[i]);
	fclose(file);
	program_ends(0);
	return 0;
}
```

```
export RETAIL_XBE=/path/to/default.xbe
python native/build.py pc --own=my/film.cpp
mkdir -p build/drives/cdrom0 && cp /path/to/a/film.bik build/drives/cdrom0/film.bik          # the folder is the drive D:
build/native/x86-32-clang-own/pc build/drives                                                # writes build/film.ppm
```

To go on, a program calls `movie_next_frame`, waits with `Sleep(1)` as long as `movie_wait` returns 1, and begins again with `movie_decode_frame`, until it
has shown `movie->frame_count` pictures; `movie_close` ends the film. [The page of the library](../src/bink/README.md) says what happens meanwhile. No
test repeats this. By hand three films were tried: their first pictures are the same in eight builds, and three seconds of each keep the time on an x86, but not
in the emulator for an ARM, which is too slow.

## wmadec: music

The build includes [src/wmadec](../src/wmadec/README.md) and two functions from [audio_decoder.c](../src/dsound/audio_decoder.c).
Follow the [test driver](../native/wmadec/program.cpp) to
`WmaCreateInMemoryDecoderEx` in [audio_file.cpp](../src/wmadec/audio_file.cpp). The read callback sets the output pointer
even at the end of the file and returns the number of bytes available.

A port also supplies `XMemAlloc`, `XMemFree`, `RtlInitializeCriticalSection`, `RtlEnterCriticalSection`, `RtlLeaveCriticalSection`
and `SwitchToThread`. Only the tests change an open decoder to use disk files and events.

## xvoice: voices

**Built:** the chat codec and the speech codec of [src/xvoice](../src/xvoice/README.md). The engine around them is a library of its own here, `voice`,
because it needs the headset, the sound chip and timers of the console: [NATIVE_SYSTEM.md](NATIVE_SYSTEM.md#voices). For the codecs alone call
`chat_encoder_create`, `chat_codec_encode_16khz`, `chat_decoder_create`, `chat_codec_decode`, and for the other codec the functions
`speech_encoder_...` and `speech_decoder_...`, as [program.c](../native/xvoice/program.c) does.

**A port gives** memory: `XMemAlloc` and `XMemFree`. This program sends 20 ms of a tone through the chat codec:

```c
// build/voice.c
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "chat_codec.h"

void values_read_or_end(void);                    // reads the tables of the codec from your executable
void *XMemAlloc(unsigned long size, unsigned long attributes) { (void)attributes; return malloc(size); }
void XMemFree(void *block, unsigned long attributes) { (void)attributes; free(block); }

int main(void)
{
	s_chat_codec *encoder, *decoder;
	s_voice_effect_block effect = { 0 };          // no disguise
	short said[320], heard[160];                  // 20 ms, with 16,000 samples a second, and with 8,000
	byte packet[9] = { 0 };                       // 8 bytes. The decoder takes them for a ring, in which one byte has to stay free
	s_chat_codec_io in = { said, 320, packet, 8 }, out = { heard, 0, packet, 9, 0, 0, 0, 8 };
	int i, error;

	for (i = 0; i < 320; i++)
		said[i] = (short)(8000 * sin(i * 0.08));
	values_read_or_end();
	error = chat_encoder_create(&encoder, 1) || chat_decoder_create(&decoder, 0) || chat_codec_encode_16khz(encoder, &in, &effect)
		|| chat_codec_decode(decoder, &out, 0);
	printf("%d: %d bytes became 8, and %d samples again\n", error, (int)sizeof(said), (int)out.sample_count);
	return error;
}
```

```
python native/build.py xvoice
clang -m32 -fshort-wchar -fms-extensions -include native/port.h -I build/native/sources/xvoice/include build/voice.c \
      build/native/x86-32-clang/libxvoice.a build/native/x86-32-clang/libvalues.a -lm -o build/voice
export RETAIL_XBE=/path/to/default.xbe
build/voice                                      # 0: 640 bytes became 8, and 160 samples again
```

## libcmt: printing, reading, mathematics

**Built:** of [src/libcmt](../src/libcmt/README.md) the `printf` family for bytes and wide characters, `fscanf`, `atoi` and its relatives, the
conversions between numbers and texts behind them, the functions for strings, `qsort`, and `sinh`, `cosh`, `tanh`, `exp`, `asin`, `acos`, `pow`,
`fmod`, `ceil` and `floor`. What needs the system is a library of its own, `crt`: files and streams, `malloc`, `rand`, `time`, `atexit`, the data of
each thread. It stands on `xapilib`, see [NATIVE_SYSTEM.md](NATIVE_SYSTEM.md#the-c-library). The machinery of exceptions is in neither: a compiler has
its own. Your program has a C library already; these are for texts and numbers that shall be those of the console, such as `1.4142e+000` with three
digits in the exponent. Their names begin with `crt_`, as [crt_names.h](../native/libcmt/include/crt_names.h) lists them: `_snprintf` is
`crt_snprintf` here.

```cpp
// build/power.cpp
#include <stdio.h>
extern "C" int crt_sprintf(char *text, const char *format, ...);
extern "C" double crt_pow(double x, double y);
extern "C" void values_read_or_end(void);         // reads the tables of the library from your executable
void install_float_conversions();                 // once, before the first floating point number is printed or read

int main()
{
	char text[100];

	values_read_or_end();
	install_float_conversions();
	crt_sprintf(text, "%.4e and %I64d", crt_pow(2.0, 0.5), 1234567890123LL);
	return puts(text) < 0;                        // 1.4142e+000 and 1234567890123
}
```

```
python native/build.py libcmt
clang -m32 build/power.cpp build/native/x86-32-clang/liblibcmt.a build/native/x86-32-clang/libvalues.a \
      build/native/x86-32-clang/liblibcmt_alone.a -lm -o build/power
export RETAIL_XBE=/path/to/default.xbe
build/power
```

And for [Windows](NATIVE_WINDOWS.md):

```
python native/build.py libcmt --for x86-64-windows
clang --target=x86_64-w64-mingw32 -static build/power.cpp build/native/x86-64-windows-clang/liblibcmt.a \
      build/native/x86-64-windows-clang/libvalues.a build/native/x86-64-windows-clang/liblibcmt_alone.a -o build/power.exe
wine build/power.exe
```

**A port gives** your executable, but for the functions for strings and sorting. What the library asks of `crt` is in the second archive, `liblibcmt_alone.a`,
for a program that has no `crt`: `_errno`, and [empty functions](../native/libcmt/alone/without_files.cpp) for files and locks. So a stream is always a text
in memory. This archive has to be the last one: the linker takes from it only what nobody else has. `install_float_conversions` has to run once before the
first floating point number. An error of the mathematics is in `*_errno()`, not in the `errno` of the host; on Windows that name is `*crt_errno()`.

## initializers: what runs before the game

The native build uses five [initializer files](../src/initializers/README.md). Their 307 functions calculate constants, angles,
masks and tables. The `other` library builds `library_objects.cpp` for its own classes. The game compiler supplies the remaining
game objects and physics records in a port.

Supply the destination variables and the game variables read by 81 functions. Most of these use a behavior number to build a mask
([behavior_masks.cpp](../src/initializers/behavior_masks.cpp)). Call the functions before the game starts, in the original order.
[test_initializers.py](../native/initializers/tests/test_initializers.py) reads that order and the game variables from your executable.

## Rounding

The original calculates on the coprocessor of the x86, which rounds each step to 53 bits, the digits of a `double`, also where the source says
`float`. Now and then it writes a number to memory, and there it gets the 24 bits of a `float`. When that happens the old compiler decided, and no
option makes another compiler decide the same. With `-ffp-eval-method=double` clang keeps 53 bits inside of an expression and rounds what goes into a
variable. gcc uses the coprocessor itself, also for variables, and comes closer. Even with clang the [C library math results](NATIVE_TESTS.md#libcmt-printing-reading-mathematics) can differ between x86 and ARM.

## With 64 bits

[NATIVE_64_BITS.md](NATIVE_64_BITS.md) says how the libraries came to run with 64 bits, what that asks of a port, and how to bring the next one there. These
places of the others keep an address in 32 bits:

| Place | What happens |
| --- | --- |
| `asf_read_stream_properties` in [asf_header.c](../src/wmadec/asf_header.c) | nothing uses the number, so it does no harm |
| `%p` in [print_format.cpp](../src/libcmt/print_format.cpp), [print_format_wide.cpp](../src/libcmt/print_format_wide.cpp) and [scan_format.cpp](../src/libcmt/scan_format.cpp) | prints and stores the lower half of an address. A port has to change it |

Records with pointers are longer with 64 bits. In the libraries that [NATIVE_64_BITS.md](NATIVE_64_BITS.md) names the compiler stops at each record that is
longer and must not be. In the others their sizes are only checked with 32.
