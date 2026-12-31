# What the game asks of the console

The game has no Windows below it. What it calls for files, threads, memory, gamepads and headsets are libraries of its own executable, and below these is
only a small kernel. Many functions have the names of Windows and do nearly the same; this page says what is different, for each function that the game
calls: 65 of the base library, 7 for the gamepads, 21 of the voice engine and 46 of the C library. The list comes from the calls that
[halo2-decompiled](https://github.com/kirklandsig/halo2-decompiled) names for each function of the game. What the page says comes from the sources and
from runs of both builds, by clang and by gcc, beside the original.

- [Two ways to port](#two-ways-to-port), and [a program of your own with gamepads or voices](#a-program-of-your-own-with-gamepads-or-voices)
- [Before the game runs](#before-the-game-runs): the heap, the drives, the first thread
- [Files and folders](#files-and-folders), [threads and waiting](#threads-and-waiting), [memory](#memory), [time and settings](#time-and-settings), [saved
  games, content, signatures](#saved-games-content-signatures), [programs and their parts](#programs-and-their-parts), [the C library](#the-c-library):
  each call, and what the port gives for it
- [Gamepads](#gamepads), and [one gamepad, packet by packet](#one-gamepad-packet-by-packet), from plugging it in to the first pressed button
- [Voices](#voices): the engine between the headsets and the network
- [The heap for the network code, and the cable](#the-heap-for-the-network-code-and-the-cable)
- [What the comparison shows](#what-the-comparison-shows)

[NATIVE.md](NATIVE.md) says what to type to build the libraries. This prints a run in words, with each call of the game and each call of the kernel. It needs
`default.xbe` from your own copy of the game, whose path is in the variable `RETAIL_XBE`:

```
python native/run_tests.py --show one_pad                # any run of the tests below
python native/run_tests.py --show saved_games_made
```

| Folder or file | What it is |
| --- | --- |
| [system_kernel.py](../native/system/tests/system_kernel.py), [base_kernel.py](../native/system/tests/base_kernel.py) | The made-up kernel: threads, waiting, timers and memory; settings, keys, sections, restarts. Each function says what it does |
| [status.py](../native/system/tests/status.py), [kernel_records.py](../native/system/tests/kernel_records.py) | The kernel's status numbers with the errors of Win32 for them, and where the members of its records lie |
| [file_system.py](../native/system/tests/file_system.py) | Its files, folders, links and disks, all in memory |
| [usb_chip.py](../native/xpp/tests/usb_chip.py), [usb_devices.py](../native/xpp/tests/usb_devices.py) | The made-up USB chip, and what is plugged into it |
| [kernel.cpp](../native/system/console/kernel.cpp) | The list of all functions of the kernel that the libraries call |
| [others.cpp](../native/xapilib/console/others.cpp), [others.cpp](../native/xpp/console/others.cpp), [sound_library.cpp](../native/voice/console/sound_library.cpp) | What the libraries call of each other and of the game |

## Two ways to port

**The calls are written anew** for the system of today. Then the middle column of the tables is what counts: it says what the game may rely on beyond the
function of the same name in Windows. This is the way for most ports.

**The library stays**, built as [NATIVE.md](NATIVE.md) says, and the port gives what is below it: the functions in the right column. They are functions of
the kernel, and most have public descriptions, because the kernel of Windows NT has them too. The made-up kernel shows how little each has to do, and
[NATIVE_PC.md](NATIVE_PC.md) has one that does it with the files, threads and clock of a PC, for the base library, the C library, the heap for the network code
and `xonlines` also [with 64 bits and on an ARM](NATIVE_PC.md#with-64-bits-and-for-an-arm). The libraries for gamepads and voices run with 64 bits,
too ([NATIVE_64_BITS.md](NATIVE_64_BITS.md)). [Below](#a-program-of-your-own-with-gamepads-or-voices) stands how a program links them.

Besides the kernel the base library asks for a few functions more: `title_main`, the game's own function; `XMemAlloc` and `XMemFree`, see [memory](#memory);
`video_cable_kind`, a number for the cable to the television; `read_time_stamp`, a fast counter of the processor; and two that may do nothing, `debugger_prints`
and `do_nothing_22d82c`, an empty function of the game that the disk gets in place of its own while the console shuts down.

### A program of your own with gamepads or voices

Your program declares the calls of a game itself, because no header has them. [usb_functions.cpp](../native/xpp/console/usb_functions.cpp) names all of the USB
library, [voice_functions.cpp](../native/voice/console/voice_functions.cpp) those of the voice engine.

```cpp
// build/pads.cpp
#include <stdio.h>
#include "xpp_lib.h"

extern "C"
{
	void __stdcall XInitDevices(dword count, s_preallocation *types);
	extern s_device_type XDEVICE_TYPE_GAMEPAD_TABLE;
}

int main()
{
	s_preallocation wanted[] = { { &XDEVICE_TYPE_GAMEPAD_TABLE, 4 } };       // four gamepads

	XInitDevices(sizeof(wanted) / sizeof(wanted[0]), wanted);
	return puts("USB has started") < 0;
}
```

```
python native/build.py xpp
clang -c -m32 -malign-double -fshort-wchar -fms-extensions -w -include native/port.h -I build/native/sources/xpp/include build/pads.cpp -o build/pads.o
```

With this program you link, in the order of the table, the file with your port and the libraries. As long as something is missing the linker names it: about
fifty functions for the USB library, and some twenty more for the voice engine. They are those in *The port gives* under [Gamepads](#gamepads) and
[Voices](#voices).

| Behind `clang -m32 build/pads.o` | Why |
| --- | --- |
| `build/native/x86-32-clang/libvoice.a build/native/x86-32-clang/libxvoice.a build/native/x86-32-clang/libvalues.a` | only for voices: the engine and its codecs, from `python native/build.py voice xvoice`, and what [reads their tables from your executable](NATIVE.md#what-comes-from-your-executable). The headers are then in `build/native/sources/voice/include`, and the engine's is `xhv_lib.h` |
| `-Wl,--whole-archive build/native/x86-32-clang/libxpp.a -Wl,--no-whole-archive` | the linker takes all files of the USB library, because its drivers are named only in a list |
| `-Wl,-T,native/xpp/lists.ld` | [puts that list together](../native/xpp/lists.ld), which the old linker did by itself. The base library has one, too: [native/xapilib](../native/xapilib/lists.ld) |
| `-lstdc++ -lm -o build/pads` | `delete`, and the mathematics of the codecs |

With 64 bits `-m32 -malign-double` goes, and the folder is `x86-64-clang`. The port then has two functions more, for
[short addresses](NATIVE_64_BITS.md#one-idea).

**Before `XInitDevices`** there has to be a page of 4 KB at the address 0x80000000, where the library puts its first records; on the console it is the first
page of all memory. On Linux `mmap` gives it with `MAP_FIXED_NOREPLACE`. With 64 bits it may lie anywhere, and the two functions say where.

**A real gamepad** says in its descriptor which kind of input device it is, a real headset which class it has. These numbers are not here:
[variables.cpp](../native/xpp/variables.cpp) of the library has made-up ones, `k_our_gamepad_kind` and `k_our_headset_class`. For a chip of your own any will
do, as long as your devices say the same; for real devices put theirs there.

**With a port that is there already.** [native/gamepads](../native/gamepads/program.cpp) is such a program: one with threads and a clock of its own that knows
what the players do, such as a port of a game, and gives the library a console for four gamepads. `python native/build.py gamepads` builds it, for each
processor, and it says in words what a game sees when a gamepad is put in, used, pulled out and put back. To copy are these parts:

| Part | What it is |
| --- | --- |
| [usb_chip.c and usb_gamepads.c](../native/xpp/chip/usb_chip.h) | the USB chip in C with a gamepad at each port: the program says what the player does, and reads how fast the motors shall run |
| [usb_console.cpp](../native/gamepads/console/usb_console.cpp) | the kernel around it, from [native/console](../native/console/kernel.h). `g_start_page_left = 0` does without the page at 0x80000000 |
| `c_in_library` in [program.cpp](../native/gamepads/program.cpp) | the lock that lets one thread at a time into the library |

`XInputOpen` and `XInputClose` wait until the gamepad has answered, and only a thread of the console can wait: `gamepads_wait_for` has one do it. A program
that calls them from a thread of its own ends with *somebody waits who must not*.

### What holds for all calls

- **Errors.** A function that fails puts a number of Win32 where `GetLastError` finds it. The library does not choose these numbers: the kernel's
  `RtlNtStatusToDosError` turns its status into one. The last error, as all variables that a thread has for itself, lies at the end of the thread's stack,
  and the library finds it through the record of the processor: `g_processor`, `g_interrupt_level` and `g_running_thread` in
  [kernel.cpp](../native/system/console/kernel.cpp).
- **Rights.** Each parameter `security` is ignored. There are no users.

## Before the game runs

`mainCRTStartup` in [startup.cpp](../src/xapilib/startup.cpp) is the entry of the program. Before it calls the game the library has done this, and a port
that leaves the library out has to do as much:

1. The first thread runs. The variables that each thread has for itself have their first values.
2. There is a heap for the process. How much of it is reserved and how much is used at once, the executable says.
3. The drive letters are connected. `D:` is the disc. `T:` is a folder on the hard disk that belongs to this title, and `U:` one for its saved games; both
   are made if they are missing, and `U:` gets a file with the title's name, and its pictures if the executable has some. `Z:` is a whole partition for
   temporary files, if the executable asks for it. Its content stays from one start to the next only while no other title needs the room.
4. If an update of the title lies on `T:`, the console restarts into it. If the disk cannot be used, or the owner does not allow titles for players of
   this age, it restarts into its own menu, the *dashboard*, with the reason.
5. The C library starts, then the constructors of the game's global objects run. They stand in [src/initializers](../src/initializers/README.md).
6. The game's own function is called: `title_main` in the sources. It is not meant to return. If it does, the console restarts into the dashboard.

**The port gives** for the first three: `PsCreateSystemThreadEx`, `HalRegisterShutdownNotification`, `NtAllocateVirtualMemory`,
`RtlInitializeCriticalSection`, `IoCreateSymbolicLink`, the functions for files below, the settings (`ExQueryNonVolatileSetting`), and the timer that
switches a console off after six hours without use (`KeInitializeTimerEx`, `KeSetTimer`, `HalInitiateShutdown`).

## Files and folders

A path always begins with a drive letter. The library hands it to the kernel as it is: there is no current folder, no `..`, and a `/` is not turned into a
`\`. Capital and small letters are the same.

| Call | Beyond Windows | The port gives |
| --- | --- | --- |
| `CreateFileA` | `model` is ignored. The last error is always written: 0, or `ERROR_ALREADY_EXISTS` if `CREATE_ALWAYS` or `OPEN_ALWAYS` has found a file. A folder needs `FILE_FLAG_BACKUP_SEMANTICS`; without it the error is `ERROR_ACCESS_DENIED`, or `ERROR_PATH_NOT_FOUND` if the path ends with a backslash | `NtCreateFile`, `RtlInitAnsiString` |
| `ReadFile`, `WriteFile` | nothing. At the end of the file an ordinary read returns TRUE with 0 bytes, one with a record for overlapped calls FALSE. The first field of such a record is the kernel's status, and 0x103 as long as the disk works | `NtReadFile`, `NtWriteFile`, `NtWaitForSingleObject` |
| `SetFilePointer` | a `method` that is none of the three counts as `FILE_CURRENT`; Windows refuses it | `NtQueryInformationFile`, `NtSetInformationFile` |
| `SetEndOfFile` | the room behind the end is given back to the disk at once | the same two |
| `GetFileSize` | nothing | `NtQueryInformationFile` |
| `FlushFileBuffers` | nothing | `NtFlushBuffersFile` |
| `CloseHandle` | also ends a search of `FindFirstFileA`; there is no function of its own for that | `NtClose` |
| `GetFileAttributesA`, `GetFileAttributesExA` | `level` is ignored | `NtQueryFullAttributesFile` |
| `SetFileAttributesA` | attributes that cannot be set are left out without an error | `NtOpenFile`, `NtSetInformationFile` |
| `DeleteFileA` | nothing: the file is gone when its last handle is closed | the same two |
| `CreateDirectoryA`, `RemoveDirectoryA` | nothing | `NtCreateFile`, `NtOpenFile`, `NtSetInformationFile` |
| `FindFirstFileA`, `FindNextFileA` | the path needs a backslash and a name behind it, else the error is `ERROR_INVALID_PARAMETER`. A folder that is missing gives `ERROR_FILE_NOT_FOUND`, in Windows `ERROR_PATH_NOT_FOUND`. The short name stays empty. `*.*` also finds names without a dot, as in Windows | `NtOpenFile`, `NtQueryDirectoryFile` |
| `GetDiskFreeSpaceExA` | what is free and what the caller may use is the same | `NtOpenFile`, `NtQueryVolumeInformationFile` |
| `XGetDiskClusterSizeA` | not in Windows. Returns the bytes of a cluster, the unit in which the disk gives room to files; with it the game calculates how much a saved game takes | the same two |
| `XMountSecondaryUtilityDrive` | not in Windows. Connects `N:` with a second partition for temporary files, which is emptied each time. It needs a `Z:` | the files of the whole disk, `IoCreateSymbolicLink`, `HalDiskCachePartitionCount` |

This is how a new file goes through the library, from the run `files`. The kernel gets the path below `\??`, the folder with the drive letters:

```
CreateFileA('T:\notes.txt', GENERIC_READ | GENERIC_WRITE, 0, 0, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, 0)
    NtCreateFile(handle, access | SYNCHRONIZE | FILE_READ_ATTRIBUTES, name, status, 0, 80, 0, FILE_CREATE, 60)
WriteFile(file, text, 33, written, 0)
    NtWriteFile(file, 0, 0, 0, status, text, 33, 0)
SetFilePointer(file, 2, 0, FILE_CURRENT)
    NtQueryInformationFile(file, status, position, 8, FilePositionInformation)
    NtSetInformationFile(file, status, position, 8, FilePositionInformation)
```

The 60 stands for two options: the call waits until the disk is done, and the path must not be a folder. With `FILE_FLAG_OVERLAPPED` the first one is left
out.

## Threads and waiting

The console has one processor: two threads never run at the same moment, and as long as a thread is ready, none with a lower priority runs. A port to a
computer with several processors has to know that the game was only tried in this way.

| Call | Beyond Windows | The port gives |
| --- | --- | --- |
| `CreateThread` | a `stack_size` of 0 is the size that the executable names. Before the thread's own function the library sets the variables that each thread has for itself, and calls the routines that asked to be told of new threads; when the function returns it calls them again | `PsCreateSystemThreadEx`, `PsTerminateSystemThread`, `RtlEnterCriticalSection`, `RtlLeaveCriticalSection` |
| `SetThreadPriority` | the priority counts from that of the title. 15 and -15 are the highest and the lowest that the kernel allows | `ObReferenceObjectByHandle`, `KeSetBasePriorityThread`, `ObfDereferenceObject` |
| `SwitchToThread` | nothing, but the game waits with it in 35 of its files: it looks, lets another thread run, and looks again | `NtYieldExecution` |
| `GetCurrentThreadId` | nothing | the thread's record |
| `CreateSemaphoreA`, `CreateMutexA` | the last error is 0 if the object is new | `NtCreateSemaphore`, `NtCreateMutant` |
| `ReleaseSemaphore`, `ReleaseMutex` | nothing | `NtReleaseSemaphore`, `NtReleaseMutant` |
| `WaitForSingleObject` | nothing: the kernel's status is the result, and has the numbers of Win32. If the owner of a mutex has ended, that is 0x80 | `NtWaitForSingleObjectEx` |
| `GetLastError`, `SetLastError` | each thread has its own, as in Windows | the thread's variables |
| `XSaveFloatingPointStateForDpc`, `XRestoreFloatingPointStateForDpc` | not in Windows. The game calls them in a function that it lets the graphics library call back, because the registers belong to the thread that was interrupted. If such a function runs on a thread of its own, both can be empty | `KeSaveFloatingPointState`, `KeRestoreFloatingPointState` |

The library also has events, `Sleep`, and waiting for several objects; other libraries need them, and the runs cover them. It has neither fibers nor
timers for a program to wait for. Critical sections are the kernel's own.

## Memory

The console has 64 MB and no page file. The chips read the same memory, and most of what they read has to lie in one piece.

| Call | Beyond Windows | The port gives |
| --- | --- | --- |
| `VirtualAlloc`, `VirtualFree` | nothing | `NtAllocateVirtualMemory`, `NtFreeVirtualMemory` |
| `GlobalMemoryStatus` | `load` and both numbers of the page file are always 0 | `MmQueryStatistics` |
| `XPhysicalAlloc` | not in Windows. Gives memory in one piece, anywhere or at a physical address, for the chips. The address for the processor is the physical one + 0x80000000 | `MmAllocateContiguousMemoryEx` |
| `XPhysicalProtect` | not in Windows. Changes the protection of such pages | `MmSetAddressProtect` |
| `physical_memory_free` | not in Windows. Frees such memory | `MmFreeContiguousMemory` |
| `XMemAllocDefault`, `XMemFreeDefault` | not in Windows. The highest bit of `attributes` chooses memory in one piece, with alignment and protection in other bits; without it the heap of the process gives the memory. [title_memory.h](../include/title_memory.h) has the bits | those above, and critical sections for the heap |

**The game gives, too.** All libraries take their memory from two functions, `XMemAlloc` and `XMemFree`. The game has its own, which look at who asks, and
lead to the two in the last row for the rest. A port that keeps a library but not this part of the game writes these two.

The heap of the process works as that of Windows NT did. A block has a header of 16 bytes and lies at a multiple of 16. `realloc` grows a block where it
lies if there is room behind it.

## Time and settings

A time is a number of units of 100 ns since 1601, as in Windows.

| Call | Beyond Windows | The port gives |
| --- | --- | --- |
| `GetTickCount` | grows by 1 in each millisecond. In Windows it grows in steps of 10 to 16 | the variable `KeTickCount` |
| `GetSystemTimeAsFileTime` | nothing | `KeQuerySystemTime` |
| `CompareFileTime` | nothing | nothing |
| `FileTimeToSystemTime` | never fails | `RtlTimeToTimeFields` |
| `GetLocalTime`, `FileTimeToLocalFileTime` | the time zone comes from the owner's settings, with summer time only if the owner wants it. The second takes the difference that holds now, not the one at the time that it is given | the same, `RtlTimeFieldsToTime`, `ExQueryNonVolatileSetting` |
| `XGetLanguage` | not in Windows, as all below. 1 is English, 2 Japanese, up to 9; more than 9 counts as English, 0 means that it cannot be read | `ExQueryNonVolatileSetting` with `XC_LANGUAGE` |
| `XGetGameRegion` | 1 America, 2 Japan, 4 the rest of the world: where the console was made for | with `XC_FACTORY_GAME_REGION` |
| `XGetVideoStandard` | 1 America, 2 Japan, 3 PAL | with `XC_FACTORY_AV_REGION` |
| `XGetVideoFlags` | what the owner allows for the picture. The three bits of high definition (0xe) only count with the cable for it, and never on a console for PAL | with `XC_VIDEO`, and `video_cable_kind` of the sound library |
| `XGetAutoLogonFlag` | 1 if the owner wants to be logged on without a question, else 2 | with `XC_MISC` |

## Saved games, content, signatures

A saved game is a folder on `U:`. Its name is made of 12 hexadecimal digits, calculated from the name that the player reads. That name stands in the
folder, in the file `SaveMeta.xbx`. What else is in the folder is up to the game.

| Call | What it does | The port gives |
| --- | --- | --- |
| `XCreateSaveGame` | makes the folder, or opens the one that belongs to the name, and gives back its path. `CREATE_NEW` and a game that is there: `ERROR_ALREADY_EXISTS`. `OPEN_EXISTING` and none: `ERROR_PATH_NOT_FOUND`. A folder that belongs to another name: 1169 with `OPEN_EXISTING`, else 82. Without `OPEN_EXISTING` a folder that is there counts as changed now | the functions for files, `KeQuerySystemTime` |
| `XDeleteSaveGame` | deletes the folder with all that is in it, files that can only be read as well. An open file in it stops that | the same |
| `XFindFirstSaveGame`, `XFindNextSaveGame`, `XFindClose` | list the folders with their names. What is no saved game is passed over. At the end the last error is `ERROR_NO_MORE_FILES` | the same |
| `XFindFirstContent`, `XFindNextContent` | list what the owner has loaded for this title, such as levels, with its name in the owner's language, or else the usual one. The game says which kinds it wants. `XFindClose` ends this search, too | the same, `XGetLanguage` |
| `XCalculateSignatureBegin`, `XCalculateSignatureUpdate`, `XCalculateSignatureEnd` | calculate a signature over data that comes in pieces, 20 bytes long. Kind 0 is good on every console, kind 1 only on this one, and 2 is a mere digest (SHA-1), without a key. 8 is for the online service, and the online library makes it. The library only calculates; what follows if two are not the same is up to the game | `XcSHAInit`, `XcSHAUpdate`, `XcSHAFinal`, `XcHMAC`, and three keys: `XboxSignatureKey`, `XboxAlternateSignatureKeys`, `XboxHDKey` |

The keys belong to the console and are not in this project. The tests use made-up ones.

From the run `saved_games_made`, a saved game with the name "Chapter 1":

```
XCreateSaveGame('U:\', 'Chapter 1', OPEN_ALWAYS, 0, path, 260)
    opens \??\U:\A952A1093F22, make
    opens \??\U:\A952A1093F22\SaveMeta.xbx, open or make
    \Device\Harddisk0\partition1\UDATA\12340064\A952A1093F22\SaveMeta.xbx gets 34 bytes: Name=Chapter 1
    returns 0, and the path is U:\A952A1093F22\
```

The 34 bytes are wide characters with their mark in front and a line end behind. `12340064` is the number of the made-up title.

## Programs and their parts

| Call | What it does | The port gives |
| --- | --- | --- |
| `XLaunchNewImageA` | ends the title and starts another program of the disc, or without a path the dashboard. The console restarts for that, so the call does not come back, unless it fails. 3,072 bytes of `data` go along in a page of memory that outlives the restart | `HalReturnToFirmware`, `MmAllocateContiguousMemory`, `MmPersistContiguousMemory`, the variable `LaunchDataPage` |
| `XGetLaunchInfo` | takes these 3,072 bytes and their kind in the program that was started. Only the first call finds them; without any it returns `ERROR_NOT_FOUND` | `LaunchDataPage`, `MmFreeContiguousMemory` |
| `section_load`, `section_free` | load a part of the executable by its name when it is needed, and give it up. Each load counts, and after as many calls of the second the part is gone | `XeLoadSection`, `XeUnloadSection` |

The game loads the programs for the sound chip in this way. A port without sections reads a file.

## The C library

The game calls 46 functions of the C library. `strncpy`, `strstr`, `wcsncpy`, `qsort`, `atoi`, `ceil` and most others are those of the standard, and any
library serves. These are different, or are not in the standard:

| Call | What to know | The port gives |
| --- | --- | --- |
| `rand` | each thread has its own row. The first thread begins as after `srand(0)`: 38, 7719, 21238. All others begin with 1. The largest number is 32,767 | the thread's variables |
| `_vsnprintf`, `_vsnwprintf` | return a negative number if the text does not fit, and then there is no 0 at its end | nothing |
| `sprintf` | an exponent has three digits: `1.4142e+000` | nothing |
| `towlower`, `_wcsicmp` | only A to Z have small letters | nothing |
| `wcscmp` | returns -1, 0 or 1; `wcsncmp` and `_wcsicmp` the difference of the two characters | nothing |
| `qsort` | equal elements may change places. The order in which they come out is always the same, but another library has another one | nothing |
| `fopen`, `fscanf`, `fgets`, `fclose` | one place of the game reads a file with them. In a text file a line may end with two characters, of which the program sees one | the base library |
| `time` | seconds since 1970, by the console's clock | `GetSystemTimeAsFileTime` |
| `operator new`, `operator delete` | memory of the process heap, in sizes that are multiples of 16. Without memory `operator new` throws `std::bad_alloc`. In the native library they are `crt_new` and `crt_delete`, so that a program keeps its own | the base library |
| `_control87`, `_clearfp` | set and read how the coprocessor rounds and which errors it reports. [NATIVE.md](NATIVE.md#rounding) says how the libraries round | nothing |
| `_ftol2`, `_chkstk`, `_allmul` and other helpers | the old compiler calls them by itself, another compiler has its own | nothing |

The first three streams have no file: what a program prints with `printf` appears nowhere.

## Gamepads

The game knows seven functions. Each port of the console has a *slot*, 0 to 3, whatever was plugged in first. A gamepad has two sockets: what is in the
first one has the slot of the gamepad, what is in the second one 16 more.

| Call | What the game may rely on |
| --- | --- |
| `XInitDevices` | starts USB, with a list of what the game wants: here 4 gamepads, 8 memory units, 4 microphones and 4 headphones. It does not wait for them: one that is there from the start is found about 140 ms later |
| `XGetDeviceChanges` | returns 1 if something has changed since the last call, with a bit for each slot: what was put in and what was taken out. A gamepad that was exchanged for another is in both. One that was put in and taken out between two calls is in none |
| `XInputOpen` | waits until the first report has come, a few milliseconds. Without a gamepad the error is 1167, for one that is open already 32. A last parameter of 0 leaves it to the library how often the gamepad is asked: here every 4 ms, a choice of ours |
| `XInputGetState` | never waits. Gives the newest report and a number that grows with each. If the gamepad is gone it returns 1167 and the last report, so a pressed button stays pressed until the game looks at the result |
| `XInputSetState` | sends the speeds of the two motors, and never waits. The record belongs to the library until its first field is no longer 997. A port that is done at once writes 0 there |
| `XInputGetCapabilities` | asks the gamepad which buttons it has: a set bit means that this bit of a report is used |
| `XInputClose` | waits until the last request has ended |

What `XInputGetState` gives, after the number, is a report without its first two bytes. The names of the buttons are those of xpad, the public driver of
Linux:

| Byte | What it is |
| --- | --- |
| 0 | a bit for each: up, down, left, right on the cross, start, back, the left stick pressed, the right stick pressed |
| 1 | 0 |
| 2 to 9 | how far each is pressed, 0 to 255: A, B, X, Y, black, white, the left trigger, the right trigger. The library makes a 0 of everything below 32 |
| 10 to 17 | four numbers of 16 bits with a sign: the left stick across and up, then the right one |

**The port gives**, if it keeps the library: the registers of the chip at 0xfed00000 and what it does with the lists in memory (it is an OHCI, for which
there is a public description; [usb_chip.py](../native/xpp/tests/usb_chip.py) has all that the library needs); an interrupt (`HalGetInterruptVector`,
`KeInitializeInterrupt`, `KeConnectInterrupt`) and the deferred calls of it (`KeInitializeDpc`, `KeInsertQueueDpc`); timers; memory in one piece and its
physical address (`MmAllocateContiguousMemory`, `MmGetPhysicalAddress`); `KeRaiseIrqlToDpcLevel` and `KfLowerIrql`; `KeSetEvent` and
`KeWaitForSingleObject`; and, for memory units, the calls of the kernel for disks. Of other libraries it calls `SetLastError` and
`XAutoPowerDownResetTimer`, which starts the six hours anew when somebody plays; `XMemAlloc` and `XMemFree`; and for headsets `sound_packet_begin` and
`sound_packet_finish`. A port that writes the seven functions anew needs none of this.

## One gamepad, packet by packet

In USB the console asks and the device answers. A **packet** is what goes over the cable in one piece. An **endpoint** is one of the sources and targets
of data inside a device; endpoint 0 is there for orders. An order has three parts: 8 bytes that say what is wanted, then data in one direction, then an
empty packet in the other, which says that all has come. The packets of an endpoint take turns between two marks, DATA0 and DATA1, so that one that came
twice is noticed. The chip works in **frames** of a millisecond.

This is the run `one_pad`: a gamepad is there from the start, and its player presses a button. The times are those of the made-up clock, in milliseconds.
The bytes that the gamepad sends are made up as well; a real one has another kind, and can have other sizes or another current.

**It is found.** The chip sees at a port that something is there. `c_node::device_connected` lets it rest for 100 ms. Then `usb_reset_port` resets the
port, which takes 10 ms, and the device rests for 10 more.

| Time | Who | Bytes | What they say |
| --- | --- | --- | --- |
| 121 | console, to address 0 | `80 06 00 01 00 00 08 00` | send the first 8 bytes of your descriptor. Each new device answers to the address 0 (`usb_ask_packet_size`) |
| | gamepad | `12 01 10 01 00 00 00 08` | 18 bytes of kind 1, a device; USB 1.1; no class of its own; the last byte is what counts here: endpoint 0 takes 8 bytes in a packet |
| | console | none | all has come |
| 123 | console | `00 05 01 00 00 00 00 00` | your address is 1 from now on (`usb_packet_size_read`). It has 2 ms to take it |
| | gamepad | none | yes |
| 128 | console, to address 1 | `80 06 00 02 00 00 50 00` | send your configuration, 80 bytes at most (`usb_ask_configuration`) |
| | gamepad | `09 02 20 00 01 01 00 80 32` | 32 bytes in all, one interface, this is configuration 1, it takes 100 mA (0x32 times 2) |
| | | `09 04 00 00 02 58 42 00 00` | interface 0 with two endpoints. Class 58, subclass 42: an input device of this console |
| | | `07 05 82 03 20 00 04` | endpoint 2, to the console (80), for short reports at regular times (3), up to 32 bytes, every 4 ms |
| | | `07 05 02 03 20 00 04` | the same from the console, for the motors |
| 130 | console | none | all has come |
| 132 | console | `00 09 01 00 00 00 00 00` | use configuration 1 (`usb_configuration_read`) |
| | gamepad | none | yes |

These 32 bytes go in four packets of 8. A fifth, empty one says that there are no more, because the console would have taken 80. Now the library knows the
class and finds the driver, `input_attach` ([input_polling.cpp](../src/xpp/input_polling.cpp)), and that asks what kind of input device it is:

| Time | Who | Bytes | What they say |
| --- | --- | --- | --- |
| 134 | console | `c1 06 00 42 00 00 10 00` | send your descriptor as an input device, 16 bytes |
| | gamepad | `10 42 00 01 21 02 14 06` and eight `ff` | 16 bytes of kind 42, version 1.0; 21 is a gamepad, a number that we chose, of the subkind 2; its reports have 20 bytes, those to it 6 |

From here on `XGetDeviceChanges` tells the game that slot 0 has a gamepad.

**It is opened.** The game looks after 300 ms and calls `XInputOpen`. The library asks once with an order how things stand (`input_open_at`), and the call
returns when the answer is there:

| Time | Who | Bytes | What they say |
| --- | --- | --- | --- |
| 301 | console | `a1 01 00 01 00 00 14 00` | send a report, 20 bytes |
| | gamepad | `00 14`, then eighteen `00` | report 0, 20 bytes long: nothing is pressed |

**It is asked.** Now the chip asks endpoint 2 every 4 ms, without the library. As long as nothing changes the gamepad says that it has nothing yet, and
the chip goes on asking; nobody else notices that. At 322 the player presses A:

| Time | Who | Bytes | What they say |
| --- | --- | --- | --- |
| 324 | gamepad | `00 14 00 00 c8 00 00 00 00 00` and ten `00` | A is pressed, 200 of 255. All other buttons and the sticks are in the report as well |

The chip notes that the packet has come and interrupts at the end of the frame. `input_report_done` copies the report, counts it, and hands the chip the
next question. The next `XInputGetState` returns 0, the number 1, and in byte 2 of the data 200.

**The motors** are an order, from the run `motors`:

| Time | Who | Bytes | What they say |
| --- | --- | --- | --- |
| 303 | console | `21 09 00 02 00 00 06 00` | here is a report for you, 6 bytes |
| | console | `00 06 00 40 ff ff` | report 0, 6 bytes long: the left motor at 0x4000 of 0xffff, the right one at full speed |
| | gamepad | none | yes |

**It is pulled out.** The chip sees that at the port, too. The game learns of it twice: `XGetDeviceChanges` has the slot among those that were taken out,
and `XInputGetState` returns 1167. If the gamepad is still there but fails several times in a row, the library resets it and finds it once more. For the
game that is a gamepad that was exchanged for another.

A keyboard or a mouse is found by the same driver, but the game has no use for them. A device without a driver only has its port switched off.

## Voices

The *voice engine*, in [src/xvoice](../src/xvoice/README.md), takes the voices from the microphones, packs them, and gives the packets to the game, which
sends them over the network. The packets of others come back through the game. The engine works by a timer every 20 ms, and the length of a packet is as
much. The words of the table are explained in the head of [xhv_lib.h](../include/xhv_lib.h).

A result is 0 when all went well, else negative; `E_FAIL` means that the call does not fit the state, such as a port without a player.

| Call | What it does |
| --- | --- |
| `XHVEngineCreate`, `XHVEngine_Release` | make the one engine, with the most players here and elsewhere; give it back |
| `XHVEngine_SetCallbackInterface` | sets the object of the game that is told (below). It is needed before the first player is registered |
| `XHVEngine_EnableProcessingMode` | makes a mode usable: talk with others, hear oneself, or mail. All have to be enabled before the first player is registered |
| `XHVEngine_RegisterLocalTalker`, `XHVEngine_UnregisterLocalTalker` | a player at a port begins or ends |
| `XHVEngine_SetProcessingMode` | puts a player into a mode. Without a headset that is only noted, and happens when one is plugged in |
| `XHVEngine_GetLocalTalkerStatus` | is there a headset, and does somebody speak into it |
| `XHVEngine_SetVoiceMask` | changes the player's voice before it is packed, so that nobody elsewhere hears the real one |
| `XHVEngine_RegisterRemoteTalker`, `XHVEngine_UnregisterRemoteTalker`, `XHVEngine_GetRemoteTalkers` | a player elsewhere, by number. Nobody hears one before one of the next two calls |
| `XHVEngine_SetPlaybackPriority`, `XHVEngine_SetMixBinMapping` | how important a voice is for a port, or that it is silent there; into which headphone or speaker it goes, and how loud. The first priority after a silence sets the full volume, so the volumes have to come after it (the run `nearby`) |
| `XHVEngine_SetMaxPlaybackStreamsCount` | how many voices are unpacked in one frame |
| `XHVEngine_SubmitIncomingVoicePacket` | hands over packets that came from the network, 10 bytes each |
| `XHVEngine_IsTalking` | was there something from this player in the last frame: for the sign beside a name |
| `XHVEngine_VoiceMailRecord`, `XHVEngine_VoiceMailPlay`, `XHVEngine_VoiceMailStop` | record a mail into memory of the game, and play one, in the headphone or the speakers |
| `XHVEngine_DoWork` | what has to happen on the game's own thread. The game calls it in each picture; only here is it told of packets and headsets |

The object of the game is `ITitleXHV`: a packet is ready to be sent, a headset has come or gone, the microphone has brought 20 ms, a mail is recorded, a
mail has ended. The microphone's 20 ms come from a deferred call, in the middle of whatever thread is running, all others from `XHVEngine_DoWork`.

**On the way** a voice becomes 400 bytes a second without its headers. The other side keeps each packet for a while, 240 ms at first, so that a late one
still fits in; for one that is lost the last one is played again, once. In the run `over_the_network` two consoles talk with their headsets through the
secure channel of [the network library](NATIVE_NETWORK.md); each packet, its time and what the headphone gets are those of the original.

**The port gives**, if it keeps the engine: the USB library with the headsets; the timer and the deferred calls of the kernel, and a stack of its own for
the codecs (`MmCreateKernelStack`); `QueryPerformanceCounter`; the codecs, which are in the same folder; and ten functions of the sound library, such as
`sound_create_stream`. The sound chip brings what is played to the 16,000 samples a second of the headset, with a program that the game loads, and the
engine takes it from a ring in memory. A port that writes this part anew keeps the codecs if it wants to talk to consoles:
[NATIVE.md](NATIVE.md#xvoice-voices).

## The heap for the network code, and the cable

For its network code the game makes a heap of its own, a `c_front_end`, see [src/other](../src/other/README.md): pieces of equal length lie together in
pages, and no piece has a header. The game calls three functions: the constructor, and the constructor and destructor of `c_area_source`, from which it
derives the source of the memory. The calls that ask for memory go through the table of virtual functions.

**The port gives** nothing but that source: three functions, to get an area, to give it back, and to tell the size of a page. With the source of the
library it is `VirtualAlloc` and `VirtualFree`. Without locks, as in the game, only one thread at a time may use the heap.

`XNetGetEthernetLinkStatus` tells whether the network cable is plugged in, how fast it is, and whether both sides can send at once, as bits; 0 without a
cable. **The port gives** `PhyGetLinkState`, and `PhyInitialize` in case that nobody has started the chip.

## What the comparison shows

Each run is a small game that calls the library, on a made-up console. After each step these are compared between the original and both builds: the calls
of the kernel with their parameters, what each chip was told, the results, the memory of the library, of the game and of the kernel, and the time.

| Library | Runs | Steps |
| --- | --- | --- |
| [xpp](../native/xpp/tests/test_xpp.py) | 33 | 497,039 |
| [xapilib](../native/xapilib/tests/test_xapilib.py) | 70 | 129,486 |
| [crt](../native/crt/tests/test_crt.py), a part of libcmt | 18 | 32,572 |
| [voice](../native/voice/tests/test_voice.py), the engine of xvoice | 21 | 987,101 |
| [other](../native/other/tests/test_other.py) | 16 | 93,799 |
| [xonlines](../native/xonlines/tests/test_xonlines.py) | 6 | 6,874 |
| [initializers](../native/initializers/tests/test_initializers.py) | 1 | 634 |

Everything is equal. The table in [NATIVE.md](NATIVE.md) says how many functions run meanwhile. `python native/run_tests.py --faults` puts small faults
into copies of the libraries, seven to 27 into each of these, and each is found.

Some runs are there for what goes wrong: `heap_without_memory` and those whose names end with "refused" let the kernel refuse one call after the other, or
have memory for one piece more each time (`refuse_each_in_turn` and `run_out_of_memory` in [runs.py](../native/system/tests/runs.py)); in `an_order_is_refused`
and `an_order_gets_no_answer` a device refuses each order of USB once, or says nothing; and the voice engine has no memory, no listener, packets that come
twice or late, and a title that calls it too seldom.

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
