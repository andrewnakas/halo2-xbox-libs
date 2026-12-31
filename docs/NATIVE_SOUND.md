# The sound library on a PC of today

On the console a sound chip mixes the sounds. The library in [src/dsound](../src/dsound/README.md) calculates no sample: it writes voices, tables and
small programs into the registers of that chip and into memory that both read. So a port needs two things: the library, built for its processor, and
something in place of the chip. This page is about both. The library is built from its sources as they are and runs on a chip made up for this purpose;
the original runs on the same made-up chip in an emulator, and every write into a register is compared.

| Build | Beside the original, with 29,352 calls and 366,625 writes into registers |
| --- | --- |
| clang, x86 and ARM with 32 bits | every write, every result and all shared memory equal |
| gcc, x86 with 32 bits | the same; but of the numbers that the reverb gets a few are one step apart, see [Rounding](#rounding) |
| clang, x86 and ARM with 64 bits | equal but for addresses, see [With 64 bits](#with-64-bits) |

How the libraries are built, which compilers are needed and which options matter stands in [NATIVE.md](NATIVE.md). For this one `-malign-double` counts,
too, on x86 with 32 bits, so that the records have the sizes that they have on the console. `-fno-threadsafe-statics` leaves out a lock that would need
the library of C++.

## What to type

```
export RETAIL_XBE=/path/to/default.xbe                        # your own copy of the game: the library takes its tables from it
python native/build.py dsound                                 # with clang, for x86 with 32 bits; --with gcc, --for arm64 ..
build/native/x86-32-clang/tune > build/tune.wav               # a made-up tune of seven seconds, as a WAV file
python native/run_tests.py --show short_sound                 # what the chip is told for one short sound, write by write
python native/run_tests.py dsound                             # beside the original, in less than a minute
```

`build.py` gives you `libdsound.a`, the library alone, and three programs. The last two lines need the Python packages that
[NATIVE.md](NATIVE.md#what-to-type) names. To start a port, read [tune.cpp](../native/dsound/tune.cpp): it makes the device, a buffer, a stream and a sound in
space, as a game does, and shows what has to happen below the library meanwhile. For a program that has threads and memory of its own there is
[in_a_program.cpp](../native/dsound/in_a_program.cpp). [NATIVE_TITLE.md](NATIVE_TITLE.md) has a title that uses the library beside those for graphics and the
network.

## The parts

| File | What it is |
| --- | --- |
| [chip.c](../native/dsound/console/chip.c), [chip.h](../native/dsound/include/chip.h) | the made-up chip: registers and memory as arrays, a log of each write, and what the voices do by themselves |
| [mixer.c](../native/dsound/console/mixer.c) | makes sound of the voices |
| [native/console](../native/console) | the part of the console's kernel that the library calls, the same as for the network: memory, interrupts, deferred calls, and a clock that only goes on when it is told to. Begin with [kernel.h](../native/console/kernel.h) |
| [system.cpp](../native/dsound/console/system.cpp), [one_file.cpp](../native/dsound/console/one_file.cpp) | the memory that kernel and chip share, the sound setting of the console, and a file with effects |
| [chip_registers.h](../native/dsound/include/chip_registers.h) | makes `APU(VOICE) = 3` in the sources a call of `chip_write`, and each read one of `chip_read` |
| [dsound_entries.h](../native/dsound/include/dsound_entries.h) | the public functions of the library, for the program that calls it |
| [rest.cpp](../native/dsound/rest.cpp), [speaker_setting.cpp](../native/dsound/speaker_setting.cpp) | room for the programs of the chip, which the sources leave out; and the question which speakers are connected |

## What a port has to give

**In place of the chip** three functions, see [chip.h](../native/dsound/include/chip.h):

- `chip_write` and `chip_read` get each access to a register, with the address that the register has on the console.
- `chip_wait` is called in each round of an empty loop in which the library waits for the chip. On the console the chip changes the register or the
  memory meanwhile; without this call such a loop never ends. `native/build.py` puts the call into the copies of the sources. A port with a thread for
  the sound can let the thread that waits sleep there.

`python native/build.py dsound --own=my/chip.c` builds the tune with a file of yours in the place of the made-up chip.c. It also needs what the made-up
console calls: `g_chip`, `chip_reset`, `chip_go_to`, which counts the frames, `chip_interrupts` and `chip_sum`. A chip that does no more than that, always
has room for commands and always has a codec that is ready, brings the tune to its end in silence. It takes 20 lines.

**In place of the kernel** what [native/console](../native/console), [system.cpp](../native/dsound/console/system.cpp) and
[one_file.cpp](../native/dsound/console/one_file.cpp) have:

- Memory: `ExAllocatePoolWithTag`, `ExQueryPoolBlockSize`, `ExFreePool`, `MmAllocateContiguousMemoryEx`, `MmQueryAllocationSize`,
  `MmFreeContiguousMemory`, `MmLockUnlockBufferPages`. Everything that the chip reads needs a physical address of 32 bits (`MmGetPhysicalAddress`), also the
  samples that the game hands over. A mixer of your own can take any number for it from which it finds the memory again. Compressed samples need memory
  without a gap between the physical addresses of its pages: the library plays whole blocks only, and a packet with a block that lies in two places does not go
  on there (`c_hardware_stream::add_to_part`), in the original as well.
- An interrupt: `KeInitializeInterrupt`, `KeConnectInterrupt`, `KeSynchronizeExecution`, `KeDisconnectInterrupt`, `HalGetInterruptVector`. When
  `chip_interrupts` says so the routine that the library has connected has to run, and soon afterward its *deferred call*, the part that may take longer; the
  sources say deferred procedure (`KeInitializeDpc`, `KeInsertQueueDpc`, `KeRemoveQueueDpc`). While the library has raised the interrupt level
  (`KfRaiseIrql`, `KfLowerIrql`), no deferred call may run. It reads two variables itself: `g_interrupt_level` and `g_in_deferred_call`.
- A timer and the time of day in units of 100 nanoseconds (`KeInitializeTimerEx`, `KeSetTimer`, `KeCancelTimer`, `KeQuerySystemTime`,
  `KeStallExecutionProcessor`). The library asks for the time in loops, so it has to go on. A program can also wait without
  looking at the clock: `sound_output_turn_on` of the player of movies asks for the status of a buffer until it has stopped. If the chip has no thread
  of its own, some time has to pass there, too; here that happens after 100 such questions (`look_at_clock`).
- Locks (`RtlEnterCriticalSection`, `RtlLeaveCriticalSection`), events (`NtSetEvent`), the sound setting of the console (`ExQueryNonVolatileSetting`,
  `HalBootSMCVideoMode`), and a file or a section of the executable with effects (`CreateFileA` and `XGetSectionHandleA`, with those that go with them).
- Three that may do nothing but return 0: `HalRegisterShutdownNotification`, `KeSaveFloatingPointState`, `KeRestoreFloatingPointState`.

All of that runs one after the other, as on a console with one processor: the interrupt routine and the game's calls change the same lists. In a program with
several threads a lock lets one of them in at a time, around each call and around the clock, in which the interrupts run.
[in_a_program.cpp](../native/dsound/in_a_program.cpp) has this lock and is one of the tests; the game of
[NATIVE_GAME.md](NATIVE_GAME.md#the-libraries-in-the-game) has played in this way.

**Again and again** the game calls `DirectSoundDoWork`, and something calls the chip, 1,500 times a second: a *frame* of the chip is 32 samples.

## What the library asks the chip

The library reads little. These are all answers that it needs, and what the made-up chip says:

| Question | Answer of the made-up chip | Who asks |
| --- | --- | --- |
| Is there room in the queue of commands? | always: a command is carried out at once | `wait_for_room`, `APU_WAIT` ([dsound_hardware.h](../include/dsound_hardware.h)) |
| Has the chip come to this mark? | at once | `c_processor::wait_for_marks` ([processor.cpp](../src/dsound/processor.cpp)) |
| Does it pass over the voices now? | at once | `c_hardware::set_idle` ([hardware.cpp](../src/dsound/hardware.cpp)) |
| Why does it interrupt? | a voice has ended, or a part of a stream was played | `c_processor::handle_interrupt` ([processor_events.cpp](../src/dsound/processor_events.cpp)) |
| Which voice has ended? | one after the other, each with an interrupt of its own | `c_processor::handle_front_end`, there |
| Which notifications were written? | those of the parts that were played and of voices that have ended | `c_notifier::is_done` ([hardware_voice_helpers.cpp](../src/dsound/hardware_voice_helpers.cpp)) |
| Has it begun with this voice? | in the next frame | `c_hardware_buffer::play_from`, `set_position`; `c_hardware_voice::play_position_bytes` |
| Where in the samples is it? | the position after the last frame | `c_hardware_voice::play_position_bytes` ([hardware_voice.cpp](../src/dsound/hardware_voice.cpp)) |
| Which volumes and pitch has it? | those that were written | `c_hardware_voice::get_levels` ([hardware_voice_sound.cpp](../src/dsound/hardware_voice_sound.cpp)) |
| At which voice of the list is it, and which comes next? | some voice of the list, another one each time | `c_hardware_voice::unlink` ([hardware_voice.cpp](../src/dsound/hardware_voice.cpp)) |
| Has the program of the effects done its order? | in the next frame | `c_effects::start_image`, `commit` ([effects.cpp](../src/dsound/effects.cpp)) |
| What is in the state of an effect? | what was copied there | `c_effects::get_data`, there |
| Is the program of the encoder whole? | yes: 0xcccccc | `c_processor::run_events` ([processor_events.cpp](../src/dsound/processor_events.cpp)) |
| Is the codec ready? | as soon as its reset is over | `codec_reset`, `codec_wait` ([output.cpp](../src/dsound/output.cpp)) |
| Has the codec played a block? | after as many samples as the block has | `c_output::handle_interrupt`, there |

One thing the chip has to do unasked. When the library closes, it has the chip pass over the voices (`VOICES_ON` = 0), and when it opens again, it does
not take that back. So a chip has to go on with them after `RUN` = 0, the first write of a new device; else the second device of a program is silent.

The *encoder* is the program of a second processor in the chip, which writes the finished mix; the *codec* turns that into sound.

## What the chip is told when a sound begins

A short sound of one channel, 16 bits and 22,050 samples a second, from the first call to its end. `--show short_sound` prints these writes, and the
original gives the same.

```
 game                      library                                              chip
  |                           |                                                   |
  | IDirectSound_CreateSoundBuffer                                                |
  |-------------------------->| voice 68 is free: the first 64 are kept for       |
  |                           | sounds in space                                   |
  |                           |-- VOICE = 0x44 ---------------------------------->| what follows is for voice 68:
  |                           |-- VOICE_FORMAT = 0x5000e0e6 --------------------->| samples of 16 bits, one channel
  |                           |-- envelopes, oscillators, filter: 10 writes ----->| all off
  |                           |-- VOICE_MIXBINS = 0x14830820 -------------------->| it plays into the sums 0 and 1, front left
  |                           |-- VOICE_VOLUMES_0 = 0x180f180f ------------------>| and right, each 0x180 / 64 = 6 decibels
  |                           |-- VOICE_VOLUMES_1, _2 = 0xffffffff -------------->| below full strength, and into no other
  |                           |-- VOICE_PITCH = 0xee0b0000 ---------------------->| 2 ^ (-4597 / 4096) = 22,050 / 48,000
  |                           |-- VOICE_HEAD_FILTER = 0xffff -------------------->| no filter for each ear
  |                           |                                                   |
  | IDirectSoundBuffer_SetBufferData                                              |
  |-------------------------->|-- PAGE = 1, PAGE_ADDRESS = 0xffa000 ------------->| where each page of 4,096 bytes with the
  |                           |-- PAGE = 2, PAGE_ADDRESS = 0xffb000 ------------->| samples lies in the memory
  |                           |                                                   |
  | IDirectSoundBuffer_Play   |                                                   |
  |-------------------------->|-- VOICE = 0x44, VOICE_LOCK = 1 ------------------>| voice 68; leave it alone for now
  |                           |-- VOICE_SAMPLES = 0x1ea0 ------------------------>| the samples begin in page 1, at byte 0xea0
  |                           |-- VOICE_LAST_SAMPLE = 0x89c --------------------->| the last one has the number 2,204
  |                           |-- VOICE_LOOP_START = 0 -------------------------->| does not count: VOICE_FORMAT has no loop
  |                           |-- VOICE_LOCK = 0 -------------------------------->|
  |                           |-- VOICE = 0x44, VOICE_LOCK = 1 ------------------>|
  |                           |-- VOICE_PLACE = 0x1ffff ------------------------->| it goes to the head of the first list,
  |                           |-- VOICE_START = 0x44 ---------------------------->| and begins
  |                           |-- VOICE_PAUSE = 0x44 ---------------------------->| without a pause
  |                           |-- VOICE_LOCK = 0 -------------------------------->| now
  |                           |                                                   |
  |                           |                                                   | plays 2,205 samples in a tenth of a second
  |                           |                                                   |
  |                           |<- interrupt: voice 68 has ended ------------------|
  |                           |-- INTERRUPTS = 0x51 ----------------------------->| the library has seen it
  |                           |-- LIST_TOP = 0x43 ------------------------------->| the list begins with voice 67 again
  |                           |-- FRONT_END = 0x1f8f, then 0x1f0f --------------->| the chip goes on
  | IDirectSoundBuffer_GetStatus: it no longer plays                              |
```

Other changes are as short: a volume is VOICE_VOLUMES_0 to 2, a new pitch only VOICE_PITCH. A move in space gives new volumes, and a set of 16 values
for the two filters of the ears in HEAD_FILTER_VALUES. A stream has no VOICE_SAMPLES: its packets become entries of a table (PIECE,
PIECE_ADDRESS, PIECE_FORMAT), and VOICE_PART_0 or VOICE_PART_1 says which of them are ready to be played.

## The mixer

[mixer.c](../native/dsound/console/mixer.c) plays what was written, 32 samples of all voices at a time. For each voice it finds the samples in the
memory (8, 16 and 32 bits, and compressed ones), takes them at the voice's pitch with straight lines between them, and applies the envelope for the
volume, the low-pass filter that the game sets, and the volume in each mix bin. A sound in space goes through a filter for each ear, which is where left and right
come from: the ear that is turned away hears it a little later and with less of the high tones.

It is a start, not a copy of the real chip. Missing are:

- the effects of a game, among them the reverb: they are programs for a processor of the chip. There is a place for yours, `g_mixer_effects` in
  [mixer.h](../native/dsound/console/mixer.h), a function that gets the sums of all mix bins once in a frame. What it leaves in the mix bins 11 to 30 is what
  buffers with `k_voice_plays_return` play in the next frame. Without such a function these sums come back as they are;
- the encoded sound for a digital receiver;
- the two oscillators, the envelope for pitch and filter, and the equalizer (filter mode 2, and half of mode 3, which leaves sounds of two channels as they are);
- the headroom of the mix bins: the sources do not show its unit. The level of the filters for the ears is chosen by ear, for the same reason.

The sources do not say how many samples a compressed block has behind its head. It is 63: the head has the first of 64, and the last four bits belong to none.
The game's own sounds show it, because with one sample more there is a click at nearly every border of two blocks. And it is a guess that an envelope with mode 1
begins with its delay, and one with any other mode with its attack. Only mode 2 is known from the game.

## What is compared

[program.cpp](../native/dsound/program.cpp) makes the calls. It is built twice: with the native library, and for the emulator around the
original, which gets the same calls from the same code and writes into the same chip. The rows of calls are random but the same each time. They have

- buffers and streams of all formats, with volume, pitch, filters, oscillators, envelopes, mix bins, loops, pauses, positions, packets that come back, and
  voices that play into a buffer;
- a listener and sounds that move, and changes that wait for each other; effects and their parameters; groups that start together;
- the sound of movies ([sound_output.c](../src/bink/sound_output.c)), also without a sound card;
- what goes wrong: images of effects that are not good, no memory left, voices that do not stop, errors of the chip's processors, a console that shuts down;
- `streams_in_space`, which calls the library as the game does for most of its sounds: a sound comes in packets and plays into a buffer in space, which has
  the place, the walls and a filter; in each picture all places change at once; and a sound ends with the release of its envelope.

They run 477 of the 492 functions of the library. Of the others eight are such as the compiler makes by itself, for deleting an object by a pointer to
its base class; the rest belongs to things for which there is no public call: events at a position, interrupts of the codec, and a start in the middle of a
block.

After each call the tests compare:

- **In order:** every write into a register of the chip or the codec, with its size. The order can be heard: `VOICE` chooses the voice for all writes
  after it, and a voice that is started before its volume is set begins with the old one.
- **As a state:** the memory that both share, that is the registers that the chip keeps of each voice, the page tables, the pieces of the streams, the
  notifications and the memory of the two processors. The chip only looks at it once in a frame, so nobody hears in which order it was filled. The
  states of the effects are compared number by number, everything else by a checksum.
- What the call has returned, which packets came back with which status, how much memory and how many pages the library has, and the time.

The tune is compared as well: played by the original it is the same WAV file, no sample more than one step of 65,536 off. For `in_a_program` there is no
original: its threads, its samples in memory of its own and its echo have to sound as loud as the numbers in it say.

If something differs, the test names the row, the call and the first other write:

```
x86-32-clang   DIFFERS: writes: 65 of 628 calls differ; speakers 0, 26 calls, call 2 (create_device), write 181 of 298:
               the original writes VOICE_VOLUMES_0 = 0x18001800, the native library VOICE_VOLUMES_0 = 0x17cc17cc
```

**Not compared,** because the original itself has no fixed value there: the bits of register 0x3ff10 but for two, and the entries 14 to 16 of the
encoder's table. Both get what happens to lie on the stack. The programs of the two processors are left out of the sources; numbers stand for them on
both sides.

**One difference is on purpose.** Three variables of the original share one address, as a remark at `c_hardware::init_ring_registers` says. So after a
call of `XAudioSetEffectData` it writes another number into register 0x2008 when the encoder is started again after an error. The native library has
three variables and always writes the right number. No row of the tests has both.

## Rounding

What rounding means here stands in [NATIVE.md](NATIVE.md#rounding). In the sound library it matters in two places:

- **The reverb.** Its filters are fractions of 24 bits. With gcc about one in 2,000 of the numbers in the effects is off by one in the last place. The
  delays are cut to whole samples and rounded to four of them, so now and then one is off by four samples. With clang all are equal.
- **The direction of a sound in space.** The compiler of the original left some of the floats in [flat_3d.cpp](../src/dsound/flat_3d.cpp) unrounded, such
  as the length of a way and one over it. The source calls them floats all the same: with doubles that compiler makes other code than the original
  has. clang rounds them, gcc some others, so an angle can be off by one in its last place. That only counts if a sound comes back to the same
  direction, which may then count as a new one, or if it lies exactly between two directions for which there are filters, such as 43.5 degrees.

No row of the tests has a case of the second kind. In 3,000 other rows clang had one, a filter that was written once more with the same values, and
gcc had one number of the reverb that was further off, because a volume lay next to a whole hundredth of a decibel.

`python native/run_tests.py dsound --rounding` lets the original round to 24 bits. That changes the numbers of the reverb a little, and in one row the
volumes of a sound at exactly 45 degrees are not written a second time; everything else stays the same.

## With 64 bits

The library builds and plays the same tune, and the effects of a game run, too. Its objects are longer there and lie at other addresses, so the tests
compare all but those. One group is left out, `no_memory`: with longer objects the memory is used up at another time.

The table of a game's effects comes from a file and keeps its form: `s_effect_entry` in [dsound_hardware.h](../include/dsound_hardware.h) has short
addresses, numbers of 32 bits that stand for places in the memories of the signal processor. [NATIVE_64_BITS.md](NATIVE_64_BITS.md#one-idea) explains
them, and what a port gives for them. The descriptions of buffers and streams that a program makes have whole pointers.

Not tried: macOS, a real ARM, and a sound card. The programs write files.
