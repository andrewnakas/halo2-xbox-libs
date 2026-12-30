# The libraries on a PC of today

Clang and gcc build these libraries of the console from the sources in `src/`, for Linux on an x86 or an ARM and for Windows, with 32 and with 64 bits. What
you can do with them today:

- **Use a library in a program of your own.** One command builds it, and [a small program](#what-to-type) shows how to link it. You need neither the game nor
  the old compiler.
- **Run a program of your own** on the files, the threads, the clock and the network of your PC, as a title runs on the console:
  [NATIVE_PC.md](NATIVE_PC.md).
- **Watch a library at work.** One command prints in words what a library says over the network or to the kernel. For the kernel you need the executable of
  the game.
- **See that it is right.** With the executable the tests run each library beside the original, and compare all that comes out.

There is no picture, no sound device and no real gamepad or headset: what a library needs of these is made up. No library has talked to a real console. The
other libraries of the game, and the missing parts of some of these, need tables that `src/` only declares;
[NATIVE_SYSTEM.md](NATIVE_SYSTEM.md#what-runs-and-what-does-not) says which.

| Page | For whom |
| --- | --- |
| this one | who wants to use a library elsewhere: what to type, [what runs where](#what-runs), and [how it is built](#how-it-is-built) |
| [NATIVE_PC.md](NATIVE_PC.md) | who writes a program of their own for a PC |
| [NATIVE_WINDOWS.md](NATIVE_WINDOWS.md) | who wants programs for Windows |
| [NATIVE_GAME.md](NATIVE_GAME.md) | who ports a game: which calls this one makes, how often and with which values, what the libraries make of them, and what goes wrong in a port that guesses |
| [NATIVE_SYSTEM.md](NATIVE_SYSTEM.md) | who ports a game: what it asks of the console in place of Windows, and what each library needs for that |
| [NATIVE_NETWORK.md](NATIVE_NETWORK.md) | who writes the network anew, or a driver below it: what goes over the cable |
| [NATIVE_64_BITS.md](NATIVE_64_BITS.md) | who brings one more library to 64 bits |

Who looks for a certain file finds the way to it [further down](#what-is-where-in-native).

## What runs

| Library | What it does | What it takes to run it | Functions that run | On |
| --- | --- | --- | --- | --- |
| [zlib](#zlib) | packs and unpacks data | nothing | 48 of 51 | all |
| [xnet](NATIVE_NETWORK.md) | the network, from the chip up to the sockets: two consoles talk on a made-up cable | a clock, random numbers, a few functions of the kernel, and the network chip or a cable of your own | 433 of 444 | all |
| [xapilib](NATIVE_SYSTEM.md), a part | what the game calls instead of Windows: files, threads, memory, time, settings | the kernel | 144 of 213 | 32; on a PC's kernel all |
| [libcmt](NATIVE_SYSTEM.md#strings-and-sorting), a part | strings and sorting of the C library | nothing | 42 of 395 | all |
| [xpp](NATIVE_SYSTEM.md#gamepads) | USB: gamepads, memory units, headsets | a USB chip, the kernel | 256 of 263 | 64 |
| [xvoice](NATIVE_SYSTEM.md#voices), the engine: `voice` | carries voices between headsets and the network, records mail | xpp, codecs, a sound library, the kernel | 302 of 862 | 64 |
| [other](NATIVE_SYSTEM.md#the-heap-for-the-network-code-and-the-cable) | a heap for the game's network code | xapilib, or another source of memory and semaphores | 134 of 213; 44 of the others clean up after an exception | 32; on a PC's kernel all |
| [xonline](NATIVE_SYSTEM.md#downloads), a part | unpacks downloads | nothing | 25 of 945 | all |
| [xonlines](NATIVE_SYSTEM.md#downloads) | files with signatures, the state of the network cable | xapilib, digests, the network chip | 19 of 19 | 32; on a PC's kernel all |
| [initializers](NATIVE_SYSTEM.md#what-runs-and-what-does-not), a part | constants and tables that are calculated before the game runs | the game's variables | 307 of 497: all that calculate | 64 |

- **Functions that run**: how many functions of the library the original has gone through while all tests went on, of all that it has. `python
  native/run_tests.py --reach` counts them, and names the others. The native library runs the same rows of calls.
- **On**: every library runs on x86 with 32 bits, built by clang and by gcc. *all* runs besides on x86 with 64 bits and on ARM with 32 and with 64, built by
  clang; *64* on the same but for the ARM with 32, where these run [if asked](#builds-that-only-run-if-asked). *32; on a PC's kernel all* are those
  whose test beside the original needs 32 bits; on the [kernel for a PC](NATIVE_PC.md#with-64-bits-and-for-an-arm) they run everywhere. [With 64
  bits](#with-64-bits) says more. All this is Linux; which of them run on Windows says [a page of its own](NATIVE_WINDOWS.md).

Everything is equal: each byte, and in the network each packet with its time.

Nothing was tried on a Mac, on an ARM outside of the emulator qemu, or on a Windows itself: the programs for Windows ran on Linux under Wine.

## What to type

You need Linux with Python 3.9 and clang or gcc; 18.1.3 and 13.3 were used, and `CLANG` and `GCC` can name others. For x86 with 32 bits, which stands
for the console, the compilers need their 32-bit part: on Debian or Ubuntu that is `gcc-multilib` and `g++-multilib`. The executable of the game and
the old compiler are not needed to build a library:

```
python native/build.py zlib                      # with clang, for x86 with 32 bits
python native/build.py xnet --with gcc
python native/build.py zlib --for x86-64         # or arm32, arm64, x86-64-windows, x86-32-windows
```

Each call says where the result is: `build/native/x86-32-clang/libzlib.a` is the library for your own program, and `zlib` beside it a small program
that the tests run. This one packs a text:

```cpp
// build/hello.cpp
#include <stdio.h>
#include "../native/zlib/one_call.h"

int main()
{
	const char text[] = "Again and again and again and again and again.";
	Bytef packed[100];
	uLongf size = sizeof(packed);                    // the room, then the length of the result
	int result = compress2(packed, &size, (const Bytef *)text, sizeof(text), 9, 0, 0, 0);

	printf("%d: %d bytes became %d\n", result, (int)sizeof(text), (int)size);
	return result;
}
```

```
clang -m32 build/hello.cpp build/native/x86-32-clang/libzlib.a -o build/hello
build/hello                                      # 0: 47 bytes became 23
```

And this shows, packet by packet, how a console is lent an address. [NATIVE_NETWORK.md](NATIVE_NETWORK.md) names more such runs:

```
python native/run_tests.py --show lease
```

Those of the other libraries, and the comparison, need the executable of the game, as `./xl` does, two packages of Python, `pip install -r
requirements.txt`, and for all libraries that run on a made-up console `lld-link` and `nm`. Then these show, call by call, how a file is made and read, and
how a gamepad is found:

```
export RETAIL_XBE=/path/to/default.xbe
python native/run_tests.py --show files
python native/run_tests.py --show one_pad
```

And this is the comparison:

```
python native/run_tests.py                       # all, in about two minutes, with building; for Windows, too, if Wine is there
python native/run_tests.py zlib secure           # one library, and the runs of the network with this word in their names. Several such
                                                 # calls can run side by side
python native/run_tests.py zlib --on x86-32-gcc  # one build
python native/run_tests.py --faults zlib         # puts faults into copies of the library, one after the other, and says which tests find each
python native/run_tests.py --reach zlib          # says which functions of the original have run meanwhile
```

The original's code is read in place from your executable and runs in the emulator Unicorn; the native library runs as a program of its own. For the
ARM builds the tests need clang with `lld`, `qemu-user`, and the C libraries for ARM (`libc6-dev-armhf-cross`, `libc6-dev-arm64-cross`,
`libgcc-13-dev-armhf-cross`, `libgcc-13-dev-arm64-cross`). A build that your PC cannot make is NOT RUN, with the reason. [Windows](NATIVE_WINDOWS.md) needs
clang, MinGW and Wine; without them one sentence for 64 bits and one for 32 say so, and the rest goes on. The tests end with 1 if a result differs, or if
the original or one of the two builds for x86 with 32 bits was not run.

### Builds that only run if asked

These find faults of other kinds than the usual builds, and take longer:

| Type behind `python native/run_tests.py` | What it is | What runs |
| --- | --- | --- |
| `--on x86-64-gcc` | gcc with 64 bits. It gives other code than clang, and is as strict about types | all libraries that run with 64 bits |
| `--on x86-64-windows-gcc` | the gcc of MinGW, for Windows with 64 bits | all that clang builds for it |
| `initializers xpp voice --on arm32-clang` | an ARM with 32 bits. The addresses of the console go beyond 3 gigabytes, so it takes the emulator or a Linux with 64 bits | the constants, USB and the voice engine |
| `--option=-O0` and `--option=-O3` | without optimization and with the most of it: whoever counts on what a compiler does by chance shows here | all, with 32 and with 64 bits. One number is another with `-O0` and gcc for 32 bits: the voice engine makes a headphone louder or softer by 1 of 8,388,607 steps, because gcc rounds a `float` there that the original does not |
| `--on x86-64-clang --option=-fsanitize=undefined --option=-fno-sanitize=alignment,function,nonnull-attribute` | clang looks at each calculation. The last option leaves out what the sources do on purpose and the [options](#how-it-is-built) allow | all libraries that run with 64 bits; with `--on x86-32-clang` all. It names only methods that are called without an object, which ask for that themselves or need none, and one sum in the USB library that leaves its block of memory on the way and ends in it, as in the original |
| `--on x86-64-clang --option=-fsanitize=address` | clang looks at each access to memory | the same: nothing found. `pc_runs`, `xpp` and `voice` need `--option=-mllvm --option=-asan-globals=0` besides, because a list that the linker puts together is many variables for this check |

The last two say at the end what they have found. The address sanitizer gives a place as a number, for which `addr2line -e` with the name of the program tells
the line. It sees variables and the stack, and not whether a library stays inside of a block that the console has given it: for that the consoles have
[guards](../native/console/memory.cpp) of their own.

## What is where in native/

| You look for | Go to |
| --- | --- |
| how a library is built | its row in `LIBRARIES` of [build.py](../native/build.py); `class Library` in front of them says what each word of a row means |
| how a library is compared | `test_<library>.py` in `native/<library>/tests`. [run_tests.py](../native/run_tests.py) runs it, and what several tests need is in [native/tests](../native/tests/beside.py) |
| a program that calls a library as a game does | `native/<library>/program.c`, or the folder `programs` there |
| what a port has to write | `native/<library>/console` for one library. The functions of the kernel stand in a list in [kernel.cpp](../native/system/console/kernel.cpp) of `native/system` |
| the console on which whole programs run | [native/console](../native/console/kernel.h) |
| the console that compares each step | [native/system](../native/system/console/console.h), and the side of the test in [runs.py](../native/system/tests/runs.py) there |
| the kernel on the PC's own files, threads and clock | [native/pc](../native/pc/parts.h) |
| what stands for assembly, and for a header of the console | [native/instead](../native/instead/README.md), [native/include](../native/include), and the folders with these names in `native/<library>` |
| how a library comes to 64 bits | [NATIVE_64_BITS.md](NATIVE_64_BITS.md): [addresses.py](../native/addresses.py) lists the places in its sources, and [layouts.py](../native/layouts.py) asks the compiler where the members of a record lie |

Where a row leads to a header, its first lines say what each of the files beside it is for.

### Two made-up consoles

A library that needs more than memory and data is tried out on a made-up console, and there are two of these:

- **[native/console](../native/console/kernel.h) is for running programs.** Its kernel is C++ and part of the program, so whole programs work on it, and a
  port can begin with it. The network library uses it. Compared is what comes out: each packet, and what the programs say about their results.
- **[native/system](../native/system/console/console.h) is for comparing each step.** There the test, in Python, is the kernel, for the library and for the
  original alike. It sees every call of the kernel with its arguments, and every byte of memory that changes, so it finds more. But no program runs on it
  without the test. The base library, the heap, USB, the voice engine, the signature files and the constructors use it.

In both the threads take turns, and the clock only goes on when it is told to, so that each run is the same again.

A third kernel is no test: with it a program of your own runs on your PC, see [NATIVE_PC.md](NATIVE_PC.md).

## How it is built

The sources stay as they are. `native/build.py` copies a library to `build/native/sources`, puts C in place of the assembly, and compiles the copy.

- Functions that are assembly as a whole come from [in_c](IN_C.md). For other assembly the folders `instead` have C;
  [their page](../native/instead/README.md) explains the form of these files.
- [native/port.h](../native/port.h) is read in front of every source. It gives the words of the old compiler that others do not know. Two things in it
  are more than words: `memcpy` is `memmove`, as in the original, because some sources move a part of an array by a few places; and `__try` catches
  nothing, so that what stands below `__except` never runs.
- What only one library needs is in its own folder, `native/<library>/`. The folders and files there have the same names for all libraries:

| In `native/<library>/` | What it is |
| --- | --- |
| `include/`, `instead/` | headers in place of those of the console or of the old compiler; C in place of assembly |
| `variables.cpp` | the variables that `src/` only declares |
| other `.c` and `.cpp` files, such as `rest.cpp` | what no source gives: they are built into the library |
| `lists.ld` | tells the linker how to put together the lists of a library that are spread over its files |
| `console/` | what the library needs of the console besides the kernel: the chip, the disk, the settings, functions of other libraries. This is what a port replaces |
| `program.cpp`, or the folder `programs/` | programs that call the library as a game does: the best example of how that is done |
| `tests/` | what `run_tests.py` runs |

A file whose name ends in `_on_linux` or `_on_windows` is only built for that system.

What the tests have in common is in [native/tests](../native/tests).

If you build a library in your own way, take these options along. Without them the code is wrong, not only slower:

| Option | Why |
| --- | --- |
| `-fshort-wchar` | a wide character has 16 bits |
| `-fsigned-char` | `char` has a sign; on ARM it would have none |
| `-fno-strict-aliasing` | the same memory is read as more than one type |
| `-fwrapv` | numbers with a sign start over when they grow too large |
| `-fno-delete-null-pointer-checks` | `if (this == 0)` is a real question: many functions of the network ask so whether it is started, and crash without this |
| `-fno-lifetime-dse` (gcc) | the network's `operator new` gives memory full of zeros, and the constructor counts on them; for gcc a new object has no value before its constructor |
| `-malign-double` (all but zlib and libcmt) | the old compiler puts numbers of 64 bits at multiples of 8, these two on Linux with 32 bits at multiples of 4; `CHECK_SIZE` finds the records that change |
| `-U_FORTIFY_SOURCE` | some records end with an array of one element that stands for any number. With this macro, which some Linux systems set by themselves, the program stops when a function writes behind the first |
| `-fmax-type-align=1` (clang) | on ARM numbers may stand at any address |
| `-fc++-abi=itanium` (clang, for an ARM with 32 bits) | in front of an array of objects with a destructor stands only its length. The rules of this processor want the size of an object there as well, and then each object lies further back than on the console |
| `-ffp-contract=off` | no multiplication and addition in one step, which leaves out a rounding |
| `-ffp-eval-method=double` (clang), `-mfpmath=387 -fno-tree-pre` (gcc) | for `src/`: expressions with floats keep 53 bits between their steps, as on the console. With gcc each thread also has to set the coprocessor to 53 bits: `round_as_the_console` in [rounding.h](../native/include/rounding.h) |

`long` has 32 bits in the sources but those of zlib. Where it has 64, port.h makes it an `int`.

## zlib

**Built:** all of [src/zlib](../src/zlib/README.md) that the executable has. The entries `compress2` and `uncompress` have more parameters than those
of zlib itself: [one_call.h](../native/zlib/one_call.h) declares them.

**A port gives** two functions for memory, or none: then zlib takes `calloc` and `free`.

**Compared:** 396 cases: texts, numbers and noise up to 70 KB, packed at each level, with too little room, too; and packed data unpacked, whole, cut
off and altered. Every byte and every result is equal in all builds.

## With 64 bits

[NATIVE_64_BITS.md](NATIVE_64_BITS.md) says how the libraries came to run with 64 bits, what that asks of a port, and how to bring the next one there. Records
with pointers are longer then. The compiler stops at each record that is longer and must not be.
