# A program of your own on four libraries

This page is for somebody who wants to write a program on the graphics, the sound, the network and the online library, or to bring one to another
system, and who does not know the console. It follows a small made-up *title*, as a game or another program of the console is called. Two copies of it
run on two made-up consoles. Each shows a triangle that moves in a circle, tells the other console where that is, and shows the triangle of the other
one, too. A tone comes from there. The page says what the title calls and in which order, what must be there before, and which parts under the
libraries are made up, so that you can put real ones in their place.

**Everything around the title is made up**: both chips, the cable, the clock, the disk, the servers, the players and their keys. The addresses are those
that are set aside for documentation. Nothing leaves your PC, and nothing here has been tried with a real console or a real service. The made-up
graphics chip draws nothing; it writes down what it is told.

- [What to type](#what-to-type)
- [The four libraries at work](#the-four-libraries-at-work): ten seconds, step by step
- [What to call, and in which order](#what-to-call-and-in-which-order)
- [What must be there before](#what-must-be-there-before) the first call
- [What to replace, and where](#what-to-replace-and-where)
- [What to look out for](#what-to-look-out-for) when the libraries run together
- [What was compared](#what-was-compared)

## What to type

[NATIVE.md](NATIVE.md#what-to-type) says which compilers you need. The title runs on a Linux with 64 bits, on an x86 or an ARM, and on a Windows with 64
bits, everywhere as a program with 32 or with 64 bits. When it starts it [takes its tables from your executable](NATIVE.md#what-comes-from-your-executable):

```
export RETAIL_XBE=/path/to/default.xbe
python native/build.py title --own=native/title/alone/main.cpp
build/native/x86-32-clang-own/title              # one console alone, for ten seconds; --for x86-64 or --for arm64 builds one with 64 bits
```

With `--for x86-64-windows` it becomes a program for Windows, `build/native/x86-64-windows-clang-own/title.exe`; [NATIVE_WINDOWS.md](NATIVE_WINDOWS.md)
says what that needs.

This title has a main program that looks at the clock of your PC. `--own` puts a file of yours in the place of the made-up part with the same name, and
any other file besides. So you can begin with a title of your own, `run_program` in a copy of [title.cpp](../native/title/programs/title.cpp), and leave
everything else as it is:

```
mkdir -p my && cp native/title/programs/title.cpp my/title.cpp
python native/build.py title --own=native/title/alone/main.cpp --own=my/title.cpp
```

To see all that the title does, and to compare it with the original, you need two packages of Python besides, as
[NATIVE.md](NATIVE.md#what-to-type) says:

```
python native/run_tests.py --show title          # two consoles with servers. Put it into a file: 70,000 lines
python native/run_tests.py title                 # the same beside the original
```

Beside the program lie the libraries as it needs them, `libd3d8_for_title.a` and five others, and [below](#what-to-look-out-for) stands why these are not
the usual ones. [title.h](../native/title/programs/title.h) names the files of the title:

| File | What it calls |
| --- | --- |
| [title.cpp](../native/title/programs/title.cpp) | the other four. Begin here, with `run_program` |
| [picture.cpp](../native/title/programs/picture.cpp) | the graphics library, [src/d3d8](../src/d3d8/README.md) |
| [tone.cpp](../native/title/programs/tone.cpp) | the sound library, [src/dsound](../src/dsound/README.md) |
| [address.cpp](../native/title/programs/address.cpp) | the network library, [src/xnet](../src/xnet/README.md), until the console has an address |
| [online.cpp](../native/title/programs/online.cpp) | the online library, [src/xonline](../src/xonline/README.md), and the sockets of the network library |

Declarations of the calls: [online_functions.h](../native/xonline/include/online_functions.h) for the online library,
[network_functions.h](../include/network_functions.h) for the network, [dsound_entries.h](../native/dsound/include/dsound_entries.h) for the sound, and
[d3d8_lib.h](../include/d3d8_lib.h) for the graphics, but for a few that picture.cpp declares itself.

## The four libraries at work

The title draws 600 pictures, 60 in a second. What needs a server takes longer than a picture, and the title does not wait for it: it asks once for
each picture whether there is a result. These are the steps of the first console. The second one does the same, but for the match.

| Picture | What happens |
| --- | --- |
| 0 | The device of the graphics library, the device of the sound library and the network have been started, in less than a tenth of a second. Drawing begins. |
| 69 | A server on the local network has lent the console an address. The online library starts, and the logon begins. |
| 214 | The player is signed in. The console offers a *match*: it asks a server to keep its address and to give them to others who look for such a match. |
| 219 | The match has a number and a key. |
| 245 | The second console has found the match, and has got number, key and address from the server. It sends a first packet. |
| 247 | The packet is here. The title draws the second triangle from now on, and the tone begins. Ten times a second each console sends where its own is. |
| 540 | 49 packets went out, and as many have come in. The title writes that number as a *statistic* to a server. |
| 546 | The server has the statistic. The console withdraws the match. |
| 600 | The title signs the player out and ends the libraries. All memory has come back. |

## What to call, and in which order

### At the start

| Step | Calls | What has to come before |
| --- | --- | --- |
| 1. Graphics | `Direct3D_SetPushBufferSize`, then `Direct3D_CreateDevice` | The size of the *push buffer*, the memory in which the chip finds its commands, counts for the next device, so it comes first. |
| 2. Sound | `DirectSoundUseLightHRTF4Channel`, `DirectSoundCreate`, `DirectSoundCreateBuffer`, `IDirectSoundBuffer_SetBufferData` | The first call chooses the functions that calculate a place in space, so it has to come before the first sound that has one. The samples stay in memory: the chip reads them there. |
| 3. Network | `XNetStartup`, then `WSAStartup` | The driver for the network chip has to be known. From here on the library looks for an address by itself. |
| 4. Address | `XNetGetTitleXnAddr`, once for each picture until the result is not 0 | step 3 |
| 5. Online | `XOnlineStartup`, `XOnlineGetUsers`, `XOnlineLogon` | An address. An account on the disk. The number, the version and the region of the title in the [header of the program](#what-must-be-there-before). |
| 6. Logon | `XOnlineTaskContinue` with the task from step 5, once for each picture as long as the player is signed in | The result `0x1510f0` says that the player is signed in. Only then do other requests make sense. |

Graphics, sound and network know nothing of each other: steps 1 to 3 can come in any order.

### For each picture

`play_the_title` in [title.cpp](../native/title/programs/title.cpp) has this loop:

```cpp
for (dword picture = 0; picture < k_picture_count; picture++)
{
	graphics_wait();                                   // the only place where the title waits
	if (!has_address && (has_address = network_has_address()))
		is_online = online_begin(is_first);
	if (is_online)
		online_step(picture, &own);                    // the logon, one request, and the packets that have come in
	go_on(&own);
	sound_step(online_other());                        // where the tone comes from, and DirectSoundDoWork
	graphics_draw(&own, online_other());               // the commands for the chip, and D3DDevice_Swap
}
```

- **Waiting.** `graphics_wait` waits for the *retrace*, the moment at which the display goes back to the top and can show another picture. The graphics
  library calls a function of the title at that moment (`D3DDevice_SetVerticalBlankCallback`), and that sets an event. The library calls it from an
  *interrupt*, for which a chip breaks off whatever runs at that moment, so it must not wait for anything itself. While the title waits,
  the network goes on: its timers run whenever nobody else does.
- **Requests.** Each request to a server gives back a *task*. The title calls `XOnlineTaskContinue` with it until the result is not 0, takes what has
  come, and calls `XOnlineTaskClose`. [NATIVE_ONLINE.md](NATIVE_ONLINE.md#how-a-program-uses-the-library) lists the results.
- **Sound.** `DirectSoundDoWork` has to be called again and again. The library has no thread of its own, and some of its work waits for this call.
- **Drawing.** What the title draws are commands in memory. `D3DDevice_Swap` tells the chip that they are complete, and the picture is seen at the next
  retrace. [NATIVE_GRAPHICS.md](NATIVE_GRAPHICS.md#one-triangle) follows one triangle through all of this.

### To find another console

| The console that offers | The console that looks |
| --- | --- |
| `XOnlineMatchSessionCreate`: how many places are taken and free, and a number that says which kind of match it is | `XOnlineMatchSearch`: which kind it looks for. If nothing was found, once more a second later |
| `XOnlineMatchSessionGetInfo`: number and key of the match | `XOnlineMatchSearchGetResults`: number, key, and the address of the other console |
| `XNetRegisterKey` with both | `XNetRegisterKey` with both, then `XNetXnAddrToInAddr`: makes an address for the sockets of that |
| `socket`, `bind`, and `recvfrom`: the first packet that comes also says where the other console is | `socket`, `bind`, `sendto` |

With the first packet the network library opens a protected channel to the other console by itself. The title sees nothing of it, and calls the sockets as
on any system. What goes over the cable meanwhile stands in [NATIVE_NETWORK.md](NATIVE_NETWORK.md#what-goes-over-the-cable).

### At the end

The other way round: close the open request, the socket and the key; close the task of the logon, which signs the player out; `XOnlineCleanup`,
`WSACleanup`, `XNetCleanup`; stop the sound, then release buffer and device; and `D3DDevice_Release`. Before that call the title waits until the last
picture is on the display, because of [the loops](#what-to-look-out-for). Memory that the sound chip reads is given back after the sound has stopped.

## What must be there before

The libraries do not run on Linux alone. They call the *kernel* of the console, the lowest part of its system, whose functions have the names and the
meaning of those of Windows NT. They touch the registers of two chips, and they read a few records that the system of the console fills in before a title
starts. `system_start` prepares all of it here, before the first line of the title runs:

| What | Who needs it | Where it is here |
| --- | --- | --- |
| **Memory at two addresses.** 64 MB at `0x80000000`, and the same bytes again at `0xf0000000`. A chip knows a place by its *physical address*, the distance from the start of this memory | the graphics library writes through both addresses; both chips read there | [memory_on_linux.cpp](../native/title/console/memory_on_linux.cpp), [memory_on_windows.cpp](../native/title/console/memory_on_windows.cpp), [devices.cpp](../native/title/console/devices.cpp) |
| **Registers.** The graphics library reads and writes at `0xfd000000`. In the sources of the sound library `build.py` makes function calls of it | the drivers in both libraries | [registers.cpp](../native/console/registers.cpp), [chip_registers.h](../native/dsound/include/chip_registers.h) |
| **Interrupts.** When a chip has something to say, a function of its library has to run at once | both; without them no picture and no sound comes to its end | [interrupts.cpp](../native/console/interrupts.cpp), and `devices_interrupt` in [devices.cpp](../native/title/console/devices.cpp) |
| **Deferred calls and timers.** A deferred call is a function that an interrupt leaves for a moment at which nothing more urgent runs | the network does nearly everything in them | [deferred_calls.cpp](../native/console/deferred_calls.cpp) |
| **Threads, events, memory in blocks, the time** | all | [native/console](../native/console), begin with [kernel.h](../native/console/kernel.h) |
| **The header of the program** with number, version and region of the title | the online library sends all three to the service when a player signs in; the made-up servers expect version 3 and region 1 | `g_executable` in [system.cpp](../native/xnet/console/system.cpp); the title sets the last two in `run_program` |
| **Settings** of the console: its hardware address, its serial number and its own key, the cable of the display, the speakers | all | [system.cpp](../native/xnet/console/system.cpp), [graphics_kernel.cpp](../native/title/console/graphics_kernel.cpp) |
| **The driver for the network chip** | the network library, in `XNetStartup` | `g_processor.network_driver`, which `devices_start` sets |
| **A disk** with the account of a player | the online library | [disk.cpp](../native/xonline/console/disk.cpp), [accounts.cpp](../native/xonline/console/accounts.cpp) |
| **Constructors.** One object of the online library is made before a title starts | the online library | `online_signature_install`, called in `online_begin` |

## What to replace, and where

Replace one part after the other: each meets the rest at one place only, which the table names. The first one is done already.

| Made-up part | Where it is | What a real one does there |
| --- | --- | --- |
| **The clock** | [xnet/console/main.cpp](../native/xnet/console/main.cpp): the test sets it | [alone/main.cpp](../native/title/alone/main.cpp) hands the clock of the PC to `kernel_run`, again and again, and sleeps in between. `kernel_next_time` says until when. |
| **The graphics chip** | [graphics_chip.c](../native/d3d8/chip/graphics_chip.c), connected in `graphics_start` of [graphics.cpp](../native/title/console/graphics.cpp) | `s_gpu::tell` gets each command with its values, in the order of drawing. Put a function that draws in place of `graphics_log_tell`. This title is seen with six methods: `0x1d90` and `0x1d94` clear the picture, `0x17fc` begins and ends a draw, `0x194c` is the color of a vertex, `0x1a00` its place, and `0x130` ends the picture. `--show title` prints every method with its number and what its values mean. [The calls](NATIVE_GRAPHICS.md#the-calls) and [the states](NATIVE_GRAPHICS.md#the-states) say what each command means. Or leave the library out, and write the functions that your title calls anew, on a graphics library of today. |
| **The display** | `graphics_work` in [graphics.cpp](../native/title/console/graphics.cpp): a retrace 59.94 times a second | Calls `gpu_retrace` when your display begins a new picture. The driver has then written to the register at `0x600800` where in the memory the picture lies that is to be seen. |
| **The sound chip** | [chip.c](../native/dsound/console/chip.c), [mixer.c](../native/dsound/console/mixer.c); `devices_work` in [devices.cpp](../native/title/console/devices.cpp) lets it go on | The mixer makes sound already, 48,000 samples a second for two speakers, but nobody plays it. After `chip_go_to` the new pieces of 32 samples each lie in `g_chip.sound`; `devices_tell` shows how to find them. Hand them to the sound output of your system. [NATIVE_SOUND.md](NATIVE_SOUND.md#what-a-port-has-to-give) says what a chip of your own has to answer. |
| **The cable** | [cable_driver.cpp](../native/xnet/console/cable_driver.cpp). A packet leaves with `frame_goes_out` in the main program, and comes in with `frame_comes_in` | Both take whole Ethernet packets. Any network card or tunnel that carries those will do. [NATIVE_NETWORK.md](NATIVE_NETWORK.md#a-driver-for-the-network-chip) says what a driver must not forget. |
| **The servers** | Python, in [xnet/tests](../native/xnet/tests) and [xonline/tests](../native/xonline/tests); [test_title.py](../native/title/tests/test_title.py) puts them on the cable | The title needs those that lend addresses, know names, sign players in, keep matches and keep statistics. [NATIVE_ONLINE.md](NATIVE_ONLINE.md) shows each message. |
| **The disk** | [disk.cpp](../native/xonline/console/disk.cpp): files in memory, gone at the end | Opens, reads and writes files of your system. Then `put_account`, which the title calls because this disk is empty, falls away. |
| **The settings** | [system.cpp](../native/xnet/console/system.cpp) | Returns those of your player. |
| **The ciphers** | [ciphers.cpp](../native/xnet/console/ciphers.cpp) | They calculate rightly, but slowly. One is made up: the check of a signature of the maker of the console takes a made-up digest for a good one. |
| **Memory and registers at fixed addresses** | `symbols` in the table of [build.py](../native/build.py), and the files with `_on_linux` and `_on_windows` in their names, in [title/console](../native/title/console) and [native/console](../native/console) | For a third system these are written anew. Without the graphics library you do not need them. |

## What to look out for

**One file of your program, one library.** The headers of the libraries do not go together: the network and the online library both have a class
`c_client`, for instance. Let each file of your title read only one of them, as here.

**All parts have to agree on the memory.** Sound chip and graphics chip share one memory of 64 MB, while the sound library alone gets by with 16 MB. The
number is compiled into the libraries, so `build.py` builds them once more for the title: `layout` in its table has the options. A library with another
number reads at wrong places, and nothing says so.

**A loop that waits for a chip.** At some places a library looks at a register, or at a number in memory, again and again until the chip has changed it. A
real chip goes on meanwhile. A made-up one that runs in the same thread has to be asked, or the loop never ends:

- For the sound library `build.py` puts a call of `chip_wait` into each such loop.
- The graphics library waits for registers and for the number of the last *fence*, which the chip writes to memory to say how far it is. `watch_memory`
  lets the console notice each look at that. After 32 looks at the same moment the clock goes on to the next retrace (`graphics_wait_for_display`).
- One loop is not watched: `D3DDevice_Release` waits so until the last picture was shown. So the title waits for two retraces before it. With a chip that
  has a thread of its own that is not needed.

**One thread.** Here one thing runs after the other: chips, interrupts, timers, and the title. If your sound or your network has a thread of its own,
hand its data over between two calls of `kernel_run`. The libraries protect their lists against interrupts by raising the interrupt level, and that stops
no other thread of your PC.

**The names of the sockets.** The network library defines `socket`, `send`, `recv`, `select`, `bind`, `connect` and `shutdown`, as your system does. The
linker takes those of the library, also for other libraries of your program. A program that needs both has to rename one kind.

**Errors.** A result with the highest bit set is an error; `FAILED(result)` asks for that. A result of 0 from `XOnlineTaskContinue` only says that the
request is still under way.

## What was compared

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
