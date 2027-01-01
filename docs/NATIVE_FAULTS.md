# Which changes do the tests catch?

## Without the game

```sh
python3 native/run_tests.py --without-the-game --random-faults --count 60 --seed 17 d3d8 other xapilib crt initializers
```

This tries 60 changes per library, each in its own copy of the sources.
The runner prints misses and totals. **Found** includes timeouts. **Unreached** means no test ran the changed code.
**Reached and missed** means it ran and passed. **Harmless** means identical code or a documented exclusion.
An unexplained miss, an unreached fault or too few compiled changes gives exit status 1.

Use the [Linux test setup](NATIVE_TESTS.md#without-the-game) with `x86-64-clang`, `llvm-profdata` and `llvm-cov`.
Keep the same sources, compiler and seed to repeat a sample. Seeds 15 and 17 used clang 18.1.3.
In either mode, replace `--count` and its value with `--fault 14` to list every run that catches fault 14 for that library and seed.

```sh
python3 native/run_tests.py --without-the-game --random-faults --count 60 --seed 13 gamepads libcmt voice xnet
python3 native/run_tests.py --without-the-game --random-faults --count 60 --seed 15 xonline xpp zlib values
python3 native/run_tests.py --without-the-game --random-faults --count 60 --seed 16 bink wmadec xvoice d3d8 other xapilib crt initializers
python3 native/run_tests.py --without-the-game --random-faults --count 60 --seed 17 bink wmadec xvoice
```

To repeat just the media part of seed 16, use `python3 native/run_tests.py --without-the-game --random-faults --count 60 --seed 16 bink wmadec xvoice`.

The runner skips headers, ciphers, keys, signatures and sign-in. `other` covers heaps only. `xapilib` skips content and title updates.
`gamepads` and `xpp` share USB code but count catches separately.

### Results by seed

No cases target seeds **13, 15 or 17**. Use these samples to estimate what the tests miss.
Seed 16 guided cases for media, system libraries and graphics. Each seed selects a different sample.

Seed | Program | Found | Unreached | Reached and missed | Harmless | Checks
---:|---|---:|---:|---:|---:|---
13 | gamepads |14|31|15|0| Four pads, motor orders and replacements
13 | libcmt |28|18|14|0| Text, buffered I/O, rounding and exceptions
13 | voice |39|1|20|0| Chat, voice mail and speaker levels
13 | xnet |33|7|20|0| DNS, leases, TCP windows and timers
13 | **Total** |114|57|69|0| 114/240 (47.5%), 62% of 183 reached. One timeout.
15 | xonline |43|4|13|0| Cabinet frames, saved distances and 16-bit codes
15 | xpp |37|3|20|0| USB devices, frame limits and endpoint lists
15 | zlib |40|3|15|2| Block types, match lengths and stream resets
15 | values |49|0|11|0| Section addresses, record spacing and file errors
15 | **Total** |169|10|59|2| 169/240 (70.4%). Four timeouts.
16 | bink |44|5|11|0| File locks, workers and transformed tiles
16 | wmadec |30|10|20|0| Overlaps, sample limits and heap balance
16 | xvoice |26|12|22|0| Chat packets and speech modes
16 | **Media** |100|27|53|0| 100/180 overall, 100/153 reached. Three timeouts.
16 | d3d8 |23|32|3|2| Shaders and clipped clears
16 | other |33|4|23|0| Shared pages and table growth
16 | xapilib |30|16|14|0| Unicode names and in-place growth
16 | crt |39|11|9|1| Read buffers
16 | initializers |59|0|1|0| Class descriptors
16 | **System and graphics** |184|63|50|3| 184/300. One timeout.
17 | bink |33|6|21|0| 10% unreached
17 | wmadec |28|6|26|0| 10% unreached
17 | xvoice |13|11|36|0| 18% unreached
17 | **Media** |74|23|83|0| 74/180 (41%), 74/157 reached (47%). Five timeouts.
17 | d3d8 |13|29|15|3| Texture levels, lights and fog
17 | other |30|6|24|0| Short batches and trimming
17 | xapilib |18|20|22|0| Files, clocks and Unicode
17 | crt |30|10|18|2| Fields and thread state
17 | initializers |57|0|2|1| Masks and callbacks
17 | **System and graphics** |148|65|81|6| 148/300 (49.3%). Two timeouts.

Excluding two harmless zlib casts, seed 15 gives 169/238 (71%) overall and 169/228 (74%) reached.

[Function coverage](NATIVE_TESTS.md#what-coverage-counts) can hide untested branches. The fault runner measures each
changed expression in the selected program. **Seed 17** shows both kinds of gap.

- **Media** left 23/180 (13%) unreached. Three need other voice transform sizes or vector types. The other 20 lie in functions that ran.
  Bink missed two timing paths, two worker stops, a second difference pass and a sound write across the ring end.
  WMA missed four block size changes, the 32 kHz version choice and a bit refill.
  Voice missed eight branches for pitch, filter roots, search effort, rate control and music callbacks.
- **System and graphics** left 65/300 (21.7%) unreached. Twelve need startup tables or a title to launch.
  Sixteen need the graphics chip to process commands or drive the display. Different calls or conditions could reach the other 37.
  These include six graphics branches, six heap retries, errors or lock paths, 15 system branches and ten CRT paths, seven in formatting.

### Cases that expose a missed change

- **Seed 12** guided the seed 13 programs. Replacing a pad between reads sets both port change bits.
  Try socket reuse on and off. With only ARP replies, TCP times out in 30 seconds.
  Mail requests for 239 and 240 ms record 220 and 240 ms.
- **Seed 14** guided the seed 15 programs. LZX block type zero fails with zero bytes.
  Check all 16 bytes at a nonzero memory unit offset. A refused first pad report leaves default button values.
  Fill a USB frame (9,071 bit times), then try one more byte.
- **Seed 16** checks include thread state, a flush with pending input and week zero.
  Signed and unsigned comparisons can agree for all tested counts or screen coordinates and still count as misses.

## With the game

With the game, [set up](NATIVE.md#what-to-type) `default.xbe` and 32-bit x86 clang. Use the same LLVM tools.
The [tests](NATIVE_TESTS.md#what-to-type) catch all handpicked `--faults` changes. Sample others with `--random-faults`.

```sh
python3 native/run_tests.py --random-faults zlib                        # 40 faults, seed 1
python3 native/run_tests.py --random-faults zlib --seed 2 --count 100
python3 native/run_tests.py --random-faults zlib --fault 14
```

Both modes show the source and replacement for each miss.

```
  41  src/zlib/orig/deflate.c:476, deflate, left out
      putShortMSB(s, (uInt)(strm->adler >> 16));
      ;
      no run comes to this place
```

`NOT NOTICED by the 3 runs that come to this place` means all three reached the change and missed it.
`changes nothing` explains an exclusion. Full searches save every trial and catch in `build/native/random_faults/`
as `zlib-1.txt` or `zlib-12-without-the-game.txt`, for example. The runner removes temporary copies
and omits differing values that could come from the executable.

## How it tries a fault

[fault_places.py](../native/tests/fault_places.py) uses clang's analysis. It skips comments, declarations, old compiler assembly
and lines replaced by `native/`. Fault kinds take turns. A rejected build advances to the next fault, so numbers can have gaps.

- A **comparison** swaps `<` for `<=` or `>=`, or `==` for `!=`. A **condition** forces all or part of an `if` true or false.
- A **sum** swaps `+` and `-`. A **constant** changes by one either way. A **shift** goes one bit farther. A **sign** change makes a value unsigned.
- Other changes swap **arguments**, skip a statement (**left out**) or return before it (**early return**).

[random_faults.py](../native/random_faults.py) times unchanged runs. A [second build](../native/tests/reached.py) counts visits.

1. Recompile affected files and relink. Identical object files count as harmless.
2. Try runs reaching the change, fastest first. Stop on failure unless given `--fault`. Allow 10 seconds plus ten times the usual duration.
3. With the game, retry reached misses in bink, libcmt, xpp and xvoice with 64-bit x86 clang checks and five times the limit.
   Other libraries sharing code and [in_c](IN_C.md) comparisons can catch remaining faults.

Game comparisons use up to 12 workers limited by CPU count and six compilers at most. Cases use original answers.
Other runs use the unchanged build. This mode skips `values`, `pc`, `pc_steps`, `pc_runs`, `gamepads` and `title`.
PC and gamepad programs use host files or time. The title combines libraries.

Both modes skip simulated devices in `native/<library>/console`. Both sides could share an error.
[Sound chip tests](../native/dsound/tests/chip_rules.py) use hand calculations.

## Results with the game

Seeds 1 to 3 each cover 1,150 faults, 100 in each of seven large libraries and 50 in each other library.
Cases target seeds 1 and 2. Seed 3 is independent. Rates exclude harmless changes and the separate [four-library samples](#why-a-fault-passes).

Seed | Overall | Among reached faults
---:|---:|---:
1 | 89% | 94%
2 | 86% | 90%
3 | 81% | 86%

Seeds 1 to 3 combined | Faults | Harmless | Found | Unreached | Reached and missed | Rate
---|---:|---:|---:|---:|---:|---:
zlib|150|11|126|6|7|91%
xvoice|300|25|224|23|28|81%
wmadec|300|40|212|15|33|82%
bink|300|32|242|7|19|90%
xapilib|150|11|122|7|10|88%
libcmt|150|13|124|9|4|91%
crt|150|10|108|19|13|77%
other|150|17|118|8|7|89%
xonlines|150|4|138|5|3|95%
initializers|150|0|150|0|0|100%
xpp|150|8|122|5|15|86%
voice|150|6|130|6|8|90%
d3d8|300|15|250|7|28|88%
dsound|300|21|240|12|27|86%
xnet|300|30|213|9|48|79%
xonline|300|30|199|16|55|74%
**all**|3450|273|2718|154|305|86%

Of 273 harmless changes, 142 gave identical code. [harmless_faults.py](../native/tests/harmless_faults.py) explains the other 131.
Examples include unsigned nonnegative numbers, reversed equality operands and unread values.

### Ten checks for seeds 1 and 2

Ordinary inputs can give the right answer by chance.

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

**Seed 5** covers 100 faults each in xonline, crt, xnet and xvoice, four libraries with high miss rates.
Each of 101 misses has one likely cause.

| Likely cause | Misses | Test or check | Caught by added cases |
| --- | ---: | --- | ---: |
| Only one branch runs | 35 | Refuse each request in turn | 13 |
| Inputs miss a limit | 18 | Try neighboring numbers and maximum lengths for names and lists | 9 |
| Apparently harmless | 17 | Check the reasoning. Ten exclusions have notes in `harmless_faults.py` | 2 |
| Right by chance | 15 | Use distinct values, fill memory with nonzero data and reuse the object | 5 |
| Nobody checks the changed value | 15 | Compare memory at each note | 9 |
| The only caller ignores the result | 1 | Call the function directly | 1 |

No run reached 16 remaining branch faults. Simulating a full disk or refused lock caught 12 of 16 additional CRT faults with seed 5.
The lock test also catches a native error if the caller keeps its lock when creation fails.
[locks.cpp](../native/crt/instead/locks.cpp) releases it before returning.

**Seed 6** independently samples 100 faults per library. Excluding harmless changes, tests catch 82% of reached faults.

Library | Found | Rate
---|---:|---:
xonline | 65 of 93 | 70%
crt | 79 of 93 | 85%
xnet | 74 of 90 | 82%
xvoice | 69 of 97 | 71%
**All four** | **287 of 373** | **77%**

In xnet and xonline, memory checks catch five of six extra seed 6 faults apiece. Separate runs catch one each.
At each note, 32-bit tests compare changed words in allocated blocks except two fields, exposing even unread record changes.

## What can still pass

About one in five behavior changes pass on independent seeds 3 and 6.

- **Close choices.** In [chat_creak.c](../src/xvoice/chat_creak.c) and [speech_pitch.c](../src/xvoice/speech_pitch.c),
  `<` and `<=` differ only at equality. Listen and check encoded size. A wrong score among hundreds of shapes may leave
  the choice unchanged. Comparing all speech memory helps little. [single_calls.py](../native/tests/single_calls.py)
  tests searches directly around limits such as pitch 72.0. Voice tests reached but missed 28/300 across seeds 1 to 3 and 19/100 on seed 6.
- **Rare failures and limits.** No picture save fails. Some callers never pass null. Tests cover saved data limits but can miss
  rectangles above the picture, negative compression and maximum heap blocks.
- **Extra work.** A loop reads or clears an unused element. A request asks for four extra bytes.
- **Simultaneous events.** A thread takes a stream while another waits for its lock. Two players receive messages together.
  Most runs use one player and simulated threads take turns.
- **Unchecked state.** Network and online variables outside allocations, upper halves of 64-bit kernel results and discarded coprocessor state.
- **[Unreached code](NATIVE_TESTS.md#what-no-run-reaches).** The game skips most of it too, including C++ exceptions, speech format music and server code.

## When a fault is left

Add cases around the limit in the closest run. If the caller ignores the result, test the function directly.
[program_calls.cpp](../native/wmadec/program_calls.cpp) lists `decoder_gain_factor` in `SINGLE_FUNCTIONS`.
[program.cpp](../native/wmadec/program.cpp) sends the message to `call_single`.
[The test](../native/wmadec/tests/test_wmadec.py) lists argument and result types. [single_calls.h](../native/tests/single_calls.h)
returns floats and doubles as blocks, integers as 32 bits and pointers as 0 for null or 1 otherwise.

To exclude a fault, explain why it cannot affect results in [harmless_faults.py](../native/tests/harmless_faults.py).
