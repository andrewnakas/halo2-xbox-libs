# Which mistakes would nobody notice?

Mutation testing shows which mistakes the [tests](NATIVE_TESTS.md) catch. The runner changes one thing in a copy of a library,
builds it and checks the result. The comparison runs caught every handpicked `--faults` change in the [sample](NATIVE.md). Use `--random-faults`
to sample places they may have missed. Both modes below need clang, `llvm-profdata` and `llvm-cov`.

## Without the game

The [checks](NATIVE_TESTS.md#without-the-game) caught **114 of 240 planted faults (47.5%)** with seed 13.
They caught 62% of the 183 they reached. One catch was a timeout.
Each program tried 60 changes that compiled. No case was written for this sample.

| Program | Found | Unreached | Reached and missed | What the tests check |
| --- | ---: | ---: | ---: | --- |
| gamepads | 14 | 31 | 15 | Four pads, motor orders and replacements |
| libcmt | 28 | 18 | 14 | Text, buffered I/O, rounding and exceptions |
| voice | 39 | 1 | 20 | Chat, voice mail and speaker levels |
| xnet | 33 | 7 | 20 | DNS, leases, TCP windows and timers |
| **Total** | **114** | **57** | **69** | |

The only build is `x86-64-clang`. To repeat the sample, use the same sources and compiler version.
The runner skips headers, ciphers, keys, signatures and sign-in.

```
python3 native/run_tests.py --without-the-game --random-faults --count 60 --seed 13 gamepads libcmt voice xnet
```

The cases come from **148 misses with seed 12** in these four programs. Each miss has one likely cause.

| Why it passed | Misses | What to check |
| --- | ---: | --- |
| No run reached the line | 60 | Have a peer answer ARP alone. The TCP connection should time out after 30 seconds. |
| No one checked the output | 43 | Replacing a pad between reads sets both change bits on its port. |
| Only one branch ran | 15 | Turn socket reuse on, then off. Read the flag each time. |
| Inputs missed a limit | 14 | Requests for 239 and 240 ms of mail should record 220 and 240 ms. |
| The answer appears unchanged | 16 | An unsigned cast can leave a nonnegative count unchanged. These still count as misses. |

Other choices are `xonline` (cabinet decoder), `xpp` (USB), `zlib` and `values`. Each program gets credit only for its own catches.
The gamepad example and `xpp` draw from the same USB code.

## What to type

With the game, [set up](NATIVE.md#what-to-type) your `default.xbe` and clang for 32-bit x86. Every library in this mode needs both.

```
python3 native/run_tests.py --random-faults zlib                        # 40 faults, seed 1
python3 native/run_tests.py --random-faults zlib --seed 2 --count 100
python3 native/run_tests.py --random-faults zlib --fault 14
```

In either mode replace `--count` and its value with `--fault 14` to list all runs that catch fault 14. A full search prints misses like this.

```
  41  src/zlib/orig/deflate.c:476, deflate, left out
      putShortMSB(s, (uInt)(strm->adler >> 16));
      ;
      no run comes to this place
```

`NOT NOTICED by the 3 runs that come to this place` means all three reached the change and missed it. `changes nothing` explains an exclusion.
An unexplained miss or unreached fault gives exit status 1. The runner removes temporary copies from `build/native/random_faults/`.
A full search logs all trials and catches there in files like `zlib-1.txt` and `zlib-12-without-the-game.txt`.
It omits differing values that might come from the executable.

## What it puts in

[fault_places.py](../native/tests/fault_places.py) reads clang's analysis. It skips comments, declarations, old compiler assembly
and lines replaced by `native/`. The kinds take turns so rare changes get a fair share. A rejected build gives the next fault a turn.

A **comparison** changes from `<` to `<=` or `>=`, or from `==` to `!=`. A **condition** forces all or part of an `if` true or false.
A **sum** swaps `+` and `-`. A **constant** changes by one in either direction. A **shift** goes one bit farther.
A **sign** change makes a value unsigned. Other faults swap **arguments**, skip a statement (**left out**) or return before it (**early return**).

## How it tries a fault

[random_faults.py](../native/random_faults.py) times unchanged runs. A [second build](../native/tests/reached.py) counts visits to each location.

1. Recompile affected files and link with the rest. Identical object files count as no change.
2. Try runs that reach the change, fastest first. Stop at the first failure unless given `--fault`.
   A timeout counts as a catch. The limit is 10 seconds plus ten times the usual duration.
3. With the game, retry faults that bink, libcmt, xpp and xvoice reached but missed. Use clang's extra checks
   on 64-bit x86 and five times the limit. Other libraries sharing the code and [in_c](IN_C.md) comparisons can catch remaining faults.

The game comparison uses up to 12 workers, limited by CPU count, and at most six compilers. Under the usual test rules,
groups of cases use the original's answers. Other runs use the unchanged build. This mode skips `values`, `pc`, `pc_steps`,
`pc_runs`, `gamepads` and `title`. PC and gamepad programs use host files or time. The title combines other libraries.

Both modes skip simulated devices in `native/<library>/console`. Both sides could share an error.
[Sound chip tests](../native/dsound/tests/chip_rules.py) use hand calculations.

## What came of it

**Seeds 1 to 3 with the game** each tried 1,150 faults, 100 in each of seven large libraries and 50 in each other library.
The tables compare the same faults before and after adding cases for seeds 1 and 2. They exclude the separate
[four-library tests](#why-a-fault-passes). Rates exclude harmless changes. Parentheses restrict the count to faults reached.

| Seed | Before | After | How the cases were chosen |
| --- | --- | --- | --- |
| 1 | 83% (89%) | 89% (94%) | Based on misses in this sample |
| 2 | 83% (87%) | 86% (90%) | Some independent cases, then cases for misses |
| 3 | 79% (84%) | 81% (86%) | Independent sample |

| Seeds 1 to 3 combined | Faults | Harmless | Found | Unreached | Reached and missed | Rate before → after |
| --- | --- | --- | --- | --- | --- | --- |
| zlib | 150 | 11 | 119 → 126 | 8 → 6 | 12 → 7 | 86% → 91% |
| xvoice | 300 | 25 | 205 → 224 | 27 → 23 | 43 → 28 | 75% → 81% |
| wmadec | 300 | 40 | 199 → 212 | 21 → 15 | 40 → 33 | 77% → 82% |
| bink | 300 | 32 | 242 → 242 | 7 → 7 | 19 → 19 | 90% → 90% |
| xapilib | 150 | 11 | 114 → 122 | 7 → 7 | 18 → 10 | 82% → 88% |
| libcmt | 150 | 13 | 113 → 124 | 12 → 9 | 12 → 4 | 82% → 91% |
| crt | 150 | 10 | 91 → 108 | 24 → 19 | 25 → 13 | 65% → 77% |
| other | 150 | 17 | 117 → 118 | 8 → 8 | 8 → 7 | 88% → 89% |
| xonlines | 150 | 4 | 126 → 138 | 7 → 5 | 13 → 3 | 86% → 95% |
| initializers | 150 | 0 | 139 → 150 | 0 → 0 | 11 → 0 | 93% → 100% |
| xpp | 150 | 8 | 118 → 122 | 5 → 5 | 19 → 15 | 83% → 86% |
| voice | 150 | 6 | 124 → 130 | 6 → 6 | 14 → 8 | 86% → 90% |
| d3d8 | 300 | 15 | 249 → 250 | 7 → 7 | 29 → 28 | 87% → 88% |
| dsound | 300 | 21 | 232 → 240 | 14 → 12 | 33 → 27 | 83% → 86% |
| xnet | 300 | 30 | 209 → 213 | 9 → 9 | 52 → 48 | 77% → 79% |
| xonline | 300 | 30 | 193 → 199 | 17 → 16 | 60 → 55 | 71% → 74% |
| **all** | 3450 | 273 | 2590 → 2718 | 179 → 154 | 408 → 305 | 82% → 86% |

Of 273 harmless changes, 142 gave identical code. [harmless_faults.py](../native/tests/harmless_faults.py) explains the other 131.
Common examples include dropping the sign of a nonnegative number, reversing an equality test's operands and setting an unread value.

### Ten faults that nobody would have noticed

The original tests missed these changes from seeds 1 and 2. Ordinary inputs often gave the right result by chance.

| Function | Fault | Effect | Test that catches it |
| --- | --- | --- | --- |
| [`blocked_remove`](../src/xonline/friends_lists.cpp) | Always true | Unblocks the first player | `xonline.many_blocked_users` removes the last from a full list |
| [`_openfile`](../src/libcmt/streams.cpp) | Constant plus one | A file opened with `r+` needs a read before a write | `crt.changed_in_its_place` writes first in every update mode |
| [`_ld12cvt`](../src/libcmt/text_to_float.cpp) | Extra shift bit | Decimal input near a midpoint rounds one bit off | `libcmt.single_functions` tries both sides |
| [`XapipLaunchNewImageInternal`](../src/xapilib/launch.cpp) | Unsigned value | Launch uses a truncated path | `xapilib.launches_refused` tries paths at and beyond the limit |
| [`lzx_read_distances`](../src/xonline/lzx.cpp) | Extra shift bit | Repeats after a plain block decode incorrectly | `xonline.packages_of_repeats` reuses each distance |
| [`lookup_receive`](../src/xnet/lookup.cpp) | Always false | Accepts another name's address | `xnet.names` answers a different question |
| [`channel_noise_levels`](../src/wmadec/spectrum.c) | Adds instead of subtracting | Excess noise makes low bit rate music hiss | `wmadec.functions_with_records` passes invented records directly |
| [`headset_start`](../src/xpp/headset.cpp) | Swapped arguments | Too few headphone slots | `xpp.headset_rates` requests one microphone of each kind and three headphones |
| [`construct_voice_channels`](../src/initializers/game_tables.cpp) | Skips loop | Channels start open unless memory was zero | `initializers.start_with_other_values` fills memory first |
| [`sound_output_clear`](../src/bink/sound_output.c) | Returns early | Old audio plays when a movie resumes | `dsound.movie_sound` checks buffer contents |

## Why a fault passes

**Seed 5 with the game** tried 100 faults each in xonline, crt, xnet and xvoice, four libraries with high miss rates. The table groups 101 misses by cause.

| Likely cause | Misses | Test or check | Caught by added cases |
| --- | ---: | --- | ---: |
| Only one branch runs | 35 | Refuse each request in turn | 13 |
| Inputs miss a limit | 18 | Try neighboring numbers and maximum lengths for names and lists | 9 |
| Apparently harmless | 17 | Check the reasoning. Ten exclusions have notes in `harmless_faults.py` | 2 |
| Right by chance | 15 | Use distinct values, fill memory with nonzero data and reuse the object | 5 |
| Nobody checks the changed value | 15 | Compare memory at each note | 9 |
| The only caller ignores the result | 1 | Call the function directly | 1 |

No run reached 16 of the remaining branch faults. Simulating failures such as a full disk or a refused lock caught 12 of
the 16 additional crt faults with seed 5. If lock creation fails, [locks.cpp](../native/crt/instead/locks.cpp) releases the lock guarding that operation before returning.

**Seed 6 with the game** tested the same four libraries with 100 faults each, unseen when the cases were chosen.
These counts exclude harmless changes. Among faults reached, the detection rate rose from 77% to 82%.

| Library | Before | After |
| --- | --- | --- |
| xonline | 59 of 93, 63% | 65 of 93, 70% |
| crt | 73 of 94, 78% | 79 of 93, 85% |
| xnet | 68 of 90, 76% | 74 of 90, 82% |
| xvoice | 65 of 98, 66% | 69 of 97, 71% |
| **All four** | **265 of 375, 71%** | **287 of 373, 77%** |

In xnet and xonline, checking memory alongside packets and notes caught five of six extra seed 6 faults apiece. New runs caught one each.
At each note, 32-bit tests compare changed words in allocated blocks, skipping two fields. This exposes errors even in unread records.

Comparing all speech memory catches few faults. A wrong score among hundreds of shapes may leave the encoder’s choice unchanged.
Test searches directly. [single_calls.py](../native/tests/single_calls.py) tries limits from source comparisons, such as pitch 72.0, and nearby values.

## What is still not noticed

Use an unseen seed to estimate what tests miss. In seeds 3 and 6 about one in five faults that changed behavior passed.

- **Close choices.** In [chat_creak.c](../src/xvoice/chat_creak.c) and [speech_pitch.c](../src/xvoice/speech_pitch.c),
  `<` and `<=` differ only at equality. Even a different choice may sound as good. Listen and check the encoded size.
  In xvoice the tests reached but missed 28 of 300 faults across seeds 1 to 3 and 19 of 100 with seed 6.
- **Rare failures.** No run fails to save a picture. Some callers never pass null.
- **Extremes.** Tests cover limits affecting saved data. Others include rectangles above the picture, negative compression and maximum heap blocks.
- **Extra work.** A loop reads or clears an unused element, or a request asks for four extra bytes.
- **Simultaneous events.** One thread takes a stream while another waits for its lock. Two local players receive messages at once.
  Most runs use one player. Simulated threads take turns.
- **Unchecked state.** Tests miss network and online variables outside allocated blocks, upper halves of 64-bit kernel results
  and coprocessor state the emulator discards.
- **[Unreached code](NATIVE_TESTS.md#what-no-run-reaches).** The game also skips most of it, including C++ exceptions, music in the speech format and server code.

## When a fault is left

Add steps or cases around the limit in the closest run. This covers nearby faults too. If the caller ignores the result, test the function directly.
For example, [program_calls.cpp](../native/wmadec/program_calls.cpp) lists `decoder_gain_factor` in `SINGLE_FUNCTIONS`.
[program.cpp](../native/wmadec/program.cpp) sends the message to `call_single`. The [test](../native/wmadec/tests/test_wmadec.py)
lists argument and result types. [single_calls.h](../native/tests/single_calls.h) returns floats and doubles as blocks,
integers as 32 bits and pointers as 0 for null or 1 otherwise.

To exclude a fault, explain why it cannot affect results in [harmless_faults.py](../native/tests/harmless_faults.py).
