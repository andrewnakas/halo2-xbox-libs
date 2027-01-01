# Bringing a library to 64 bits

This page is for somebody who wants to run one more library of the console on a processor with addresses of 64 bits. On the console an address has 32, and the
sources count on that in many places. Most of these do no harm. The others are of a few kinds, and each kind has one rule. The network, the online, the sound,
the graphics and the USB library, the voice engine, the film player, the base library with the C library above it, the heap for the network code, the library
for signature files, and the constants that are calculated before the game follow these rules; [NATIVE.md](NATIVE.md) has the table of which library runs
where.

- [One idea](#one-idea): some addresses keep 32 bits, and all others are whole
- [The kinds](#the-kinds), and the rule for each
- [Step by step](#step-by-step), with what to type
- [What only a run shows](#what-only-a-run-shows)

## One idea

An address is an address, and gets the length of the processor, also in a record that a program and the library share. Only what a chip, a cable or a file
reads keeps 32 bits: a chip wants such a number for a place in memory, and a table of effects comes from a file. So does the handle of a socket, because a
program keeps it as a number of 32 bits. There the source has a *short address*: a number that stands for the address.
[short_addresses.h](../include/short_addresses.h) has a word for each way to use one:

| Word | What it is | For the old compiler |
| --- | --- | --- |
| `SHORT_POINTER(dword) state;` | a pointer in a record that a chip or a file has. The code uses it as any other pointer | `dword *state;` |
| `SHORT_ADDRESS(socket)` | the number for an address | `(dword)(socket)` |
| `FROM_SHORT_ADDRESS(s_socket, handle)` | the address for a number | `(s_socket *)(handle)` |
| `ADDRESS_BITS(data, k_page_mask)` | the lowest bits of an address, such as its place in a page. They are the same however long it is | `((dword)(data) & (k_page_mask))` |
| `LOWER_HALF(push)` | the lower 32 bits of an address, where any number of it will do, such as for its order among others. No address is made of them again | `(dword)(push)` |

So the old compiler makes the same bytes as before. For 64 bits [another header](../native/include/short_addresses.h) stands in place of this one: there the
number is the distance from the start of the memory, and two functions know where that is. The made-up console has them in
[short_addresses.cpp](../native/console/short_addresses.cpp), the [kernel for a PC](NATIVE_PC.md) in
[a file with the same name](../native/pc/short_addresses.cpp); a port writes its own.

**What this asks of a port.** All that gets a short address, which is the memory that the library takes from the kernel and what the chips read, may be at most
4 gigabytes together, and the two functions have to know where it lies: best in one stretch. A program has its data and its stack wherever it likes, and hands
them to `send`, to `recv` or in an `s_buffer` as they are. In exchange it has to be built with the headers of this library: a record with an address in it is
longer than on the console, and a program that was made for the form of the console cannot read it.

The graphics library asks for three things more. The lowest 28 bits of a short address have to be the address that the chip knows, 8 in the four bits above them
stands for the same memory, and f there for writing without the processor's cache. The variable `g_direct_shader` needs a number, because a program can get it
as the handle of a shader. And so does each function that a program hands to `D3DDevice_InsertCallback`: its address goes through a register of the chip and
comes back. [short_addresses.cpp](../native/system/console/short_addresses.cpp) of the console that compares each step shows all three.

By default the USB library puts its first records in the 4 KB page at short address 0x80000000.
[usb_allocate_at_start](../src/xpp/usb_nodes.cpp) uses the kernel pool when the space left in that page is too small.
To use the pool from the start, set `g_start_page_left = 0` before `XInitDevices`, as [the gamepad example](../native/gamepads/console/usb_console.cpp) does.

**How the tests see to it.** With 64 bits the made-up console puts its memory, the stacks of its threads and the program with its data thousands of gigabytes
apart ([far_memory_on_linux.cpp](../native/console/far_memory_on_linux.cpp), and one for Windows). So an address that is cut leads nowhere, and one that gets
a number though it lies outside of the stretch stops the console at once.

**The console that compares each step** ([native/system](../native/system/console/console.h)) does the same, and has one task more. Its kernel, its chips and
its runs are in Python, and they see the memory of the library: there each record with an address is longer than in the original. So none of them sees it as
it is. One class, `WholeAddresses` in [whole_addresses.py](../native/system/tests/whole_addresses.py), stands between them and the program and gives them
everything in the form of the console: addresses of 32 bits, and records with the members at their old places. Where a member really lies in a build, the
compiler says ([layouts.py](../native/layouts.py)). This lets the same runs work with both address sizes.

**USB and voice comparisons.** With larger records, fewer descriptors fit on each page. For 64-bit builds,
`as_seen_from_outside` in [usb_console.py](../native/xpp/tests/usb_console.py) filters both logs before comparing the sequence of calls,
results, device traffic and timing.

- It keeps only writes to game memory. It skips bytes 0x10 through 0x3f of each feedback record passed to `XInputSetState`.
  The driver keeps its request there.
- It omits the five kernel calls listed in `ABOUT_MEMORY` for allocation, page locking and physical addresses. It drops the size argument of
  `IoCreateDevice`. [The voice tests](../native/voice/tests/voice_console.py) also drop the size argument of `XMemAlloc`.
- It replaces internal addresses with one marker. For the shared area and the heads of the control and bulk lists it compares only whether
  the register is zero. It ignores the tag that pairs a memory unit command with its reply.

## The kinds

**An address in a number.** The compiler finds nearly all of these.

| Kind | An example | The rule |
| --- | --- | --- |
| A number stands for an address, because a program or a chip keeps the number | the handle of a socket in [socket_calls.cpp](../src/xnet/socket_calls.cpp); the blocks of the network chip in [chip.cpp](../src/xnet/chip.cpp); the description of a signature file, whose head has the address of a copy until the file is written, in [signature_file.cpp](../src/xonlines/signature_file.cpp) | `SHORT_ADDRESS` and `FROM_SHORT_ADDRESS`, if possible in one function for each thing |
| A function is a number for a while | the callback in [interrupts.cpp](../src/d3d8/interrupts.cpp), which comes back from a register of the chip | `SHORT_ADDRESS` and `FROM_SHORT_ADDRESS`, as for memory |
| Only the lowest bits of an address count | where a sample lies in its page, in [page_pool.cpp](../src/dsound/page_pool.cpp) | `ADDRESS_BITS` |
| Two addresses are taken apart as numbers, for the room that is left | `asn1_encoder_reserve` in [asn1_coder.cpp](../src/xonline/asn1_coder.cpp) | the difference of the two pointers: `(dword)(encoder->at - old)`. It mostly gives the same code |
| Any number of an address will do, and no other place reads it | the order of places in the push buffer, `unwrap` in [push_buffer.cpp](../src/d3d8/push_buffer.cpp) | `LOWER_HALF` |
| Memory lies at a fixed address, because it is there before anybody could ask for some | the first page, in [usb_nodes.cpp](../src/xpp/usb_nodes.cpp) | `FROM_SHORT_ADDRESS` of the fixed number. The port maps the page if it uses the default allocator settings |
| A number takes the way of an address, or an address that of a number, and is none in truth | the choice between 0 and new memory on the stack, `KEEP` in [xonline_asn1.h](../include/xonline_asn1.h); the number of a packet, which a sound stream hands back as its `context`, in [remote_talker.cpp](../src/xvoice/remote_talker.cpp) | `size_t` for the number, or the parameter becomes the pointer that it is |
| A function answers with a dword, and that is an address for some questions | `d3d_answer_question` in [textures_and_viewport.cpp](../src/d3d8/textures_and_viewport.cpp) | the whole address is written, through a pointer to one. Who asks gives room for it |
| A type of the kernel or of the C library that is as long as an address | `SIZE_T` and `ULONG_PTR`, with which the heap counts; `size_t internal_high` in [overlapped.h](../include/overlapped.h), which the kernel writes; the handle of a file in [crt_files.h](../include/crt_files.h) | the source uses these types, or `intptr_t`, and not `dword`, also for a variable that such a value only passes through, as in [files.cpp](../src/libcmt/files.cpp): the build does not stop at a `long` there, but [the list](#step-by-step) names it. The runs of the kernel for a PC have their handles above 4 gigabytes, and find it, too. The two of the kernel have 32 bits in the header of the console and are whole in [that for native/](../native/instead/include/xboxkrnl/xboxdef.h) |

**A record that gets longer,** because there is an address in it.

| Kind | An example | The rule |
| --- | --- | --- |
| A record that a chip or a file has, too, has a pointer in it | `s_effect_entry` in [dsound_hardware.h](../include/dsound_hardware.h), and `_DSEFFECTMAP` in [xhv_lib.h](../include/xhv_lib.h), which is the same | `SHORT_POINTER` |
| A chip reads only the front of a record, and the library the rest, with pointers in it | `s_endpoint`, `s_transfer_descriptor` and `s_isochronous_descriptor` in [xpp_lib.h](../include/xpp_lib.h) | the front keeps its form, the record gets longer. If the chip finds such a record only at some multiple, the record says so: `__declspec(align(32))` |
| The forms of a union, of which one reads what another has written | `s_request` in [xpp_lib.h](../include/xpp_lib.h) | each form has its pointers in the same places. So there is no `#pragma pack` around them, which would put some of them elsewhere with 64 bits |
| A record that a program and the library share has a pointer in it | `s_buffer` in [network_records.h](../include/network_records.h) | none. It gets longer, and stands in the library's own `longer_records.h` |
| A record that only the library reads has a pointer in it | `s_socket`, `c_stack`, `s_device` | the same |
| A record is declared twice, once in the header of each library that has it | `s_overlapped`: two forms of it had the same size with 32 bits, but not with 64 | one declaration in a header that both read. Where its members mean something else for each, they stand in a `union` |
| The size of such a record, or the place of a member, is written as a number | `k_packet_header_size` was `0x14` | `sizeof`, or `OFFSET_OF(s_packet, link)`; `offsetof` where the member may be an array |
| A number of entries is the size of a table divided by 4 | the blocks of results in `s_device::close` of [device.cpp](../src/d3d8/device.cpp) | divided by `sizeof` of one entry |
| A record of the kernel stands in the library's own as so many bytes | `s_miniport::interrupt` in [d3d8_lib.h](../include/d3d8_lib.h), 0x70 bytes | the bytes are counted in addresses: `28 * sizeof(void *)` |
| A heap counts memory in units that are as long as the record in front of a block | `k_unit` in [xapi_heap.h](../include/xapi_heap.h): 16 bytes on the console, 32 here | `sizeof` of the record |
| Memory for many records together is measured by experience | the memory for the parts of a ticket, 2000 bytes, in [kerberos_requests.cpp](../src/xonline/kerberos_requests.cpp) | it is counted in addresses: `500 * sizeof(void *)` |
| Variables that a thread has for itself lie at a distance that the library calculates | [startup.cpp](../src/xapilib/startup.cpp), [thread_data.cpp](../src/libcmt/thread_data.cpp) | `sizeof(void *)` where the console has 4 bytes for an address |
| The header of a program lies in memory and in a file | `s_file_header` in [title_update.cpp](../src/xapilib/title_update.cpp) | two records: in the file an address is a number of the console, in memory it is a pointer |
| One function serves two records, because the linker of the original has joined two with the same code | the flags of a message were read with the function for the user of a task | two functions. The second one has its address in a line `@symbol` ([message_draft.cpp](../src/xonline/message_draft.cpp)) |

**What a source says of a function, or of a place,** and what is only right with 32 bits.

| Kind | An example | The rule |
| --- | --- | --- |
| The source declares a function of the C library with 32 bits for a size | `operator new(unsigned int)`; [presence_peers.cpp](../src/xonline/presence_peers.cpp) with `qsort`, [xonline_lib.h](../include/xonline_lib.h) with `_strnicmp` | `size_t` |
| One source declares a function with a number of 32 bits, and in its own source it takes a size or an address | [text.cpp](../src/xapilib/text.cpp) with `wcslen` | the types that the function has. The upper half would be whatever the register holds, and no compiler tells of it |
| The values behind a text such as `"%d"` are found by the address of the text's parameter | `d3d_debug_print` in [patches.cpp](../src/d3d8/patches.cpp) | `va_list` and `va_start`: they give the same code |
| A number that can be -1 is a `dword`, and an address is calculated with it | the number of a service in [web_request_head.cpp](../src/xonline/web_request_head.cpp) | the numbers are added up first, as `dword`s: `table[service + 1]`. That sum starts over at 0. A sum with an address does so only with 32 bits |
| A difference is added to an address, and it can be below zero, but is a `dword` | the end of an erase block in [memory_unit_command.cpp](../src/xpp/memory_unit_command.cpp) | the parts are taken together so that none is below zero |

**What looks like one and needs no rule.**

| Kind | An example | The rule |
| --- | --- | --- |
| A pointer to a method | `s_timer::callback` | none in the source. `build.py` makes an [s_method_pointer](../native/xnet/include/method_pointers.h) of it, which is as long as an address |
| The distance of two addresses, or the place of a member, goes into a `dword` | `AROUND` in [xnet.h](../include/xnet.h) | none: both lie in one record or packet, so the number is small |
| `long` and `unsigned long` | sources built with [port.h](../native/port.h) | On 64-bit Linux the header maps `long` to `int`. Windows already uses 32 bits. zlib keeps the host type with `k_long_as_it_is`. The builder skips this header for `in_c/` |
| Records of the cable, the disk, or a chip | `s_ip_header`, `s_settings`, `s_chip_block` | none: they have no pointers. `CHECK_SIZE` watches over them |
| The way in which the console passes arguments | `__stdcall` | none: port.h leaves the word out, and all functions are built together |

There is no second copy of a function for 64 bits, and no `#if` in one.

**Linux or Windows** makes no difference for a source: what is right for one is right for the other. In C++ the two only give other names to a function with a
`dword` among its parameters, because that is an `unsigned int` on Linux here and an `unsigned long` on Windows. Whoever needs such a name for the linker gives
the function one with `LINKED_AS`, as [xpp_lib.h](../native/xpp/instead/include/xpp_lib.h) does.

## Step by step

**1. The list.** This reads the sources of a library for 64 bits, without changing anything, and names each place:

```
python native/addresses.py wmadec
```

In a library that is done it finds nothing. A line is a file, the line in it, the kind, and what stands there. `an address goes into 32 bits` and `32 bits
become an address` belong to the first group above, `this record is longer` to the second: look for who reads it, whether it is declared a second time, and for
numbers that are its size in the console. The comments behind the members have these offsets. `a function is declared with other lengths` names two sources that
do not agree. `the compiler does not take it` comes with the reason; mostly a function of the C library, often `new`, is declared with 32 bits for a size. One
such line in a header stands for many below it.

The word behind the command is a row in [build.py](../native/build.py). Sources that no row has yet get one first. For the list it only needs the names of the
files and `only_32_bits=True`; what else a row says is explained there, at `class Library`.

**2. The source.** Change one kind after the other, and let the old compiler say after each step that nothing was lost:

```
./xl lib src/xpp
```

Change a record of a header with care: how many declarations stand in front of a class can change the code of a function ([STEERED.md](STEERED.md), G).
Macros do not count.

**3. The build.** In the row of the library in [build.py](../native/build.py) put `whole_addresses=True` in place of `only_32_bits=True` (a library whose own
test needs 32 bits, as in step 4, keeps both), and give it a list of its own, `native/<library>/include/longer_records.h`. The
[online library](../native/xonline/include/longer_records.h) has it, and takes in that of the
[network](../native/xnet/include/longer_network_records.h), which it uses. Where nearly all records may be longer it names the others, as for the
[films](../native/bink/include/longer_records.h). From then on the compiler refuses, for 64 bits, to cut an address or to make one
of a short number without the words above, to hand a `SHORT_POINTER` to a function such as `printf`, and to build a record that has another size than on the
console and must not have it. So none of these faults can come back.

```
python native/build.py xnet --for x86-64
python native/build.py xnet --for arm64
python native/build.py xnet --for x86-64-windows      # what this needs says NATIVE_WINDOWS.md
```

**4. The runs.** The same ones as with 32 bits, beside the original. For the network and the online library `mixed-x86-64-clang` is one console with the
original and one with 64 bits on the same cable.

```
python native/run_tests.py xnet xonline --on x86-64-clang --on arm64-clang
python native/run_tests.py xnet.secure xnet.stream --on x86-64-clang --option=-fsanitize=address
```

The second line watches each access to memory. It found the last record with a pointer in it that nobody had thought of.
[NATIVE_TESTS.md](NATIVE_TESTS.md#builds-that-only-run-if-asked) has more builds of this kind, such as that of gcc with 64 bits.

A library that runs on [native/system](../native/system/console/console.h), as the graphics library does, also needs these:

- The declarations in `native/<library>/console` name all parameters. With 32 bits a call does without: there all arguments are dwords on the stack.
- `records_for` in the `Console` of its test says for which records the library asks the kernel for memory: only it can know that
  ([graphics_console.py](../native/d3d8/tests/graphics_console.py)).
- Variables of the game that hold addresses are defined in the console of the library, so that the compiler can say what they are
  ([others.cpp](../native/initializers/console/others.cpp)).
- A run that puts a longer record into memory which a chip reads says so with `memory.holds`, and leaves room behind it.
- A library that cuts its memory into pieces itself tells the test about each: with 64 bits the linker puts a function of the console in front of the one that
  cuts ([usb_functions.cpp](../native/xpp/console/usb_functions.cpp)), and `memory.holds_parts` hears what lies there.
- If the library says with each request for memory whom it is for, as the voice engine does with its tags, the made-up kernel tells the test with
  `memory.holds_records` what will be in the block ([voice_console.py](../native/voice/tests/voice_console.py)).

The base library, `crt`, the heap `other` and `xonlines` cut their memory into pieces themselves, and with 64 bits these lie at other places than on the
console. So here they do not run beside the original. They go on the kernel of the PC instead, below a program that says in words what comes of each step, and
the words have to be those of the build with 32 bits ([NATIVE_TESTS.md](NATIVE_TESTS.md#the-kernel-for-a-pc)):

```
python native/run_tests.py pc_runs
python native/run_tests.py pc_runs --on x86-64-clang --option=-fsanitize=address --option=-mllvm --option=-asan-globals=0
```

The second line watches the memory here, too. Its last two options leave out the variables of the program: a list that the linker puts together is made of
many of them, and for the tool each is one alone; and `signature_file_write_section` clears the variable behind its own as well, as the original does.

**5. Faults of this kind.** `FAULTS` in the test of a library takes a processor as its last word, and all that have `x86-64` there are of this kind: those of
the [network](../native/xnet/tests/test_xnet.py), the [online](../native/xonline/tests/test_xonline.py), the [sound](../native/dsound/tests/test_dsound.py), the
[graphics](../native/d3d8/tests/test_d3d8.py) and the [USB library](../native/xpp/tests/test_xpp.py), of the
[voice engine](../native/voice/tests/test_voice.py), of the [base library and the heaps](../native/pc/tests/test_pc_runs.py), of the
[constants](../native/initializers/tests/test_initializers.py) and of the [title](../native/title/tests/test_title.py). Each has to be found by a run. Plant one
at each kind of place that your library has: what is not found shows what the runs leave out. Others have `x86-64-windows` there, such as an address that is
kept in a `long`. On Linux the `long` of the system has room for it, on Windows not: so such a fault can only stand in a file for Windows.

```
python native/run_tests.py --faults xnet xonline dsound d3d8 xpp voice pc_runs initializers title
```

## What only a run shows

- **A number for a size** that no record leads to. The compiler cannot know that `0x14` is the front of a packet, nor that a 4 is the length of an address: the
  graphics library gave back twice as many blocks as it has.
- **A test that counts bytes of a record.** The program for the network added up a whole `s_channel`, with the pointers in it. It leaves these out now. And
  what the online library leaves behind are tables of addresses, which are counted for themselves.
- **One function for two records, and a -1 in a `dword`.** Nothing about them is wrong for the compiler.
- **Two forms of one record.** The library fills in `s_request` in one form and reads it in another. With 64 bits a number came out as half an address, until
  all forms had their pointers in the same places.
- **Memory that is just enough.** Whether it is long enough shows only when it is full: some runs send the longest description of a home router and the longest
  news of players that there can be, and keep datagrams of all small lengths side by side. No run comes near the end of the memory for a ticket, neither with 32
  bits nor with 64. That it is counted in addresses is there for a ticket that no test has.
- **A distance in place of an address.** A test that only looks at how far two addresses lie apart finds no fault in either.
- **An address that is right by chance.** While the data of the program lay beside the memory of the library, a short address served for both. And half an
  address is a whole one if the other half was there before: a run has to clear the room for an answer. A console must not help either. Ours stops when it is
  asked for a page outside of its memory, and takes no number for an address, even if it is the right number. On Windows the stack of a program may lie below 4
  gigabytes, where a cut address of it is a whole one: so all programs there see to it that none does
  ([program_on_windows.c](../native/tests/program_on_windows.c)).
- **A page with more than one thing in it.** On Windows the console that compares each step cannot share the variables of a library with the test. It copies
  them, page by page, and closes a page that is watched. With 64 bits the linker puts variables of the console into the same pages. So what the console notes
  about closed pages has a page of its own, and all else that it sets has to be in the copy before the test sends the next message. That message is stored
  only when the pages have come back, and it lies in one of them on purpose: so the first run fails if somebody turns this round
  ([main.cpp](../native/system/console/main.cpp)).
- **The registers of a chip.** The library reaches them at a fixed address. On an x86 the console lets the processor do the instruction and stops it
  afterward ([registers.cpp](../native/console/registers.cpp)); on an ARM it does the instruction itself, and for watched memory puts a breakpoint behind it
  ([registers_on_arm.cpp](../native/console/registers_on_arm.cpp)). Most ports have no such chip and need neither.
