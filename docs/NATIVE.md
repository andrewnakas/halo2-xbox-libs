# Two libraries on a PC of today

[zlib](../src/zlib/README.md) and [xnet](../src/xnet/README.md), the network, run on Linux, built by clang or gcc from the sources in `src/`. Tests run
each beside the original on the same input and compare every byte that comes out. Who wants to use one of them elsewhere begins here: this page says
what to type, what your program has to give, what was compared, and what does not work.

| Library | What it does | Beside the original |
| --- | --- | --- |
| [zlib](#zlib) | packs and unpacks data | every byte equal |
| [xnet](NATIVE_NETWORK.md) | the network, from the chip up to the sockets: two consoles talk on a made-up cable | every packet equal, and its time |

The messages of the online library (xonline), the films (bink), the music decoder (wmadec), the voice codecs (xvoice) and the printing and mathematics
of the C library (libcmt) can be built in the same way as soon as the values of their tables are in `src/`, which only declares them today.

Both libraries run on x86 with 32 bits, built by either compiler. xnet needs such a processor, because it keeps addresses in numbers of 32 bits. zlib
also runs on x86 with 64 bits and on ARM with 32 and 64, built by clang. Nothing was tried on Windows, on a Mac, or on an ARM outside of the emulator
qemu.

## What to type

You need Linux with Python 3.9 and clang or gcc; 18.1.3 and 13.3 were used, and `CLANG` and `GCC` can name others. For x86 with 32 bits, which stands
for the console, the compilers need their 32-bit part: on Debian or Ubuntu that is `gcc-multilib` and `g++-multilib`. The executable of the game and
the old compiler are not needed to build a library:

```
python native/build.py zlib                      # with clang, for x86 with 32 bits
python native/build.py xnet --with gcc
python native/build.py zlib --for x86-64         # or arm32, arm64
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

And this shows, packet by packet, how a console is lent an address:

```
python native/run_tests.py --show lease
```

The comparison needs the executable of the game, as `./xl` does, a package of Python, `pip install unicorn`, and for the network `lld-link` and `nm`:

```
export RETAIL_XBE=/path/to/default.xbe
python native/run_tests.py                       # both, in less than a minute
python native/run_tests.py zlib secure           # one library, and the runs of the network with this word in their names
python native/run_tests.py zlib --on x86-32-gcc  # one build
python native/run_tests.py --faults zlib         # puts three faults into copies of the library, and says which tests find them
```

The original's code is read in place from your executable and runs in the emulator Unicorn; the native library runs as a program of its own. For the
ARM builds the tests need clang with `lld`, `qemu-user`, and the C libraries for ARM (`libc6-dev-armhf-cross`, `libc6-dev-arm64-cross`,
`libgcc-13-dev-armhf-cross`, `libgcc-13-dev-arm64-cross`). A build that your PC cannot make is NOT RUN, with the reason. The tests end with 1 if a
result differs, or if the original or one of the two builds for x86 with 32 bits was not run.

## How it is built

The sources stay as they are. `native/build.py` copies a library to `build/native/sources`, puts C in place of the assembly, and compiles the copy.

- Functions that are assembly as a whole come from [in_c](IN_C.md). For other assembly the folders `instead` have C;
  [their page](../native/instead/README.md) explains the form of these files.
- [native/port.h](../native/port.h) is read in front of every source. It gives the words of the old compiler that others do not know. Two things in it
  are more than words: `memcpy` is `memmove`, as in the original, because some sources move a part of an array by a few places; and `__try` catches
  nothing.
- What only one library needs is in its own folder, `native/<library>/`. There `program.cpp`, for the network the folder `console/`, is the best example
  of how the library is called, and holds all that a port has to give.

If you build a library in your own way, take these options along. Without them the code is wrong, not only slower:

| Option | Why |
| --- | --- |
| `-fshort-wchar` | a wide character has 16 bits |
| `-fsigned-char` | `char` has a sign; on ARM it would have none |
| `-fno-strict-aliasing` | the same memory is read as more than one type |
| `-fwrapv` | numbers with a sign start over when they grow too large |
| `-fno-delete-null-pointer-checks` | `if (this == 0)` is a real question: many functions of the network ask so whether it is started, and crash without this |
| `-fno-lifetime-dse` (gcc) | the network's `operator new` gives memory full of zeros, and the constructor counts on them; for gcc a new object has no value before its constructor |
| `-malign-double` (xnet) | the old compiler puts numbers of 64 bits at multiples of 8, these two on Linux with 32 bits at multiples of 4; `CHECK_SIZE` finds the records that change |
| `-fmax-type-align=1` (clang) | on ARM numbers may stand at any address |

`long` has 32 bits in the sources but those of zlib. Where it has 64, port.h makes it an `int`.

## zlib

**Built:** all of [src/zlib](../src/zlib/README.md) that the executable has. The entries `compress2` and `uncompress` have more parameters than those
of zlib itself: [one_call.h](../native/zlib/one_call.h) declares them.

**A port gives** two functions for memory, or none: then zlib takes `calloc` and `free`.

**Compared:** 396 cases: texts, numbers and noise up to 70 KB, packed at each level, with too little room, too; and packed data unpacked, whole, cut
off and altered. Every byte and every result is equal in all builds.
