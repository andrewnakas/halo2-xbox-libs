# DirectSound on a PC

[DirectSound](../src/dsound/README.md) tells the chip what to play, at what speed and where. On a PC the simulated chip's
[mixer](#the-mixer) plays buffers and streams in stereo at 48,000 samples per second, including spatial sound. You supply effects.

## What to type

On x86-64 Linux with clang, the first two commands need no game, emulator or sound card. The second gives `in_a_program` sample tables to test levels, echo, a long compressed packet and playback from two threads.

```
python3 native/build.py dsound --for x86-64
python3 native/run_tests.py --without-the-game dsound --on x86-64-clang

# For a seven-second WAV file, use your copy of the game.
export RETAIL_XBE=/path/to/default.xbe
build/native/x86-64-clang/tune > build/tune.wav
```

For live sound, see [sound.cpp](../native/pc/duet/sound.cpp). The [PC kernel](NATIVE_PC.md#sound-and-network-together)
passes signed 16-bit pairs, left first, to `sound_goes_out`. In [loudspeaker_on_linux.cpp](../native/pc/duet/loudspeaker_on_linux.cpp), `loudspeaker_start` opens a pipe to `aplay` (alsa-utils) and `loudspeaker_end` closes it.

[Comparisons](NATIVE.md#what-to-type) need 32-bit x86 and the Python packages. Inspect a native trace with `python3 native/run_tests.py --show short_sound` or compare with `python3 native/run_tests.py dsound`.

## The parts

[build.py](../native/build.py) adapts copies of the sources. It builds `libdsound.a`, its dependencies `libbink.a` and
`libvalues.a`, and four programs. On 32-bit x86 Linux, `-malign-double` preserves the console's record layout. `-fno-threadsafe-statics` omits the C++ runtime lock for initializing local statics.

| Program | Where to start |
| --- | --- |
| [tune.cpp](../native/dsound/tune.cpp) | `tune` plays two buffers and a stream. One buffer circles the listener. `play_for` advances time and writes samples. |
| [in_a_program.cpp](../native/dsound/in_a_program.cpp) | `in_a_program` shares the library across threads and adds an effect. |
| [program.cpp](../native/dsound/program.cpp) | `dsound` logs call results, register writes, memory checks and effect states. |
| [chip_alone.cpp](../native/dsound/chip_alone.cpp) | `chip_alone` takes register commands and reports mix bin samples without the library or game tables. |

Run directly, the first three load [tables](../native/dsound/from_executable.c) at startup. [NATIVE_TITLE.md](NATIVE_TITLE.md) combines sound, graphics and networking.

| File | Role |
| --- | --- |
| [dsound_entries.h](../native/dsound/include/dsound_entries.h) | Declares the functions a game calls. |
| [chip_registers.h](../native/dsound/include/chip_registers.h) | Turns a register assignment like `APU(VOICE) = 3` into a call to `chip_write`. Reads call `chip_read`. |
| [chip.c](../native/dsound/console/chip.c), [chip.h](../native/dsound/include/chip.h) | Store registers and memory, log writes, advance voices and raise interrupts. |
| [mixer.c](../native/dsound/console/mixer.c) | Reads samples, applies filters and mixes voices. |
| [native/console](../native/console) | Supplies memory, interrupts, deferred calls and a clock. Start with [kernel.h](../native/console/kernel.h). |
| [system.cpp](../native/dsound/console/system.cpp), [one_file.cpp](../native/dsound/console/one_file.cpp) | Connect the kernel to the chip, supply speaker settings and present one effects image as a file or executable section. |
| [rest.cpp](../native/dsound/rest.cpp), [speaker_setting.cpp](../native/dsound/speaker_setting.cpp) | Reserve space for the omitted signal processor programs and forward the speaker settings query. |

## What a port has to give

Follow `main` and `play_for` in [tune.cpp](../native/dsound/tune.cpp).

1. Call `round_as_the_console`, `values_read_or_end` and `system_start`. Set `g_chip.mixes` to 1. For 3-D sound select `DirectSoundUseLightHRTF4Channel`. Create the device and record `g_chip.frames`.
2. Keep samples in chip-accessible memory until the buffer releases it or the stream returns the packet. For 64 bits see `room_for` in [in_a_program.cpp](../native/dsound/in_a_program.cpp).
3. Advance time with `kernel_pass_time`. At 1,500 frames per second each channel gets 32 samples per frame.
   Read `g_chip.sound[frame % k_chip_sound]` before the ring wraps at 64 frames. Call `DirectSoundDoWork` for events, every 10 ms in `tune`.

Interrupts run as time advances. Lock calls and clock updates together as `c_in_library` and `take_sound` do in `in_a_program.cpp`.

**Replacing the chip.** `chip_read` and `chip_write` take a register address and byte count. The library also accesses shared memory.
The builder inserts `chip_wait` in empty loops to advance one frame. [Queue waits](../include/dsound_hardware.h) poll `QUEUE_ROOM` directly. The simulated queue always has room.

`python3 native/build.py dsound --for x86-64 --own=my/chip.c` replaces `chip.c` throughout the build. See [chip.h](../native/dsound/include/chip.h).
The console and tests use `g_chip`, `chip_reset`, `chip_go_to`, `chip_interrupts` and `chip_sum`. The mixer calls `chip_voice_registers`, `chip_piece`, `chip_find_sample` and `chip_oscillator`.

**Replacing the kernel.** Start with `native/console`, `system.cpp` and `one_file.cpp` above.

| Service | Calls and data |
| --- | --- |
| Memory | `ExAllocatePoolWithTag`, `ExQueryPoolBlockSize`, `ExFreePool`, `MmAllocateContiguousMemoryEx`, `MmQueryAllocationSize`, `MmFreeContiguousMemory`, `MmLockUnlockBufferPages`, `MmGetPhysicalAddress` |
| Interrupts | `HalGetInterruptVector`, `KeInitializeInterrupt`, `KeConnectInterrupt`, `KeSynchronizeExecution`, `KeDisconnectInterrupt`. Run the handlers for the processor and codec lines reported by `chip_interrupts`. |
| Deferred work | `KeInitializeDpc`, `KeInsertQueueDpc`, `KeRemoveQueueDpc`, `KfRaiseIrql`, `KfLowerIrql`, `g_interrupt_level`, `g_in_deferred_call`. When the level drops below `DISPATCH_LEVEL`, run queued procedures at `DISPATCH_LEVEL`. |
| Time | `KeInitializeTimerEx`, `KeSetTimer`, `KeCancelTimer`, `KeQuerySystemTime`. System time counts 100 ns units. `KeStallExecutionProcessor` takes microseconds. |
| Locks, events and shutdown | `RtlEnterCriticalSection`, `RtlLeaveCriticalSection`, `NtSetEvent`, `HalRegisterShutdownNotification` |
| Floating-point state | `KeSaveFloatingPointState` and `KeRestoreFloatingPointState` just return success here. |
| Settings and effects | `ExQueryNonVolatileSetting` and `HalBootSMCVideoMode` supply the audio setting and cable type. [one_file.cpp](../native/dsound/console/one_file.cpp) shows the file and section calls. |

Samples need 32-bit physical addresses. Buffers use a page table. Each stream block needs contiguous physical memory.
For compressed packets, keep the whole packet contiguous. See `c_hardware_stream::add_to_part` in [hardware_stream.cpp](../src/dsound/hardware_stream.cpp).

Advance time during polling. For example, `sound_output_turn_on` in [sound_output.c](../src/bink/sound_output.c) polls buffer status. After 100 checks at one instant, `look_at_clock` advances time.

## What the library asks the chip

| Query | Simulated response | Caller |
| --- | --- | --- |
| Queue space | Always full capacity | `wait_for_room`, `APU_WAIT` ([dsound_hardware.h](../include/dsound_hardware.h)) |
| Queue mark | Written immediately on release of hold | `c_processor::wait_for_marks` ([processor.cpp](../src/dsound/processor.cpp)) |
| Idle | Immediate acknowledgment | `c_hardware::set_idle` ([hardware.cpp](../src/dsound/hardware.cpp)) |
| Processor interrupt | Voice or stream part ended | `c_processor::handle_interrupt` ([processor_events.cpp](../src/dsound/processor_events.cpp)) |
| Ended voices | One at a time, oldest first | `c_processor::handle_front_end` |
| Notifications | Completed parts and ended voices | `c_notifier::is_done` ([hardware_voice_helpers.cpp](../src/dsound/hardware_voice_helpers.cpp)) |
| Voice started | First pass clears the new flag even when paused | `c_hardware_buffer::play_from`, `c_hardware_buffer::set_position`, `c_hardware_voice::play_position_bytes` |
| Position | Sample after the last frame | `c_hardware_voice::play_position_bytes` ([hardware_voice.cpp](../src/dsound/hardware_voice.cpp)) |
| Volume and pitch | Register values before oscillator and envelope changes | `c_hardware_voice::get_levels` ([hardware_voice_sound.cpp](../src/dsound/hardware_voice_sound.cpp)) |
| Current and next voice | Current slot cycles by frame through four list positions. Missing slots read as empty | `c_hardware_voice::unlink` |
| Effects command | Running processor copies data and clears command next frame | `c_effects::start_image`, `c_effects::commit` ([effects.cpp](../src/dsound/effects.cpp)) |
| Effect state | Last bytes written or copied | `c_effects::get_data` |
| Encoder guard | Set at encoder startup | `c_processor::run_events` |
| Codec ready | Usually immediate on setting run bit | `codec_reset`, `codec_wait` ([output.cpp](../src/dsound/output.cpp)) |
| Output complete | Each active channel consumes 128 bytes per frame and interrupts at block end | `c_output::handle_interrupt` |

Shutdown can clear `VOICES_ON`. When `c_hardware::init_registers` writes `RUN = 0`, the chip restores it so a second device can play.

## What the chip is told when a sound begins

`short_sound` plays 0.1 s of silence, 2,205 mono 16-bit samples at 22,050 Hz. `--show short_sound` runs the first case
natively and summarizes calls with at least 100 writes, including device creation. Compare with `python3 native/run_tests.py dsound.short_sound`.

The trace groups writes in order. Addresses and page numbers vary. Voices 0 through 63 require a special request. Four looping silence buffers occupy voices 64 through 67.

```
IDirectSound_CreateSoundBuffer
  VOICE=0x44  VOICE_FORMAT=0x5000e0e6    Voice 68, mono, 16 bits
  VOICE_MODES and nine more zeros        No envelope, oscillator or filter
  VOICE_MIXBINS=0x14830820               First routes to bins 0 and 1
  VOICE_VOLUMES_0=0x180f180f             Front left and right, 6 dB down
  VOICE_VOLUMES_1=0xffffffff  VOICE_VOLUMES_2=0xffffffff    Six silent routes
  VOICE_PITCH=0xee0b0000                 Pitch -4597, about 22050/48000 speed
  VOICE_HEAD_FILTER=0xffff               No ear filters
IDirectSoundBuffer_SetBufferData         Two 4,096-byte pages
  PAGE=1  PAGE_ADDRESS=0xffa000
  PAGE=2  PAGE_ADDRESS=0xffb000
IDirectSoundBuffer_Play
  VOICE=0x44  VOICE_LOCK=1  VOICE_FORMAT=0x5000e0e6    Single pass
  VOICE_SAMPLES=0x1ea0  VOICE_LAST_SAMPLE=0x89c        Page 1, offset 0xea0, last index 2204
  VOICE_LOOP_START=0  VOICE_LOCK=0                     No loop
  VOICE=0x44  VOICE_LOCK=1  VOICE_FORMAT=0x5000e0e6
  VOICE_PLACE=0x1ffff  VOICE_START=0x44                Head of first list
  VOICE_PAUSE=0x44  VOICE_LOCK=0                       Play
Output block ends twice    analog status=8  digital status=8  codec global status=0x50
Voice 68 ends
  INTERRUPTS=0x51  LIST_TOP=0x43         Acknowledge, voice 67 first again
  FRONT_END=0x1f8f  FRONT_END=0x1f0f     Resume
Deferred procedure
  HOLD=1  MARK_ADDRESS=0x9000  MARK_VALUE=1  HOLD=0    Check completion
IDirectSoundBuffer_GetStatus             Stopped, no writes
```

Volume changes lock the selected voice and write three registers. Pitch changes select it and write `VOICE_PITCH`. For direction changes `update_head_filter` packs both filters and the signed delay into 16 words and selects the set.
Streams set `PIECE`, `PIECE_ADDRESS` and `PIECE_FORMAT` per piece. `VOICE_PART_0` and `VOICE_PART_1` specify each part's first piece and count.

## The mixer

[mixer.c](../native/dsound/console/mixer.c) mixes one frame at a time.

1. `mixer_hear` interpolates at playback speed. Buffers use the page table and streams use physical addresses. Both support 8-, 16- and 32-bit PCM and IMA ADPCM. Buffers also accept 24 bits in four bytes.
   Each ADPCM block yields 64 samples per channel. The header supplies one and 63 use four bits each. The last nibble is unused.
2. `mixer_voice` applies the filter and volume envelope. Eight routes with individual levels feed 32 *mix bins*.
   Stereo routes alternate left and right from route zero. Voices 0 through 63 follow the spatial rules below. `k_voice_mixes` reads and clears bin 31.
3. `mixer_frame` clips sums to 24 bits, calls optional effects, saves returns and mixes bins 0 through 9 into stereo in `g_chip.sound`. The codec tracks block timing separately.

**Effects.** The chip loads images and copies data without executing effects or encoder programs. The mixer omits digital encoding
and the pitch and filter envelope. Set `g_mixer_effects` in [mixer.h](../native/dsound/console/mixer.h) to process all 32 bins each frame.
Bins 0 through 9 affect stereo immediately. Bins 11 through 30 return 24-bit samples next frame, unchanged without a callback.
Buffers use `k_voice_plays_return` or `k_voice_plays_return_only`. In `in_a_program.cpp`, `echo` adds half of bin 10 to bin 11.

### What was measured on a console

raddad772 measured the chip on a console for xemu. See [xemu pull request 3105](https://github.com/xemu-project/xemu/pull/3105).
The first ten [chip cases](../native/dsound/tests/chip_rules.py) send invented samples and register writes to `chip_alone` and compare bins with hand calculations.

| What | Rule used by the mixer |
| --- | --- |
| Ear filters | Each ear has 31 taps, one weight per sample. A byte holds sign, three exponent bits e and four mantissa bits m. Magnitude is m/2048 for e = 0, otherwise (16 + m) × 2^(e − 1)/2048. Weights stay unnormalized. The simulated chip accepts up to 42 samples of delay (`k_latest` in `mixer.c`). |
| Spatial routes | First channel only. Routes 0 and 1 feed the left ear, 2 and 3 the right. Routes 4 through 7 bypass ear filters. |
| Headroom | Each bin attenuates its inputs. `HEADROOM_32` has no effect. |
| Interpolation | Eight-point Lagrange interpolation uses three samples before the current one and four after. Weights round to the nearest 1/65,536. |
| Volume | Each step attenuates by 1/64 dB. Amplitude varies linearly between whole decibels through 48 dB, then falls linearly to zero at 63 dB. |
| Frame changes | Ear filter outputs, delay, volume factors, rate and filter steps move linearly to their new values by the last sample. |
| Release | Level holds one frame. After t more frames the remaining fraction approximates exp(−t/(2R)) for positive release R. From 11R to 15R frames it falls linearly to zero. |
| Filters | Low-pass preserves steady levels. Equalization adds G × q × band, with q = 2^(−Q) and G = gain/8192. The signed center multiplier is 1 + G. |
| Oscillators | Both triangle waves rise from zero. At full swing each depth unit shifts pitch 1/128 octave. The first also shifts volume 1/8 dB and filter frequency 1/16 octave per unit. |
| Mix bins | Bin 31 clips to signed 24 bits before a mixing voice applies its level. |

### What is still a guess

Check these assumptions by recording the console's digital output.

| Mixer assumption | What to listen for | Test |
| --- | --- | --- |
| Each headroom unit halves bin input amplitude. | Overall level | Play a tone at settings 0, 1 and 2. |
| Each side sums its front and rear bins including spatial sound, plus 0.7 times center and bass. Clamp to ±1 and multiply by 32,767. | Speech, bass, clipping | Play individual bins, then several loud bins. |
| A mixing buffer hears earlier voices in list order within the same frame as direct playback. | Hollow echo | Send a click both ways. |
| Spatial routes select bins. The mixer ignores `SPACE_MIXBINS` set by `c_hardware::init_voices`. | Wrong speaker | Change one voice's bins. |
| Spatial voices use separate one-pole filters before ear filtering and on routes 4 through 7. Divide pole settings by 65,536. | Duller direct sound or echo | Play noise behind a wall with and without reverb. |
| Step is 2^(f/4096) for signed f. Zero gives 1 at 8,000 Hz. Low-pass damping uses the upper half-word divided by 32,768. | Cutoff and resonance | Sweep settings with noise. |
| Signed equalizer gain below −1 reverses center phase. | Boost during a cut | Compare tone level and phase across gains. |
| Mode 3 applies low-pass then equalization only to ordinary mono voices. | Speech tone | Compare mono, stereo and spatial noise. |
| Oscillators start after their delay and ignore restart bits. Positive volume depth rises first to full scale at most. | First swell timing and direction | Start a slow cycle twice. |
| Envelope modes start at full level (0), delay (1) or attack (others). Delay, attack, hold and decay use 16-frame units. Attack and decay are linear. | Swell timing | Compare modes with long attack. |
| Voices stop on the last release frame unless `k_format_stays` applies. | End time | Time a looping buffer's notification. |
| Interpolation uses silence outside available samples and reads ahead from loop start at a wrap. | Clicks at changed rates | Compare a loud onset with and without looping. |
| Pitch, volumes and filters start at current settings. Damping and equalizer gain changes take one frame. | Clicks | Start a tone and change its filter. |
| One signed delay selects the ear. Fractional delays interpolate adjacent samples linearly. | Brief treble loss | Move a high tone across center. |
| Each mixing voice headroom unit halves level again. The library sets zero. | Level change only with direct writes | Set the field manually. |
| Effects return one frame later. | Roughly 0.67 ms timing shift | Pass a click through unchanged. |

## Rounding

- [reverb.cpp](../src/dsound/reverb.cpp) uses 24-bit filter fractions. At 24,000 Hz it truncates delays to samples, then rounds
  to groups of four. Only remainder three rounds up. One boundary crossing moves a delay four samples (16 bytes).
- [flat_3d.cpp](../src/dsound/flat_3d.cpp) normalizes horizontal offset and estimates direction. [sound_3d.cpp](../src/dsound/sound_3d.cpp)
  compares angles. Rounding can repeat a filter write or switch pairs midway between three-degree directions.

`python3 native/run_tests.py dsound --rounding` compares the original with itself at [53 and 24 bits of precision](NATIVE.md#rounding).

## What the tests compare

The native library and the [original in the emulator](../native/dsound/tests/original_sound.py) use the same simulated chip. The [chip cases](#what-was-measured-on-a-console) check the mixer separately.

On 32-bit builds, [program.cpp](../native/dsound/program.cpp) reports ordered writes with addresses, sizes and values.
At register offset `0x3ff10` only bits 0 and 3 enter the log. The tests also compare call results, packet information,
effect states, shared memory checksums, bytes in use, page and event counts and time. Checksums skip the effect states, the effects table and entries 14 through 16 of the encoder table. The tests compare effect states separately.

The [judges](../native/dsound/tests/test_dsound.py) allow a difference of one step per 16-bit sample in the tune.
For effect states and selected effect results, fewer than 1% of the words may differ. Each difference must be one unit
or 16 bytes from a 16-byte-aligned original value below 1 MiB. See [NATIVE_TESTS.md](NATIVE_TESTS.md#dsound-sound).

## With 64 bits

Buffer and stream descriptions use native pointers. Each `s_effect_entry` in [dsound_hardware.h](../include/dsound_hardware.h)
keeps its 32-byte layout. `short_address` and `from_short_address` translate pointers to and from [32-bit numbers](NATIVE_64_BITS.md#one-idea).

Larger objects change memory use and addresses. Tests skip `no_memory` because allocations can fail at different points.
They filter both answers. They drop writes to `*_ADDRESS`, `PAGE` and `VOICE_SAMPLES`. Only the call number survives for `caps`.
Memory blocks retain only call number and clock, dropping checksums, bytes in use, page counts and event counts.

The tune and effect state comparisons still run with the game.
