# As in the original

What the libraries in the executable do and a reader would not expect: probably mistakes, sometimes only odd. Whoever ports the game or writes
these functions anew may want to know them. The sources keep every one of them, because their bytes have to be those of retail.

All of this comes from reading the code. Hardly anything was tried in a running game, so take each entry as a hint. Many of these cases can
hardly happen, for example because the game never passes such a value.

Made by `python tools/oddities.py write` from the comments; correct an entry there, not here. The number is the function's address.


## bink (25)

- the whole file ([convert_tables.c](../src/bink/convert_tables.c)): As in the original the factor is 0.98; 0 to 255 would need 1.164, which the MMX converters take.
- the whole file ([movie.c](../src/bink/movie.c)): At `static s32 g_open_track_count;`: opened tracks of all movies; as in the original it is never counted down.
- the whole file ([plane_decoder.c](../src/bink/plane_decoder.c)): How many bits a number up to x takes; as in the original the table is never used, x is always larger.
- the whole file ([convert_rgba5551_mmx.asm](../src/bink/convert_rgba5551_mmx.asm)): With `blue` the blue part is shifted by 0, as in the original.
- `36d220` `movie_memory_reserve` ([memory_reserve.c](../src/bink/memory_reserve.c)): As in the original, from the sixth block on all begin on the same line, and nothing checks whether the list could grow.
- `3e0420` `movie_set_error` ([movie.c](../src/bink/movie.c)): Keeps the text of the last error. As in the original its length is not checked, and there is room for 256 characters.
- `3e0af0` `movie_open` ([movie.c](../src/bink/movie.c)): As in the original some things are not checked: a frame rate divisor of 0 in the file is a division by zero, and a track is kept without memory for its decoder.
- `3e0af0` `movie_open` ([movie.c](../src/bink/movie.c)): At `movie_memory_free(local.pictures[0]);`: always null: as in the original the pictures are not freed.
- `3e2680` `movie_set_mixbin_volumes` ([movie.c](../src/bink/movie.c)): As in the original that happens only to the first track, because sound_on is 0 afterwards.
- `3e2870` `movie_decode_frame` ([movie.c](../src/bink/movie.c)): At `return 1;`: as in the original player_works stays 1.
- `3e35c0` `sound_output_start` ([sound_output.c](../src/bink/sound_output.c)): Starts it again if nothing has moved for 50 ms. As in the original it waits without a limit and without letting other threads run.
- `3e3730` `sound_output_set_pan` ([sound_output.c](../src/bink/sound_output.c)): Keeps the pan, at most 65536. As in the original nothing uses it.
- `3e3a10` `sound_output_open` ([sound_output.c](../src/bink/sound_output.c)): Returns 0 if there is no device or no sound buffer; as in the original the memory and the user of the device are not given back then, and nothing checks whether there was memory.
- `3e4300` `worker_yield` ([worker.c](../src/bink/worker.c)): Returns 0 if it is not there, or if `worker` is null. As in the original it needs a thread that has at least one job.
- `3e4a40` `track_decode_block` ([track_decoder.c](../src/bink/track_decoder.c)): Returns the number of bytes it took from `in`, a multiple of 4. As in the original nothing checks where the data ends.
- `3e5880` `list_read_types` ([lists.c](../src/bink/lists.c)): As in the original a row of only one color is told by a count below 0: the loop then runs once.
- `3e6ae0` `plane_decode` ([plane_decoder.c](../src/bink/plane_decoder.c)): As in the original nothing checks the data: runs, motion and lists can lead out of their memory.
- `3e9250` `convert_need_rows` ([convert.c](../src/bink/convert.c)): Makes sure that the row buffer has room for two rows of `size` bytes. As in the original nobody checks whether there was memory.
- `3e97e0` `convert_prepare` ([convert.c](../src/bink/convert.c)): As in the original nothing is chosen without MMX, also not the slow converters: those of the last time stay, and `rest` is not set.
- `3e97e0` `convert_prepare` ([convert.c](../src/bink/convert.c)): As in the original the tables for MMX (4 to 7) are not swapped back.
- `3ea0f0` `convert_blocks` ([convert.c](../src/bink/convert.c)): As in the original these two edges come from a wrong row with k_size_half_rows if from_y is not 0: it is halved here, and once more in convert_picture.
- `3eab30` `convert_set_surface` ([convert_tables.c](../src/bink/convert_tables.c)): As in the original the 16-bit table for gray is only filled the first time, for the format of that time, and its brightest entries are 255 instead of white.
- `3eb3a0` `transform_block` ([transform.c](../src/bink/transform.c)): The inverse cosine transform of a block; writes 8x8 pixels. As in the original a result outside of 0..255 is not cut.
- `3ebad0` `block_transform_add` ([transform.c](../src/bink/transform.c)): Writes the sum of a transformed block and the 8x8 pixels `old`. As in the original a sum outside of 0..255 is not cut.
- `3f2f30` ([convert_rgba5551_mmx.asm](../src/bink/convert_rgba5551_mmx.asm)): As in the original the second row goes on with the transparency of the first one, whose pointer stays where it was.

## d3d8 (20)

- `3f7870` `D3DDevice_SetRenderTarget` ([shaders_and_targets.cpp](../src/d3d8/shaders_and_targets.cpp)): At `for (dword i = 0; i < 2; i++)`: all of it twice, as in the original; the reason is not known.
- `3f7ca0` `d3d_copy_rectangles` ([textures_and_viewport.cpp](../src/d3d8/textures_and_viewport.cpp)): As in the original: a whole surface of more than k_largest_pitch bytes loses what is left below a multiple of 4,096 bytes.
- `3f8100` `D3DDevice_SetViewport` ([textures_and_viewport.cpp](../src/d3d8/textures_and_viewport.cpp)): As in the original, one that begins outside of the target is not noticed: its width or height becomes negative.
- `3f8a50` `d3d_create_picture` ([textures_and_viewport.cpp](../src/d3d8/textures_and_viewport.cpp)): `height` and `width` get the two words of the header, as in the original.
- `3f9f00` `d3d_draw_scaled_copy` ([swap_and_clear.cpp](../src/d3d8/swap_and_clear.cpp)): As in the original: the gaussian filter is written into the stage's states after these were sent, and is not marked in g_changes.
- `3f9fc0` `D3DDevice_Clear` ([swap_and_clear.cpp](../src/d3d8/swap_and_clear.cpp)): At `case k_format_linear_a1r5g5b5:`: as in the original, though this format has five bits for green.
- `3f9fc0` `D3DDevice_Clear` ([swap_and_clear.cpp](../src/d3d8/swap_and_clear.cpp)): At `return;`: as in the original: for a swizzled target the format that was sent above is not taken back here.
- `3fbc10` `d3d_open_device` ([device.cpp](../src/d3d8/device.cpp)): Returns an error code; the caller cleans up after a failure (s_device::close). As in the original: whether the driver could be started is not looked at.
- `3fc930` `d3d_create_buffers` ([device.cpp](../src/d3d8/device.cpp)): At `if (full_width != 1920)`: as in the original: such a picture gets no tile, and the reason is not known.
- `3fc930` `d3d_create_buffers` ([device.cpp](../src/d3d8/device.cpp)): At `if (full_width != 1920)`: as in the original: such a picture gets no tile, and the reason is not known.
- `3fe49b` `s_miniport::register_object` ([miniport.cpp](../src/d3d8/miniport.cpp)): As in the original, the place has 11 bits though the table has only 512 entries (claim_instance_memory); it does no harm, because all handles are below 32.
- `3fe98d` `s_miniport::set_alarm` ([miniport.cpp](../src/d3d8/miniport.cpp)): As in the original: the timer gets only the low 32 bits, and handle_timer does not look whether the time has really come.
- `3feff0` `s_miniport::handle_graphics` ([interrupts.cpp](../src/d3d8/interrupts.cpp)): At `dword channel = method >> 20 & 0x1f;`: as in the original: these bits are cut off above, so it is always channel 0.
- `3ff6b1` `s_miniport::choose_video_mode` ([video_mode.cpp](../src/d3d8/video_mode.cpp)): As in the original: k_show_emulate_refresh starts the timer even if the function then fails, and nothing stops it when a later call wants no emulation; the timer goes on counting the retraces until the device is closed.
- `400a20` `d3d_send_lights` ([state_changes.cpp](../src/d3d8/state_changes.cpp)): As in the original, a matrix that has no inverse is not noticed: then the chip gets what `inverse` holds by chance.
- `401690` `d3d_film_after_swap` ([film.cpp](../src/d3d8/film.cpp)): At `header.bits = true_color != 0 ? 24 : 16;`: as in the original: the frames have 32.
- `401690` `d3d_film_after_swap` ([film.cpp](../src/d3d8/film.cpp)): At `if (!GetDiskFreeSpaceExA("t:", &space, 0, 0))`: as in the original: it goes on, and `space` is what the stack holds.
- `401c33` `s_miniport::read_clocks` ([chip_setup.cpp](../src/d3d8/chip_setup.cpp)): At `REGISTER(registers, NV_PMC_ENABLE) = value;`: without effect, as in the original.
- `4022f7` `s_miniport::switch_graphics_channel` ([chip_setup.cpp](../src/d3d8/chip_setup.cpp)): Resets a part of the engine and clears 15 dwords in it, as in the original; the reason is not known.
- `403320` `d3d_debug_print` ([patches.cpp](../src/d3d8/patches.cpp)): Prints a text for the debugger, at most 259 characters: a longer one is cut, and has no 0 at its end then, as in the original.

## dsound (11)

- the whole file ([hardware.cpp](../src/dsound/hardware.cpp)): How many samples of each channel fit into the ring with plain samples: two channels, two bytes a sample. In processor.cpp the same number comes from g_ring_sizes, as in the executable.
- `37cc6a` `c_device_settings::c_device_settings` ([settings.cpp](../src/dsound/settings.cpp)): At `listener.dirty = k_changed_listener;`: these two are set once more, as in the executable.
- `37cd15` `c_device::commit_deferred_settings` ([device.cpp](../src/dsound/device.cpp)): A voice that does not play is left out. It keeps the marks of its own changes until it starts, but those of the listener are cleared here, as in the executable: when it starts again it is not calculated anew for a listener that has moved in the meantime, unless its own position was set, too.
- `37ed47` `c_processor::start_group` ([processor.cpp](../src/dsound/processor.cpp)): One that it has refused waits, too, and is started here as well: its numbers go behind the end of the list, as in the executable.
- `37f618` `c_hardware_stream::add_to_part` ([hardware_stream.cpp](../src/dsound/hardware_stream.cpp)): A piece only takes whole blocks of samples. So the size of a packet must be a multiple of a block: as in the executable a smaller rest never fits, and the packet waits until the stream is flushed.
- `3811fa` `c_hardware_voice::set_pause` ([hardware_voice.cpp](../src/dsound/hardware_voice.cpp)): The voice then waits all the same, though it is not counted, and leave_group takes it off the count later nevertheless, as in the executable.
- `3818e5` `c_hardware_voice::get_levels` ([hardware_voice_sound.cpp](../src/dsound/hardware_voice_sound.cpp)): At `values[7] |= (volumes_1 & 0xf) << 4;`: the same bits again, not volumes_1 >> 16, as in the executable.
- `3821c4` `c_hardware_voice::disconnect_output` ([hardware_voice_sound.cpp](../src/dsound/hardware_voice_sound.cpp)): The settings still name the buffer at this moment, so what goes to the processor still counts with it, as in the executable.
- `382863` `c_hardware_buffer::pause` ([hardware_buffer.cpp](../src/dsound/hardware_buffer.cpp)): For a buffer that does not play it does nothing and returns `mode` itself, as the executable does.
- `38368b` `sound_3d_reverb` ([reverb.cpp](../src/dsound/reverb.cpp)): At `long high_room = float_to_long(high_occlusion) + values->room;`: not room_hf, as in the executable.
- `383da1` `c_signal_processor::allocate_scratch` ([signal_processor.cpp](../src/dsound/signal_processor.cpp)): In the second case, as in the executable, the old memory is lost, and the new size is noted without memory behind it: a second call with the same size then does nothing and returns 0.

## initializers (1)

- `378170` `set_impact_matching_normal_cosine` ([game_constants.cpp](../src/initializers/game_constants.cpp)): The number was surely meant as 45 degrees, but cos takes radians: the result is 0.525, the cosine of 58 degrees. As in the original.

## libcmt (18)

- the whole file ([math_exits.asm](../src/libcmt/math_exits.asm)): The other way round would make sense, and __check_overflow_exit does it so; as in the original.
- the whole file ([mul_div.cpp](../src/libcmt/mul_div.cpp)): A * b / c with 64 bits in between, rounded to the nearest number, from the middle away from 0; -1 if the result does not fit or c is 0. As in the original: -2147483648 counts as not fitting, although it does.
- `321846` `towlower` ([characters.cpp](../src/libcmt/characters.cpp)): Only the locale "C" really does it: in any other the character comes back as it is, as in the original.
- `3223e5` `_fread_lk` ([stream_data.cpp](../src/libcmt/stream_data.cpp)): As in the original: that size * count can be too large for 32 bits is not noticed; `count` comes back then although less was read.
- `322529` `_fseek_lk` ([stream_position.cpp](../src/libcmt/stream_position.cpp)): As in the original: a failure of _ftell_lk or _flush is not noticed; the -1 of the first is even added to `offset`.
- `322d61` `construct_array` ([exception_objects.cpp](../src/libcmt/exception_objects.cpp)): As in the original: one that had no memory for its text also counts as owner, and copying it reads address 0.
- `324411` `_raise_exc` ([math_errors.cpp](../src/libcmt/math_errors.cpp)): At `switch (record->Precision)`: clears the rounding bits, not its own, as in the original.
- `3252d4` `_input` ([scan_format.cpp](../src/libcmt/scan_format.cpp)): At `char size;`: 0: short; 1: int, float; 2: long, double; -1 (%hh): int, as in the original.
- `3252d4` `_input` ([scan_format.cpp](../src/libcmt/scan_format.cpp)): At `done++;`: as in the original: the character behind the 0 is lost (%1i).
- `3252d4` `_input` ([scan_format.cpp](../src/libcmt/scan_format.cpp)): At `if (type == 'F')`: never: type is a small letter, as in the original.
- `3252d4` `_input` ([scan_format.cpp](../src/libcmt/scan_format.cpp)): At `number = position;`: as in the original: %I64n does not store this, but 0.
- `3252d4` `_input` ([scan_format.cpp](../src/libcmt/scan_format.cpp)): At `while (*set != ']')`: as in the original: without ']' it runs past the end of the format string.
- `326216` `_mtinit` ([thread_data.cpp](../src/libcmt/thread_data.cpp)): As in the original, the test of the new data is the wrong way round: if there is memory the first values are left out, so rand starts from 0 here, and without memory it writes to address 0.
- `326836` `_write_lk` ([files.cpp](../src/libcmt/files.cpp)): As in the original: when a text file fails in the middle, the number is too small, because the added characters of the piece that failed are taken off too.
- `326d82` `call_catch_block` ([frame_handler.cpp](../src/libcmt/frame_handler.cpp)): At `int rethrown = 0;`: never set, as in the original; next = 0 says the same.
- `328235` `_NMSG_WRITE` ([program_end.cpp](../src/libcmt/program_end.cpp)): At `if (number == g_fatal_messages[i].number)`: for an unknown number it looks behind the table, as in the original.
- `328d85` `__strgtold12` ([text_to_float.cpp](../src/libcmt/text_to_float.cpp)): At `if (digits[k_max_read_digits - 2] >= 5)`: as in the original: not the digit that is dropped decides.
- `329249` `_fptostr` ([float_to_text.cpp](../src/libcmt/float_to_text.cpp)): As in the original: the text of an infinite number is rounded too, since nobody looks at is_number; "%.2f" makes 1.#J of 1#INF.

## other (11)

- the whole file ([heap_cache.cpp](../src/other/heap_cache.cpp)): A stack must be shorter than 0x1ffff, otherwise that is reported; it is kept in 16 bits all the same, as in the original.
- `32ae60` `report_failure` ([heap_failures.cpp](../src/other/heap_failures.cpp)): The argument of the exception is the beginning of the text itself, not its address, as in the original.
- `32af40` `c_spinlock::wait` ([heap_spinlock.cpp](../src/other/heap_spinlock.cpp)): False if a sleep takes `timeout` milliseconds; then the thread stays counted in `waiting`, as in the original.
- `32ba90` `c_new_pages::new_permanent` ([heap_new_pages.cpp](../src/other/heap_new_pages.cpp)): Returns 0 if `size` is not shorter than a page, or without memory; then the lock stays claimed, a mistake of the original.
- `32c020` `c_heap::multiple_delete` ([heap.cpp](../src/other/heap.cpp)): Without a shared table an address that is not in the heap ends in a read through a null pointer, unlike in delete_allocation, as in the original.
- `32c380` `c_heap::next_allocation` ([heap.cpp](../src/other/heap.cpp)): The heap is not `active` any more when the locks are to be claimed, so they are not, as in the original.
- `32c380` `c_heap::next_allocation` ([heap.cpp](../src/other/heap.cpp)): This tests the parameter, which hides the member: whether the heap is active is not looked at, as in the original.
- `32cb20` `c_heap::multiple_new` ([heap.cpp](../src/other/heap.cpp)): True if all were made. With `zero` they are filled with 0, but not if they are longer than maximum_size, as in the original.
- `32eaa0` `c_cache::delete_data_page` ([heap_cache.cpp](../src/other/heap_cache.cpp)): False if it was not allocated. A page that cannot be found is reported; the result is not set then, as in the original.
- `32ffd0` `c_sharelock::wake` ([heap_sharelock.cpp](../src/other/heap_sharelock.cpp)): False if that takes `timeout` milliseconds; then the thread stays counted in `waiting`, as in the original.
- `372bf0` `havok_create_default_filter` ([havok_default_filter.cpp](../src/other/havok_default_filter.cpp)): The first callback of the class: makes a default filter. Without memory it would write through a null pointer, as in the original.

## wmadec (26)

- the whole file ([output_fast.c](../src/wmadec/output_fast.c)): As in the original the oscillators of s_channel::fade are not moved along: if write_samples takes over in the middle of a window, it begins that window again.
- `387b41` `c_audio_file::read` ([audio_file.cpp](../src/wmadec/audio_file.cpp)): As in the original it returns 0 without giving back the lock, and does not notice if a synchronous read fails.
- `387b41` `c_audio_file::read` ([audio_file.cpp](../src/wmadec/audio_file.cpp)): At `HRESULT_FROM_WIN32(GetLastError());`: as in the original, which drops the result.
- `387cea` `asf_read` ([audio_file.cpp](../src/wmadec/audio_file.cpp)): At `memset(&stream, 0, sizeof(stream));`: once more, as in the original.
- `388463` `asf_seek` ([asf_stream.c](../src/wmadec/asf_stream.c)): As in the original the errors k_asf_failed and k_asf_bad_argument (1 and 2) look like times, and it divides by zero if the packets are shorter than a millisecond.
- `388777` `asf_feed_decoder` ([asf_stream.c](../src/wmadec/asf_stream.c)): At `if (stream->superframe_left == 0)`: again, as in the original.
- `388e8a` `asf_read_stream_properties` ([asf_header.c](../src/wmadec/asf_header.c)): As in the original a superframe size of 0, or no format at all, leads to a division by zero.
- `388e8a` `asf_read_stream_properties` ([asf_header.c](../src/wmadec/asf_header.c)): As in the original it takes the address of the second factor, not its value.
- `389181` `asf_read_protection` ([asf_header.c](../src/wmadec/asf_header.c)): As in the original nothing checks that the three fit into their places, and if the address is not there the last loop does not end.
- `389427` `asf_read_attributes` ([asf_header.c](../src/wmadec/asf_header.c)): Reads the list of names with values (extended content description); only the first such object counts. asf_close frees it. k_asf_no_memory, or k_asf_read_failed if a part is not there. Two things go wrong as in the original.
- `38985a` `asf_read_header` ([asf_header.c](../src/wmadec/asf_header.c)): As in the original an unknown object with a size of 0 is read again and again without end.
- `3899c3` `asf_read_packet_header` ([asf_packet.c](../src/wmadec/asf_packet.c)): For a packet with opaque data it only sets has_opaque_data. k_asf_failed for a form that is not supported, k_asf_read_failed if the packet is not there; as in the original not every read is checked. A field that is missing keeps the value of an earlier packet, also as in the original: so the padding of one packet can be taken off the next one.
- `389dcb` `asf_read_payload_header` ([asf_packet.c](../src/wmadec/asf_packet.c)): At `payload->payload_stream = data[0] & 3;`: as in the original only two of seven bits: streams from 4 on are not found.
- `389dcb` `asf_read_payload_header` ([asf_packet.c](../src/wmadec/asf_packet.c)): At `total = *(word *)(data + 1);`: as in the original a word, also where the length is only a byte.
- `38a0c5` `decoder_open` ([decoder.c](../src/wmadec/decoder.c)): E_OUTOFMEMORY, k_decoder_unsupported, or E_FAIL for all other errors, also for a lack of memory further down. `out` stays as it is then, and as in the original the memory is not given back.
- `38ae77` `decoder_set_up` ([decoder.c](../src/wmadec/decoder.c)): As in the original nothing checks the number of samples for 0 (see decoder_frame_samples), by which codec_set_up then divides.
- `38c0d5` `decoder_gain_factor` ([spectrum.c](../src/wmadec/spectrum.c)): The weight of an exponent: 10 ^ (x / 16), for -71 to 50. As in the original -72 reads one entry too far.
- `38c4c0` `drop_samples` ([output.c](../src/wmadec/output.c)): As in the original it moves half as much as it should: the caller gives the number of channels for `size`, but a sample has two bytes.
- `38caf0` `codec_set_up` ([codec_setup.c](../src/wmadec/codec_setup.c)): At `codec->write_samples = write_samples;`: is replaced below, as in the original.
- `38d3c3` `channel_save_overlap` ([output.c](../src/wmadec/output.c)): As in the original `rest` grows, so that this would not end.
- `38d3c3` `channel_save_overlap` ([output.c](../src/wmadec/output.c)): At `position++;`: not 16, as in the original; block_finish sets it anew anyway.
- `38ddff` `channel_write_samples_16` ([output_fast.c](../src/wmadec/output_fast.c)): As in the original that is 0 if fewer than 16 are wanted, which looks as if the block had no more samples.
- `38ea85` `stereo_write_samples_16` ([output_fast.c](../src/wmadec/output_fast.c)): As in the original two things would go wrong in that case: with less than 16 samples the loop would not end, because it counts down from 0, and there is no `emms` before the floating-point code of write_samples.
- `38fb92` `block_read_header` ([block_header.c](../src/wmadec/block_header.c)): As in the original, if the data of version 1 runs out in the middle of the exponents, the next call reads the first exponent once more, from bits that belong to the others.
- `3901ab` `channel_noise_levels` ([spectrum.c](../src/wmadec/spectrum.c)): The line of this block at which a band of the older one ends, at most `limit`. As in the original it returns the number of bands if there is no such band.
- `39091b` `channel_make_spectrum` ([spectrum.c](../src/wmadec/spectrum.c)): As in the original it divides by zero if no block with exponents came before; channel_read_spectrum checks that.

## xapilib (25)

- `2d0b60` `BuildUpdateFilePath` ([title_update.cpp](../src/xapilib/title_update.cpp)): If `path` is too short, returns FALSE with ERROR_INSUFFICIENT_BUFFER, and `size` says how many bytes are needed. As in the original, a path that fits only without its 0 is taken as well.
- `2d111e` `XapipLaunchNewImageInternal` ([launch.cpp](../src/xapilib/launch.cpp)): As in the original: `status` is looked at only afterwards, so without memory for the page this writes through a null pointer.
- `2d174f` `XapiMapLetterToDirectory` ([drive_letters.cpp](../src/xapilib/drive_letters.cpp)): At `directory->Length--;`: as in the original: this changes the caller's text.
- `2d1d3e` `GetLastError` ([errors.cpp](../src/xapilib/errors.cpp)): At `current_thread();`: its result is not used, as in the original.
- `2d21c6` `CreateThread` ([threads.cpp](../src/xapilib/threads.cpp)): Returns 0 on failure; but at a raised interrupt level, or in a thread without variables of its own, a failure leaves the result undefined, as in the original.
- `2d2a1d` `XapiLoadContentMetadataHeader` ([content.cpp](../src/xapilib/content.cpp)): As in the original: a header_size below k_first_read is not refused, and the length to read wraps around.
- `2d2afe` `XapiVerifyAndLoadOptionalSectionData` ([content.cpp](../src/xapilib/content.cpp)): As in the original: for a head longer than an s_content_header this reads past the record.
- `2d2ce1` `XInstallContentSignaturesWithFileName` ([content.cpp](../src/xapilib/content.cpp)): As in the original: if the old signature was checked, the file's position is behind the whole head already, so of a head longer than an s_content_header the wrong bytes are signed.
- `2d2ce1` `XInstallContentSignaturesWithFileName` ([content.cpp](../src/xapilib/content.cpp)): At `return FALSE;`: as in the original: the target stays open.
- `2d2f6d` `XLoadContentSignaturesWithFileName` ([content.cpp](../src/xapilib/content.cpp)): At `memset(content->options, 0, sizeof(DWORD));`: as in the original: only the first four bytes of each.
- `2d38f0` `RtlpGrowBlockInPlace` ([heap_blocks.cpp](../src/xapilib/heap_blocks.cpp)): At `heap->total_free += free_units;`: as in the original: RtlpInsertFreeBlock has counted them already.
- `2d426c` `RtlCreateHeap` ([heap_create.cpp](../src/xapilib/heap_create.cpp)): At `return 0;`: as in the original: the heap's own memory is not given back.
- `2d4690` `RtlAllocateHeap` ([heap_blocks.cpp](../src/xapilib/heap_blocks.cpp)): As in the original: a size less than 32 bytes below 4 GB is not refused, and the sum wraps around.
- `2d592c` `XapiSelectCachePartition` ([utility_drive.cpp](../src/xapilib/utility_drive.cpp)): At `found = HalDiskCachePartitionCount - 1;`: the entry that makes room; as in the original not limited to k_cache_partitions.
- `2d5d0a` `XMountSecondaryUtilityDrive` ([utility_drive.cpp](../src/xapilib/utility_drive.cpp)): At `last = count - 1;`: as in the original: before the count is limited.
- `2d65a7` `XapipCalculateSaveGameSignatureBegin` ([signatures.cpp](../src/xapilib/signatures.cpp)): At `SetLastError(ERROR_ACCESS_DENIED);`: as in the original: the context is not freed.
- `2d65a7` `XapipCalculateSaveGameSignatureBegin` ([signatures.cpp](../src/xapilib/signatures.cpp)): At `if (i >= sizeof(certificate->alternate_title_ids))`: as in the original: 64, the bytes, not 16, so this is never true: with 16 titles in the list, any other title gets a key behind the end of the table.
- `2d680c` `XapiNukeDirectoryFromHandle` ([file_names.cpp](../src/xapilib/file_names.cpp)): As in the original the attributes are not its own but those of the last file in it, or what stood in the buffer before if it was empty.
- `2d680c` `XapiNukeDirectoryFromHandle` ([file_names.cpp](../src/xapilib/file_names.cpp)): At `XapiNukeDirectoryFromHandle(file, buffer);`: as in the original: a failure in there is not noticed.
- `2d6c04` `XapiFormatFATVolumeEx` ([disk.cpp](../src/xapilib/disk.cpp)): At `block[2] = (UCHAR)(cluster_size >> sector_shift);`: sectors in a cluster; as in the original one byte: 256 sectors become 0.
- `3303f9` `XapiGetLocalizedMetadataValue` ([find_content.cpp](../src/xapilib/find_content.cpp)): As in the original: FALSE also if "[Default]" had a value and only the language's section did not.
- `3303f9` `XapiGetLocalizedMetadataValue` ([find_content.cpp](../src/xapilib/find_content.cpp)): At `if (language != 0 && language <= 19)`: as in the original: the table has only nine.
- `330a4a` `XapiValidateAndSkipUnicodeSignature` ([saved_games.cpp](../src/xapilib/saved_games.cpp)): Meant to return FALSE if it is missing; but any two bytes that can be read are accepted, as in the original.
- `330a92` `XapiFindValueInMetaFile` ([saved_games.cpp](../src/xapilib/saved_games.cpp)): As in the original, no 0 is put behind what was read, so the search can run into what stood in the buffer before; and lines that are in the buffer when the file has ended are not searched if a line was skipped in front of them.
- `330df2` `XCreateSaveGame` ([saved_games.cpp](../src/xapilib/saved_games.cpp)): At `RemoveDirectoryA(path);`: as in the original: the file is still in the folder, which should be empty for this.

## xnet (1)

- `3d9596` `c_stack::same_name_first_half` ([address.cpp](../src/xnet/address.cpp)): Compares the first halves of two names in UTF-8 without regard to case; a mistake of the original, see below.

## xonline (125)

- the whole file ([kerberos_requests.cpp](../src/xonline/kerberos_requests.cpp)): As in the original that can be KRB_ERR_GENERIC, which is above 0: the callers look only for results below 0 and take it for a success.
- the whole file ([friends_files.cpp](../src/xonline/friends_files.cpp)): As in the original the functions here do not know that and close it once more; only friends_file_close and blocked_file_close forget the file in any case.
- the whole file ([teams_requests.cpp](../src/xonline/teams_requests.cpp)): As in the original, a start that fails after the service task was made frees only the body and not the task, though nobody else has its address.
- the whole file ([kerberos_read.cpp](../src/xonline/kerberos_read.cpp)): Lengths may be open, and strings may come in parts. A list or a member with a tag of its own has a function for each use, as in the original.
- the whole file ([kerberos_write.cpp](../src/xonline/kerberos_write.cpp)): Tag 0 as an argument means the tag of the type itself; APPLICATION(..) and CONTEXT(..) have the numbers of RFC 4120. A list or a member with a tag of its own has a function for each use, as in the original.
- the whole file ([asn1_read.cpp](../src/xonline/asn1_read.cpp)): Four bits below them can get lost without an error, as in the original.
- `3a0a96` `c_client::client_flush_files` ([client.cpp](../src/xonline/client.cpp)): At `task_close((void *)content_task->has_record);`: as in the original, which takes this truth value for a task.
- `3a0bfa` `c_client::client_stop` ([client.cpp](../src/xonline/client.cpp)): As in the original, without a heap `settings` is still 0 here and not -1, and 0 is closed as if it were a disk.
- `3a0d36` `XOnlineCleanup` ([client.cpp](../src/xonline/client.cpp)): As in the original every call, not only the last one, takes the pointer to the client out of `events`, though a client with open calls still uses it there.
- `3a1512` `c_client::server_lookup_cancel` ([ticket_request.cpp](../src/xonline/ticket_request.cpp)): Another task that waits for the same look-up is not told, as in the original: it gets no result until somebody asks for the server again.
- `3a1ad1` `c_client::ticket_request_start` ([ticket_request.cpp](../src/xonline/ticket_request.cpp)): Fails with k_online_no_memory, or if the look-up of the server cannot begin; in the second case the new ticket stays in the heap, as in the original.
- `3a23e4` `c_client::console_ticket_continue` ([console_ticket.cpp](../src/xonline/console_ticket.cpp)): Without it the file is searched as well, but a ticket from it is only kept as `old_ticket` if it is past half of its life; a newer one is thrown away, as in the original.
- `3a2a72` `c_client::console_ticket_start` ([console_ticket.cpp](../src/xonline/console_ticket.cpp)): At `task->state = k_ticket_requests;`: replaced below, as in the original.
- `3a2c1d` `c_client::services_ticket_continue` ([services_ticket.cpp](../src/xonline/services_ticket.cpp)): Without it the file is searched as well, but a ticket from it only stands in if the task fails and the logon need not have new tickets (old_ticket), and only one past half of its life is kept for that, as in the original.
- `3a2c1d` `c_client::services_ticket_continue` ([services_ticket.cpp](../src/xonline/services_ticket.cpp)): As in the original `now` is set only if k_ticket_search_file ran in the same call; after a wait the age below is measured with what is on the stack.
- `3a346d` `c_client::services_ticket_start` ([services_ticket.cpp](../src/xonline/services_ticket.cpp)): Fails with k_online_no_memory only (then the tickets made so far stay in the heap, as in the original); what goes wrong in the first step comes from services_ticket_continue.
- `3a3a80` `c_client::logon_continue` ([logon.cpp](../src/xonline/logon.cpp)): As in the original the size of the answer, in i, is not looked at.
- `3a4fd5` `c_client::logon_start` ([logon_start.cpp](../src/xonline/logon_start.cpp)): Fails with k_online_no_cable, k_online_busy if there is a logon already, k_online_bad_guest if a guest is there without the user of the same account, or k_online_no_memory; the task is freed then, and *out is 0. As in the original its socket and logon_event stay open, if it had come so far.
- `3a55d3` `c_client::logon_change_start` ([logon_start.cpp](../src/xonline/logon_start.cpp)): The task is freed then, and *out is 0; but as in the original its socket stays open and user_list still points into it, if it had come so far.
- `3a5d58` `c_peer_pool::add_free` ([presence_peers.cpp](../src/xonline/presence_peers.cpp)): Puts a peer in front of the free list. If that is empty the peer's `next` is not cleared, as in the original: after all 1000 were in use it can still point at one that is.
- `3a5ef0` `c_peer_list::fill_slot` ([presence_peers.cpp](../src/xonline/presence_peers.cpp)): As in the original a peer that was used before is not cleared: until news come, it shows the state and the game of the player that it stood for, and that player's data even until news bring others.
- `3a5fa9` `c_peer_list::join_group` ([presence_peers.cpp](../src/xonline/presence_peers.cpp)): Counts a peer, and an invitation from that player, in the group of the game, with a new group if there is none; who is in no game goes into no_group. If the group of the game exists already the slot does not learn which group it is, as in the original.
- `3a60ea` `c_peer_list::leave_group` ([presence_small.cpp](../src/xonline/presence_small.cpp)): A group without peers has no session and is free again; as in the original the invitation of the last peer stays counted, also for the next game that gets the group.
- `3a64d4` `c_peer_list::update_peer` ([presence_list.cpp](../src/xonline/presence_list.cpp)): As in the original the mark of the invitation goes before leave_group looks at it, so the old group keeps it in `inviting`; and who begins a game is not counted out of no_group.
- `3a66cc` `c_client::presence_invite_details` ([presence_list.cpp](../src/xonline/presence_list.cpp)): As in the original that never happens: the task has not finished yet when this is called, and messages_get_attribute gives k_online_busy, see messages_details_arrived.
- `3a69a3` `c_client::presence_submit` ([presence_list.cpp](../src/xonline/presence_list.cpp)): With no names the server only stops watching, and the peers stay in the list. If that had to wait, submit_waiting is not cleared, and presence_step asks the server for it again and again: a mistake of the original.
- `3a6ba5` `c_client::presence_get_latest` ([presence_list.cpp](../src/xonline/presence_list.cpp)): As in the original neither presence_submit nor the news ask for that, so that peers of this number behind others can be missing.
- `3a6dcf` `c_peer_list::apply_message` ([presence_list.cpp](../src/xonline/presence_list.cpp)): As in the original a message that changes nothing also clears `changed` if an earlier one has set it.
- `3a7136` `c_client::message_request_new` ([message_requests.cpp](../src/xonline/message_requests.cpp)): As in the original the message goes first, though the task still points to it: message_request_close writes into it once more.
- `3a81ad` `c_client::teams_answer_recruit` ([message_requests.cpp](../src/xonline/message_requests.cpp)): After "no" or "never" what is known about the user's teams counts as out of date; as in the original not after a "yes", which adds a team.
- `3a85d4` `c_client::messages_get_attribute` ([message_draft.cpp](../src/xonline/message_draft.cpp)): As in the original it is not reported if a text does not fit: its front is written, without a zero, and the result is 0 with `*value_size` 0.
- `3a88e3` `c_client::messages_draft_new` ([message_draft.cpp](../src/xonline/message_draft.cpp)): At `memory_free(draft, k_friends_body_tag);`: as in the original: another tag than the one it was allocated with.
- `3a8a17` `c_client::messages_draft_set` ([message_draft.cpp](../src/xonline/message_draft.cpp)): As in the original the 4 KB are only looked at when the memory grows, and some things are not checked at all: whether there are more attributes than announced, whether the size of a value fits into a word, and whether a path fits into its field (it is cut there and has no zero).
- `3a8a17` `c_client::messages_draft_set` ([message_draft.cpp](../src/xonline/message_draft.cpp)): As in the original `size` is given as the room, though the word in front is part of it.
- `3a8cfa` `c_client::messages_draft_get` ([message_draft.cpp](../src/xonline/message_draft.cpp)): As in the original this works only until the file is stored: then it is not among the uploads any more, and `source` and `length` are not set.
- `3a94b5` `c_client::messages_send_step` ([message_tasks.cpp](../src/xonline/message_tasks.cpp)): The place is computed as for a request of messages_send in both cases; in the requests to other services, which are built differently, it is the wrong one: a mistake of the original.
- `3a9c9f` `c_client::messages_details_arrived` ([message_list.cpp](../src/xonline/message_list.cpp)): If the library has asked by itself the listeners are told, and the title gets a notice. As in the original two things do not work.
- `3aa003` `c_client::messages_add` ([message_list.cpp](../src/xonline/message_list.cpp)): As in the original details_count is not lowered for a message that leaves the list while its details are still wanted.
- `3aa003` `c_client::messages_add` ([message_list.cpp](../src/xonline/message_list.cpp)): At `memcpy(entry, entry + 1, left * sizeof(s_message));`: the two overlap, as in the original.
- `3aa282` `c_client::messages_enumerate` ([message_server.cpp](../src/xonline/message_server.cpp)): At `memcpy(message, message + 1, left * sizeof(s_message));`: the two overlap, as in the original.
- `3aaa12` `c_client::messages_list_step` ([message_server.cpp](../src/xonline/message_server.cpp)): At `word *count = &reply->count;`: as in the original it is not compared with k_most_messages, the size of the two lists.
- `3ab2b5` `c_client::messages_step` ([message_server.cpp](../src/xonline/message_server.cpp)): At `if (index < list->new_count)`: as in the original: index is compared, not k.
- `3ac2d0` `c_client::storage_upload_end_cabinet` ([storage_upload.cpp](../src/xonline/storage_upload.cpp)): At `dword count = k_signature_offset - sizeof(s_cabinet);`: nothing reads this value, as in the original.
- `3ac7cb` `c_client::storage_upload_step` ([storage_upload.cpp](../src/xonline/storage_upload.cpp)): At `HRESULT result;`: not set if the task is over, as in the original: the executable takes the address of the task, no error.
- `3aca10` `c_client::storage_upload_folder_start` ([storage_upload.cpp](../src/xonline/storage_upload.cpp)): `time` goes to the server with the name. k_online_no_user or k_online_no_such_user without a user, E_OUTOFMEMORY, k_storage_bad_text if the name cannot be converted, or the error of a step; then nothing runs. If the teams of the user are not known the start fails with k_online_teams_unknown, though the task that asks for them has been made: it is not ended, as in the original.
- `3aca10` `c_client::storage_upload_folder_start` ([storage_upload.cpp](../src/xonline/storage_upload.cpp)): At `if (user >= k_most_users)`: too late, as in the original: the user is read above.
- `3acd01` `c_client::storage_upload_memory_start` ([storage_memory.cpp](../src/xonline/storage_memory.cpp)): The title must keep the block until the task is over. k_storage_bad_text if the name cannot be converted, E_FAIL if there can be no signature, or the error of a step. Whether there is memory for the task is not checked, as in the original.
- `3ad1b1` `c_client::storage_upload_start_cabinet` ([storage_upload.cpp](../src/xonline/storage_upload.cpp)): As in the original, if the entry cannot be written the file is closed here and by storage_upload_clean_up once more.
- `3ad491` `c_client::storage_upload_next_file` ([storage_upload.cpp](../src/xonline/storage_upload.cpp)): As in the original, if the entry or the first read fails the file is closed here and by storage_upload_clean_up once more.
- `3ad6ed` `c_client::arbitration_group_size` ([arbitration.cpp](../src/xonline/arbitration.cpp)): As in the original arbitration_put_group does not agree with this: it writes each group, and of the length of the text only the low byte counts for it.
- `3adf1f` `c_client::arbitration_report_start` ([arbitration.cpp](../src/xonline/arbitration.cpp)): The list stands in front of the groups, but does not count for the datagram, as in the original: that has the list all the same, and lacks as many bytes at its end.
- `3af833` `c_client::teams_ask_step` ([teams_info.cpp](../src/xonline/teams_info.cpp)): Run: asks for the teams of one user after the other. Then it adds them to the request that waits for them, if there is one, and writes the head of that request again for the new length; as in the original nobody hears of it if the head does not fit into the buffer any more.
- `3af833` `c_client::teams_ask_step` ([teams_info.cpp](../src/xonline/teams_info.cpp)): At `if (reply->type != k_teams_for_request_reply || reply->user > 4)`: 4 is one too many, as in the original.
- `3aff8b` `c_client::query_start` ([query.cpp](../src/xonline/query.cpp)): E_OUTOFMEMORY without memory for the task; for the body and the answer that is not checked, as in the original.
- `3b0272` `online_launch_image` ([title_launch.cpp](../src/xonline/title_launch.cpp)): At `if (EXECUTABLE->certificate->domain == k_domain_gsrv)`: as in the original: without effect, both are 0 already.
- `3b0a87` `c_client::accounts_list` ([accounts.cpp](../src/xonline/accounts.cpp)): Memory_unit_read_header returns an error of Win32, a positive number, so a failure passes this test as in the original; accounts_unseal, which accounts_add calls first, is what keeps such data out.
- `3b148c` `c_client::package_start_over` ([package.cpp](../src/xonline/package.cpp)): As in the original its handle replaces that of a file that state 5 has opened, which nobody closes then.
- `3b1657` `c_client::package_answered` ([package.cpp](../src/xonline/package.cpp)): Or a plain one has not changed: nothing to install 206  the rest comes, as asked for 416  there is no rest: all was there already else the next server is tried As in the original, if a plain one has not changed its file is closed here, but the handle stays, so package_clean_up closes it once more.
- `3b17a5` `c_client::package_wait_signature` ([package.cpp](../src/xonline/package.cpp)): As in the original an answer that is not one good result, but is no error of the request, leaves the state as it is: a bad signature is no failure here, but the installation does not go on.
- `3b17f6` `c_client::package_unpack` ([package.cpp](../src/xonline/package.cpp)): As in the original a block that is not packed goes to the front of `output` and overwrites them, and their number is added all the same.
- `3b17f6` `c_client::package_unpack` ([package.cpp](../src/xonline/package.cpp)): At `length = 0x200;`: as in the original: more than path has.
- `3b1f84` `c_client::package_clean_up` ([package.cpp](../src/xonline/package.cpp)): As in the original the folder task is cleared without its clean-up: if a folder is just being deleted, the search in it stays open.
- `3b3c57` `c_title_names::drop_name` ([title_names.cpp](../src/xonline/title_names.cpp)): E_UNEXPECTED if there are no entries. As in the original the search begins one place behind the last entry.
- `3b3dfc` `c_title_names::store_name` ([title_names.cpp](../src/xonline/title_names.cpp)): 1 if there is no such entry, else 0. If the room for names is full, one entry goes first; whether the name fits then is not checked, as in the original: an entry without a name gives no room.
- `3b3f83` `c_title_names::run_names_task` ([title_names.cpp](../src/xonline/title_names.cpp)): As in the original an answer without data or with another status than k_http_ok leads nowhere: the state stays k_title_names_wait_answer, and each further call finds the same answer.
- `3b4c15` `c_client::friends_send_message` ([friends_requests.cpp](../src/xonline/friends_requests.cpp)): Without memory for the entry of the list, or without a task, it is not freed, as in the original; without a task the result is even a success code.
- `3b5834` `c_client::friends_shut_down` ([friends_lists.cpp](../src/xonline/friends_lists.cpp)): As in the original the notes of blocked users that are not in the file yet (s_player.changes) are lost without being freed.
- `3b5bd8` `c_client::blocked_block_user` ([blocked_users.cpp](../src/xonline/blocked_users.cpp)): The change stays noted even if the message cannot be sent. k_friends_not_started without that task, k_friends_own_name if `who` is the player, else an error of memory or of the sending. If there is no memory for the note the message is not freed, as in the original.
- `3b5e30` `c_client::blocked_get_run` ([blocked_users.cpp](../src/xonline/blocked_users.cpp)): If changes are noted it first lets the other task bring them into the file; as in the original it only looks whether the first player has any.
- `3b661a` `c_client::friends_player_task_end` ([friends_player_task.cpp](../src/xonline/friends_player_task.cpp)): As in the original it goes by the place that the player had: if the users have changed since, it frees the list of the one who has the place now.
- `3b71e4` `c_client::friends_answer_invitation` ([friends_answers.cpp](../src/xonline/friends_answers.cpp)): After a yes the user's own invitations are forgotten, and if the friend plays another title (or this is the test title) the invitation is kept in a file for that title. If the file cannot be written the answer is not sent; its message is not freed then, as in the original.
- `3b7b95` `c_client::friends_take_news` ([friends_player_task.cpp](../src/xonline/friends_player_task.cpp)): A state with too much data is passed over. That the user is one of the four is not checked, as in the original.
- `3b839a` `c_client::friends_lists_start` ([friends_start.cpp](../src/xonline/friends_start.cpp)): E_OUTOFMEMORY without memory: `*out` is 0 then, and the task is cleaned up but not freed, as in the original; the lists that were made stay until friends_shut_down.
- `3b8568` `c_client::friends_change_players` ([friends_start.cpp](../src/xonline/friends_start.cpp)): As in the original the notes of blocked users of those who are gone (s_player.changes) are not freed.
- `3b8e55` `c_client::feedback_make_task` ([feedback.cpp](../src/xonline/feedback.cpp)): If only that for the message is missing the task is freed, but `*out` still points at it, and feedback_send closes it once more: a mistake of the original.
- `3b9105` `c_client::web_request_wait_delay` ([web_request.cpp](../src/xonline/web_request.cpp)): Step 1, for both kinds of requests (the numbers of the states are the same so far): waits the time that the limits demand, then connects. If that cannot begin the error is only returned, and the state goes on as in the original.
- `3b958e` `c_client::web_download_received` ([web_download.cpp](../src/xonline/web_download.cpp)): At `request->state = k_download_done;`: as in the original: not k_download_end, so that only the clean-up closes the connection.
- `3b9d63` `c_client::web_request_get_results` ([web_request.cpp](../src/xonline/web_request.cpp)): At `task_no_op((long)request);`: does nothing, as in the original.
- `3ba1c7` `c_client::web_request_part_received` ([web_request.cpp](../src/xonline/web_request.cpp)): As in the original it is `done`, which counts from the first part on, that is compared with the size of the buffer: after the first part each piece that arrives is handed over at once, however small it is.
- `3ba54a` `c_client::web_request_send` ([web_request.cpp](../src/xonline/web_request.cpp)): At `heap_free(0);`: as in the original: the request is lost.
- `3ba817` `c_client::stats_read_get_result` ([stats_results.cpp](../src/xonline/stats_results.cpp)): By the bytes in the answer, not by the characters, as in the original: may come out larger than texts_size, and then the checks above let every further text pass.
- `3bb26c` `c_client::stats_step` ([stats_tasks.cpp](../src/xonline/stats_tasks.cpp)): As in the original, if the request cannot be started only this call returns the error; each further one returns k_online_done. task->result, which stats_write_get_result gives to the title, is that of the request alone: it does not have the errors that are found in the answer here.
- `3bb9e2` `c_notices::add` ([player_events.cpp](../src/xonline/player_events.cpp)): As in the original events_add_notice gives the flags of a message here, though these have their places already: a text becomes a file then.
- `3bbacf` `c_events::events_change_players` ([player_events.cpp](../src/xonline/player_events.cpp)): As in the original the copy keeps the number of the old place, by which read_counters asks the network library. A new player, or an empty place, starts as if nothing had been seen; the notices of the one before stay in the ring, as in the original.
- `3bf115` `c_cache::count_blocks` ([cache_tasks.cpp](../src/xonline/cache_tasks.cpp)): How many blocks hold so many bytes of content. As in the original one block too few if a single byte is left over.
- `3bf475` `c_cache::check_signatures` ([cache_file.cpp](../src/xonline/cache_file.cpp)): As in the original it leaves out the last block of each read, so data that take only one block are not checked at all.
- `3c007a` `c_cache::pack_data` ([cache_file.cpp](../src/xonline/cache_file.cpp)): As in the original the zeros are counted without the signatures between the blocks: a few bytes in front of the last mark can keep what they had.
- `3c0596` `c_client::cache_save_and_close` ([cache_tasks.cpp](../src/xonline/cache_tasks.cpp)): As in the original the callers in friends_files.cpp do not know that: after such an error they close it once more.
- `3c0a56` `c_cache_task::run_open` ([cache_tasks.cpp](../src/xonline/cache_tasks.cpp)): After an error of the disk the file is closed and the cache freed, though the caller still has its address and mostly closes it again, as in the original.
- `3c0af3` `c_cache_task::run_store` ([cache_tasks.cpp](../src/xonline/cache_tasks.cpp)): As in the original one that comes while a part is written is returned but does not end it: the file counts as in use until the task is closed or cache_save_and_close comes.
- `3c1756` `c_client::web_request_end_call` ([web_request_frame.cpp](../src/xonline/web_request_frame.cpp)): At `GetTickCount();`: the result is not used, as in the original.
- `3c17e0` `c_client::web_url_read_address` ([web_request_head.cpp](../src/xonline/web_request_head.cpp)): As in the original two texts that are not complete pass, too: a number that is missing in front of a point counts as 0, and a colon without a port gives 3074.
- `3c18d4` `c_client::web_request_read_line` ([web_request_head.cpp](../src/xonline/web_request_head.cpp)): As in the original: the flags are taken only if there is a bit above the low five, which means nothing here.
- `3c2c49` `kerberos_add_versions` ([kerberos_requests.cpp](../src/xonline/kerberos_requests.cpp)): Adds the versions of library and title as a text with a zero, with a digest in front (HMAC with SHA-1). If the text did not fit, the -1 of write_versions would become 0 here, and the test below would not notice it; as in the original.
- `3c36e6` `c_client::service_decode_reply` ([kerberos_requests.cpp](../src/xonline/kerberos_requests.cpp)): As in the original the error of kerberos_decrypt is compared with one that it never returns.
- `3c3852` `kerberos_decrypt_and_decode` ([kerberos_requests.cpp](../src/xonline/kerberos_requests.cpp)): As in the original `type` is compared with that of a whole answer, which no caller gives, so that k_use_first_reply is never used; RFC 4757 has k_use_reply for both answers.
- `3c3d33` `c_client::ticket_encode_request` ([kerberos_requests.cpp](../src/xonline/kerberos_requests.cpp)): As in the original the versions are signed before the nonce is chosen, so always with 0, and at most eight requests find room for their nonces; that is not checked.
- `3c4ad8` `c_client::services_ticket_encode_request` ([kerberos_requests.cpp](../src/xonline/kerberos_requests.cpp)): The renewal is filled in, but without k_body_has_renewal it is not sent; as in the original.
- `3c52c1` `c_client::gateway_skip_prefix` ([gateway_text.cpp](../src/xonline/gateway_text.cpp)): As in the original the colon is not needed: a name that only begins with the letters of a prefix loses them, too.
- `3c6b6f` `online_storage_get_folder_time` ([storage_download.cpp](../src/xonline/storage_download.cpp)): As in the original a path of 256 characters is let through, one more than `copy` can hold with its zero.
- `3c6c13` `c_client::storage_download` ([storage_download.cpp](../src/xonline/storage_download.cpp)): As in the original three cases are not covered: without memory the end still reads task->file_request, at an address near 0; an error after package_init frees the task without package_clean_up, so that install_count stays one too high; and a folder of 511 characters without a backslash at its end gets its zero one byte behind `path`.
- `3c6c13` `c_client::storage_download` ([storage_download.cpp](../src/xonline/storage_download.cpp)): As in the original only what is left, though storage_file_request_run takes the size of the name off once more.
- `3c6c13` `c_client::storage_download` ([storage_download.cpp](../src/xonline/storage_download.cpp)): At `if (task->file_request != 0)`: a look-up that was started before this is set is not ended, as in the original.
- `3c75b1` `c_client::storage_get_folder` ([storage_names.cpp](../src/xonline/storage_names.cpp)): As in the original a length equal to the room counts as fitting: the name is then left out and the zero stands one byte behind the room.
- `3c75b1` `c_client::storage_get_folder` ([storage_names.cpp](../src/xonline/storage_names.cpp)): At `if (facility > 0 && facility <= k_facility_user)`: the same question once more, as in the original.
- `3c7640` `online_storage_remove_oldest` ([storage_names.cpp](../src/xonline/storage_names.cpp)): If a folder cannot be removed the result is 1, too: the error is overwritten, as in the original.
- `3c77a3` `c_client::storage_file_request_run` ([storage_names.cpp](../src/xonline/storage_names.cpp)): Any failure ends the request; k_e_buffer_too_small if head, name and teams are more than its buffer, which is noticed only after they have been written there, as in the original.
- `3c7b28` `c_client::storage_block_start` ([storage_names.cpp](../src/xonline/storage_names.cpp)): As in the original the teams that are known at once may take all of `space`, though they are written behind the name.
- `3c7d1d` `online_content_get_folder` ([content_folders.cpp](../src/xonline/content_folders.cpp)): If there is too little the result is k_e_buffer_too_small and *size the length; as in the original it is one more then for the places 0, 1, 2, 4 and 5.
- `3c8296` `c_client::package_read_server_list` ([content_folders.cpp](../src/xonline/content_folders.cpp)): Only the first 16 links count, and as in the original the number in the answer itself is lowered to that.
- `3c85d2` `c_client::storage_lookup_run` ([storage_lookup.cpp](../src/xonline/storage_lookup.cpp)): As in the original too much is copied: it runs over task->name up to its end, so that the search for old records below has no proper name.
- `3c85d2` `c_client::storage_lookup_run` ([storage_lookup.cpp](../src/xonline/storage_lookup.cpp)): At `task->state = k_lookup_failed;`: without effect, as in the original: the next line sets another one.
- `3c85d2` `c_client::storage_lookup_run` ([storage_lookup.cpp](../src/xonline/storage_lookup.cpp)): The record that was found is in `best`; this looks at the one of the search before, as in the original.
- `3c8ab3` `c_client::storage_lookup_start` ([storage_lookup.cpp](../src/xonline/storage_lookup.cpp)): E_OUTOFMEMORY if there is none; if only the request fails, a task that is not pooled is not freed, as in the original.
- `3c8c26` `c_client::folder_make_step` ([folder_tasks.cpp](../src/xonline/folder_tasks.cpp)): As in the original never true: result is 0 here.
- `3c8d6f` `c_client::folder_delete_step` ([folder_tasks.cpp](../src/xonline/folder_tasks.cpp)): As in the original a kept name would hold the task up for ever: the folder around it never becomes empty and is looked through again and again.
- `3c9532` `c_client::folder_walk_stop_search` ([folder_tasks.cpp](../src/xonline/folder_tasks.cpp)): As in the original that in the present folder is left out: it stays open when a walk is given up in the middle.
- `3c95f7` `c_client::folder_walk_init` ([folder_tasks.cpp](../src/xonline/folder_tasks.cpp)): As in the original two limits are not checked: a tree may not have more than 128 levels (k_most_depth), and if a path with the name of a folder is only one byte shorter than the room, the zero behind its backslash goes one byte too far.
- `3ca529` `asn1_text_to_time` ([asn1_time.cpp](../src/xonline/asn1_time.cpp)): As in the original two digits are passed over even if only one is there at the end of the text, and the reading goes on behind its zero.
- `3ca7de` `asn1_encoder_reserve` ([asn1_coder.cpp](../src/xonline/asn1_coder.cpp)): As in the original a buffer of the tagged rules grows by 256 bytes at most, and the result is 1 even if more were asked for.
- `3cc105` `lzx_unpack_blocks` ([lzx.cpp](../src/xonline/lzx.cpp)): As in the original a damaged code is not seen here: nobody looks at the results of lzx_read_low_code and lzx_read_codes, and lzx_read_lengths does not look at that of lzx_make_table.
- `3cc105` `lzx_unpack_blocks` ([lzx.cpp](../src/xonline/lzx.cpp)): At `if (part == 0)`: never, as in the original: both are above 0 here.
- `3cc493` `lzx_read_distances` ([lzx.cpp](../src/xonline/lzx.cpp)): False if no more than 4 bytes are left; as in the original it does not look whether all 12 are there.
- `3cccca` `lzx_make_table` ([lzx.cpp](../src/xonline/lzx.cpp)): At `if (i != k_all_codes)`: always so, as in the original.
- `3ccec2` `lzx_make_low_table` ([lzx.cpp](../src/xonline/lzx.cpp)): False if the lengths fit no code; as in the original not if all are 0, and the table is all 0 then.

## xonlines (7)

- `36c538` `signature_file_reset` ([signature_file.cpp](../src/xonlines/signature_file.cpp)): A signature file that is still open is emptied and closed. The information of the title is not freed, as in the original.
- `36c733` `signature_file_remove_signature` ([signature_file.cpp](../src/xonlines/signature_file.cpp)): Takes a signature out again and shortens its table to the last entry that is in use, but, as in the original, never below one.
- `36c793` `signature_file_compare_files` ([signature_file.cpp](../src/xonlines/signature_file.cpp)): As in the original it compares up to the length of the longer name, so it may read what stands behind the shorter one.
- `36c8af` `XcsRegisterSignatureWithData` ([signature_file.cpp](../src/xonlines/signature_file.cpp)): If something fails the signature and the part are taken out again; the memory of a part that was in its table is lost, as in the original.
- `36c8af` `XcsRegisterSignatureWithData` ([signature_file.cpp](../src/xonlines/signature_file.cpp)): At `size = file->size - offset;`: as in the original: an `offset` behind the end is not noticed then.
- `36cdc2` `signature_file_write_section` ([signature_file.cpp](../src/xonlines/signature_file.cpp)): At `memset(&g_signature_file_head.sections[2], 0, sizeof(s_head_signature));`: too much, as in the original: runs over the end of the head.
- `36cef2` `XcsWriteSignatureFile` ([signature_file.cpp](../src/xonlines/signature_file.cpp)): If it fails before the writing, because the entries of the files take more than 64 KB or without memory, the file stays open; if the writing fails it is left empty. The memory for the second section is not freed, as in the original. Also as in the original: there must be at least one signature without a number of its own or one hash made here; otherwise g_signature_file_first_hash is still k_no_index, and the first loop runs far behind the table.

## xpp (3)

- `40d9b3` `ohci_cancel_queued_requests` ([ohci_requests.cpp](../src/xpp/ohci_requests.cpp)): Has no value if no request is kept, so *end gets a random one: a mistake of the original.
- `40e1cd` `usb_hub_halt_cleared` ([usb_hub.cpp](../src/xpp/usb_hub.cpp)): A request for a status has failed: sends it again; the fourth error in a row resets the hub. usb_hub_change_cleared uses it as well, for a request without data and buffer. The length does not fit there: a mistake of the original.
- `40f5ef` `ohci_finish_flushed` ([ohci_interrupt.cpp](../src/xpp/ohci_interrupt.cpp)): The list is linked by `close.link`, but the original goes on with `queued`, a field that these requests do not have. A mistake: after the first request it follows whatever stands there.

## xvoice (63)

- the whole file ([vector_sum_products.asm](../src/xvoice/vector_sum_products.asm)): A count of 0 gives 0, except in sum_products_float, sum_products_short and sum_products_short_scaled: where `a` does not stand at a multiple of 16 (float) or 8, these multiply elements even then, as in the original.  Hand-written assembly: sums run ahead by one turn of the loop (the products of the last turn are added while the next ones are loaded), ebp serves as loop counter where the general registers do not suffice and waits in an MMX register or below the stack pointer meanwhile, epilogues are written out at every end, MASM's own long filler stands in front of the loops.
- the whole file ([fft_order.asm](../src/xvoice/fft_order.asm)): A count of 0 is not allowed for copy_order_: it copies two elements even then, as in the original.  Hand-written assembly: the same register plan and the same table walk in all thirteen, scaled indexes as they stand in the table, MASM's own long filler in front of the loops.
- the whole file ([fft_multiply.asm](../src/xvoice/fft_multiply.asm)): Fewer than 516 elements plainly, more with prefetch; these go around the cache if the end of dest stands at a multiple of 16 and dest is not b (whether it is a is not asked, as in the original).
- the whole file ([vector_sum_products.asm](../src/xvoice/vector_sum_products.asm)): Right down to an ecx of -14: -15 changes the sign, since 8000h is negative, and less gives 0, as in the original.
- the whole file ([fft_short_complex.asm](../src/xvoice/fft_short_complex.asm)): Bytes up to the next page of the source; the lowest three bits of its address are left out, as in the original.
- `333884` `c_chat_mode::set_max_streams` ([chat_mode.cpp](../src/xvoice/chat_mode.cpp)): As in the original the number is not checked: `work` has room for k_usual_streams of them, and is overrun if more than these have a packet at the same time.
- `333b72` `c_chat_mode::run_work` ([chat_mode.cpp](../src/xvoice/chat_mode.cpp)): As in the original a single entry that is left is not done without `all`, so the timer only comes again until the next frame does it.
- `3343ec` `c_mail_mode::queue_recording_end` ([mail_mode.cpp](../src/xvoice/mail_mode.cpp)): As in the original it is lost if the queue is full, that is if the title has not called DoWork for 160 ms: the mail is not finished then, and the title does not hear of it.
- `334531` `c_mail_mode::remove_talker` ([mail_mode.cpp](../src/xvoice/mail_mode.cpp)): As in the original mail_state is cleared before queue_stop looks at it: the title hears that the mail was stopped, but it is not finished, and its header still has the size 0.
- `3348f9` `c_microphone_input::process_loopback_frame` ([microphone_input.cpp](../src/xvoice/microphone_input.cpp)): The test for an encoder comes too late, as in the original: detect_voice has used it already.
- `3349ac` `c_microphone_input::close_encoder` ([microphone_input.cpp](../src/xvoice/microphone_input.cpp)): The buffer `encoded` stays; as in the original it is lost if open_encoder makes a new one.
- `3349c3` `c_microphone_input::close_mail_encoder` ([microphone_input.cpp](../src/xvoice/microphone_input.cpp)): Deletes the encoder of the mails. Its buffers stay; as in the original they are lost if open_mail_encoder makes new ones.
- `334d1f` `c_local_talker::headphone_packet_done` ([local_talker.cpp](../src/xvoice/local_talker.cpp)): As in the original the error of GetSRCInfo is not looked at: if the title gave no map of its effects, `size` is 0 and is divided by.
- `334fd2` `c_local_talker::send_packets` ([local_talker.cpp](../src/xvoice/local_talker.cpp)): As in the original they come in the order of the ring; if it was full, that is not the order of time.
- `335017` `c_local_talker::start_mail` ([local_talker.cpp](../src/xvoice/local_talker.cpp)): As in the original an encoder that cannot be opened is not noticed: the error is taken for the size of the header, and the mail ends with its first frame, with the error as its size.
- `335215` `c_local_talker::prepare_chat` ([local_talker.cpp](../src/xvoice/local_talker.cpp)): As in the original an error also deletes the encoder that the loopback mode uses, if that one was enabled before.
- `3354fe` `c_local_talker::apply_device_changes` ([local_talker.cpp](../src/xvoice/local_talker.cpp)): As in the original the error of handle_insertion is not looked at: the talker goes back to its mode and the title hears of a headset, although it is closed again.
- `3356e8` `c_remote_talker::reset` ([remote_talker.cpp](../src/xvoice/remote_talker.cpp)): As in the original `pairs` keeps its mix bins and volumes: as soon as the outputs are set again, the next one is heard at the ports where the last one was, whatever `priorities` says.
- `3359ea` `c_remote_talker::set_playback_priority` ([remote_talker.cpp](../src/xvoice/remote_talker.cpp)): Returns the error of the sound library, or E_FAIL for a wrong port; as in the original the interrupt level stays raised after that.
- `335a93` `c_remote_talker::set_mixbin_mapping` ([remote_talker.cpp](../src/xvoice/remote_talker.cpp)): Returns the error of the sound library, or E_FAIL for a wrong number; as in the original the interrupt level stays raised after that.
- `335b9e` `c_remote_talker::unmute_port` ([remote_talker.cpp](../src/xvoice/remote_talker.cpp)): As in the original not only the one of `port`: also those that mute_port made silent for local talkers who are still in another mode.
- `335c63` `c_remote_talker::play_mail` ([remote_talker.cpp](../src/xvoice/remote_talker.cpp)): As in the original the decoder stays open after an error, because finish_mail closes it only for a mail that was played: after one bad mail this port plays no other, until the mode is shut down.
- `33626e` `c_packet_queue::round_to_common_start` ([packet_queue.cpp](../src/xvoice/packet_queue.cpp)): Moves a time to a multiple of the period since the first queue started, so that all queues take out their packets at the same moment. It was to be the nearest multiple, but as in the original the time itself is compared with half a period, not the rest; so it is always the next one.
- `336bed` `c_packet_queue::add_packet` ([packet_queue.cpp](../src/xvoice/packet_queue.cpp)): As in the original every other number of a spurt counts as a new one, also that of the spurt before in a packet that comes late; so the test for a late packet's spurt is always true.
- `336ea6` `c_chat_encoder::detect_voice` ([voice_codecs.cpp](../src/xvoice/voice_codecs.cpp)): As in the original the first 200 ms after the encoder was made count as voice too, because silence_time begins at 0.
- `336f26` `c_mail_encoder::encode` ([voice_codecs.cpp](../src/xvoice/voice_codecs.cpp)): As in the original the third parameter, the room in `out`, is not looked at: the codec is told that there is room for a whole block.
- `3370b6` `c_mail_encoder::write_sizes` ([voice_codecs.cpp](../src/xvoice/voice_codecs.cpp)): Writes the size of the mail into its header; as in the original the sizes count the header with them, although `size` contains it already.
- `3374df` `c_mail_decoder::open` ([voice_codecs.cpp](../src/xvoice/voice_codecs.cpp)): As in the original the codec stays open after a wrong header or format, so that every further call fails until somebody calls close.
- `337950` `chat_codec_decode` ([chat_codec.c](../src/xvoice/chat_codec.c)): As in the original the filter begins with its first coefficient, which is always 1, so that the last one is missing.
- `337ca0` `chat_decoder_delete` ([chat_codec.c](../src/xvoice/chat_codec.c)): As in the original a decoder without a state is not expected: `state` is read through although it is null.
- `337dc0` `chat_decoder_create` ([chat_codec.c](../src/xvoice/chat_codec.c)): As in the original *codec is not null then: if one of the last two allocations failed the caller must still close the decoder, else it was freed already.
- `337f67` `speech_encoder_set_up` ([speech_encoder_setup.c](../src/xvoice/speech_encoder_setup.c)): At `memset(encoder->part_analyses, 0, sizeof(encoder->part_analyses));`: as in the original: only the size of the pointer.
- `3393a2` `encoder_write_packet` ([speech_encoder.c](../src/xvoice/speech_encoder.c)): As in the original: both ways count the same, and with no superframe in the packet left_samples is read in front of the list.
- `339a62` `speech_encoder_encode` ([speech_encoder.c](../src/xvoice/speech_encoder.c)): As in the original: compared as 16-bit numbers.
- `339a62` `speech_encoder_encode` ([speech_encoder.c](../src/xvoice/speech_encoder.c)): As in the original: never true.
- `33bd5f` `speech_decoder_decode` ([speech_decoder.c](../src/xvoice/speech_decoder.c)): As in the original: never true.
- `33c190` `encoder_state_create` ([chat_encoder.c](../src/xvoice/chat_encoder.c)): As in the original it is not noticed if the memory for pitch_state, creak or onset is missing.
- `33c270` `encoder_state_free` ([chat_encoder.c](../src/xvoice/chat_encoder.c)): As in the original it always counts one user of the transforms' tables out, also if encoder_state_create failed before it had counted one in; other codecs can lose their tables by that.
- `33c750` `encoder_analyze_frame` ([chat_encoder.c](../src/xvoice/chat_encoder.c)): 1 if the encoder is not ready, which does not happen, else 0. With an effect the gain, which is already that of the stretched envelope, is multiplied by its change once more, as in the original; that makes the change larger instead of taking it back.
- `33cc20` `conceal_frame` ([chat_concealment.c](../src/xvoice/chat_concealment.c)): As in the original `countdown` begins at 1 and is 0 when it is used, so the voice comes back at once.
- `33cdc0` `concealment_note_frame` ([chat_concealment.c](../src/xvoice/chat_concealment.c)): Notes that the next frame is missing. As in the original only after another missing one, so it never happens.
- `33cef0` `decoder_state_free` ([chat_decoder.c](../src/xvoice/chat_decoder.c)): As in the original it always counts one user of the transforms' tables out, see encoder_state_free.
- `33e9a1` `part_classify` ([speech_pitch.c](../src/xvoice/speech_pitch.c)): Also as in the original: last_energy has the new energy already, so the test for a jump below is never true.
- `33e9a1` `part_classify` ([speech_pitch.c](../src/xvoice/speech_pitch.c)): As in the original: a peakiness is at least 1, so this is never true; the like tests above and below have 2.2.
- `33f910` `rate_control_superframe_bits` ([speech_rate_control.c](../src/xvoice/speech_rate_control.c)): As in the original: `part->energy` is the energy of the first part each time, not of part[i].
- `33fab3` `rate_control_adjust_levels` ([speech_rate_control.c](../src/xvoice/speech_rate_control.c)): As in the original: no comparison here, so `richest` becomes the mode of the last class (transition).
- `33ffbb` `rate_control_choose_modes` ([speech_rate_control.c](../src/xvoice/speech_rate_control.c)): As in the original: counted from the start of the packet, not of the superframe.
- `3415c4` `encoder_prime_speech` ([speech_encode_frames.c](../src/xvoice/speech_encode_frames.c)): As in the original nothing is returned at the end, so the result is what prediction_filter left behind: 0.
- `342966` `synthesis_filter` ([speech_filters.c](../src/xvoice/speech_filters.c)): As in the original: no test of the count follows, the jump looks at the order again.
- `342d86` `prediction_filter` ([speech_filters.c](../src/xvoice/speech_filters.c)): As in the original: wrong for other orders, each four samples get only one coefficient; no caller has such an order.
- `344ef5` `encoder_classify_frames` ([speech_input_analysis.c](../src/xvoice/speech_input_analysis.c)): As in the original: twice half of the first part's correlation, where the pitch takes the mean of both.
- `3453b8` `search_interpolate_pitch` ([speech_search_state.c](../src/xvoice/speech_search_state.c)): As in the original the shares are exchanged: the first part gets most of the new pitch, the last one most of the old one; decoder_interpolate_pitch does the same.
- `345cce` `decoder_interpolate_pitch` ([speech_decode_frame.c](../src/xvoice/speech_decode_frame.c)): As in the original the parts are the wrong way round: the first one gets most of the new pitch.
- `34dc2e` `search_code_frame` ([speech_code_frame.c](../src/xvoice/speech_code_frame.c)): As in the original: not used, `sample` gets its value below.
- `3518d8` `lsf_read_pair_16` ([speech_lsf_reader.c](../src/xvoice/speech_lsf_reader.c)): The same as lsf_read_pair_10 for order 16, in three parts; `rate_index` is 0 for 16000 Hz, 1 for 22050. k_wmav_fail if the tables have too many stages; as in the original it lets four pass, but there is only room for three behind the index of the mixture.
- `351d1b` `window_two_pulses` ([speech_window_decode.c](../src/xvoice/speech_window_decode.c)): Two pulses anywhere, for a half frame without a window, the reverse of two_pulse_code: bit 9 turns both around, the other bits count through the pairs. As in the original it starts again at distance 2 if the pairs run out.
- `357440` `peaks_add_differences` ([chat_pitch_refine.c](../src/xvoice/chat_pitch_refine.c)): Small ones are dropped if there are ten or more; as in the original the bound is 0.05 and `limit` is not used.
- `357a60` `exp2_fast` ([chat_math.c](../src/xvoice/chat_math.c)): As in the original it is wrong for a negative number that is not whole: the number is cut off towards 0, and the rest is taken for a positive one. -0.25 gives 1.5.
- `358fea` `window_search_extra_pulse` ([speech_window_search.c](../src/xvoice/speech_window_search.c)): As in the original: the square is not divided by `total`, unlike in the other two searches; very likely a forgotten pair of parentheses.
- `358fea` `window_search_extra_pulse` ([speech_window_search.c](../src/xvoice/speech_window_search.c)): At `printf("div by zero!");`: as in the original.
- `359e04` `window_search` ([speech_window_search.c](../src/xvoice/speech_window_search.c)): As in the original `sign` only moves on for places inside the half frame, so behind a place outside the signs belong to other places.
- `35b4ec` `lag_search` ([speech_adaptive_code.c](../src/xvoice/speech_adaptive_code.c)): Halves; as in the original the same range is searched for each candidate.
- `35b4ec` `lag_search` ([speech_adaptive_code.c](../src/xvoice/speech_adaptive_code.c)): Quarters; as in the original limits[2] is asked below, not limits[1].
