# Matches that rest on steered spellings

A list for readers and reviewers of the places in `src/` and `include/` where the source is written the way it is because the compiler
then gives retail's bytes, and not because the program needs it or because we have reason to think that the original said so. The bytes of
all these functions match; what is in doubt is the source. State: commit 90d244c (2026-12-26). Added later: 3fc720 and 3fcf80 (3fbc10 matches without a steered spelling),
and the entries on dsound at 3825a3, 382303, 37db87, 37dbc4, 37dfe1, 332368 (in C), 37cc6a, 381aa9, 37ba6f, 3838a4, 379d4b, 37c0e9, 382a9f and 38467b, on wmadec at 38a2d3,
and on xpp at 40b969, 40d50e, 408f92, 40abf2, 40ff8c, 40bc9e, 40d912 and 4109de (each was tried without the spelling; so many rows are wrong then).
Dropped later: 3bbddf, whose real callers stand in its file now. The entries of xnet with a number of rows were tried
without the spelling on 2026-12-27: so many rows of the function are then wrong.

**116 entries** in groups A to F, which name 137 different functions (a few entries are about whole files or libraries); 18 more entries on matches that are fragile for other reasons (G).

How the list was made: a search of comments, casts, pragmas, flags and `docs/IDIOMS.md`, scripts that look for if/else arms that are equal,
tests repeated inside themselves and equal statements behind a test, and a look at the code of the entries in A to E (for F and G
partly the comments and IDIOMS.md alone). Nothing was compiled for it:
that a spelling is still *needed* is taken from IDIOMS.md or the comment, not tested again. What the search cannot find is listed at the end.

"Why" is what IDIOMS.md or a comment in the source records. **Plausible** marks a spelling that a programmer could well have written;
the others look like nobody's code. Addresses are retail addresses; paths are relative to `src/`.

## A. `volatile` on ordinary data (19)

A read or write is forced to happen, or to happen at its place, for data that neither hardware nor an interrupt touches.

- 2d0834 `xapilib/launch.cpp`: the first test of `*LaunchDataPage` through a volatile pointer. Why: retail compares in memory (`cmp [g],0`) and loads the value again for the second test; ours used one register for both.
- 2d32e9 `xapilib/heap_segments.cpp`: `((s_heap_range *volatile &)previous)->address`, one of two reads of the local `previous`. Why: reason not recorded.
- 328b2c `libcmt/text_to_float.cpp`: `volatile unsigned long lost`, a local of the shift loop. Why: retail stores the value and loads it again at once, while a less used value has a register. The caller 328ba7 depends on this match (IDIOMS: 31 rows).
- 329798 `libcmt/float_80_bits.cpp`: `*(volatile unsigned long *)(p - 4)` as an argument of `__addl`. Why: the sum is read through the pointer that is passed as well, with the product already in eax.
- 33f2e8 `xvoice/speech_pitch.c`: `volatile int *closest = &nearest`, used in the loop only. Why: retail reads the index from its slot at every use although registers are free.
- 3564c0 `xvoice/chat_pitch_list.c`: `found[i] = *(volatile int *)&index` on a parameter. Why: a second read from memory, so that the parameter is pushed and not passed in ebx. (See also C.)
- 3834f3 `dsound/reverb.cpp`: `*(volatile long *)&high_volume != 0` on a parameter. Why: retail reads the parameter from the stack twice.
- 3acd01 `xonline/storage_memory.cpp`: `byte *volatile body` with a helper `next`. Why: retail stores the pointer to its slot and adds to the register; ours computed the sum again at the use.
- 3c133c `xonline/web_request_head.cpp`: `char *text = *(char *volatile *)&out` on a parameter. Why: otherwise the cursor is replaced by the parameter it was set from, and is loaded at another place. IDIOMS: "only" this gave it.
- 3c7b28 `xonline/storage_names.cpp`: `*(volatile dword *)&file_size + space` on a parameter. Why: turns the order in which the two terms are loaded. IDIOMS: "only" this gave it.
- 3d480f `xnet/channel_messages.cpp`: `((s_service_session *volatile &)session)->private_number`, one of two reads of a local in one call. Why: retail loads the pointer twice (5 rows). IDIOMS: "the natural spelling is not known".
- 3d6726 `xnet/chip.cpp`: `*(volatile dword *)&physical_offset`, the second of two uses of a member in a row (the register it is written to is real hardware, the member is not). Why: only the order of two loads (2 rows).
- 3d915c `xnet/probes.cpp`: `*(volatile word *)&target->console.online_port != 0`. Why: the code of this comparison (9 rows).
- 409628 `xpp/ohci_start.cpp`: `volatile s_host *shared = host`, used for two of the stores (`largest_packet` and one to a register). The registers are volatile already; the member of the host is plain memory. Why: reason not recorded (it can only fix the order of the stores).
- 40ed27 `xpp/ohci_endpoints.cpp`: `*(volatile byte *)&i ^ 1` on a local. Why: retail reads the byte once for the xor and once for the index.
- 3fc530 `d3d8/device.cpp`: `*(push_dword *volatile *)&device->push_start` in the wait for the chip. Why: retail reads the member twice, once for the test and once in front of the loop.
- 3ff920 `d3d8/state_changes.cpp`: `dword bits = *(volatile dword *)&most`, the bits of the local float `most`. Why: reason not recorded.
- 400a20 `d3d8/state_changes.cpp`: three times `const volatile float *v` on a local array (`direction` twice, `position` once). That the *push buffer* is written through volatile pointers is genuine; the arrays are not shared with anybody. One component of the last group is read without it. Why: loads and stores stay in the order of the source and the copies go through the x87 stack.
- 403360 `d3d8/patches.cpp`: `*(volatile dword *)&g_device.flags |= k_device_stages_use_specular`. Why: retail loads, changes and stores in three instructions; a plain `|=` gives `or [m],40h`, and load and store by hand change the registers of the whole function.

## B. References to temporaries (6)

A computed value is bound to a constant reference. It means the same as a variable, but the compiler does not fold it back into its use.

- 3aaa12 `xonline/message_server.cpp`: `void *const &answer = body->reply`. Why: the address is computed before the pushes, in a register of its own.
- 3aae77 `xonline/message_server.cpp`: the same line. Why: the same.
- 3ab2b5 `xonline/message_server.cpp`: three of them, `void *const &answer`, `const dword &total`, `const long *const &number`. Why: the first as above; `total` would be merged with a later constant; `number` makes the load come before the index of the store.
- 3c7394 `xonline/storage_names.cpp`: `byte *const &text = out + sizeof(s_storage_name)`. Why: the address is computed before the test and not inside the branch (33 rows).
- 3fa5e0 `d3d8/push_buffer.cpp`: `const dword &size = segments * sizeof(s_fence)`. Why: the product is made in place; otherwise it is copied and the later scratch registers rotate.
- 401690 `d3d8/film.cpp`: `const dword &size = SECTORS(bytes)`. Why: the same cause.

## C. Tests, branches and stores without effect (21)

### Invented, or without any sense as they stand

- 3fc720 `d3d8/device.cpp`: `for (int i = 0; i < 1; i++) XMemFreeDefault(..);` in the inline function `free_tiled_memory`, a loop of one pass. Why: the address must cross the border of a block to be pushed from eax while the scratch registers keep their turn.
- 34077e `xvoice/speech_rate_control.c`: `if (last_type == 0) { .. }` in the loop: a whole branch of nine lines that never runs, because `last_type` is only ever 1. Why: it keeps the loop optimiser away from the loop and moves the numbers of the temporaries; it leaves no code. That *some* branch stood there is inferred from the code, its content is a guess (the comment says so).
- 3ea0f0 `bink/convert.c`: the macro `EITHER_WAY(other, test)`, twice: the same test in both arms of an unrelated one. Why: no code is left, but it decides which variables get registers. The tests chosen as `other` have no meaning at their places.
- 3ec770 `bink/block_reader.c`: `value = high > 0 ? high : (u16)high`, always `high`. Why: keeps the copy apart from `high` until registers are given out (the comment says so).
- 3348d4 `xvoice/microphone_input.cpp`: `if (size == 0) return 0; return 0;`. Why: an extra test with equal ends keeps a branch that would become `neg; sbb; and`.
- 3cd9f9 `xnet/socket_options.cpp`: `if (FAILED(status) && send_size == 0) return status; return status;`. Why: naming the variable keeps its register to the end, so `pop esi` stands at the exit (3 rows).
- 3cddd8 `xnet/socket_select.cpp`: `if (wait < 0) ready |= waiting ? k_event_child : 0; else ready |= waiting ? k_event_child : 0;`. Why: keeps the lines from being sorted into one sum (4 rows).
- 3564c0 `xvoice/chat_pitch_list.c`: `*chosen = best;` in the middle, overwritten at the end by the same store, and `if (count)` around a loop that tests the same. Why: the store is removed late, so a jump lands on a known test as in retail; the `if` is one more reference to `count`.
- 3e35c0 `bink/sound_output.c`: `moved = 0;` in a branch that is entered only when it is 0. Why: vanishes, but counts when registers are given out (two were swapped).

### Without effect, but plausible

- 3e97e0 `bink/convert.c`: `do { again = 0; f(flags); } while (again);`, a loop that runs once. Plausible as what is left of a macro or a removed retry. Why: leaves the padding of a loop head in front of the block.
- 33b88c `xvoice/speech_decoder.c`: `if (used > decoder->bits_used) return k_wmav_fail;` in front of `return k_wmav_fail;`. Plausible (two error cases). Why: the pair is compared twice, which turns the operands of the first comparison.
- 38c069 `wmadec/block_header.c`: a table of limits by `if`: the first two steps give 13 both times, the last test (`gain < 55`) has equal arms. Plausible. Why: reason not recorded.
- 3df8d3 `xnet/udp.cpp`: `found`, which notes that a socket has got the packet, though nothing depends on it. Plausible (it may once have been counted). Why: retail stores it (2 rows).
- 3d05e3 `xnet/ip.cpp`: `else if (value == k_address_everybody) *mask = 0; else *mask = 0;`. Plausible (the broadcast address as a case of its own). Why: retail has the test (17 rows).
- 349c50 `xvoice/chat_window.c`: five endings that all return 161, the last behind a test. Plausible (a table). Why: retail has a comparison left over whose jump is gone.
- 32116c, 3211fe `libcmt/float_control.cpp`: `case k_x87_nearest: result |= _RC_NEAR; break;`, both of them 0. Plausible (the original may name the constant too). Why: an empty case would vanish, retail tests for it.
- 388777 `wmadec/asf_stream.c`: `if (stream->superframe_left == 0)` twice inside itself. Plausible if the inner part was a macro or an inline function. Why: reason not recorded.
- 332368 `dsound/audio_decoder.c`: `if (codec->last_line < end) end = codec->last_line;` a few lines after `end` was cut to `last_line` already. Why: retail tests it twice.
- 37cc6a `dsound/settings.cpp`: `listener.dirty` and `reverb.dirty` get the same value twice. Why: retail stores them twice.
- 40b969 `xpp/memory_unit_disk.cpp`: the code of the command is stored, cleared with the rest of it and stored again. Plausible (the first store is older). Why: retail stores it twice (5 rows).
- 40d50e `xpp/memory_unit_command.cpp`: the flag of the first request is set before and after the timer is started. Plausible (the timer's part and the request's part each set it). Why: retail has both (5 rows; 4 with only the second one).

## D. Barrier and `volatile` that removes itself (2)

- 3fecc0 `d3d8/interrupts.cpp`: `_ReadWriteBarrier();` behind the store of the flip count, which goes through a volatile helper. Plausible, since the count is shared with the interrupt. But it was put in because no order of the statements gave retail's order of a store and an `and`; it makes no code. The only barrier in the project.
- 3808be, 3824ea `dsound/hardware_voice.cpp`: the parameter is `volatile word *`, and the body casts that away, `*(word *)flags |= set`. The flags really are shared with the interrupt. Why: a plain pointer gives the single `or word [ecx],dx`; a volatile one gives load and store.

## E. Spellings chosen by trial (58)

Each of these is harmless C, and something like it may have stood in the original. But which variant stands here was found by trying, and
IDIOMS.md records that the choice matters far away from the place, or only through the count of temporaries or scheduler nodes.

- 332368 `dsound/audio_decoder.c`: `TIMES(a, b) ((a) * (b))` for every product. Why: parentheses move the numbers of temporaries, by which operands are sorted (+54). Also `if (a) do { .. } while (a);` where a `while` would say the same (51 rows).
- 390ef1 `wmadec/transform.c`: `TIMES` and `MINUS` on most but not all terms (the first difference of the first loop is written plainly), `*p = (*p + *q)` once against `*p += *q` elsewhere. Why: the same.
- 391a77 `wmadec/filter.c`: `TIMES` on some of eight like lines, plain products on others. Why: moves the window of the scheduler (12 rows to 0).
- 391ca6 `wmadec/filter_weights.c`: `TIMES` macro. Why: comment: sums of products are sorted another way without the parentheses.
- 3582a0 `xvoice/chat_envelope.c`: `product *= (1.0f - (r[i] * r[i]))`. Why: place of one constant load behind the unrolled loop.
- 358bf8 `xvoice/speech_gains.c`: `(f(..) * 2.0f)` in parentheses, three times. Why: place of the pushes against an `fstp`.
- 35a4a8 `xvoice/speech_window_search.c`: `twice = (x * 2.0f)` and `twice = (-(x * 2.0f))`. Why: a node without code at the end of both arms delays one `push`.
- 38a2d3 and 38b19f `wmadec/codec_memory.c`: five floats set to 0 as integers (`*(dword *)&channel->fade.sine = 0;`), and two neighboring fields through a `dword *`. Why: written plainly, 116 rows of 38a2d3 and 3 of 38b19f are wrong.
- 38d3c3 `wmadec/output.c`: `wide = value; value = (float)wide;` with `double wide`, in macros used 34 times. Why: no instruction, but moves the float code by a row or two (230 rows).
- 3825a3 `dsound/hardware_buffer_samples.cpp`: `dword *control = &format_bits; *control |= ..;` and a second name for `settings`. Why: the order of the loads.
- 382303 `dsound/hardware_voice.cpp`: `flags;` as the last statement. The member is volatile, so it is a read whose value nobody uses. Why: retail has the load.
- 37db87, 37def9 `dsound/flat_3d.cpp`: a second name for a pointer, `const s_vector *v = b;`, used in some of the terms. Why: the order in which the factors are loaded.
- 37dbc4 `dsound/flat_3d.cpp`: `(float)(sum / difference * 45.0f) * 4.0f`. Why: without the cast both constants are folded into one.
- 381aa9, 3826e4, 37ba6f `dsound/hardware_voice.cpp`, `hardware_buffer_samples.cpp`, `effect_parameters.cpp`: `WRITE_VOLUMES` and `COPY_RESULT` are macros. Why: as inline functions they give other code in these three.
- 3838a4 `dsound/reverb.cpp`: three of the five steps behind the settings are `__forceinline` functions, two stand in the function itself. Why: with a fourth one 16 rows differ. Seven of the ten choices of three fit, so the choice says nothing about the original. The rounding to four samples is the macro `TO_FOUR_SAMPLES`; as an inline function it costs 16 rows, too.
- 37c0e9 `dsound/voice.cpp`: the nine reverb values of a voice are copied one by one. Plausible. Why: a copy of the whole record gives other code (43 rows).
- 382a9f `dsound/hardware_buffer.cpp`: a pointer to the place behind an event, which is then read as `behind[-1]`. Why: with a pointer to the event itself 3 rows differ.
- 37dfe1 `dsound/flat_3d.cpp`: `((angle * (1.0f / 90.0f) - 1.0f + 1.0f) * 0.5f) * 2.0f - 0.5f`. Plausible as what is left of a general formula. Why: retail computes each step.
- 38baf0 `wmadec/output.c`: `wide = -sine; .. (float)wide`, the same device. Why: reason not recorded for this function.
- 3518d8 `xvoice/speech_lsf_reader.c`: `.. * scale + (double)bias` in four lines, assigned to floats. Why: about 70 more temporaries; turns a pair of address operands.
- 347bf0 `xvoice/chat_spectrum_codes.c`: `residual[i] = spectrum[i] - (double)mean[i]`. Why: shifts the numbers by which factors are sorted.
- 349a10 `xvoice/chat_window.c`: `(float)(y * cosine) - x`. Why: takes a place in the scheduler, no instruction.
- 348af0 `xvoice/chat_creak.c`: `(float)(0.8f * pitch)` in one of two like comparisons. Why: the same.
- 367d6e `xvoice/speech_pulse_search.c`: `(float)(a[p] * 2.0f)` in all equal blocks. Why: place of single instructions; in one block alone it turned the registers of the whole function.
- 34fdb6 `xvoice/speech_lsf_quantizer.c`: three arrays cleared by nested loops, while the same function uses `memset` for the same array later. Why: more temporaries (0 rows with two such loops).
- 350490 `xvoice/speech_lsf_quantizer.c`: which of its 28 loops share an index variable was found by random trial (IDIOMS: about 1 in 100 assignments fits).
- 34434a `xvoice/speech_input_analysis.c`: three `goto done;` in a long if/else tree that would arrive there anyway; the places were found by script. Why: which of the equal blocks is kept.
- 33e9a1 `xvoice/speech_pitch.c`: `energy = &part->energy;` in every arm of the chain of sample rates, and the code behind the chain written out in every arm (more than 100 lines each). Plausible as a macro or as copied code. Why: the names of the variables count once per copy; the pointer stays in a register.
- 34685d `xvoice/speech_decode_frame.c`: `short unused` and `short codes[9]`, sizes chosen to fit the frame; `scale = 1.0f` set before `gain = 0.0f`, and `(float)(gain * scale)`. Why: place of slots, order of a product.
- 3c0af3 `xonline/cache_tasks.cpp`: `else state = 1;` twice in nested ifs in place of one condition. Plausible. Why: the registers of the constants 0 and 1.
- 3d63fb `xnet/chip.cpp`: `s_mac *current = &mac; .. *current = copy;` for `mac = copy`. Plausible. Why: changed the code of the *other* branch (8 rows).
- 3d430a `xnet/channel_messages.cpp`: `channel->remote_port = (word)(dword &)port;` for a parameter of 16 bits. Why: retail loads the whole dword (1 row).
- 3d480f `xnet/channel_messages.cpp`: `s_times *times = (s_times *)&channel->receive_time`, a structure of its own for two stores, and the inline function `is_whole` for `(size & 7) == 0`. Why: a register for the address (2 rows), and a second copy of the size (5 rows).
- 3dbf00 `xnet/ppp.cpp`: four `if`s in a row with the same body in place of one condition with `||`. Plausible. Why: retail has the call four times (more than 100 rows). In the same function the offer of a server is kept for the program in place and not by an inline function, because it goes on with variables of the function: with their own copies 21 rows are wrong.
- 3d3c01 `xnet/logon.cpp`: `s_watch *watch = (s_watch *)users`, the users and the member behind them as one structure. Why: the array behind them is reached through the pointer to the users (22 rows).
- 3d6e80, 3d6b8c `xnet/lookup.cpp`: `part - end == 0`, `found - k_lookup_address_count == 0`, `end - in == 0` for comparisons with `==`. Why: retail subtracts (2, 18 and 6 rows). In 3d6b8c also `count <= 0` for `== 0`, of a byte without a sign (1 row).
- 3d03ea, 3cfd9b `xnet/packets.cpp`: `HAS_FLAG(flags, k_packet_ppp) << 3` for `* k_ppp_head_size`, and `fields_size <<= 1` for `*= 2`. Why: retail shifts (8 rows); other registers (28 rows).
- 3da4de `xnet/address.cpp`: `SECONDS(parameters.guess_time) / SECONDS(1)` for a time that is given in ticks, twice. Plausible (a number of seconds in fifths). Why: retail multiplies by 5 and divides by 5 (6 rows).
- 3d1664 `xnet/channels.cpp`: `address == 0 || (byte)address != 0` for `!is_made_up()`. Why: the order of two exits (6 rows).
- 3d298f, 3d52d8, 3d16ad `xnet/channel_packets.cpp`: `channel->is_server`, a bit field, for the flag that all other places test with a mask; `units << 8` for `PACKET_SET_SECRET_SIZE(secret_size)`. Why: retail shifts the flag, and has no mask for the size (4 and 1 rows). In 3d16ad the inline function `has_right_digest` takes numbers by reference, and the room for the old digest from its caller. Why: when the values are read (46 rows with plain values, 2 with a room of its own).
- 3cebe3, 3ced9f `xnet/sockets.cpp`: the inline function `finish_at_once` takes the event, the flags and the number of bytes by reference or through a pointer. Why: retail reads each of them only when it is stored (43 and 19 rows).
- 3d0130 `xnet/stack_base.cpp`: `size` counts bytes at first and units of 32 bytes later, and `asked` keeps the bytes. Plausible. Why: with a variable of its own for the units the compiler does not make the copy (6 rows).
- 3d1cef, 3d19ad `xnet/logon.cpp`: `* SECONDS(1) / 1000` for `/ k_tick_milliseconds`, and `NOTICE_LESS_ONE(own) != size - 1` for `NOTICE_SIZE(own) != size`. Plausible. Why: retail has both steps (34 rows) and the subtraction (2 rows).
- 3ce35a `xnet/socket_options.cpp`: two labels, `bad_default` and `bad`, at one place. Why: the order of the exits (5 rows).
- 3dd914 `xnet/tcp_connection.cpp`: `!HAS_FLAG(socket->flags, k_socket_ending)`, a shift, for a flag tested with a mask elsewhere. Why: zero register and frame of the whole function (32 rows).
- 356650 `xvoice/chat_pitch_list.c`: `last = i == 0 ? 0 : found_count - 1;` as a named value. Plausible. Why: a variable does not move the rotation of the scratch registers, an expression does.
- 3e0af0 `bink/movie.c`: `!(flags & k_movie_in_memory)` twice although its copy `in_memory` exists. Plausible. Why: one temporary more; turns the operands in a later loop.
- 3f8100 `d3d8/textures_and_viewport.cpp`: `right = size = MINIMUM(..); bottom = size = MINIMUM(..);`, `size` being used later for something else, and `size = device->target_height;` as a statement of its own. Why: keeps a copy (`mov edi,edx`) and places a load.
- 3f8760 `d3d8/textures_and_viewport.cpp`: the rectangle is addressed by how far the *push buffer* has been written: `(byte *)rectangles + ((byte *)push - (byte *)start) - 0x14`. Why: retail reads the array at the distance of the write position. No programmer is likely to have written it; `rectangles[i]` is what is meant.
- 3faed0 `d3d8/push_buffer.cpp`: `header = push + 2; *header = ..` for one of a row of stores. Plausible. Why: the store comes one place too late otherwise.
- 3fcf80 `d3d8/device.cpp`: the first step of the reciprocal square root is an `__asm` block, the second is C. Plausible (small float functions around it are assembly too). Why: this compiler does not make retail's `mov eax,K; sub eax,[value]` and the masking through one stack slot from C.
- 3ff920 `d3d8/state_changes.cpp`: `factor = height; factor = most / (factor * size);`, one variable for two things. Plausible. Why: place of one `fstp`.
- 3ffa80 `d3d8/state_changes.cpp`: one pair `program`, `control` for all copies of a macro in place of an inline function's result. Plausible. Why: the inline function's result is joined with its target (148 rows).
- 400900 `d3d8/state_changes.cpp`: `push += 7;` in the middle of a group of stores and the rest at `[-3]`, `[-2]`, `[-1]`; the group above it in the same function is written plainly. Why: the step stands between the stores in retail.
- 408f92 `xpp/usb_start.cpp`: the first entries of three lists read as `needs[0]`, `needs[5]`, `needs[10]` of one array. Why: written by the names of the lists, the numbers are added in another order (2 rows).
- 40abf2 `xpp/input_polling.cpp`: `abandoned`, a second name for the record that is closed after a failure. Why: with `input` itself the registers are others (25 rows).
- 40ff8c `xpp/ohci_transfers.cpp`: `if (left != 0) {..} else ..; if (left != 0) {..}` instead of one `if` around all of it. Why: 24 rows.
- 40bc9e `xpp/memory_unit_disk.cpp`: in `run_transfer`, which is inlined there, the length is read through `unit` and all else through `transfer`. Why: 10 rows.
- 40d912, 40d94b `xpp/ohci_requests.cpp`: taking a request out of a queue is a macro. Why: as an inline function with pointers or references to the two ends of the queue each has 4 rows wrong; 40d984 matches in all forms.
- 4109de `xpp/headset.cpp`: `idle_transfer` written out at the start of the function and called at the end of its loop. Why: with the call in both places 4 rows differ.

## F. Stand-ins, flags and compiler hints (8)

The stand-ins are not in retail; they replace parts of the game or of a library that the small link does not contain.

- 3f7b30, 3f6cf0, 3f77c0, 3f7410 `d3d8/d3d8.cpp`: `call_set_render_target`, `call_select_vertex_shader`, `call_reset`, `call_set_vertex_constants` with an array `arguments[]`: invented callers. Why: the convention of a function depends on its callers, and these are in the game.
- d3d8 as a whole (`d3d8/d3d8.cpp`, `inlined.cpp`): `@nopin`, i.e. functions called from outside are not given the standard convention; `inlined.cpp` holds public functions without an address in retail, so that their callees have callers.
- 3fac30 `d3d8/push_buffer.cpp`: `(byte *)g_stopped_channel - 0x40`, with `g_stopped_channel` declared as an array of two dwords: "a stand-in for the registers of the channel". A made-up base for an address inside a structure.
- 3762f0, 376a20, 377f00, 379720, 376a50, 3772f0, 376bf0 `initializers/register_objects.cpp`: the callees 01c4a0, 058e70, 2135c0, 0815e0, 0816f0, 147645, 0b62b0, 0b5cd0 have made-up bodies (they are the game's and match there; here they show as "near", which means nothing), `#pragma inline_depth(0)`, `@nopin`, and the undocumented option `/d2inlT-60`. Why: the callers pass the object in the same register only if the callee uses it in the same way. The options are not explained.
- zlib as a whole (`zlib/one_call.cpp`, 51 functions): `@nopin`, two invented callers `call_compress`, `call_uncompress`, and the undocumented option `/d2inlT40`. The zlib sources themselves are unchanged according to the file's comment (not compared). Why the option: reason not recorded.
- 3f5d20, 3f9fc0, 3fb690, 3fd860, 3fd970, 4001f0, 403360, 403400 `d3d8`: `default: __assume(0);` in a `switch`. Plausible as a macro for "cannot happen". Why: without it there is a range check in front of the jump table (recorded for 3fd860).
- `/QIf` on most files of the chat codec in `xvoice` (`chat_*.c`): an undocumented switch that turns the alignment of the stack off. Why: without it functions that fill a local array align the stack, retail never does. Plausible as a flag of the original, since it is needed in several functions; most of these files do not need it.
- `#pragma auto_inline(off)` in 13 files of `libcmt`, `#pragma optimize("g", off)` around two parts of `libcmt/frame_jumps.cpp`. Plausible (GUIDE.md takes them as settings of these files). Why: retail inlines nothing there by itself, or loads every parameter again before each use.

## Doubtful `volatile`, not counted

These may well be genuine; the evidence is only that the compiled code reads or writes the way volatile data does.

- 4098c5 `xpp/input_devices.cpp`: `((volatile s_device_type *)type)->changed` for one read. The interrupt side changes this word, and the read stands behind the raised interrupt level, so a fresh read makes sense; but the first test of it in the function is a plain read. Reason not recorded.
- 410c10 `xpp/headset.cpp`: `volatile word status[8]` in the result of a transfer, read by the completion routine. The controller writes such words, but at that time it has finished. Why: retail reads the word a second time.
- 387503 `wmadec/audio_file.cpp`: `dword *volatile completed`: the *pointer* is volatile; for a counter that another thread watches one would expect the thing pointed to.
- `bink_lib.h`, `bink/movie_file.c`: nearly every member of the file reader's state is volatile, also those that are set only when it is opened. It is shared with the reading thread or interrupt, so the habit is plausible, member by member it is not proven.
- `xhv_lib.h` (`removed`, `change`, `packet_index`, `packet_count`, `talking`) and `other_lib.h` (counters of the locks): shared with other threads or deferred calls; taken as genuine.

Left out as genuine: registers of the graphics, sound, network and USB chips, the push buffer, memory shared with the sound processor, delay
loops, the targets of interlocked operations, and `IsBadReadPtr`/`IsBadWritePtr` (`xapilib/memory.cpp`), which must touch memory.

## G. Fragile for other reasons (17)

- 3df3b2 `xnet/udp.cpp`: the declaration of `udp_packet_sent` stands at a chosen place among the methods of `c_stack` in `xnet.h`. The number of declarations before it, modulo 64, decides the order in which two registers are loaded. If declarations are added or taken away in front of it, two rows may come back; then another place in the class has to be found (with the header of 2026-12-27 about one place in five is good). For the same reason the `CHECK_SIZE` lines of `xnet.h` and `xonline_lib.h` stand at the end of these headers, and `xl.h` has none.
- 3d5b66 `xnet/ip.cpp`: the same with the declarations of `reassembly_free` and `reassembly_timed_out` (most places are good). 3c8ab3 `xonline/storage_lookup.cpp`: the same cause, or one more inline helper in the class. Check them when a header grows.
- 3ddd6b `xnet/tcp_connection.cpp`: needs the body of 3dd35d (`tcp_measure_round_trip`) in its file. 3dffcc `xnet/icmp.cpp`: the opposite; it must not see the functions that it calls and has a file of its own.
- 32da70 `other/heap_find.cpp`: the names of the locals `new_hash_bits` and `new_recent_bits` decide which of the two stands first on the stack; some other pairs of names cost 8 rows.
- d3d8, all functions: the order of the files in `d3d8/d3d8.cpp`, with `palette.cpp` last, and the order of declarations in the headers decide the order in which the linker compiles functions and thus their register conventions. The functions are counted in the small link; the link with the whole game (`tools/gamelink.py`) is the real test.
- d3d8, `begin_push` in `d3d8_lib.h`: how this one helper is written (a local instead of two `return`s) decides the operand order in its callers (3fa680, 3f84d0, 3f5d20).
- 3e9c70 `bink/convert.c` and the functions that call it: the callers match only through `bink/convert_all.c`, which includes all converters into one file, because they pass an argument in a register. For 3e9c70 itself the order of the parameters of 3e97e0 (`flags` before `converter`) decides the registers.
- 4093b3 `xpp/ohci_start.cpp`: needs the body of 40ea0d in front of it, which therefore exists twice (also in `ohci_ports.cpp`). The two copies must stay equal.
- 38bdfe `wmadec/block_header.c`: needs a static copy of 3901a2 (`float_truncate`), which also stands in `codec_setup.c`. The same rule. 38caf0 `wmadec/codec_setup.c` needs the body of 38c5d1 (`codec_allocate`) in its file, 38c180 `wmadec/values.c` that of 38c146 (`channel_band_factor`); 39091b `wmadec/spectrum.c` must not see 38c146.
- 37c825 `dsound/settings.cpp`: needs the body of 37bc89 in its file (comment there).
- 3badc9 `xonline/stats_changes.cpp`: needs the bodies of both 3ba726 and 3ba75c in front of it, where they stand now. Which file held them in retail is not recorded.
- 2d4fff `xapilib/heap_blocks.cpp`, 35a7d0 `xvoice/speech_window_search.c`, 3b5bd8, 3b6d0e, 3b7462, 3b7b95 in the `xonline/friends_*.cpp` files and `blocked_users.cpp`: match only as long as certain small functions stand in front of them in the same file (named in IDIOMS.md). Splitting or sorting these files breaks them; for xonline the functions stand in `friends_small.cpp`, which the others include.
- The opposite: the callee must *not* be visible. In xvoice `queue_start.cpp`, `voice_memory.cpp`, `chat_tables.c` and `chat_value_codes.c`, and `peaks_pick`, `pitch_search` and `voicing_of_pitch`, which are not in the file of their caller; in xapilib `physical_memory.cpp` and `settings.cpp`; in xpp `usb_tree.cpp`, `ohci_pool.cpp` and `memory_unit_helpers.cpp`; in dsound `hardware_voice_helpers.cpp`, `hardware_buffer_samples.cpp`, `physical_memory.cpp` and `vector_length.cpp`; in xonline and libcmt those that `docs/files/<library>.txt` names. Which functions shared a file in retail is known only from this effect.
- 379d4b `dsound/units.cpp`: the body stands a second time in `dsound/reverb.cpp`, because ten functions there depend on which registers it leaves alone. The two copies must stay equal.
- `__declspec(noinline)` on the bodies in `dsound_lib.h` (379c90, 379cb2, 379cc9, 379cee) and on two empty constructors in `xnet.h` (3cd272): kept from being inlined by hand. That the bodies are visible to their callers is needed; the attribute is our way to have both.
- 350490 `xvoice/speech_lsf_quantizer.c`, 35159d, 3518d8 `xvoice/speech_lsf_reader.c`: several names for one address (`g_lsf_16_low_stages` and `g_lsf_16_middle_stages` for 42d4d8, ..). Explained as constants with equal contents that the linker folded; the compiler must not know that they are the same. An inference.
- 38467b, 37e9ab, 37ba6f `dsound/hardware.cpp`, `processor.cpp`, `effect_parameters.cpp`: a number that is known when the program is compiled stands in a static that an inline function sets at the first call. Retail does so, and it has one address (385768) for the three statics, though each has a bit of its own that says whether it was set. Presumably the linker has folded three constants that were all 0 in the file.
- 37daca, 3808a8 `dsound/memory.cpp`, `dsound/shared_heap.cpp`, with `dsound_lib.h`: a file-scope object whose constructor calls an inline function that returns 0 and otherwise prints an invented text. An explanation for start-up code that sets references; the original is unknown.

## Functions counted as assembly

310 functions carry `@asm`: 241 as hand-written in retail, 69 as output of Intel's compiler. They are given as assembly (`.asm` files or
`__asm`), so they say nothing about the original source. By library (as `config/functions.csv` assigns them):

| library | hand-written | Intel output |
|---|---:|---:|
| libcmt | 93 | |
| xvoice | 85 | 69 |
| bink | 23 | |
| other libraries | 17 | |
| d3d8 | 13 | |
| xnet | 4 | |
| xapilib | 4 | |
| wmadec | 2 | |
| **all** | **241** | **69** |

15 of the 17 "other" ones and 2 of xapilib are the thunks in `src/imports`.

## What this list cannot say

- It holds what a comment, a cast, a flag, IDIOMS.md or an equal pair of branches gives away. A statement written into both arms of an `if`,
  the choice between a named value and an expression, the order of statements, `goto done` against `return`, local pointers to members:
  hundreds of functions were matched by varying these. They are ordinary code and are not listed, but they are not evidence of the original either.
- About 240 lines hold a cast such as `(float)(a * b)` or `(double)`. Some produce code, some only move it. Only the functions named in
  IDIOMS.md are listed in E; the others were not told apart.
- Whether an entry could be dropped today, after later changes around it, was not tried.
- Functions credited to `upstream:` files in `config/status.csv` have no source here and were not looked at.
