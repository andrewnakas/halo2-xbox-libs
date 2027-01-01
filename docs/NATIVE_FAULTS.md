# Which mistakes would nobody notice?

This page is for whoever changes the libraries for a program of their own, and wants to know how much the tests would tell them. How the libraries are
compared with the original says [NATIVE_TESTS.md](NATIVE_TESTS.md).

A test is worth as much as the mistakes that it notices. `run_tests.py --faults` puts mistakes into a copy of a library that somebody thought of while
writing the test; the runs find all of them, which says little about the places that nobody thought of. So a program thinks of others: `--random-faults`
changes one small thing in a source, builds the library, plays the runs that come to this place, and says whether one of them notices it. Then it takes the
next place. Elsewhere this is known as mutation testing.

- [What to type](#what-to-type), and how to read what comes
- [What it puts in](#what-it-puts-in), and [how it tries a fault](#how-it-tries-a-fault)
- [What came of it](#what-came-of-it): the tables, and [ten faults](#ten-faults-that-nobody-would-have-noticed) that nobody would have noticed
- [What is still not noticed](#what-is-still-not-noticed)
- [When a fault is left](#when-a-fault-is-left): what to do with it

## What to type

```
python native/run_tests.py --random-faults zlib                          # 40 faults, in less than a minute
python native/run_tests.py --random-faults zlib --seed 2 --count 100     # others, and more of them
python native/run_tests.py --random-faults zlib --fault 14               # one of them, by its number, and all runs that notice it
```

It needs what the tests need, clang with its tool `llvm-profdata` and `llvm-cov`, and for the libraries that only calculate your `default.xbe`
([NATIVE.md](NATIVE.md#what-to-type)). Nothing in the folder of the sources is changed: each fault gets copies in `build/native/random_faults`, which go
away afterwards. The same seed gives the same faults as long as the sources stay as they are.

Those that nobody has noticed are printed. Each has its number, its place, its kind, the lines before and after, and what came of it:

```
  41  src/zlib/orig/deflate.c:476, deflate, left out
      putShortMSB(s, (uInt)(strm->adler >> 16));
      ;
      no run comes to this place
```

The last line can also say `NOT NOTICED by the 3 runs that come to this place`: that is the bad case. Or `changes nothing`, with the reason. The file
`build/native/random_faults/zlib-1.txt` has all of them, also those that were found, with the run that found them. It never has what differed, because that
can be a number out of the executable. The command ends with 1 if a fault is left that changes something.

## What it puts in

| Kind | For example |
| --- | --- |
| comparison | `<` becomes `<=` or `>=`, `==` becomes `!=` |
| sum | `+` becomes `-`, or the other way round |
| constant | a number becomes one more or one less |
| condition | the condition of an `if`, or a part of it, is always true or never |
| left out | a statement is not there |
| arguments | two arguments of a call are exchanged |
| shift | a shift goes one bit further |
| sign | a signed number counts as one without a sign |
| early return | the function ends in front of a statement |

The kinds take turns, so that there are as many of a rare kind as of a frequent one. The places come from the compiler:
[fault_places.py](../native/tests/fault_places.py) reads what clang has understood of a file, and puts no fault into comments, declarations, assembly for
the old compiler, or lines that `native/` replaces. A fault with which a file does not go through the compiler is not counted, and the next one takes its
place.

## How it tries a fault

[random_faults.py](../native/random_faults.py) does it in four steps:

1. It builds the library once with counters in it and plays all runs. That says which run comes to which line and how long it takes
   ([reached.py](../native/tests/reached.py)). The result is kept until a source or a test changes.
2. For each fault it compiles only the files that have it in them, and links them with all others as they are. If the compiler makes the same code as
   before, the fault changes nothing.
3. It plays the runs that come to this place, the quickest first, and stops at the first one that differs. A run that takes more than ten times as long as
   usual counts as one that has noticed. What differs is judged by the same rules as in the usual tests.
4. What is left is tried with what else would see it: the checks of clang, for the four libraries that always run with them; the runs of the other
   libraries that contain this one; and for a function of [in_c](IN_C.md) its own comparison.

Twelve faults are at work at the same time, but no more than six compilers. All of this happens with clang for an x86 with 32 bits. A fault that only shows
on another processor is not found here: for those there are the usual builds.

For a library that only calculates the faulty program is compared with what the original gives. For the others, the right program takes the place of the
original, which the usual tests have shown to be the same.

No faults go into `pc`, `pc_steps`, `pc_runs`, `gamepads` and `title`. The first four run on the files and the clock of your PC, where a faulty program
shall not be let loose. The title has no sources of its own.

## What came of it

Three seeds were tried, with 1,150 faults each: 100 in each of the seven large libraries, and 50 in each of the others. All were tried with the tests as
they were before this program, and with those of now, which have new cases for places that it found. This is how many of the faults that change something
were noticed, in brackets only of those to which a run comes:

| Seed | Before | Now | What it says |
| --- | --- | --- | --- |
| 1 | 83% (89%) | 89% (94%) | The new cases were written for what this seed had left |
| 2 | 83% (87%) | 86% (90%) | The first of the new cases were written without a look at this seed, the last ones for what it had left |
| 3 | 79% (84%) | 81% (86%) | No case was written for this seed: so that is what to expect of any other |

By library, all three seeds together. An arrow leads from before to now:

| Library | Faults | Change nothing | Found | No run comes there | Not noticed | Found, of those that change something |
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

Of the 273 faults that change nothing the compiler makes the same code for 142. For the other 131 [harmless_faults.py](../native/tests/harmless_faults.py)
says why: most often a number that is never below 0 loses its sign, two things are compared for being equal in the other order, or a value is set that
nobody reads.

### Ten faults that nobody would have noticed

All of them were put in by the program, with seed 1 or 2. When it was first run, the tests of the time passed with each.

| Where | The fault | What a player or a programmer would have seen | What notices it now |
| --- | --- | --- | --- |
| [friends_lists.cpp](../src/xonline/friends_lists.cpp), `blocked_remove` | the condition is always true | who forgives one player gets the first of the list back | `xonline.many_blocked_users`: the list is full, and the last one goes |
| [streams.cpp](../src/libcmt/streams.cpp), `_openfile` | a constant one more | in a file opened with `r+` nothing can be written before something was read | `crt.changed_in_its_place`: each way to open a file for both, and a write at once |
| [text_to_float.cpp](../src/libcmt/text_to_float.cpp), `_ld12cvt` | a shift by one more | a number read from a text is off in its last bit, if it lies near the middle of two | `libcmt.single_functions`: numbers just beside such a middle |
| [launch.cpp](../src/xapilib/launch.cpp), `XapipLaunchNewImageInternal` | a sign lost | a path that is too long is no error anymore: the console starts what the cut path says | `xapilib.launches_refused`: paths up to the limit and beyond |
| [lzx.cpp](../src/xonline/lzx.cpp), `lzx_read_distances` | a shift by one more | a downloaded file with repeats in a part that is not packed comes out wrong | `xonline.packages_of_repeats`: a cabinet made to use each distance again |
| [lookup.cpp](../src/xnet/lookup.cpp), `lookup_receive` | the condition is never true | the address of another name counts as the answer | `xnet.names`: a name server that answers another question |
| [spectrum.c](../src/wmadec/spectrum.c), `channel_noise_levels` | `+` for `-` | music with few bits a second hisses, because the noise in its gaps is too loud | `wmadec.functions_with_records`: the function by itself, with made-up records |
| [headset.cpp](../src/xpp/headset.cpp), `headset_start` | two arguments exchanged | a game that wants more headphones than microphones has too few places for them | `xpp.headset_rates`: one microphone is wanted, and three headphones |
| [game_tables.cpp](../src/initializers/game_tables.cpp), `construct_voice_channels` | the loop never runs | nothing, as long as the memory was 0; else the voice channels begin open | `initializers.start_with_other_values`: the memory is full of something else before the start |
| [sound_output.c](../src/bink/sound_output.c), `sound_output_clear` | an early return | when a film is switched off and on again, a piece of its old sound is heard | `dsound.movie_sound`: what stands in the buffer is compared, too |

Most of them have the same cause. The case was not missing because nobody had thought of the function, but because the usual way through it gives the right
result by chance: the first of the list was the one to go, the memory was 0 already, the path was short. So the new cases are such in which chance does not
help: the last one, memory full of something else, a list or a path of just the longest length and one more.

## What is still not noticed

The new cases find the faults for which they were written, and few others: seed 3 shows it best. Of the faults that a program of this kind can put in, and that
change something, about one in five will pass. They are of these kinds:

- **A codec chooses among many ways that are nearly equal.** The speech encoders try hundreds of shapes for each piece of a sound and keep the best. A
  fault in a limit or in one step of the search mostly leads to the same choice, and else to one that is as good. In
  [chat_creak.c](../src/xvoice/chat_creak.c) or [speech_pitch.c](../src/xvoice/speech_pitch.c) a `<` for `<=` is found only by a sound that lies just on
  the limit. In `xvoice` one fault in ten is reached and not noticed, mostly for this reason. Whoever changes these files should also listen to the result
  and look at its size.
- **An error that no run has.** A result below 0 is checked, but the call never fails here, as when the picture is recorded to the disk or the
  codec for a mail is made; or a function gets a null pointer that no caller gives.
- **A number that is never so low or so high.** A rectangle that begins above the picture, a level of compression below 0, a block of just the longest size
  in a heap. The limits that cost a game its data have a case now; many others have none.
- **One more than needed.** A loop goes a round too far and clears or reads what nobody uses; a request for memory asks for four bytes more.
- **Two things at the same time.** One thread takes a stream while another one waits for its lock; two players of one console both get a message. Most runs
  have one player, and the threads of the made-up kernel take turns.
- **What the tests do not compare.** The upper half of a result with 64 bits in the runs of the kernel, and what the coprocessor has noted, which the
  emulator does not keep.

And there is the code that no run reaches: [NATIVE_TESTS.md](NATIVE_TESTS.md#what-no-run-reaches) names it. A fault there is never noticed. Nearly all of
it is code that the game does not come to either: exceptions of C++, music in the format for speech, the server's half of a program.

## When a fault is left

Look at the place, and at the run that comes nearest. Mostly one of these is the answer:

- **The case is missing.** Give the run one more step or the group one more case, at the limit that the line is about. A group of cases is better than one
  for each fault: next time another line nearby gets one.
- **The run does not look.** What the function returns goes to a caller that does not care. Then call it by itself:
  [single_calls.h](../native/tests/single_calls.h) lets a test call any function of a library with made-up arguments, in the original and in the native
  program. A row of a table is enough: `'decoder_gain_factor': (float, lambda r: [r.randrange(-50, 200)], 4)`. The tests of
  [xvoice](../native/xvoice/tests/single_functions.py), [wmadec](../native/wmadec/tests/test_wmadec.py) and [libcmt](../native/libcmt/tests/test_libcmt.py)
  have such tables.
- **The fault changes nothing.** The compiler makes other code, but what comes out cannot differ. Say why in
  [harmless_faults.py](../native/tests/harmless_faults.py), and it does not count from then on.