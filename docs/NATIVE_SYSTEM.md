# What the game asks of the console

The game has no Windows below it. What it calls for files, threads, memory and headsets are libraries of its own executable, and below these is only a small
kernel. Many functions have the names of Windows and do nearly the same; this page says what is different. It has the libraries that run on a PC of today
without any value of the executable. What it says comes from the sources and from runs of the libraries beside the original.

- [What runs, and what does not](#what-runs-and-what-does-not)
- [Two ways to port](#two-ways-to-port), and what comes [before the game runs](#before-the-game-runs)
- [Files and folders](#files-and-folders), [threads and waiting](#threads-and-waiting), [memory](#memory), [time and settings](#time-and-settings),
  [signatures and sections](#signatures-and-sections), [strings and sorting](#strings-and-sorting): each call, and what the port gives for it
- [Voices](#voices): the engine between the headsets and the network
- [The heap for the network code, and the cable](#the-heap-for-the-network-code-and-the-cable)
- [Downloads](#downloads): how they are unpacked, and the files with their signatures
- [What is not compared](#what-is-not-compared)

[NATIVE.md](NATIVE.md) says what to type to build the libraries. This prints a run in words, with each call of the game and each call of the kernel:

```
python native/run_tests.py --show files                  # any run of the tests below
python native/run_tests.py --show headset_pulled_out
```

## What runs, and what does not

Each run is a small game that calls the library, on a made-up console. After each step these are compared between the original and each build: the calls
of the kernel with their parameters, the results, the memory of the library, of the game and of the kernel, and the time. Everything is equal.
[NATIVE.md](NATIVE.md) says on which processors each library runs.

| Library | What of it | Runs | Steps | Functions reached |
| --- | --- | --- | --- | --- |
| [xapilib](../native/xapilib/tests/test_xapilib.py) | files, threads, memory, time, settings, signatures, sections | 33 | 19,955 | 144 of 151 |
| [voice](../native/voice/tests/test_voice.py), in src/xvoice | the voice engine, without its codecs | 7 | 105,394 | 268 of 277 |
| [other](../native/other/tests/test_other.py) | the heap for the network code | 10 | 59,218 | 99 of 106 |
| [xonlines](../native/xonlines/tests/test_xonlines.py) | signature files, the state of the network cable | 5 | 5,953 | 19 of 19 |
| [initializers](../native/initializers/tests/test_initializers.py) | constants that are calculated before the game starts | 1 | 634 | 307 of 307 |
| [xonline](../native/xonline/tests/test_xonline.py) | the unpacking of downloads | 48 files | | 21 of 21 |
| [libcmt](../native/libcmt/tests/test_libcmt.py) | strings, sorting, `MulDiv` | 1,310 cases | | 21 of 26 |

`python native/run_tests.py --faults` puts small faults into copies of the libraries, three to six into each of these, and each is found.

**No value of the executable is here.** The variables that a library needs stand in its `variables.cpp`: most begin empty, some are numbers of public
standards, such as those of UTF-8, and five are a choice of ours, such as how much a heap reserves; the test gives the original the same five. All others
are empty in the native library, so a run that needed one would differ from the original. Only `initializers` gets more: 81 of its functions read variables
of the game, mostly the number of a behavior to make a mask of it ([behavior_masks.cpp](../src/initializers/behavior_masks.cpp)), and the test reads these
in place from your executable.

**What stays out** needs tables or texts that only the executable has:

- the graphics (`src/d3d8`): each of the runs that there are for it reads at least 14 tables, such as the first values of its render states;
- the sound (`src/dsound`): at least 10, such as the formats and the registers of its lists;
- the service for online players (`src/xonline`) but for the unpacking: at least 10, such as the readers and writers of its tickets;
- USB (`src/xpp`): 10, the records of its drivers and the lists of them;
- the codecs of the voices (`src/xvoice`), the music (`src/wmadec`) and the films (`src/bink`): the tables that they calculate with;
- of the base library the start of a program, the drive for temporary files, saved games, content, and the start of another program: names of files and disks;
- of the C library printing, reading, mathematics and the classes of characters: tables again.

The made-up console, and where to look for what:

| Folder or file | What it is |
| --- | --- |
| [system_kernel.py](../native/system/tests/system_kernel.py), [base_kernel.py](../native/system/tests/base_kernel.py) | The made-up kernel: threads, waiting, timers and memory; settings, keys, sections. Each function says what it does |
| [whole_addresses.py](../native/system/tests/whole_addresses.py) | With 64 bits: turns the memory and the messages of the library into the form that they have on the console |
| [status.py](../native/system/tests/status.py), [kernel_records.py](../native/system/tests/kernel_records.py) | The kernel's status numbers with the errors of Win32 for them, and where the members of its records lie |
| [file_system.py](../native/system/tests/file_system.py) | Its files and folders, all in memory |
| [kernel.cpp](../native/system/console/kernel.cpp) | The list of all functions of the kernel that these libraries call |
| [others.cpp](../native/xapilib/console/others.cpp), [sound_library.cpp](../native/voice/console/sound_library.cpp), [headsets.cpp](../native/voice/console/headsets.cpp), [codecs.cpp](../native/voice/console/codecs.cpp) | What the libraries call of each other and of the game |

## Two ways to port

**The calls are written anew** for the system of today. Then the middle column of the tables is what counts: it says what the game may rely on beyond the
function of the same name in Windows. This is the way for most ports.

**The library stays**, built as [NATIVE.md](NATIVE.md) says, and the port gives what is below it: the functions in the right column. They are functions of
the kernel, and most have public descriptions, because the kernel of Windows NT has them too. The made-up kernel shows how little each has to do, and
[NATIVE_PC.md](NATIVE_PC.md) has one that does it with the files, threads and clock of a PC, also [with 64 bits and on an
ARM](NATIVE_PC.md#with-64-bits-and-for-an-arm).

Besides the kernel the base library asks for a few functions more: `XMemAlloc` and `XMemFree`, see [memory](#memory); `video_cable_kind`, a number for the
cable to the television; `read_time_stamp`, a fast counter of the processor; and two that may do nothing, `debugger_prints` and `do_nothing_22d82c`, an empty
function of the game that the disk gets in place of its own while the console shuts down.

Two things hold for all calls:

- **Errors.** A function that fails puts a number of Win32 where `GetLastError` finds it. The library does not choose these numbers: the kernel's
  `RtlNtStatusToDosError` turns its status into one. The running thread and the interrupt level stand in the record of the processor: `g_processor`,
  `g_interrupt_level` and `g_running_thread` in [kernel.cpp](../native/system/console/kernel.cpp).
- **Rights.** Each parameter `security` is ignored. There are no users.

## Before the game runs

On the console `mainCRTStartup` in [startup.cpp](../src/xapilib/startup.cpp) prepares all that the calls below need. A port that takes the library from here
does three things in its place, as `begin` in [base_console.py](../native/xapilib/tests/base_console.py) does:

1. It connects the drive letters with folders: `D:` is the disc, `T:` a folder on the hard disk that belongs to this title, and `U:` one for its saved games.
2. It makes the heap of the process with `HeapCreate` and writes it to `g_process_heap`.
3. It makes the lock `g_thread_notify_lock` with `RtlInitializeCriticalSection`, before the first thread.

The [kernel for a PC](NATIVE_PC.md) does the same for a program: [program_start.cpp](../native/pc/program_start.cpp).

If the console is to switch itself off after six hours without use, it also calls `XapiInitAutoPowerDown`, and `XAutoPowerDownResetTimer` whenever somebody
plays.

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

## Signatures and sections

| Call | What it does | The port gives |
| --- | --- | --- |
| `XCalculateSignatureBegin`, `XCalculateSignatureUpdate`, `XCalculateSignatureEnd` | calculate a signature over data that comes in pieces, 20 bytes long. Kind 0 is good on every console, kind 1 only on this one, and 2 is a mere digest (SHA-1), without a key. 8 is for the online service, and the online library makes it. The library only calculates; what follows if two are not the same is up to the game | `XcSHAInit`, `XcSHAUpdate`, `XcSHAFinal`, and three keys: `XboxSignatureKey`, `XboxAlternateSignatureKeys`, `XboxHDKey` |
| `section_load`, `section_free` | load a part of the executable by its name when it is needed, and give it up. Each load counts, and after as many calls of the second the part is gone | `XeLoadSection`, `XeUnloadSection` |

The keys belong to the console and are not in this project. The tests use made-up ones. The game loads the programs for the sound chip as sections; a port
without sections reads a file.

## Strings and sorting

The functions of [src/libcmt](../src/libcmt/README.md) for strings are those of the standard, and any library serves. Three things are different:

| Call | What to know |
| --- | --- |
| `towlower`, `_wcsicmp` | only A to Z have small letters |
| `wcscmp` | returns -1, 0 or 1; `wcsncmp` and `_wcsicmp` the difference of the two characters |
| `qsort` | equal elements may change places. The order in which they come out is always the same, but another library has another one |

In the library the names begin with `crt_`, so that both can be in one program.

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
| `XHVEngine_SetPlaybackPriority`, `XHVEngine_SetMixBinMapping` | how important a voice is for a port, or that it is silent there; into which headphone or speaker it goes |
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

**The port gives**, if it keeps the engine: the headsets (`headset_open`, `input_get_devices`); the timer and the deferred calls of the kernel, and a stack
of its own for the codecs (`MmCreateKernelStack`); `QueryPerformanceCounter`; the codecs, which are in the same folder; and ten functions of the sound
library, such as `sound_create_stream`. The sound chip brings what is played to the 16,000 samples a second of the headset, with a program that the game
loads, and the engine takes it from a ring in memory. The tests have all of these made up: [headsets.py](../native/voice/tests/headsets.py),
[sound_library.py](../native/voice/tests/sound_library.py) and [made_up_codecs.py](../native/voice/tests/made_up_codecs.py).

## The heap for the network code, and the cable

For its network code the game makes a heap of its own, a `c_front_end`, see [src/other](../src/other/README.md): pieces of equal length lie together in
pages, and no piece has a header. The game calls three functions: the constructor, and the constructor and destructor of `c_area_source`, from which it
derives the source of the memory. The calls that ask for memory go through the table of virtual functions.

**The port gives** nothing but that source: three functions, to get an area, to give it back, and to tell the size of a page. With the source of the
library it is `VirtualAlloc` and `VirtualFree`. Without locks, as in the game, only one thread at a time may use the heap.

`XNetGetEthernetLinkStatus` tells whether the network cable is plugged in, how fast it is, and whether both sides can send at once, as bits; 0 without a
cable. **The port gives** `PhyGetLinkState`, and `PhyInitialize` in case that nobody has started the chip.

## Downloads

A download is a cabinet file, packed by LZX, for which there is a public description. `lzx_init` gives the unpacker a window, `lzx_unpack` unpacks one block
of at most 32 KB after the other ([lzx_start.cpp](../src/xonline/lzx_start.cpp)); [program.cpp](../native/xonline/program.cpp) shows both. **The port
gives** the memory, and nothing else. The runs pack files of up to 256 KB themselves ([packed_file.py](../native/xonline/tests/packed_file.py)), with each
kind of block and with four sizes of the window.

What a title gets in addition to its disc has a file that says which bytes belong to it. `XcsCreateSignatureFile` begins one, `XcsRegisterSignatureWithData`
takes each file or a part of one, and `XcsWriteSignatureFile` writes it ([signature_file.cpp](../src/xonlines/signature_file.cpp)). **The port gives** the
functions for files, the heap, and the digests `XcSHAInit`, `XcSHAUpdate` and `XcSHAFinal`.

## What is not compared

- What a disk or a headset does. The made-up ones do what the libraries need, in an order that is the same each time.
- Two things at the same moment: the console has one processor, and threads change only where the kernel lets them.
- What the libraries do when their own records are damaged, and most of what they do without memory.
- The constructors of the game's objects in [src/initializers](../src/initializers/README.md) that only write constants or addresses. Reading them shows as
  much.
- The voice engine together with its codecs. The tests answer for the codecs.
- Real time.
