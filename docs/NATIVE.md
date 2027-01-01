# The libraries on a PC of today

**What it is.** `native/` builds the libraries of `src/` with the clang and gcc of today, for x86 and ARM, Linux and Windows, with 32 and with 64 bits.
What the libraries need of the console is made up: a small kernel, chips, servers, gamepads.

**What it proves.** Each library gets the same calls as the original, whose code is read from your `default.xbe` and runs in an emulator. All that comes out
has to be the same: results, files, each packet with its time, each word for a chip. 4,683 of the 5,057 functions in `src/` run so. Where the last digits of a
calculation differ, [a table](#what-runs) says by how much. The comparison is tested, too: 487 mistakes are put into copies of the libraries, one at a time, and
each is found.

**What it does not prove:**

- what [no run reaches](NATIVE_TESTS.md#what-no-run-reaches): 374 functions, most of them constructors of the game or for exceptions of C++, and
  66,000 of the 923,000 bytes of code;
- that the made-up chips and servers are like the real ones. Nothing here has talked to a real console or service, and nothing draws a picture;
- that it works on a real ARM or on Windows itself: the emulator qemu and Wine stood in for them.

**Try it in five minutes,** on Linux with Python 3.9 and [clang](#what-to-type). The first two lines need no copy of the game:

```
python3 native/build.py zlib                     # builds a library, in seconds
python3 native/run_tests.py --show stream        # two consoles on a made-up cable, packet by packet
pip install -r requirements.txt                  # for the comparison; most systems want a venv for it
export RETAIL_XBE=/path/to/default.xbe
python3 native/run_tests.py zlib bink            # 895 cases beside the original, in a minute or two; without names all, in seven
python3 native/run_tests.py --faults zlib        # four mistakes, and what finds each
```

**How it comes in.** `native/`, `in_c/` and their pages are new. `./xl` and the sources do not use them, and they change no file outside of `build/`. What
`src/` and `include/` got for them, such as types that hold an address of 64 bits, changes no byte of a function: `./xl all` says `lost 0`.

**If you want to read some of it:** `LIBRARIES` in [build.py](../native/build.py), then one test from end to end,
[test_zlib.py](../native/zlib/tests/test_zlib.py) with [program.cpp](../native/zlib/program.cpp). Skip the made-up servers and chips: the original and the
library get the same ones, so a mistake there hides no difference between the two.

## What you can do with them

- **Use a library in a program of your own.** One command builds it, and [a small program](#what-to-type) shows how to link it. You do not need the old
  compiler. Most libraries read their tables from [your own copy of the game](#what-comes-from-your-executable) when your program starts.
- **Run a program of your own** on the files, the threads, the clock and the network of your PC, as a title runs on the console:
  [NATIVE_PC.md](NATIVE_PC.md) says how, and has [a small program](NATIVE_PC.md#sound-and-network-together) to copy that uses the sound and the network
  library together.
- **Watch a library at work.** One command prints in words what a library says over the network, to a server, to a chip or to a gamepad.
- **See that it is right.** The tests run each library beside the original, and compare all that comes out: [NATIVE_TESTS.md](NATIVE_TESTS.md).

You need Linux, Python 3.9 and clang (or [gcc](#what-to-type)), and for most of it `default.xbe`, the executable from your own copy of the game.
Begin with these lines:

```
python3 -m venv build/python                     # a place for the packages that the tests need; most systems want one
. build/python/bin/activate                      # in each new shell: from here on there is `python`, too
pip install -r requirements.txt
python native/build.py zlib values               # two small libraries. It says where they are
export RETAIL_XBE=/path/to/default.xbe
build/native/x86-32-clang/executable_check       # tells whether that is the right file
python native/run_tests.py zlib bink             # the packer and the film library beside the original, in one or two minutes
```

**Without the executable** you can build all libraries, use `zlib` and the network library in a program of your own, and watch two consoles on a cable:
`python native/run_tests.py --show stream`. Whatever needs it says so in one sentence.

There is no picture yet and no real gamepad or headset: the chips and the devices are made up.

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

| Library | What it does | Functions that run | On | Beside the original |
| --- | --- | --- | --- | --- |
| [zlib](#zlib) | packs and unpacks data | 51 of 51 | all | every byte equal |
| [libcmt](#libcmt-printing-reading-mathematics) | printing, reading, texts, sorting and mathematics of the C library | 320 of 395, with `crt` | all | every byte equal; on ARM the last places of the mathematics are not |
| [bink](#bink-films) | films: pictures and their sound | 285 of 286 | all | every byte of the pictures equal, the sound at most 1 of 65,536 steps off |
| [wmadec](#wmadec-music) | music | 136 of 136 | all | with gcc at most 1 step off, with clang a few samples up to 5 |
| [xvoice](#xvoice-voices), the codecs | pack voices and unpack them | 848 of 862, with `voice` | all | the same but for rounding, which can change what an encoder chooses |
| [initializers](#initializers-what-runs-before-the-game), a part | constants and tables that are calculated before the game runs | 309 of 497: all that calculate | 64 | everything equal |
| [d3d8](NATIVE_GRAPHICS.md) | graphics: a made-up chip notes what it is told, and draws nothing | 225 of 226 | 64 | every word equal, but for the last digits of calculated floats |
| [dsound](NATIVE_SOUND.md) | sound: buffers, streams, sounds in space, on a made-up sound chip with a small mixer | 484 of 492 | all | everything equal that it tells the chip; with gcc a few numbers of the reverb one step off |
| [xnet](NATIVE_NETWORK.md) | the network, from the chip up to the sockets: two consoles talk on a made-up cable | 442 of 444 | all | every packet equal, and its time |
| [xonline](NATIVE_ONLINE.md) | the online service: signing in, friends, matches, statistics, files, messages, teams, against made-up servers | 945 of 945 | all | every packet, result and file equal |
| [xapilib](NATIVE_SYSTEM.md) | what the game calls instead of Windows: files, threads, memory, time, settings, saved games | 210 of 213 | 32; on a PC's kernel all | everything equal |
| [libcmt](NATIVE_SYSTEM.md#the-c-library), the rest: `crt` | files and streams, the heap, the data of each thread, the start and the end of a program | counted with `libcmt` | 32; on a PC's kernel all | everything equal |
| [xpp](NATIVE_SYSTEM.md#gamepads) | gamepads, memory units and headsets on USB | 256 of 263 | 64 | everything equal; with 64 bits all that it says to the game, the devices and the kernel |
| [xvoice](NATIVE_SYSTEM.md#voices), the engine: `voice` | carries voices between headsets and the network, records mail | counted with the codecs | 64 | everything equal; with 64 bits all that it says to the game, the devices, the codecs and the kernel |
| [other](NATIVE_SYSTEM.md#the-heap-for-the-network-code-and-the-cable) | a heap for the game's network code | 147 of 213 | 32; on a PC's kernel all | everything equal |
| [xonlines](NATIVE_SYSTEM.md#the-heap-for-the-network-code-and-the-cable) | the state of the network cable; files with signatures | 19 of 19 | 32; on a PC's kernel all | everything equal |

- **Functions that run**: how many functions of the original have run in all tests together, of all that the library has. `python native/run_tests.py
  --reach` counts them. The native library gets the same calls. [NATIVE_TESTS.md](NATIVE_TESTS.md#what-no-run-reaches) says why the others do not.
- **On**: every library runs on x86 with 32 bits, built by clang and by gcc. *all* runs besides on x86 with 64 bits and on ARM with 32 and with 64, built by
  clang; *64* on the same, but on the ARM with 32 only [if asked](NATIVE_TESTS.md#builds-that-only-run-if-asked). *32; on a PC's kernel all* are those whose
  test beside the original needs 32 bits; on the [kernel for a PC](NATIVE_PC.md#with-64-bits-and-for-an-arm) they run everywhere. [With 64
  bits](#with-64-bits) says more. All this is Linux; which of them run on Windows says [a page of its own](NATIVE_WINDOWS.md).
- **Beside the original**: [NATIVE_TESTS.md](NATIVE_TESTS.md#what-was-compared) says what was compared for each library, and what was not.

One folder of `src/` is not in the table: [src/imports](../src/imports) has nothing but 15 jumps to the kernel. Nothing was tried on a Mac, on an ARM outside of
the emulator qemu, or on a Windows itself: the programs for Windows ran on Linux under Wine.

## What comes from your executable

The sources of these libraries say what each table and each first value is, but not its numbers: these are in the executable of the game, which whoever uses this
work has anyway. So a program with such a library opens your `default.xbe` when it starts, reads the numbers straight into their variables, and closes the file
again. It writes nothing, and prints no number. The variable `RETAIL_XBE` of the environment says where the file is, as for `./xl`.

| When it runs, it needs the executable | It does without |
| --- | --- |
| bink, wmadec, xvoice and voice, d3d8, dsound, xonline, crt; xapilib for the names of drives and folders, and with it other and xonlines; of libcmt what prints, reads and calculates; the title, and [a program on the kernel for a PC](NATIVE_PC.md) | zlib, xnet, xpp, initializers; of libcmt the functions for strings and `qsort` |

In a program of your own call this before the first function of a library:

```cpp
extern "C" const char *values_read(const char *path);         // native/values/values.h

const char *wrong = values_read("/path/to/default.xbe");      // 0 for the path: RETAIL_XBE says where it is
if (wrong)
	puts(wrong);                                              // a sentence that tells the user what to do, such as that the path is that of a folder
```

It knows the right edition by the addresses in the header of the file. It refuses any other, and a file that is not complete. A program that cannot do without
calls `values_read_or_end()`, which prints the sentence and ends with 2. `executable_check`, which `python native/build.py values` makes, only looks at the
file.

- **What is read** stands in `native/<library>/from_executable.c` (or `.cpp`): the name of each variable, how many numbers it has, of which kind, and at which
  address. [values.h](../native/values/values.h) explains the form.
- **What is calculated** stands in `native/<library>/variables.c`: windows, sines, masks and the classes of characters follow from a formula, and come out as in
  the original to the last bit. Beside them stand the variables that begin empty, the tables of functions, and numbers of public standards, such as those of UTF-8.
- **What is a choice of ours**: how long the network waits and how often it tries ([start_parameters.h](../native/xnet/include/start_parameters.h)), how often a
  gamepad is asked, and by which numbers a gamepad and a headset say what they are ([variables.cpp](../native/xpp/variables.cpp) of xpp). The tests give the
  original the same numbers.
- **What nobody gets** are keys, the start values of ciphers, a secret number of the C library, and the programs of the two processors in the sound chip. The sources
  leave these out on purpose, and no list has them. Where a library asks for one, the made-up consoles have something else in its place.

The tests compare each variable of these lists with the original: `values` among the runs of a library. The reader itself is tried out with made-up files, among
them a folder, the image of a disc, another edition and a part of the file: `python native/run_tests.py values`.

## What to type

You need Linux with Python 3.9 and clang or gcc; 18.1.3 and 13.3 were used, and `CLANG` and `GCC` can name others. For x86 with 32 bits, which stands
for the console, the compilers need their 32-bit part: on Debian or Ubuntu that is `g++-multilib`. Which libraries need the executable of the game when
they run says [the table above](#what-comes-from-your-executable); to build one you do not need it.

```
python native/build.py zlib                      # with clang, for x86 with 32 bits
python native/build.py xnet --with gcc
python native/build.py zlib --for x86-64         # or arm32, arm64, x86-64-windows, x86-32-windows
```

Each call says where the result is: `build/native/x86-32-clang/libzlib.a` is the library for your own program, and `zlib` beside it a small program
that the tests run. For a library that reads its tables `libvalues.a` is there, too, and goes behind it in your command. This one packs a text:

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

A program that also reads headers of `include/` takes the copies that `build.py` has made for the compilers of today, and what these compilers do not
know by themselves: `-fshort-wchar -fms-extensions -include native/port.h -I build/native/sources/<library>/include`, and `-malign-double` for the
libraries that [the table of options](#how-it-is-built) names. [The voices](#xvoice-voices) have such a program. A library that calculates needs `-lm` at the
end of the command. As long as something is missing that your program has to give, the linker names it.

And this shows, packet by packet, how a console is lent an address. [NATIVE_NETWORK.md](NATIVE_NETWORK.md) names more such runs:

```
python native/run_tests.py --show lease
```

Those of the other libraries need the executable, the packages of Python in requirements.txt, and `lld`. These show how a gamepad is
found, and word by word, what the graphics chip is told for one triangle. [The page on the title](NATIVE_TITLE.md) shows four libraries at once:

```
python native/run_tests.py --show one_pad
python native/run_tests.py --show triangle
python native/run_tests.py --show xnet           # no name of a run, so it lists those that there are
```

## What is where in native/

| You look for | Go to |
| --- | --- |
| what a library takes from your executable | `native/<library>/from_executable.c` or `.cpp`; [native/values](../native/values/values.h) reads it |
| how a library is built | its row in `LIBRARIES` of [build.py](../native/build.py); `class Library` in front of them says what each word of a row means |
| how a library is compared, and how to add a run | [NATIVE_TESTS.md](NATIVE_TESTS.md#a-run-of-your-own) |
| whether anybody would notice a mistake of yours | [NATIVE_FAULTS.md](NATIVE_FAULTS.md) |
| a program that calls a library as a game does | `native/<library>/program.c`, or the folder `programs` there |
| what a port has to write | `native/<library>/console` for one library. `build.py dsound --own=my/chip.c` builds with your file in the place of the one there that has its name. The functions of the kernel stand in a list in [kernel.cpp](../native/system/console/kernel.cpp) of `native/system` |
| the console on which whole programs run | [native/console](../native/console/kernel.h). There is [another one](NATIVE_TESTS.md#two-made-up-consoles) for tests alone |
| the kernel on the PC's own files, threads and clock | [native/pc](../native/pc/parts.h) |
| a small program on it, to copy | [native/pc/duet](../native/pc/duet/duet.h) |
| the program that uses four libraries at once | [native/title](../native/title/programs/title.h) |
| what stands for assembly, and for a header of the console | [native/instead](../native/instead/README.md), [native/include](../native/include), and the folders with these names in `native/<library>` |
| how a library comes to 64 bits | [NATIVE_64_BITS.md](NATIVE_64_BITS.md): [addresses.py](../native/addresses.py) lists the places in its sources, and [layouts.py](../native/layouts.py) asks the compiler where the members of a record lie |

Where a row leads to a header, its first lines say what each of the files beside it is for.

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
| `variables.c`, `from_executable.c` | the variables that the sources only declare: what begins empty or is calculated, and what [your executable](#what-comes-from-your-executable) has |
| other `.c` and `.cpp` files, such as `rest.cpp` | what no source gives: they are built into the library |
| `alone/`, only of libcmt | what it asks of `crt`, for a program without that: an [archive of its own](#libcmt-printing-reading-mathematics) |
| `console/` | what the library needs of the console besides the kernel: the chip, the disk, the settings, functions of other libraries. This is what a port replaces |
| `program.c`, or the folder `programs/` | programs that call the library as a game does: the best example of how that is done. For sound begin with `tune.cpp`, for the graphics library with the runs in [device_runs.py](../native/d3d8/tests/device_runs.py) |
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

`long` has 32 bits in all sources. Where it has 64, port.h makes it an `int`. On an x86 every thread that calculates calls `round_as_the_console` of
[rounding.h](../native/include/rounding.h) first: it tells the coprocessor how many bits a result has. For gcc these are 53, and for clang all 64, because
clang only takes it for the mathematics of the C library.

Two rules of the compilers of today are not those of the old one, and no option changes them. The copies of the sources have something else there:

- An array of objects with a destructor has its length in front. The old compiler takes 4 bytes for it, clang and gcc 8 if the objects hold numbers of
  64 bits.
- A base class without members takes no room. The old compiler gives it a byte, and what comes after it lies further back.

## zlib

**Built:** all of [src/zlib](../src/zlib/README.md) that the executable has. The entries `compress2` and `uncompress` have more parameters than those
of zlib itself: [one_call.h](../native/zlib/one_call.h) declares them.

**A port gives** two functions for memory, or none: then zlib takes `calloc` and `free`.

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

**Built:** all of [src/wmadec](../src/wmadec/README.md), and [audio_decoder.c](../src/dsound/audio_decoder.c) of the sound library, which has two of
its functions.

**A port gives**, see [program.cpp](../native/wmadec/program.cpp): the function that brings the file piece by piece, which has to set its pointer in
any case; memory, `XMemAlloc` and `XMemFree`; the locks `RtlInitializeCriticalSection`, `RtlEnterCriticalSection` and `RtlLeaveCriticalSection`; and
`SwitchToThread`. The functions for files and events are never called: nothing makes an object that would need them.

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

**Built:** of [src/initializers](../src/initializers/README.md) the five files that calculate: 307 functions for constants, angles, masks and tables. The others make
objects of the game and records of the physics library; a port that builds the game gets those from its own compiler. One of these files,
`library_objects.cpp`, is built with the library `other`, whose classes it uses.

**A port gives** the variables that they fill, and those of the game that 81 of them read, mostly the number of a behavior to make a mask of it
([behavior_masks.cpp](../src/initializers/behavior_masks.cpp)). It calls the functions before the game runs, in the order of the original's own list, as
[test_initializers.py](../native/initializers/tests/test_initializers.py) does. The test reads the variables of the game in place from your executable.

## Rounding

The original calculates on the coprocessor of the x86, which rounds each step to 53 bits, the digits of a `double`, also where the source says
`float`. Now and then it writes a number to memory, and there it gets the 24 bits of a `float`. When that happens the old compiler decided, and no
option makes another compiler decide the same. With `-ffp-eval-method=double` clang keeps 53 bits inside of an expression and rounds what goes into a
variable. gcc uses the coprocessor itself, also for variables, and comes closer. All clang builds give the same bits, on x86 and on ARM.

## With 64 bits

[NATIVE_64_BITS.md](NATIVE_64_BITS.md) says how the libraries came to run with 64 bits, what that asks of a port, and how to bring the next one there. These
places of the others keep an address in 32 bits:

| Place | What happens |
| --- | --- |
| `asf_read_stream_properties` in [asf_header.c](../src/wmadec/asf_header.c) | nothing uses the number, so it does no harm |
| `%p` in [print_format.cpp](../src/libcmt/print_format.cpp), [print_format_wide.cpp](../src/libcmt/print_format_wide.cpp) and [scan_format.cpp](../src/libcmt/scan_format.cpp) | prints and stores the lower half of an address. A port has to change it |

Records with pointers are longer with 64 bits. In the libraries that [NATIVE_64_BITS.md](NATIVE_64_BITS.md) names the compiler stops at each record that is
longer and must not be. In the others their sizes are only checked with 32.
