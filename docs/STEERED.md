# Places that are worded only for the compiler

The source in this repository has to give the same bytes as the executable of the game. Mostly the plain way to write something does that.
This page lists the places in `src/` and `include/` where it does not: a line stands there as it does because the compiler then gives the right
bytes, not because the program needs it, and not because there is reason to think that the original said so. The bytes of all these functions
match; what is in doubt is the wording of the source. So if a line puzzles you while you read, look for its function here. If you write the code
anew for another machine, take the plain form. For nearly all entries the plain form was tried, and often hundreds of others: it does not give
retail's bytes.

Words:

- *retail* is the executable of the game, *ours* what the compiler makes of this source.
- An entry begins with the address of the function in retail, then its file in `src/`. After a change to the function
  `./xl check FILE ADDRESS` shows where the two codes differ, side by side.
- A *row* is a line of that comparison, one instruction. "9 rows" means: with the plain wording so many instructions differ.
- A *temporary* is a value that the compiler keeps for itself while it works out an expression, a *slot* the place of a variable on the stack.
  The *scheduler* is the part of the compiler that puts instructions into their final order, a *node* one step in its plan.
- "Why" is what a comment in the source or [IDIOMS.md](IDIOMS.md) records, a collection of what this compiler does with which wording.
- The *small link* is the graphics library, or another library that needs it, linked by itself: there the linker, not the compiler, makes the
  machine code. The link with the whole game is made by `tools/gamelink.py`.
- *Plausible* marks a wording that a programmer could well have chosen; the others look like nobody's code.

**94 entries** in groups A to F, which name 161 different functions (a few entries are about whole files or libraries); 20 more entries on matches that are fragile for other reasons (G).

Where an entry gives a number of rows, so many differ with the plain wording. *Tried* names other ordinary wordings that do not give retail's
bytes either, with the rows that then differ. The entries were found by a search of the comments, casts, pragmas and flags, and by scripts that
look for branches with equal arms, tests inside of the same test, and equal statements after a test. What such a search cannot find is said at
the end.

## A. `volatile` on ordinary data (10)

A read or write is forced to happen, or to happen at its place, for data that neither hardware nor an interrupt touches.

- 2d32e9 `xapilib/heap_segments.cpp`: `((s_heap_range *volatile &)previous)->address`, one of two reads of the local `previous`. Why: reason not recorded. Tried: the sum of address and size in either order, with either pointer type, as one expression or two, about 1,500 random small changes, and some 300 forms with an inline function or a copy for the end of the range, a record or a union for `previous`, other loops over the ranges: 1 row stays.
- 328b2c `libcmt/text_to_float.cpp`: `volatile unsigned long lost`, a local of the shift loop. Why: retail stores the value and loads it again at once, while a less used value has a register. The caller 328ba7 depends on this match (IDIOMS: 31 rows). Tried: about 2,800 ordinary forms of the loop. With `value = fraction[i]` as a name for what is read, 12 rows are left of 40; an array, a record or a union for `lost` and `carry` gives 32 or more.
- 329798 `libcmt/float_80_bits.cpp`: `*(volatile unsigned long *)(carry_word - 4)` as an argument of `__addl`. Why: the sum is read through the pointer that is passed as well, with the product already in eax. Tried: a pointer to the sum, an inline function for sum and carry, the places counted by an index, `part` made in two steps, the numbers by pointers, inline functions that add a part, about 1,100 mixtures: 10 rows stay.
- 3564c0 `xvoice/chat_pitch_list.c`: `found[i] = *(volatile int *)&index` on a parameter. Why: a second read from memory, so that the parameter is pushed and not passed in ebx. (See also C.) Tried: an inline function that puts a value into the list: 36 rows stay. If the address of `index` is taken, for `memcpy` or for such a function, it is pushed as in retail, and 12 rows stay. The place of `found` among the parameters changes nothing.
- 3834f3 `dsound/reverb.cpp`: `*(volatile long *)&high_volume != 0` on a parameter. Why: retail reads the parameter from the stack twice. Tried: constant first, doubling in place, the test in two steps, one or more returns, inline functions for the test, the doubling and the calculation, the two volumes as a record, other functions in front of it, about 1,100 mixtures: 8 rows stay.
- 3d480f `xnet/channel_messages.cpp`: `((s_service_session *volatile &)session)->private_number`, one of two reads of a local in one call. Why: retail loads the pointer twice (5 rows). IDIOMS: "the natural spelling is not known". Tried: names for the two numbers, inline functions that take the session or give one number, a null test in between, the session got in other steps, about 200 forms: 5 rows stay.
- 3d6726 `xnet/chip.cpp`: `*(volatile dword *)&physical_offset`, the second of two uses of a member in a row (the register it is written to is real hardware, the member is not). Why: only the order of two loads (2 rows). The inline function `installed_driver` reads a member of the processor block in assembly of its own. Why: with `current_processor()` the same two loads turn round (2 rows).
- 3ff920 `d3d8/state_changes.cpp`: `dword bits = *(volatile dword *)&most`, the bits of the local float `most`. Why: reason not recorded. Tried: three stores of the float or its bits, a chain, a union, inline functions that take the float by value, reference or pointer, the header and the load at other places, about 180 forms: 2 rows stay.
- 400a20 `d3d8/state_changes.cpp`: three times `const volatile float *v` on a local array (`direction` twice, `position` once). That the *push buffer* is written through volatile pointers is genuine; the arrays are not shared with anybody. One component of the last group is read without it. Why: loads and stores stay in the order of the source and the copies go through the x87 stack. The plain form costs 15 rows. Tried: inline functions for one or three floats: 15 rows; each vector copied as a record: 21; d3d_transform_vector in an object of its own, so that the compiler does not know what it does with the array: 45.
- 403360 `d3d8/combiners.cpp`: `*(volatile dword *)&g_device.flags |= k_device_stages_use_specular`. Why: retail loads, changes and stores in three instructions; a plain `|=` gives `or [m],40h`, and load and store by hand change the registers of the whole function. Tried: an inline function that sets the flag, the device by a pointer, a named copy, a bit field: 56 rows or more. With `flags` volatile in s_device this function matches, but 16 others do not.

## B. References to temporaries (1)

A computed value is bound to a constant reference. It means the same as a variable, but the compiler does not fold it back into its use.

- 3ab2b5 `xonline/message_server.cpp`: two of them, `const dword &total` and `const dword *const &number`. Why: `total` would be merged with a later constant (10 rows); `number` makes the load come before the index of the store (4 rows). Tried: names, the sum the other way round or in two steps, inline functions for the sum, the room and the number, `total` and the counters in other variables, pointers to the records of news, about 900 forms.

## C. Tests, branches and stores without effect (13)

### Invented, or without any sense as they stand

- 34077e `xvoice/speech_rate_control.c`: `if (last_type == k_superframe_music) { .. }` in the loop: a whole branch of nine lines that never runs, because `last_type` is only ever `k_superframe_speech`. Why: it keeps the loop optimizer away from the loop and moves the numbers of the temporaries; it leaves no code. That *some* branch stood there is inferred from the code, its content is a guess (the comment says so). There is nothing more to find in the code of retail. Without the branch 110 rows differ.
- 3ea0f0 `bink/convert.c`: the macro `EITHER_WAY(other, test)`, twice: the same test in both arms of an unrelated one. Why: no code is left, but it decides which variables get registers. The tests chosen as `other` have no meaning at their places. Tried: the plain tests in several forms, with a `switch` or an `if` for each value, and 440 mixtures with other spellings of the sums around them: for the first test alone 209 rows or more, for the second 34, or 2 if it stands in both arms of `from_y == 0`, which is no better.
- 3ec770 `bink/block_reader.c`: `value = high > 0 ? high : (u16)high`, always `high`. Why: keeps the copy apart from `high` until registers are given out (the comment says so). Tried: the plain copy (72 rows); IDIOMS.md has what else was tried.
- 3cd9f9 `xnet/socket_options.cpp`: `if (FAILED(status) && send_size == 0) return status; return status;`. Why: naming the variable keeps its register to the end, so `pop esi` stands at the exit (3 rows). Tried: a return or a jump in the arm, the status set in both arms, 1,500 random small changes, the limits and the stores as inline functions or in both arms, an assertion or a debug line that leaves no code, about 1,300 forms: 3 rows stay.
- 3cddd8 `xnet/socket_select.cpp`: `if (wait < 0) ready |= waiting ? k_event_child : 0; else ready |= waiting ? k_event_child : 0;`. Why: keeps the lines from being sorted into one sum (4 rows). Tried: one sum, `if` in place of `?:`, the child by its pointer, inline functions for the bits or for the whole part, about 1,400 forms: 4 rows stay. It matches if `ready` is changed through a pointer to it, which is no better.
- 3564c0 `xvoice/chat_pitch_list.c`: `*chosen = best;` in the middle, overwritten at the end by the same store, and `if (count)` around a loop that tests the same. Why: the store is removed late, so a jump lands on a known test as in retail; the `if` is one more reference to `count` (3 rows without the store, 27 without the `if`).

### Without effect, but plausible

- 3e97e0 `bink/convert.c`: `do { again = 0; f(flags); } while (again);`, a loop that runs once. Plausible as what is left of a macro or a removed retry. Why: leaves the padding of a loop head in front of the block (1 row). Tried: `while (0)`, a `break` at the end, a `goto` that is never taken: only a loop that tests a variable gives the padding.
- 33b88c `xvoice/speech_decoder.c`: `if (used > decoder->bits_used) return k_wmav_fail;` in front of `return k_wmav_fail;`. Plausible (two error cases). Why: the pair is compared twice, which turns the operands of the first comparison. Tried: the pair compared the other way round (1 row), `!=` first, a difference, inline functions that compare, pointers to the member, about 170 forms: 1 row stays. All that match compare the pair twice.
- 357ab0 `xvoice/chat_filter.c`: `j = i + 1;`, which nothing uses. Plausible. Why: decides registers of the loop (22 rows without it). Tried: `j` as the falling index of this loop, or in the sum or the store after it, the next order under a name of its own, orders counted from 1, about 1,000 forms: 19 rows or more.
- 349c50 `xvoice/chat_window.c`: five endings that all return 161. Plausible (a table). Three of these tests stand in retail, the third one as a comparison without a jump. That one more test follows is certain, since the comparison is gone without it (12 rows); its limit, 32, is a guess after the others.
- 3cb028 `xonline/asn1_coder.cpp`: two empty branches, one for each set of rules that is allowed, in front of `else return ASN1_ERR_RULE;`. Plausible (a word per set of rules may have stood there). Why: with one condition the return stands at another place (5 rows). Tried: an inline function for the condition, which asn1_init_module could share (5 rows); both sets in one mask (3 rows); with a call of asn1_encoder_reserve in each arm and one test after both it matches, but then the two arms are equal.
- 323158 `libcmt/print_format.cpp`, 323a25 `libcmt/print_format_wide.cpp`: `is_wide` is set in plain text and in the conversion Z, where nothing reads it or where it has this value already. Plausible. Why: retail has the stores (without the first, the second or both 7, 9 and 35 rows differ, in the wide function 109, 52 and 123).
- 391ca6 `wmadec/filter_weights.c`, 388dd1, 388e8a, 389427 `wmadec/asf_header.c`: a logarithm that nothing uses, and `data` moved past the last value that is read. Plausible (a macro that always does both, and a habit). Why: retail calculates them (without them 146 rows differ in the first, and 1 to 43 for each step of `data`).

## D. One spelling in several functions (11)

Harmless C, but a reader meets these forms in several places and may wonder why the rest of the library does without them. In each function named
here the plain form gives other code.

- 2d0834 `xapilib/launch.cpp`, 330659 `xapilib/find_content.cpp`, 330c15 `xapilib/saved_games.cpp`, 336236 `xvoice/queue_start.cpp`, 336326, 3365bb `xvoice/packet_queue.cpp`, 3348d4 `xvoice/microphone_input.cpp`, 380168 `dsound/flat_3d.cpp`, 384a36 `dsound/hardware.cpp`, 3a69a3 `xonline/presence_list.cpp`, 3b594b `xonline/friends_lists.cpp`, 40b9ea `xpp/memory_unit_disk.cpp`: a constant stands first in a comparison, `0 == data`; everywhere else it stands second. Plausible, as a habit of whoever wrote these. Why: the compiler then compares in memory, or tests a whole dword and not a byte of it (the other way round 4, 2, 2, 11, 4, 7, 9, 6, 1, 7, 23 and 4 rows).
- 349a10 `xvoice/chat_window.c`, 358bf8 `xvoice/speech_gains.c`, 35a4a8 `xvoice/speech_window_search.c`, 367d6e, 3693dc `xvoice/speech_pulse_search.c`, 3518d8 `xvoice/speech_lsf_reader.c`, 37db87, 37def9 `dsound/flat_3d.cpp`, 38baf0, 38d3c3 `wmadec/output.c`, 39091b `wmadec/spectrum.c`, 391ca6 `wmadec/filter_weights.c`, 332368 `dsound/audio_decoder.c`: products stand in parentheses of their own, written out or in the macros `TWICE`, `FOUR_TIMES` and `TIMES`; in 35a4a8 also a minus. Plausible, above all as macros. Why: such a pair is a step of its own for the compiler, which then sorts the terms of a sum, or the float code, in another way (without them 3, 6, 7, more than 1,000, 108, 4, 4, 14, 27, 30, 10, 273 and 7 rows).
- 2d616a, 2d61eb, 2d626c `xapilib/kernel_objects.cpp`, 33095a `xapilib/find_content.cpp`, 33122f `xapilib/saved_games.cpp`, 2d6459, 2d64c0 `xapilib/signatures.cpp`, 320fc6, 321099 `libcmt/math.cpp`, 3ffa80 `d3d8/state_changes.cpp`, 3d16ad, 3d2100, 3d52d8 `xnet/channel_packets.cpp` (`begin_digest` in `include/xnet.h`; 3d16ad and 3d52d8 call it through `take_digest`), 3d23ec, 3d25bb, 3d480f, 3d4b08 `xnet/channel_messages.cpp` (`service_session` there): parameters of inline helpers that come by reference, in 3ffa80 the place for the result. Plausible: the original may have had macros. Why: by value 8, 6, 6, 30, 28, 5, 8, 9, 9, 148, 8, 60, 6, 2, 20, 4 and 4 rows differ.
- 3aaa12, 3aae77, 3ab2b5 `xonline/message_server.cpp`, 3c7394 `xonline/storage_names.cpp`: place and size of a piece of memory go into a local `s_buffer`, which only the next call reads. Plausible. Why: the address is calculated before the other arguments (with place and size written into the call 3, 9, 11 and 68 rows).
- 347840 `libcmt/row_product.cpp`, and 3a5fa9, 3a64d4, 3a66cc `xonline/presence_peers.cpp`, `xonline/presence_list.cpp`, which call `compare_sessions` in `include/xonline_lib.h`: a result has a name before it is returned, `float sum = float_dot_product(a, b, count); return sum;` and `int order = memcmp(a, b, k_session_size); return order;`. Plausible. Why: returned at once the first becomes a jump where retail calls (6 rows), and the second loses its three-way value (14, 12 and 6 rows).
- 3c2e3f, 3c32e0, 3c33c9, 3c3558, 3c3929, 3c3aff, 3c406d, 3c43f3, 3c4956, 3c4ad8 `xonline/kerberos.cpp`, `xonline/kerberos_requests.cpp`: the inline functions `open_section`, which reads two members by their offsets, and `drop_section`, which does what `close_section` does through a pointer to a member. Why: loads that pass no store, and the order of a load and a decrement (with the members by name 2 to 19 rows of the ten; if the first takes a copy of its parameter, or has the depth and the marks as a record of their own, only 3c32e0, 3c33c9 and 3c4956 differ, by 4 to 6 rows, and no accessor, type or order of the statements around it helps, in about 60 forms; the second is 2 rows off in five functions, in 30 forms, also with one function that both share).
- 3c235c, 3c2429, 3c248a `xonline/transfer.cpp`: five inline functions such as `connect_to` that only hand over to a function of the sockets. Plausible. Why: with the sockets' functions themselves 7, 10 and 50 rows differ.
- 3fe4cb `d3d8/miniport.cpp`, 3feea0 `d3d8/interrupts.cpp`: the registers are written directly, `REGISTER(..) = ..`; everywhere else the driver has `WRITE(..)` for that. Why: with the inline function behind `WRITE` 7 and 3 rows differ.
- 40203c `d3d8/chip_setup.cpp`, 3fe005 `d3d8/miniport.cpp`, 3fd9c0, 3fdbc0 `d3d8/formats.cpp`: steps that stand twice or more are the macros `COPY_TO_ENGINE`, `SET_UP_EVENT` and `SET_LINE_BYTES`. Plausible. Why: as inline functions they give 20, 19, 36 and 86 other rows.
- 401030, 400a20 `d3d8/state_changes.cpp`, 3f9fc0 `d3d8/swap_and_clear.cpp`: inline functions that write commands move the caller's `push` on through a reference, and `clear_rectangle` changes the edges, `depth_for_buffer` the depth of its caller. Plausible. Why: with a result or by value 29 rows of the first and 46 to 107 of the last differ.
- 3a88e3 `xonline/message_draft.cpp`, 3a680e `xonline/message_requests.cpp`, 33e37f `xvoice/speech_pitch.c`, 34260a `xvoice/speech_filters.c`: equal cases of a `switch`, each written out. Why: with one body for the first three types of messages 46 rows differ, with one for the two about competitions 11, with one for the two replies 15; with one for 8000 Hz and the default 13 in each of the two filters.

## E. Spellings chosen by trial (55)

Each of these is harmless C, too, and something like it may have stood in the original. But which variant stands here was found by trying, and
IDIOMS.md records that the choice matters far away from the place, or only through the count of temporaries or scheduler nodes.

- 3e0820 `bink/movie.c`: `frame_start`, `offset ^ (offset & 1)` with a name for the bit, for the second use of a frame's offset; all other places have the macro `OFFSET`, `& ~1`. Why: retail works the offset out twice (9 rows with the macro at both, 8 to 36 with one function for both, with a function for the size of a frame, or with other ways to clear the bit, in 15 forms).
- 3e3380 `bink/sound_output.c`: the way round the ring is written out for the room that is left, though `distance_in_ring` stands above and does the same. Why: with a call of it 8 to 16 rows differ, in three forms.
- 3e8c60 `bink/movie_file.c`: one variable, `bytes`, for three counts one after the other. Plausible. Why: with a variable for each 2 rows differ.
- 3e97e0 `bink/convert.c`: the macro `SWAP_SLOW_TABLES`. Plausible. Why: as an inline function it gives 275 other rows.
- 3e9c70 `bink/convert.c`: one variable, `left`, counts pixels first and groups of four pixels later. Plausible. Why: with a variable for each 53 to 88 rows differ, in 6 forms.
- 3f7600 `d3d8/shaders_and_targets.cpp`: the body of `pitch_of` written out a second time. Why: with a call of it 21 rows differ, and seven other functions of the library get other registers; the same if the inline functions read the format from the surface at each use, as retail does here.
- 3f7ca0 `d3d8/textures_and_viewport.cpp`: `format > k_format_dxt3 - 1 && format <= k_format_dxt5` for `>= k_format_dxt3`. Why: retail compares with the number below (2 rows). The range is what the compiler makes of the `switch` in `is_compressed`, but with a call of that 111 to 159 rows differ, in 27 forms; the same line in 3fde00 is such a call now.
- 3f8320 `d3d8/textures_and_viewport.cpp`: the pitch is taken out of `size` with the bits masked first, not with `LINEAR_PITCH`. Why: 79 rows with that.
- 3f8760 `d3d8/textures_and_viewport.cpp`: the rectangle is addressed by how far the *push buffer* has been written: `(byte *)rectangles + ((byte *)push - (byte *)start) - 20`. Why: retail reads the array at the distance of the write position. No programmer is likely to have written it; `rectangles[i]` is what is meant (38 rows with that, with a pointer that moves along, or with an inline function for a rectangle; 40 to 96 in other forms, 17 in all).
- 3faed0 `d3d8/push_buffer.cpp`: `header = push + 2; *header = ..` for one of a row of stores. Plausible. Why: the store comes one place too late otherwise. Tried: a step of the pointer: 8 rows, the plain form 2.
- 3fcf80 `d3d8/math.cpp`: the first step of the reciprocal square root is an `__asm` block, the second is C. Plausible (small float functions around it are assembly too). Why: this compiler does not make retail's `mov eax,K; sub eax,[value]` and the masking through one stack slot from C. A C form was not looked for beyond that.
- 3fd180 `d3d8/math.cpp`: in the inverse of a matrix `y0` to `y3` also hold a column, and at the end `z0` to `z3` and `y0` to `y3` rows of the result. Why: the order of the slots on the stack (325 rows before the variables were shared like that; IDIOMS.md tells how it was found). Plausible in hand-written mathematics.
- 400900 `d3d8/state_changes.cpp`: `push += 7;` in the middle of a group of stores and the rest at `[-3]`, `[-2]`, `[-1]`; the group above it in the same function is written plainly. Why: the step stands between the stores in retail (8 rows written plainly). Tried: five forms of the loop, an inline function for the values (8), two groups with a step after each (13), other orders and a function for a whole side (9 to 77).
- 332368 `dsound/audio_decoder.c`: `if (a) do { .. } while (a);` where a `while` would say the same. Why: 51 rows.
- 37c0e9 `dsound/voice.cpp`: nine assignments for `values = *reverb`. Plausible. Why: with a copy of the record 43 rows differ.
- 380327 `dsound/page_pool.cpp`: `if (!found) found = range; else if (range->count < found->count) found = range;` for one condition. Plausible. Why: 7 rows with `||`.
- 3825a3 `dsound/hardware_buffer_samples.cpp`: `dword *control = &format_bits; *control |= ..;` and a second name for `settings`. Why: the order of the loads. With the settings by a local pointer, which is ordinary, only `control` is left (2 rows with `format_bits |= ..` or `loops = 1`; 6 to 19 without a name for `settings`; 26 forms). An inline function that sets bits matches here, but fits in few of the other places that change the format.
- 321b9f `libcmt/stream_data.cpp`: `FILE *stream = from;`, a second name for the parameter. Plausible. Why: with the parameter itself 12 rows differ.
- 323158 `libcmt/print_format.cpp`: `char bytes[MB_LEN_MAX + 1]`, one byte more than `wctomb` needs. Plausible. Why: the places on the stack (11 rows).
- 328d85 `libcmt/text_to_float.cpp`: the state `_after_zero` repeats the cases of `after_digits`. Why: with a call of it, as in `_in_number` and `_in_decimals`, 13 rows are wrong; with the 0 as a case of `after_digits` 144, with a test for it in front 24.
- 38a2d3 `wmadec/codec_memory.c`: five floats set to 0 as integers (`*(dword *)&channel->fade.sine = 0;`). Why: written plainly 116 rows are wrong; with `memset` or a loop over the five 91, with a copy of an empty record 171, with an inline function 112. Retail does store these five as integers, while `divisor` a few lines below goes through the x87 stack; so they had another type here, or were cleared by something that is not known.
- 390ef1 `wmadec/transform.c`: `TIMES` and `MINUS` on most but not all terms (the first difference of the first loop is written plainly), `*p = (*p + *q)` once against `*p += *q` elsewhere. Why: parentheses move the numbers of temporaries, by which operands are sorted. Tried: no macros (3 rows, 17 without `TIMES` alone), both on every term (2), one for sums, too (13 or more), about 15,000 random mixtures: about 1 in 300 fits, and none that follows the parts of the function.
- 391a77 `wmadec/filter.c`: `TIMES` on some of eight like lines, plain products on others. Why: moves the window of the scheduler (12 rows with the products by 0.5 all plain or all in the macro, 2 if also the results of get_root stand in parentheses, 49 and more with a function that halves both parts; about 6,000 mixtures).
- 2d0ea4, 2d0dae `xapilib/launch.cpp`, `xapilib/title_update.cpp`: the fields of an `s_saved_d_drive` through a `BYTE *` that moves from one to the next. Plausible. Why: with `saved->length` and so on 24 and 3 rows differ.
- 2d2488, 2d2582 `xapilib/file_io.cpp`: `case FILE_CURRENT: goto current;` in front of `default: current:`, for two labels that could stand together. Why: with the labels together 34 rows of each differ.
- 2d38f0, 2d3e3b, 2d3fc2 `xapilib/heap_blocks.cpp`, `xapilib/heap_segments.cpp`: one variable that counts bytes first and units later, or holds an address first and a size later. Plausible. Why: with a variable for each 202, 15 and 48 rows differ.
- 2d426c `xapilib/heap_create.cpp`: the macro `DEFAULT_THEN` writes what follows a default into both arms of its `if`. Why: with four plain `if`s 115 rows differ. Tried: `?:`, inline functions with a value or a reference, nine forms: 115 rows in each.
- 2d4690 `xapilib/heap_blocks.cpp`, 330df2 `xapilib/saved_games.cpp`: the macros `RAISE_NO_MEMORY` and `VERIFY_SAVED_GAME`. Plausible. Why: as inline functions they give 130 and 12 to 19 other rows.
- 2d2ce1 `xapilib/content.cpp`: the flag for the deletion is a variable of the whole function, `remove`, where file_names.cpp has the inline function `mark_deleted`. Plausible. Why: with a call of that 47 rows differ, in 64 forms.
- 2d57b5 `xapilib/sections.cpp`: `if (!win32_result(status)) return FALSE; return TRUE;` for `return win32_result(status);`. Plausible. Why: 7 rows, in four forms.
- 331d50 `xapilib/text.cpp`: `return count;` twice in a row, behind the test for the room and after it. Plausible. Why: with one return 9 rows differ.
- 3d0130 `xnet/stack_base.cpp`: `size` counts bytes at first and units of 32 bytes later, and `asked` keeps the bytes. Plausible. Why: with a variable of its own for the units the compiler does not make the copy (6 rows, 8 to 79 with other types and places for it, in about 25 forms).
- 3d03ea `xnet/packets.cpp`: `HAS_FLAG(flags, k_packet_ppp) << 3` for `* k_ppp_head_size`. Why: retail has the shift by itself. Tried: a product, with parentheses or without, a bit field, a pointer to the header, an inline function for the size of the head, raw_size (8 rows), `?:` (4), about 25 forms. raw_size in `xnet.h` matches only with the product.
- 3cfd9b `xnet/packets.cpp`: `fields_size <<= 1` for `fields_size *= 2`. Plausible. Why: other registers (28 rows).
- 3ce35a `xnet/socket_options.cpp`: a status goes into `error`, which holds a number of Windows Sockets everywhere else. Plausible. Why: with a variable of its own, or with the call inside of `FAILED(..)`, 9 rows differ.
- 3d3c01 `xnet/logon.cpp`: `s_watch *watch = (s_watch *)users`, the users and the member after them as one structure. Why: the array after them is reached through the pointer to the users (20 rows with the member itself, its address, an index or inline functions, 4 with a second pointer that walks along the array, 23 to 90 with counters or a method that takes a user out). With users and changes as one record in `c_stack` the cast can go, but a pointer to that record must then stand in the loop for this one line (0 rows; 1 with the pointer in front of the loops, 16 to 85 if the loop uses it for the users too). About 100 forms.
- 3d430a `xnet/channel_messages.cpp`: `channel->remote_port = (word)(dword &)port;` for a parameter of 16 bits. Why: retail loads the whole dword (1 row). Tried: the port as the structure `s_port` or as a variable, inline functions that test or store address and port, 29 forms: 1 row stays. With a parameter of 32 bits this function matches, but its caller has 6 wrong rows.
- 3d480f `xnet/channel_messages.cpp`: `s_times *times = (s_times *)&channel->receive_time`, a structure of its own for two stores. Why: a register for the address (2 rows). Tried: all orders of these stores, a function for the two delays that three places could share, a pointer to the first delay (matches, but is no better): 2 rows stay.
- 3d6e80 `xnet/lookup.cpp`: `part - end == 0` for `part == end`. Why: retail subtracts, in this order (2 rows). Tried: `end - part`, the inline function `bytes_left`, `<` or `<=`, a named number, other sizes and comparisons, about 90 forms: 2 rows or more.
- 3a3a80 `xonline/logon.cpp`: one variable, `value`, holds a port, then whether a ticket is a saved one, then a truth value. Plausible: in retail the three lie in one place on the stack that a variable for each would not share (5 to 30 rows, in 20 mixtures).
- 3aa83a `xonline/message_server.cpp`: `if (draft != 0) carried = draft;`, a second name for the parameter without a value on the other path. Plausible. Why: retail keeps both (28 to 31 rows with `draft` itself, or with the name set at its declaration or in the block that uses it, 19 if it is 0 otherwise).
- 3b094c `xonline/accounts.cpp`: `k = j - i; users[i + k] = users[i + k - 1];` for `users[j] = users[j - 1]`. Why: retail counts the entries after the place (44 rows plainly, 21 with a loop over `k` alone, 21 to 117 in 20 forms; 0 with an inline function for one entry that gets the place and the distance, which only hides the same).
- 3c4ad8 `xonline/kerberos_requests.cpp`: the macro `KEEP` written out, and five locals in one record. Why: the size is loaded after the test for the spare block (2 rows with the macro); the order on the stack (8 to 51 rows with any of the five by itself).
- 3cbdf9 `xonline/asn1_write.cpp`: the body of `write_piece` written out in the loop, while the function uses it above. Why: 7 rows differ with the call, 6 to 9 in 21 forms of the function and the loop, 39 with a call of `asn1_write_bytes`.
- 3b987b `xonline/web_request.cpp`: the macro `BEGIN_AFTER` written out in the branch without a request. Why: 9 rows with the macro there.
- 3c5d34 `xonline/router_text.cpp`: the two bytes of a port exchanged by shifts, while the lines after it use `_byteswap_ushort`. Why: 11 rows with that.
- 3c6f4d `xonline/storage_download.cpp`: `length` holds three sizes one after the other, and `buffer` and `size` are used again for other things. Why: 21 to 29 rows with names of their own.
- 3c8d6f `xonline/folder_tasks.cpp`: two labels, `done` and `out`, at one place. Why: with one label the compiler merges other ends of the branches (7 rows).
- 40bc9e `xpp/memory_unit_disk.cpp`: in its three steps the length is reached through `unit->transfer`, all else through the local pointer `transfer`. Why: 10 rows with `transfer->length` in any of them. Tried: all mixtures of `unit` and `transfer` here and in the callers (with `unit` throughout 2 rows of each are left), one pointer for all steps (48 rows). The step in the middle fits without the pointer, too; the first needs it only for `buffer`, the last for `direction`, `buffer_from` and one of the other two.
- 33c400 `xvoice/chat_encoder.c`: `*out = envelope[(short)(i * scale)];` though `from` has this index already. Why: 4 rows with `from`. Tried: the index written out at every place, `from` as an int, a name for the value (4 to 7 rows). That a value is stored here at all, and again in the next lines, is the original's doing.
- 3459f0 `xvoice/speech_decode_frame.c`: the arrays `window_counts` and `window_starts` as one list, `window_numbers`, for the first half of the frame, while the second half names its array; and the pitch of the second half is set inside of the condition of its loop. Why: retail does not share the pitch that the last test has loaded, and the loop is entered by a jump (9 rows with a pointer to `window_starts`, 14 to 28 with the arrays by name, in 350 forms of the two loops).
- 34685d `xvoice/speech_decode_frame.c`: `short codes[9]`, a size chosen to fit the frame (with 5 to 10 elements 26 to 118 rows differ); `gain_factor = 1.0f` set before `gain = 0.0f` (6 rows), and `(float)(gain * gain_factor)` (122). Why: place of slots, order of a product. Tried: parentheses in place of the cast, which match but say no more.
- 347bf0 `xvoice/chat_spectrum_codes.c`: `residual[i] = spectrum[i] - (double)mean[i]`. Why: shifts the numbers by which factors are sorted. Tried: a plain difference, parentheses, a cast to `float`, a name: 6 rows stay; in two steps more than 100; an inline function or a macro for the four loops over a vector, about 350 mixtures: 5 or 6.
- 34ccbf `xvoice/speech_post_filter.c`: `m` is the pitch lag that is tried, and later the index of a sample. Plausible. Why: 36 rows with a variable for the lag.
- 35b4ec `xvoice/speech_adaptive_code.c`: `best`, `lowest` and `highest` hold the codes of pitch lags first, then the lags. Plausible. Why: 64 to 103 rows with variables for the codes.

## F. Stand-ins, flags and compiler hints (4)

The stand-ins are not in retail; they replace parts of the game or of a library that the small link does not contain.

- d3d8 as a whole (`d3d8/d3d8.cpp`, `inlined.cpp`): `@nopin`, i.e. functions called from outside are not given the standard convention; `inlined.cpp` holds public functions without an address in retail, so that their callees have callers.
- 3762f0, 376a20, 377f00, 379720, 376a50, 3772f0, 376bf0 `initializers/register_objects.cpp`: the callees 01c4a0, 058e70, 2135c0, 0815e0, 0816f0, 147645, 0b62b0, 0b5cd0 have made-up bodies (they are the game's and match there; here they show as "near", because their code differs from the original, as it must), with calls of a function `outside` that is not defined anywhere, and `@nopin`. Why: the callers pass the object in the same register only if the callee uses it in the same way; without the calls 4 of the 7 differ.
- zlib as a whole (`zlib/one_call.cpp`, 51 functions): `@nopin` and the undocumented option `/d2inlT40`. The zlib sources themselves are unchanged according to the file's comment (not compared). Why the option: without it seven functions contain others that retail calls, such as `read_buf` in `fill_window`. All values from 30 to 40 give the same code; 20 is too low, 45 too high.
- `/QIf` on most files of the chat codec in `xvoice` (`chat_*.c`): an undocumented switch that turns the alignment of the stack off. Why: without it functions that fill a local array align the stack, retail never does. Plausible as a flag of the original, which had one set for the whole codec: four of the 24 files need it (`chat_encoder.c`, `chat_envelope.c`, `chat_harmonics.c`, `chat_peaks.c`).

## Doubtful `volatile`, not counted

These may well be genuine; the evidence is only that the compiled code reads or writes the way volatile data does.

- 4098c5 `xpp/input_devices.cpp`: `((volatile s_device_type *)type)->changed` for one read. The interrupt side changes this word, and the read stands after the raise of the interrupt level, so a fresh read makes sense; but the first test of it in the function is a plain read. Reason not recorded.
- 410c10 `xpp/headset.cpp`: `volatile word status[..]`, eight words, in the result of a transfer, read by the completion routine. The controller writes such words, but at that time it has finished. Why: retail reads the word a second time.
- 387503 `wmadec/audio_file.cpp`: `dword *volatile completed`: the *pointer* is volatile; for a counter that another thread watches one would expect the thing pointed to.
- `bink_lib.h`, `bink/movie_file.c`: nearly every member of the file reader's state is volatile, also those that are set only when it is opened. It is shared with the reading thread or interrupt, so the habit is plausible, member by member it is not proven.
- `xhv_lib.h` (`removed`, `change`, `packet_index`, `packet_count`, `talking`) and `other_lib.h` (counters of the locks): shared with other threads or deferred calls; taken as genuine.

Left out as genuine: registers of the graphics, sound, network and USB chips, the push buffer, memory shared with the sound processor, delay
loops, the targets of interlocked operations, and `IsBadReadPtr`/`IsBadWritePtr` (`xapilib/memory.cpp`), which must touch memory.

## G. Fragile for other reasons (20)

These are written plainly, but they match only as long as something around them stays as it is: how many declarations stand in front of a class,
which functions the compiler can see in the same file, in which order they stand. Read this list before you move something.

- 3df3b2 `xnet/udp.cpp`: the declaration of `udp_packet_sent` stands at a chosen place among the methods of `c_stack` in `xnet.h`. The number of declarations before it, modulo 64, decides the order in which two registers are loaded. If declarations are added or taken away in front of it, two rows may come back; then another place in the class has to be found (about one place in five is good). For the same reason the `CHECK_SIZE` lines of `xnet.h` and `xonline_lib.h` stand at the end of these headers, `xl.h` has none, `atomic_numbers.h` is a header of its own that `xnet.h` does not include, and `xnet.h` includes `network_functions.h` behind the class.
- 3d5b66 `xnet/ip.cpp`: the same with the declarations of `reassembly_free` and `reassembly_timed_out` (most places are good). 3c8ab3 `xonline/storage_lookup.cpp`: the same with the declarations in front of the class `c_client`, among them those of `network_functions.h`: about 45 of 64 numbers are good. Check them when a header grows.
- 3ddd6b `xnet/tcp_connection.cpp`: needs the body of 3dd35d (`tcp_measure_round_trip`) in its file. 3dffcc `xnet/icmp.cpp`: the opposite; it must not see the functions that it calls and has a file of its own.
- 32fd20 `other/heap_bucket.cpp`: the condition `HAS_NO_GAPS()` is a macro; as an inline function it costs 34 rows.
- 32da70 `other/heap_find.cpp`: the names of the locals `new_hash_bits` and `new_recent_bits` decide which of the two stands first on the stack; some other pairs of names cost 8 rows. And `c_find::is_crowded` in `other_lib.h` is forced inline; as a plain inline function the compiler calls it here.
- d3d8, all functions: the order of the files in `d3d8/d3d8.cpp`, with `palette.cpp` last, and the order of declarations in the headers decide the order in which the linker compiles functions and thus their register conventions. The functions are counted in the small link; the link with the whole game (`tools/gamelink.py`) is the real test.
- d3d8, `begin_push` in `d3d8_lib.h`: how this one helper is written (a local instead of two `return`s) decides the operand order in its callers (3fa680, 3f84d0, 3f5d20).
- 3e9c70 `bink/convert.c` and the functions that call it: the callers match only through `bink/convert_all.c`, which includes all converters into one file, because they pass an argument in a register. For 3e9c70 itself the order of the parameters of 3e97e0 (`flags` before `converter`) decides the registers.
- 4093b3 `xpp/ohci_ports.cpp`: needs the body of 40ea0d in front of it, in the same file.
- 38bdfe `wmadec/block_header.c`: needs a static copy of 3901a2 (`float_truncate`), which also stands in `codec_setup.c`. The same rule. 38caf0 `wmadec/codec_setup.c` needs the body of 38c5d1 (`codec_allocate`) in its file, 38c180 `wmadec/values.c` that of 38c146 (`channel_band_factor`); 39091b `wmadec/spectrum.c` must not see 38c146.
- 37c825 `dsound/settings.cpp`: needs the body of 37bc89 in its file (comment there).
- 3badc9 `xonline/stats_changes.cpp`: needs the bodies of both 3ba726 and 3ba75c in front of it, where they stand now. Which file held them in retail is not recorded.
- 2d4fff `xapilib/heap_blocks.cpp`, 35a7d0 `xvoice/speech_window_search.c`, 3b5bd8, 3b6d0e, 3b7462, 3b7b95 in the `xonline/friends_*.cpp` files and `blocked_users.cpp`: match only as long as certain small functions stand in front of them in the same file (named in IDIOMS.md). Splitting or sorting these files breaks them; for xonline the functions stand in `friends_small.cpp`, which the others include.
- The opposite: the callee must *not* be visible. In xvoice `queue_start.cpp`, `voice_memory.cpp`, `chat_tables.c` and `chat_value_codes.c`, and `peaks_pick`, `pitch_search` and `voicing_of_pitch`, which are not in the file of their caller; in xapilib `physical_memory.cpp` and `settings.cpp`; in xpp `usb_tree.cpp`, `ohci_pool.cpp` and `memory_unit_helpers.cpp`; in dsound `hardware_voice_helpers.cpp`, `hardware_buffer_samples.cpp`, `physical_memory.cpp` and `vector_length.cpp`; in xonline and libcmt those that `docs/files/<library>.txt` names. Which functions shared a file in retail is known only from this effect.
- 379d4b `dsound/reverb.cpp`: a conversion of units that stands here and not in `dsound/units.cpp`, because ten functions here depend on which registers it leaves alone.
- `__declspec(noinline)` on the bodies in `dsound_lib.h` (379c90, 379cb2, 379cc9, 379cee) and on two empty constructors in `xnet.h` (3cd272): kept from being inlined by hand. That the bodies are visible to their callers is needed; the attribute is our way to have both.
- 350490 `xvoice/speech_lsf_quantizer.c`, 35159d, 3518d8 `xvoice/speech_lsf_reader.c`: several names for one address (`g_lsf_16_low_stages` and `g_lsf_16_middle_stages` for 42d4d8, ..). Explained as constants with equal contents that the linker folded; the compiler must not know that they are the same. An inference.
- 38467b, 37e9ab, 37ba6f `dsound/hardware.cpp`, `processor.cpp`, `effect_parameters.cpp`: a number that is known when the program is compiled stands in a static that an inline function sets at the first call. Retail does so, and it has one address (385768) for the three statics, though each has a bit of its own that says whether it was set. Presumably the linker has folded three constants that were all 0 in the file.
- 37daca, 3808a8 `dsound/memory.cpp`, `dsound/shared_heap.cpp`, with `dsound_lib.h`: a file-scope object whose constructor calls an inline function that returns 0 and otherwise prints an invented text. An explanation for start-up code that sets references; the original is unknown.
- 342966 `xvoice/speech_filters.c`: the names of the arrays for the SSE part, `m0` to `m15`, decide the places of these arrays on the stack, because all are used equally often. No numbering by the coefficient that an array holds gives the places of retail (12 rows at best, with 1,110 pairs of names).

## Functions counted as assembly

308 functions carry `@asm`: 239 as hand-written in retail, 69 as output of Intel's compiler. They are given as assembly (`.asm` files or
`__asm`), so they say nothing about the original source. By library (as `config/functions.csv` assigns them):

| library | hand-written | Intel output |
|---|---:|---:|
| libcmt | 93 | |
| xvoice | 85 | 69 |
| bink | 23 | |
| other libraries | 17 | |
| d3d8 | 13 | |
| xnet | 4 | |
| xapilib | 2 | |
| wmadec | 2 | |
| **all** | **239** | **69** |

15 of the 17 "other" ones are the jumps to the kernel in `src/imports`: the linker made those, nobody wrote them.

## What this list cannot say

- It holds what a comment, a cast, a flag, IDIOMS.md or an equal pair of branches gives away. A statement written into both arms of an `if`,
  the choice between a named value and an expression, the order of statements, `goto done` against `return`, local pointers to members:
  hundreds of functions were matched by varying these. They are ordinary code and are not listed, but they are not evidence of the original either.
- About 200 lines hold a cast such as `(float)(a * b)` or `(double)`. Some produce code, some only move it. Only those that D and E name were told
  apart.
- That no plain wording exists: the entries say what was tried, not more. The entries of G and the flags in F were tried less than the others.
- Functions credited to `upstream:` files in `config/status.csv` have no source here and were not looked at.
