# Your program on the PC's own system

This page is for somebody who wants to put the libraries of `src/` under a program of their own, on the real files, threads, memory and clock of a PC.
The other pages on `native/` run the libraries on a made-up console, where time stands still until a test lets it go on. Here what is below the
libraries is [native/pc](../native/pc/parts.h): it has the functions of the console's *kernel*, the small system that each game stands on, and does what
they ask for with what Linux or Windows has.

You get the part of the base library that needs no value of the executable (files, threads, events, memory, time, settings), and the network between two
programs on the same PC. There is no sound, no picture, no gamepad and no window:
[what is not there, and where it would go in](#what-is-not-there-and-where-it-goes-in).

- [What to type](#what-to-type), and what the example does
- [A program of your own](#a-program-of-your-own)
- [In a program that you have already](#in-a-program-that-you-have-already)
- [With 64 bits, and for an ARM](#with-64-bits-and-for-an-arm)
- [What is different from other programs](#what-is-different-from-other-programs)
- [What is not there, and where it goes in](#what-is-not-there-and-where-it-goes-in)
- [Another system](#another-system)
- [How it is proven](#how-it-is-proven)

## What to type

You need an x86 with Linux, Python 3.9, and clang with what it takes for programs of 32 bits: on Debian or Ubuntu `clang` and `g++-multilib`. The console
has 32 bits, and so has the program, if you do not [ask for 64](#with-64-bits-and-for-an-arm). You need neither the game nor its executable. If you have gcc
and no clang, put `--with gcc` behind each call of `build.py`; the results are then in `build/native/x86-32-gcc`.

```
python native/build.py pc                        # some seconds; only the first call takes longer
build/native/x86-32-clang/pc build/drives        # the example. The folder will have its drives; it is made if it is not there
```

```
U:\hero.sav has 31 bytes: The hero is in the third room.
the event was set after 51 ms
the timer ran out after 100 ms
left: 0 handles, 0 objects, 0 threads, 0 blocks, 0 pages, 0 ranges, 0 blocks of the game
all is well
```

The example is [native/pc/example](../native/pc/example/example.cpp): the base library in `example.cpp`, the network library in `talk.cpp`. The file is in
`build/drives/partition1/saved games/50430002`. With a number behind the folder the program has a network cable that leads to a second one with the other
number:

```
build/native/x86-32-clang/pc build/one 1 & build/native/x86-32-clang/pc build/two 2; wait
```

Each now also prints `heard: hello from console 2`, or 1. The cable is a pair of UDP ports, 47001 and 47002, at 127.0.0.1. No packet leaves the PC.

**For Windows** the program is built on Linux, for 64 or for 32 bits. [NATIVE_WINDOWS.md](NATIVE_WINDOWS.md) names the packages for that; one of them is
Wine, in which `build.py` tries whether a program runs. On a Windows itself nobody has tried it yet:

```
python native/build.py pc --for x86-64-windows   # or x86-32-windows
wine build/native/x86-64-windows-clang/pc.exe build/drives
```

## A program of your own

Any file will do that has a function `title_main` and says which title it is:

```cpp
// my/hello.cpp
#include <stdio.h>
#include "pc.h"                   // native/pc/include/pc.h: what the kernel gives to a program besides the functions of the console
#include "win32_functions.h"      // include/: functions of the base library, and the numbers for them
#include "win32_values.h"

s_own_title g_own_title = { 0x12340001, "Hello" };          // names the folders of your drives T: and U:

int title_main(int, char **, char **)
{
	const char text[] = "Hello from a PC.\n";
	dword written = 0;
	void *file = CreateFileA("T:\\hello.txt", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);

	WriteFile(file, text, sizeof(text) - 1, &written, 0);
	CloseHandle(file);
	printf("%u bytes\n", (unsigned int)written);
	program_ends(0);
	return 0;
}
```

```
python native/build.py pc --own=my/hello.cpp     # in place of the example. It says where the result is
build/native/x86-32-clang-own/pc build/drives    # 17 bytes
cat "build/drives/partition1/data of titles/12340001/hello.txt"
```

More files of yours go in with more `--own=`, or with a folder behind it, which stands for its `.c` and `.cpp` files. If you would rather build yourself,
take the archives that `native/build.py pc` has made. The first two options after `-m32` belong to the form of the records that you share with the libraries;
what the others are for says [NATIVE.md](NATIVE.md#how-it-is-built):

```
clang -m32 -malign-double -fshort-wchar -fms-extensions -include native/port.h -I build/native/sources/pc/include \
      my/hello.cpp -Wl,--start-group build/native/x86-32-clang/lib{pc,xapilib,libcmt,xnet}.a -Wl,--end-group \
      -lm -lstdc++ -o build/hello
build/hello build/drives
```

The same for Windows with 64 bits, where the program also needs three libraries of the system:

```
clang --target=x86_64-w64-mingw32 -static -w -fshort-wchar -fms-extensions -include native/port.h -I build/native/sources/pc/include \
      my/hello.cpp -Wl,--start-group build/native/x86-64-windows-clang/lib{pc,xapilib,libcmt,xnet}.a -Wl,--end-group -Wl,--allow-multiple-definition \
      -lws2_32 -lwinmm -ladvapi32 -o build/hello.exe
wine build/hello.exe build/drives
```

Which functions there are, and what each may be relied on for, says [NATIVE_SYSTEM.md](NATIVE_SYSTEM.md) for files, threads, memory and time, and
[NATIVE_NETWORK.md](NATIVE_NETWORK.md) for the network. This is where they are declared:

| What you call | Header in `include/` |
| --- | --- |
| files, events, semaphores, waiting, `Sleep`, and the numbers for them | `win32_functions.h`, `win32_values.h` |
| other functions of the base library, such as `CreateThread`, `CreateDirectoryA`, `HeapCreate` | none that goes together with those of other libraries. Declare what you need yourself, as [the example](../native/pc/example/example.cpp) does; `xapi_lib.h` has all of them |
| locks (`RtlEnterCriticalSection`), timers (`KeSetTimer`) | `xboxkrnl/xboxkrnl.h`: a game asks the kernel for these directly |
| `XMemAlloc`, `XMemFree` | `title_memory.h` |
| the network | `xnet.h`, `network_functions.h`, `start_parameters.h`. They do not go together with `xapi_lib.h`: a file for each |

Two things in the library give way if you have your own: the variable `g_own_title`; and `main`, for a program that begins in its own way. It calls
`kernel_start_here` and then `program_starts`, as [main.cpp](../native/pc/main.cpp) does.

## In a program that you have already

It keeps its own `main`, its window and its threads. The console gets one thread more, which your program starts and never waits for:

```cpp
// my/old.cpp
#include <chrono>
#include <thread>

void kernel_start_here(const char *folder, unsigned long console_number);         // on Linux with 64 bits `unsigned int`
void program_starts();

static void run_console()
{
	kernel_start_here("build/drives", 0);       // the folder of the drives, and which end of the cable this is, 0 = none
	program_starts();                           // runs title_main, and does not come back
}

int main()
{
	std::thread(run_console).detach();
	for (;;)                                    // here stands what your program does
		std::this_thread::sleep_for(std::chrono::seconds(1));
}
```

`title_main` is the one of the chapter before, and the libraries are those that `native/build.py pc` has made:

```
clang++ -m32 -c my/old.cpp -o build/old.o        # as you build your program anyway, without anything from here
clang -m32 -malign-double -fshort-wchar -fms-extensions -include native/port.h -I build/native/sources/pc/include \
      my/hello.cpp build/old.o -Wl,--start-group build/native/x86-32-clang/lib{pc,xapilib,libcmt,xnet}.a -Wl,--end-group \
      -lm -lstdc++ -o build/old
build/old                                        # 17 bytes
```

For another build these words of the two commands are others:

| `native/build.py pc` with | in place of `clang++ -m32` | in place of `clang -m32 -malign-double` | in place of `x86-32-clang` |
| --- | --- | --- | --- |
| `--with gcc` | `g++ -m32` | `gcc -m32 -malign-double` | `x86-32-gcc` |
| `--for x86-64` | `clang++` | `clang` | `x86-64-clang` |
| `--for x86-64 --with gcc` | `g++` | `gcc` | `x86-64-gcc` |
| `--for arm64` | `clang++ --target=aarch64-linux-gnu` | `clang --target=aarch64-linux-gnu -fuse-ld=lld -static` | `arm64-clang` |
| `--for arm32` | `clang++ --target=arm-linux-gnueabihf` | `clang --target=arm-linux-gnueabihf -fuse-ld=lld -static` | `arm32-clang` |
| `--for x86-64-windows` | `clang++ --target=x86_64-w64-mingw32` | `clang --target=x86_64-w64-mingw32 -static -w` | `x86-64-windows-clang` |
| `--for x86-64-windows --with gcc` | `x86_64-w64-mingw32-g++` | `x86_64-w64-mingw32-gcc -static -w` | `x86-64-windows-gcc` |
| `--for x86-32-windows` | `clang++ --target=i686-w64-mingw32` | `clang --target=i686-w64-mingw32 -static -w` | `x86-32-windows-clang` |

On Linux with 64 bits, on an ARM as well, the program declares the number as `unsigned int`. For Windows the second command ends with
`-lstdc++ -Wl,--allow-multiple-definition -lws2_32 -lwinmm -ladvapi32 -o build/old.exe` in place of `-lm -lstdc++ -o build/old`. For Windows with 32 bits
`<thread>` is in one more package, `g++-mingw-w64-i686`.

`title_main` runs beside your program. Only its thread, and those that it makes itself, may call the libraries. What both sides have to tell each other goes
through memory of your own, with a lock of your system. `program_ends` ends all of it.

**Two functions with one name.** The libraries have a `CreateFileA`, a `Sleep` and a `socket`, and so has Windows. Both are in your program, and the headers
decide which one a file gets: with those of Windows that of Windows, with those from here that of the console. So no file may read both. Compile the files
that you have already as before, like the one above. A file that you give to `build.py` with `--own=` reads `pc.h`, and then
[windows_functions.h](../native/include/windows_functions.h) in place of the headers of Windows.

On Linux it is only the sockets, and there those of the library count in the whole program. A file that wants those of the system has to
ask it through `syscall`, as [system_on_linux.cpp](../native/pc/system_on_linux.cpp) does.

## With 64 bits, and for an ARM

```
python native/build.py pc --for x86-64           # the result is build/native/x86-64-clang/pc
python native/build.py pc --for arm64            # or arm32
qemu-aarch64 build/native/arm64-clang/pc build/drives
```

gcc builds only for an x86, also with 64 bits. For an ARM clang needs `lld`, `qemu-user` and the C libraries that [NATIVE.md](NATIVE.md#what-to-type)
names. qemu is an emulator, and `build.py` tries in it whether a program runs; on an ARM itself nobody has tried it yet. All builds can go on with the
drives of another one, and two consoles of different kinds talk with each other:

```
build/native/x86-64-clang/pc build/one 1 & build/native/x86-32-clang/pc build/two 2; wait
```

Your own files go in with `--own=` as before. Who builds without `build.py` finds the words for each processor in
[the table above](#in-a-program-that-you-have-already). Three things are different in the program:

- **An address does not fit into a `dword`.** Handles of files, events and threads are addresses for a program: keep them in a `void *`. The handle of a
  socket is still a number with 32 bits.
- **Records with an address in them are longer** than on the console. So include the headers from here, and write `sizeof`, not a number.
- **`long` has 32 bits**, as on the console. Windows has it so; on Linux [port.h](../native/port.h) makes an `int` of it. A header of Linux that is read later
  may need the long one: the first lines of [system_on_linux.cpp](../native/pc/system_on_linux.cpp) show how it gets it, and
  [linux_functions.h](../native/include/linux_functions.h) has some of these headers ready.

[NATIVE_64_BITS.md](NATIVE_64_BITS.md) says how the libraries came to 64 bits.

## What is different from other programs

- **One thread at a time.** The console has one processor, and the libraries count on it. Each thread is one of the PC, but only the one that has the
  *turn* runs. It gives the turn away when it waits, and when a more important thread can go on. So your threads need no locks against each other
  between two calls of the kernel. But a thread that only calculates holds up all others, the timers and the cable, until it calls `Sleep`, asks for the
  time of day or enters and leaves a critical section.
- **Threads of your own system** must not call the libraries: they never have the turn. Put their data into memory, and let a thread of the console look for it.
- **The drives** are folders in the one that you name at the start:

  | Drive | Folder | What it is |
  | --- | --- | --- |
  | `D:` | `cdrom0` | the disc. Put your data there; the program cannot change them |
  | `T:`, `U:` | `partition1/data of titles/number`, `partition1/saved games/number` | what your title keeps, and its saved games. On the console these folders have other names |
  | none | `partition3` to `partition5` | for temporary files. `IoCreateSymbolicLink` gives one a letter, and `XapiFormatFATVolumeEx` empties it |

  A name such as `..` or one with a `/` is an error (123), so no path leads out of that folder. The exception is a link that you put there yourself. The
  program follows it, and what it deletes behind it is gone; only when a partition is emptied does the link go alone. A path that has 260 characters or more
  on the PC, with the one of your folder in front, gives the same error: keep that one short.
- **Memory.** There are 64 MB for all that the program takes, as on the console. `g_most_pages` in [memory.cpp](../native/pc/memory.cpp) gives more to the
  heaps, up to 256 MB. What a chip reads has to come from `XPhysicalAlloc`, or the program stops and says so. Of this kind there are 48 MB at most.
- **The end.** `program_ends(code)` ends the program. If `title_main` returns, or the program calls `HalReturnToFirmware`, the console would restart, and the
  exit code is 3: whoever started the program may start the next one on the same folder, and it finds in `LaunchDataPage` the page that this one left there.
  1 is the end of a program that broke a rule of the kernel, with the reason in the last line of the log.
- **The log** goes to the standard error output. A call that makes no sense on a PC, such as switching the console off, writes one line that begins with
  `not on a PC`, and returns what [NATIVE_SYSTEM.md](NATIVE_SYSTEM.md) names for it.
- **Exceptions.** `__try` catches nothing.
- **Settings and keys** are made up: English, and the time of Greenwich. They stand in [settings.cpp](../native/pc/settings.cpp).
- **What is left.** `what_is_left` counts handles, objects, threads and memory. Two looks at it, as at the end of the example, show what your program
  has not given back.

## What is not there, and where it goes in

| Missing | Where it goes in |
| --- | --- |
| **Sound, a picture** | The sources of both libraries are here, `src/dsound` and `src/d3d8`, but the values of their tables are only in the executable: [NATIVE_SYSTEM.md](NATIVE_SYSTEM.md#what-runs-and-what-does-not). They write to chips at fixed addresses. A chip of your own would stand in [devices.cpp](../native/pc/devices.cpp): `devices_work` lets it go on, `devices_interrupt` says when it wants something, and `devices_next_time` when it has to be looked after. |
| **A gamepad** | The shortest way leaves out the USB library: write the seven functions that [a game calls](NATIVE_SYSTEM.md#gamepads) with what your system has for gamepads. Who keeps the library puts a USB chip into `devices.cpp`. |
| **Saved games, the drive for temporary files, the start of another program** | These parts of `src/xapilib` need names of files and drives that only the executable has. The functions for files do the same work with names of your own. |
| **Another PC on the cable** | `system_cable_open`, `system_cable_send` and `system_cable_take` in [system.h](../native/pc/system.h) carry whole Ethernet packets. They lead to 127.0.0.1 on purpose: the keys in `settings.cpp` stand in public, so what goes over this cable is no secret. |
| **The other libraries** | `needs` of `pc` in the table of [build.py](../native/build.py) names the libraries that go in. Those that only calculate, such as `zlib`, can be linked besides, from the archive that `python native/build.py zlib` makes. Of the online library only the unpacker of downloads is here. |

## Another system

Everything that is different from system to system stands in one file for each: [system_on_linux.cpp](../native/pc/system_on_linux.cpp) and
[system_on_windows.cpp](../native/pc/system_on_windows.cpp). [system.h](../native/pc/system.h) lists what they have, 33 functions: a clock, threads and
signals, memory in pages, files and folders, the cable, and random numbers. For a third system

1. write a file with these functions. No other file of the folder has a `#ifdef` or a header of a system;
2. add the system to `PROCESSORS`, `system_of`, `for_system` and `LIBRARIES_OF` in [build.py](../native/build.py), where the names of such files are chosen;
3. see whether its C library lacks the two functions in [texts_on_linux.cpp](../native/pc/texts_on_linux.cpp), or has names that the libraries define,
   too, as that of Windows does: [names_on_windows.h](../native/libcmt/include/names_on_windows.h).

The processor is an x86 or an ARM, with 32 or 64 bits. Another one has to put the lowest byte of a number first, as these do.
[parts.h](../native/pc/parts.h) says what each file is for and what they need of each other.

## How it is proven

```
python native/run_tests.py pc                    # the example, and
python native/run_tests.py pc_steps              # the kernel beside the made-up one: ten seconds each
python native/run_tests.py pc_runs               # each processor beside the x86 with 32 bits: some seconds
python native/run_tests.py --faults pc pc_steps pc_runs         # 45 planted faults, and what finds each: two minutes
python native/run_tests.py pc pc_runs --on x86-64-windows       # both under Wine
python native/run_tests.py pc pc_steps --on x86-32-windows
```

The first and the third need what the example needs. The others play the runs of the libraries, and need what those need: [NATIVE.md](NATIVE.md#what-to-type).
A processor for which your PC has no compiler or no emulator is NOT RUN, with the reason.

**The example** ([test_pc.py](../native/pc/tests/test_pc.py)) runs alone, as two consoles, and as two of which one is the build for an x86 with 32 bits. All
builds take part. The test looks at the times that it has waited, at the file, and at the sockets, whose ends are both at 127.0.0.1. At its end the program
has nothing more than at its start. And the program of this page is taken from here, built, and does what the page says; so is the one that you have already,
with the commands of its chapter, for each row of its table but the last. There only a program in C was tried, by hand, which starts the thread with the
functions of Windows.

**The kernel** ([test_pc_steps.py](../native/pc/tests/test_pc_steps.py)): the made-up console has 49 runs of the base library, the heap `other` and
`xonlines`, which were compared with the original call by call. 46 of them are played on both kernels. After each call of the game the result has to be
the same, the memory of the game, which of its functions were called, and the time that has passed. Two things are not compared: the times of files and
how much room is free, because these are the PC's. Handles, addresses and numbers of threads may be others, but have to stand for the same thing each time.

Three runs cannot be played on a PC:

| Run | Why |
| --- | --- |
| `xapilib.overlapped` | The disk of the run takes five milliseconds for each transfer, and the game goes on meanwhile. Here a transfer is done when the call comes back |
| `xapilib.space` | It fills the disk up to the last byte |
| `xapilib.sections` | A program of a PC has no sections that are loaded when they are needed |

Three are played, and what they demand themselves is met, but their steps come in another order: in `xapilib.thread_of_its_own` the more important of
two threads goes first here, while the made-up kernel has all take turns; in `other.many_pages` and `other.two_heaps` the heap goes through its pages by
their addresses, and those are others. On Windows the ten runs of `other` are left out, because the test cannot call the methods of that heap there.

34 more runs are only for this kernel ([own_runs.py](../native/pc/tests/own_runs.py)). Each says in a sentence what it demands. They are about names that
would lead out of a drive, the disc, links of the owner, the rights of a file on the PC, files that two have open, when a file is deleted, what may be
emptied, how large a partition is, second handles and closed ones, which thread goes first, waiting for several objects, timers, the fast counter and the
date, a PC that has much else to do, more memory than there is, blocks that become shorter, the end, the page for the next program, and the log.

**Each processor** ([test_pc_runs.py](../native/pc/tests/test_pc_runs.py)): the runs above share the memory of the game with the test, at addresses of 32
bits, so they stay with the x86 that has these, on Linux and on Windows. A [program](../native/pc/tests/runs/runs.h) with 10 runs goes further: files,
folders, signatures, the signature files of content, threads, locks, pages, 5,700 random steps with the two heaps, and the network. It says in words what
comes of each step. These 6,100 lines, and all files that are left, have to be those of the build for an x86 with 32 bits. Among them are each packet that
the network library sends, with the same key for its random numbers. One file is left out: in it the network library keeps a seed for its random numbers,
made of whatever its memory holds at the first start.
