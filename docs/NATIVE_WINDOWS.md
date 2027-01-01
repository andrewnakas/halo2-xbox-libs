# The libraries on Windows

This page is for whoever wants the libraries in a program for Windows, or wants to know what a port to it meets. How the libraries are built on every system,
and what each of them asks of a program, stands in [NATIVE.md](NATIVE.md).

Nothing was tried on a Windows itself: the programs ran on Linux under *Wine*, which does for them what Windows does.

- [What to type](#what-to-type)
- [What runs](#what-runs)
- [What is different from Linux](#what-is-different-from-linux), for a port

## What to type

The programs for Windows are built on Linux: by clang, with the headers, the libraries and the linker of MinGW, which brings the C library of Windows to
other compilers. For 64 bits that takes the package `g++-mingw-w64-x86-64` on Debian or Ubuntu, for 32 bits `gcc-mingw-w64-i686`, and to run them `wine`,
for 32 bits with its part for these. If one is missing, `build.py` stops and says which.
`run_tests.py` can go on with the other builds. The small program of
[NATIVE.md](NATIVE.md#what-to-type), once more:

```
python native/build.py zlib --for x86-64-windows
clang --target=x86_64-w64-mingw32 -static build/hello.cpp build/native/x86-64-windows-clang/libzlib.a -o build/hello.exe
wine build/hello.exe                             # 0: 47 bytes became 23
python native/run_tests.py --on x86-64-windows   # only these; without the two words they run together with those for Linux
```

For 32 bits the two names are `x86-32-windows` and `i686-w64-mingw32`. For 64 bits the gcc of MinGW can build, too: `--with gcc`.

A program that [needs your executable](NATIVE.md#what-comes-from-your-executable) takes the variable `RETAIL_XBE` from the shell in which Wine is called, with
the path as Linux writes it, in the letters of any language.

Wine makes itself a folder at the first call, `~/.wine`. If a program ends with "the memory at f0000000 is not free", the program could not put memory
there. A library of Wine may be in the way. Try `setarch -R wine` in place of `wine`, as the tests do.

## What runs

**With 64 bits** the libraries that `build.py` supports run there. `crt`, xapilib, other and xonlines do so as parts of the [kernel for a PC](NATIVE_PC.md), the others and
[the title](NATIVE_TITLE.md) by themselves.

**With 32 bits** the same, but for the voice engine and the initializers; and of `other` nothing was compared [there](NATIVE_TESTS.md#the-kernel-for-a-pc).

A library that is not built says why: `python native/build.py voice --for x86-32-windows`. The compiler of Microsoft was not tried.

## What is different from Linux

A port to Windows meets these differences between the systems, too:

| What differs | What was done |
| --- | --- |
| Another system says that somebody touches the registers of a chip, and gives memory at a certain address | a file for each system: `registers_on_windows.cpp` in [native/console](../native/console), `system_on_windows.cpp` in [native/system/console](../native/system/console), `memory_on_windows.cpp` in [native/title/console](../native/title/console) |
| Reservations and file views start on 64 KB boundaries. Pages can be committed separately. The chip for USB has two things in one block | `take_pages` in `registers_on_windows.cpp` takes single pages of a block. What the test shares with such a page goes to the file and back with each message |
| The headers of Windows have the names of the console's kernel and of its Win32, some with other types | only files that are for Windows alone read them, through [windows_functions.h](../native/include/windows_functions.h) |
| In text mode output adds a carriage return before a newline. Input translates line endings and can stop at 0x1a | [program_on_windows.c](../native/tests/program_on_windows.c) turns that off for the programs of the tests |
| Printing and wide characters: the C library of Windows knows `%I64u`, and a `wchar_t` has 16 bits, both as on the console | nothing. What Linux needs for it, `texts_on_linux.cpp` in [native/xonline](../native/xonline), is left out |
| Adjacent bit fields of types of different sizes start separate units. On Linux they can share one | nothing: `CHECK_SIZE` finds the same sizes on both, and no result differs |
| Numbers of 64 bits lie at multiples of 8, as with the old compiler | nothing: `-malign-double` changes nothing here |
| Some functions of libcmt and xapilib have the names of functions of Windows and its C library | in a program with both they get [other names](../native/libcmt/include/names_on_windows.h) |
| On x86, `long double` uses the 80-bit format with MinGW and on Linux. The Microsoft format has 64 bits | nothing. For that compiler [coprocessor.h](../native/dsound/include/coprocessor.h) of the sound library needs another type |
| **Only with 32 bits:** | |
| Memory above 2 gigabytes is only there for a program that asks for it, on a Windows with 64 bits | the linker gets `--large-address-aware`; the graphics library and the title need it |
| A method gets its object in a register, not on the stack | [method_pointers.h](../native/xnet/include/method_pointers.h) calls methods through a pointer of the compiler |
| The linker has an underscore in front of each name of C | assembly and `__asm__` names take `SYMBOL` and `LINKED_AS` of [port.h](../native/port.h) |
| **Only with 64 bits:** | |
| A function gets its arguments in other registers than on Linux, has to keep more registers, and may write into 32 bytes above the place where it goes back to | the compilers see to it. The one piece of assembly that changes from thread to thread, in [threads.cpp](../native/console/threads.cpp), is called in the way of Linux on both systems |
| For the linker a function such as `Sleep` has the same name whether the console has it or Windows | `--allow-multiple-definition`: the first one counts, which is that of the console. The files for Windows alone get that of Windows, because its headers call it by another name, `__imp_Sleep`. A function that nobody else has comes from Windows: in your own program that can be right, as for `CreateFileA`, with which bink opens a film |
| Where the stack of a thread lies is up to the system. Below 4 gigabytes an address of it that a source cuts to 32 bits works by chance, and no run finds that | [program_on_windows.c](../native/tests/program_on_windows.c) tries to reserve up to 64 free stretches below 4 gigabytes. It starts a thread and checks its stack before calling `main` there |
| Tables say how to go back through the stack after an exception. They can keep unused functions that call others which are not there | `-fno-asynchronous-unwind-tables -fno-unwind-tables`: no library needs them |
