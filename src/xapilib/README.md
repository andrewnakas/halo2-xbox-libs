# xapilib: the base library

This library is what the game calls instead of Windows: files, threads, memory, time, saved games, settings of the console. Many functions
have the names of Win32 and do what its public documentation says, with fewer choices; the comments say where they differ. Below it is only
the console's small kernel. For files and threads the library mostly translates a call for the kernel. The heap, saved games, added content
and updates it does itself. The game (*the title* in the comments) calls for example `CreateFileA` (2d2750), `ReadFile` (2d2241),
`CreateThread` (2d21c6) and `XCreateSaveGame` (330df2). The other libraries call it as well, and it also starts the program.

## Start here

1. `ReadFile` ([file_io.cpp](file_io.cpp)) shows how a function of Win32 is made here: call the kernel, then turn its status into an answer
   and an error code.
2. `mainCRTStartup` ([startup.cpp](startup.cpp)) is the first function of the program, and `mainXapiStartup` leads from there to the game's
   own code.
3. `RtlAllocateHeap` ([heap_blocks.cpp](heap_blocks.cpp)) hands out memory. The head of [xapi_heap.h](../../include/xapi_heap.h) explains
   how a heap is built.

## How it works

**The program starts.** All of this is in [startup.cpp](startup.cpp) where no other file is named.

1. The kernel loads the program and calls `mainCRTStartup`. It makes the first thread, with `mainXapiStartup` as its function.
2. `XapiThreadStartup` ([threads.cpp](threads.cpp)) runs first in this thread and in every later one. A thread can have variables of its
   own: they get their first values here, or 0. Then the libraries that asked for it are told of the thread, and its function is called.
3. `XapiApplyKernelPatches` changes one number in an instruction of the running kernel, if it is one of five known versions and has that
   instruction. If no debug monitor runs, it also takes the right to be executed from the kernel's start-up code, which is over.
4. `XapiInitProcess` starts the timer that can switch an unused console off, and makes the *heap*, the store from which `malloc` takes its
   memory. Then it connects the drive letters: D: is the disc, T: the game's own folder on the hard disk, U: the one for its saved games
   (`XapiSetupPerTitleDriveLetters` in [drive_letters.cpp](drive_letters.cpp)), and Z:, if the program wants it, is for temporary files.
5. If the disk cannot be used, or the owner does not allow games with this rating, `XapiBootToDash` ([launch.cpp](launch.cpp)) restarts the
   console into its own menu, the *dashboard*, and tells it the reason.
6. `XapipUpdateRebootIfNecessary` ([title_update.cpp](title_update.cpp)) looks on T: for an update, if the program came from D:. It must be
   signed and name the running version as one that it is for. Then the console restarts into it.
7. `_rtinit` and `_cinit` run the start-up functions: first those of the C library, then those of the game's global objects, which are in
   [initializers](../initializers/README.md).
8. Now the game itself is called. It is not meant to return: if it does, the console restarts into the dashboard.

**A file is read.** `CreateFileA` ([file_io.cpp](file_io.cpp)) translates the flags of Win32 into those of the kernel. The kernel looks the
path up among its drive letters and returns a handle, which `ReadFile` passes on. With an `s_overlapped` record the call names the position
in the file. If the file was opened with `FILE_FLAG_OVERLAPPED`, `ReadFile` can come back before the data is there: it returns FALSE, and
the error is `ERROR_IO_PENDING`. `GetOverlappedResult` tells later whether the data has come, and waits for it if the caller wants that.

**A file is written.** `CreateFileA` makes it, with `CREATE_NEW` or `CREATE_ALWAYS`. T: in its path is a link to a folder on the hard disk, which
`XapiMapLetterToDirectory` ([drive_letters.cpp](drive_letters.cpp)) made when the program started. `WriteFile` hands the data to `NtWriteFile`, and there
`src/` ends: the file system and the driver of the disk are in the kernel. What that still keeps in memory goes to the disk with `FlushFileBuffers`.

**A read fails**, because the disc is dirty, for example. `ReadFile` returns FALSE. `XapiSetLastNTError` ([errors.cpp](errors.cpp)) turns
the kernel's status into a number of Win32 and keeps it for this thread, and `GetLastError` returns it. The library shows nothing and does
not try again: what the player sees is up to the game.

**A saved game is made.** The game gives `XCreateSaveGame` ([saved_games.cpp](saved_games.cpp)) the name that the player reads. On U: it makes a folder whose
own name is a *hash* of that one, a number calculated from it, in 12 hexadecimal digits (`XapiSaveGameHashEncode`). Into a new folder it writes the file
`SaveMeta.xbx` with the name. Two names can have the same hash, so in a folder that is there already it compares this file. The game writes the data itself.
To list the games `XFindFirstSaveGame` goes through the folders, in the kernel's order, and `XapiFillInSaveGameData` reads the name in each that has one.

**A saved game is signed.** The library neither does nor checks that by itself. The game calls `XCalculateSignatureBegin` ([signatures.cpp](signatures.cpp)),
hands over data and stores the 20 bytes that it gets. When it loads the file, it calculates them again and compares. They are an *HMAC*, a digest that only the
owner of a secret key can make. They protect what the game has handed over, not the name in `SaveMeta.xbx`, and hide nothing. One kind is good on every console,
the other only on the one that made it.

## The files

| File | What it does |
| --- | --- |
| **The program and the console** | |
| [startup.cpp](startup.cpp) | The first thread, and what is made before the game runs. |
| [code_selector.asm](code_selector.asm) | Replaces the kernel's entry in the processor's table of code segments. |
| [launch.cpp](launch.cpp) | Starts another program: the console restarts, and a page of memory outlives that. |
| [title_update.cpp](title_update.cpp) | Is there a valid update of the game? Does the dashboard need the one on the disc? |
| [sections.cpp](sections.cpp) | Loads parts of the program's file only when they are wanted. |
| [settings.cpp](settings.cpp) | Language, video, region and other settings of the console. |
| [power_down.cpp](power_down.cpp) | Switches the console off after six hours without use, if its owner has chosen that. |
| **Files** | |
| [file_io.cpp](file_io.cpp) | Opens, reads and writes files. |
| [file_names.cpp](file_names.cpp) | Finds and deletes files by name, makes folders. |
| [drive_letters.cpp](drive_letters.cpp) | Makes the game's folders for T: and U:, and connects the letters with them. |
| [disk.cpp](disk.cpp) | Checks and formats volumes, and tells how much room they have. |
| [utility_drive.cpp](utility_drive.cpp) | Gives the game a drive for temporary files. Decides whose old one is thrown away. |
| **Saved games and added content** | |
| [saved_games.cpp](saved_games.cpp) | Makes, finds and deletes the folders of saved games. |
| [content.cpp](content.cpp) | The folders of added content. Signs the file in each that describes it, and checks that signature. |
| [find_content.cpp](find_content.cpp) | Lists the content that can be used, with its name in the console's language or else the usual one. |
| [signatures.cpp](signatures.cpp) | Calculates signatures of saved games, and digests of files of content. Comparing is up to the caller. |
| **Memory** | |
| [memory.cpp](memory.cpp) | Decides by attributes whether memory comes from the heap or directly from the kernel. |
| [physical_memory.cpp](physical_memory.cpp) | Memory without gaps between its physical pages, for the hardware. |
| [heap_create.cpp](heap_create.cpp) | Makes and destroys a heap. |
| [heap_blocks.cpp](heap_blocks.cpp) | Allocates, frees, grows and joins the blocks of a heap. |
| [heap_segments.cpp](heap_segments.cpp) | Gets more memory from the kernel for a heap, and gives unused memory back. |
| **Threads, time, texts** | |
| [threads.cpp](threads.cpp) | Makes threads. What each thread does before and after its own function. |
| [kernel_objects.cpp](kernel_objects.cpp) | Events, mutexes, semaphores, and waiting for them. |
| [errors.cpp](errors.cpp) | The last error of each thread, and exceptions that nobody handles. |
| [time.cpp](time.cpp) | Clock, time zones, dates, counters. |
| [text.cpp](text.cpp) | Copies texts and turns them into other character sets. |
| **The way to the kernel** | |
| [kernel_imports.asm](../imports/kernel_imports.asm) | Jumps to functions of the kernel, one instruction each. |

## Good to know

- The program has the rights of the kernel. The library uses them: it writes into the kernel's code, and switches interrupts off meanwhile.
- To start another program means to restart the console.
- A block of the heap can also be so large that it lies outside of it, in memory of its own.
- Files of added content have a plain digest without a key (SHA-1). The digests stand in the file that describes the content, and that one
  is signed with a key.
- The six hours begin again when a button of a gamepad is pressed; the sticks and two of the digital buttons do not count
  (`XAutoPowerDownResetTimer` in [power_down.cpp](power_down.cpp)).
- Two files here are assembly, [code_selector.asm](code_selector.asm) and the jumps in [src/imports](../imports), and a few functions of C++
  have a line of it. All that is the machine itself, so `in_c/` has nothing for it.
