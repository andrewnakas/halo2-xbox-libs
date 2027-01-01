// Run one row of DirectSound calls on the simulated console. Each e_call number selects a handler in run_call.
// Handlers read arguments with take_number from message.h and local readers such as take_float.
// Each call returns four blocks in order. They contain the result, chip register writes, memory checksums and counts with the time, and effect state.
// See tests/test_dsound.py for the matching reader.
//
// native/tests/around_the_original.py also builds this driver around the original for the emulator.
// See disturb for calls to internal functions.
#include "message.h"
#include "dsound_entries.h"
#include "dsound_hardware.h"
#include "layout_checks.h"
#include "chip_programs.h"
#include "system.h"
#include "rounding.h"
#include "compare_values.h"

// The player of movies, for its sound: both libraries have names such as e_list.
namespace bink
{
	extern "C"
	{
#include "bink_lib.h"
	}
}

enum e_call
{
	_call_console, _call_use_3d, _call_create_device, _call_release_device, _call_caps, _call_speakers, _call_mixbin_headroom,
	_call_start_group, _call_commit, _call_distance_factor, _call_doppler_factor, _call_rolloff_factor, _call_orientation, _call_position,
	_call_work, _call_pass_time, _call_shut_down, _call_disturb,
	_call_load_effects, _call_get_effect, _call_set_effect, _call_set_effect_units,
	_call_samples,
	_call_create_buffer, _call_buffer_release, _call_buffer_data, _call_buffer_fill, _call_buffer_play, _call_buffer_stop, _call_buffer_stop_at,
	_call_buffer_pause, _call_buffer_status, _call_buffer_get_position, _call_buffer_set_position, _call_buffer_lock, _call_buffer_volume,
	_call_buffer_rate, _call_buffer_filter, _call_buffer_headroom, _call_buffer_mixbins, _call_buffer_mixbin_volumes, _call_buffer_levels,
	_call_buffer_place, _call_buffer_cone_volume, _call_buffer_max_distance, _call_buffer_min_distance, _call_buffer_doppler, _call_buffer_rolloff,
	_call_buffer_reverb,
	_call_create_stream, _call_stream_share, _call_stream_release, _call_stream_info, _call_stream_status, _call_stream_packet, _call_stream_end,
	_call_stream_flush, _call_stream_flush_at, _call_stream_pause, _call_stream_volume, _call_stream_pitch, _call_stream_oscillator,
	_call_stream_envelope, _call_stream_filter, _call_stream_headroom, _call_stream_mixbins, _call_stream_mixbin_volumes, _call_stream_output,
	_call_stream_levels,
	_call_movie_open, _call_movie_feed, _call_movie_volume, _call_movie_pan, _call_movie_mixbins, _call_movie_mixbin_volumes, _call_movie_turn_on,
	_call_movie_pause, _call_movie_close
};

#define k_none 0xffffffff                         // in a message: no such thing, a null pointer
#define k_slots 32                                // for buffers, for streams and for samples
#define k_packets 64
#define k_events 16

static s_device *g_device;
static s_buffer *g_buffers[k_slots];
static c_media_object *g_streams[k_slots];
static struct { byte *data; uint32_t size; } g_samples[k_slots];      // what the game would have loaded
static struct { dword completed, status; } g_packets[k_packets];      // what the library reports about a packet
static HANDLE g_events[k_events];                 // that it sets for a packet, if the stream has no function for that; the first one is none
static bool g_has_function[k_slots];              // the streams that have one

// ---- results of the call that runs

static uint32_t g_results[0x4000], g_result_count;

static void result(uint32_t value)
{
	if (g_result_count < sizeof(g_results) / sizeof(g_results[0]))
		g_results[g_result_count++] = value;
}

static void result_bytes(const void *data, uint32_t size)
{
	uint32_t value, i;

	for (i = 0; i < size; i += 4)
	{
		value = 0;
		memcpy(&value, (const byte *)data + i, size - i < 4 ? size - i : 4);
		result(value);
	}
}

// ---- reading a call

static float take_float()
{
	uint32_t bits = take_number();
	float value;

	memcpy(&value, &bits, sizeof(value));
	return value;
}

static s_buffer *take_buffer() { return g_buffers[take_number() % k_slots]; }
static c_media_object *take_stream() { return g_streams[take_number() % k_slots]; }

static qword take_time()
{
	qword low = take_number();

	return low | (qword)take_number() << 32;
}

// Reads a list of mix bins with their volumes. k_none in place of their number stands for no list.
static const s_mixbins *take_mixbins()
{
	static s_mixbin_volume entries[k_mixbin_count];
	static s_mixbins mixbins;

	mixbins.count = take_number();
	if (mixbins.count == k_none)
		return 0;
	mixbins.entries = entries;
	for (uint32_t i = 0; i < mixbins.count; i++)
	{
		entries[i].mixbin = take_number();
		entries[i].volume = (long)take_number();
	}
	return &mixbins;
}

static const s_wave_format *take_format()
{
	static struct { s_wave_format format; dword kind[4]; } wave;          // with room for the GUID of WAVE_FORMAT_EXTENSIBLE

	wave.format.tag = (word)take_number();
	wave.format.channels = (word)take_number();
	wave.format.rate = take_number();
	wave.format.block_size = (word)take_number();
	wave.format.bits = (word)take_number();
	wave.format.bytes_per_second = wave.format.rate * wave.format.block_size;
	wave.format.extra_size = 0;
	wave.format.channel_mask = take_number();
	wave.kind[0] = take_number();                 // the rest of the GUID is the same for all kinds
	wave.kind[1] = 0x00100000;
	wave.kind[2] = 0xaa000080;
	wave.kind[3] = 0x719b3800;
	return &wave.format;
}

// Reads the records that the library takes as they are, such as an s_filter.
template <class record> static const record *take_record()
{
	static dword words[sizeof(record) / 4];

	for (uint32_t i = 0; i < sizeof(record) / 4; i++)
		words[i] = take_number();
	return (const record *)words;
}

static byte *take_bytes(uint32_t *size)
{
	byte *block = take_block(size), *copy = (byte *)ExAllocatePoolWithTag(*size, k_program_tag);

	memcpy(copy, block, *size);
	free(block);
	return copy;
}

// ---- the image of effects, which the library loads as a file or as a section of the executable

static uint32_t g_states, g_table, g_table_size;                      // where the states of the effects lie in it, and the table after them

// Fills a program of the chip, which the sources leave out, with numbers that nobody could take for others.
template <dword count> static void make_up(dword (&program)[count], dword number)
{
	for (dword i = 0; i < count; i++)
		program[i] = number << 16 | i;
}

static void make_programs()
{
	make_up(g_encoder_start, 1);
	make_up(g_encoder_program, 2);
	make_up(g_encoder_part_0, 3);
	make_up(g_encoder_part_1, 4);
	make_up(g_encoder_part_2, 5);
	make_up(g_encoder_part_3, 6);
	make_up(g_encoder_part_4, 7);
	make_up(g_encoder_part_5, 8);
	make_up(g_encoder_settings, 9);
	make_up(g_default_effects_image, 10);
}

// ---- what the library shares with the chip

// Writes a block that begins with the number of the call.
static void put_words(uint32_t call, const void *words, uint32_t count)
{
	put_number((count + 1) * 4);
	put_number(call);
	put_bytes(words, count * 4);
}

// Writes what the call has written into registers: address, size and value of each, see s_chip::log. For the next call the log is empty again.
static void put_writes(uint32_t call)
{
	if (g_chip.log_count > k_chip_log_size)
		give_up("a call has written more than the log of the chip holds");
	put_words(call, g_chip.log, g_chip.log_count * 3);
	g_chip.log_count = 0;
}

// A checksum of a block without `gap_size` bytes from `gap` on.
static uint32_t sum_with_gap(const s_shared_memory *memory, uint32_t gap, uint32_t gap_size)
{
	return chip_sum(memory->physical, gap) * 3 ^ chip_sum(memory->physical + gap + gap_size, memory->size - gap - gap_size);
}

// Writes a checksum of each block of the shared memory, and what the kernel knows: memory that is in use, how often the events were set, and the time.
static void put_memory(uint32_t call)
{
	uint32_t sums[k_shared_count + 5], signals = 0, i, count = 0;
	dword blocks, bytes;

	for (i = 0; i < k_shared_count; i++)
	{
		const s_shared_memory *memory = &g_shared_memory[i];

		if (memory->address == 0)
			sums[count] = 0;
		else if (i == _shared_effects)            // without the states, which put_effects has, and the table: it has addresses, others in each program
			sums[count] = sum_with_gap(memory, g_states, g_table + g_table_size - g_states);
		else if (i == _shared_encoder)            // without the entries 14 to 16 of its table, which nobody sets (src/dsound/encoder.cpp)
			sums[count] = sum_with_gap(memory, 0x400 + 14 * 8, 3 * 8);
		else
			sums[count] = chip_sum(memory->physical, memory->size);
		count++;
	}
	kernel_count_memory(&blocks, &bytes);
	sums[count++] = bytes;
	sums[count++] = kernel_count_pages();
	sums[count++] = g_locked_pages;
	for (i = 1; i < k_events; i++)
		signals = signals * 31 + kernel_count_signals(g_events[i]);
	sums[count++] = signals;
	sums[count++] = (uint32_t)kernel_time();
	put_words(call, sums, count);
}

// Writes the states of the effects, in the shared memory and in that of the signal processor.
static void put_effects(uint32_t call)
{
	uint32_t count = g_shared_memory[_shared_effects].address ? (g_table - g_states) / 4 : 0;

	put_number((2 * count + 1) * 4);
	put_number(call);
	put_bytes((const byte *)g_shared_memory[_shared_effects].address + g_states, count * 4);
	put_bytes(&g_chip.window[k_effects_states / 4], count * 4);
}

// ---- the calls

// What a stream calls when it is done with a packet, as a function of the game.
static void __stdcall packet_is_done(void *context, void *packet_context, unsigned long status)
{
	result(0x9ac4e7);                             // a mark, so that a call and a packet cannot be taken for each other
	result((uint32_t)(size_t)context);
	result((uint32_t)(size_t)packet_context);
	result(status);
}

static void create_buffer()
{
	s_buffer_description description;
	uint32_t slot = take_number() % k_slots;

	description.size = sizeof(description);
	description.flags = take_number();
	description.bytes = take_number();
	description.format = take_format();
	description.mixbins = take_mixbins();
	description.input_mixbin = take_number();
	g_buffers[slot] = 0;
	result(g_device ? IDirectSound_CreateSoundBuffer(g_device, &description, &g_buffers[slot], 0)
		: DirectSoundCreateBuffer(&description, &g_buffers[slot]));
	result(g_buffers[slot] != 0);
}

static void create_stream()
{
	s_stream_description description;
	uint32_t slot = take_number() % k_slots;

	description.flags = take_number();
	description.packet_count = take_number();
	description.format = take_format();
	g_has_function[slot] = take_number() != 0;
	description.callback = g_has_function[slot] ? packet_is_done : 0;
	description.callback_context = (void *)(size_t)(0x57000000 + slot);      // a mark of ours, which has to come back
	description.mixbins = take_mixbins();
	g_streams[slot] = 0;
	result(g_device ? IDirectSound_CreateSoundStream(g_device, &description, &g_streams[slot], 0)
		: sound_create_stream(&description, &g_streams[slot]));
	result(g_streams[slot] != 0);
}

// Hands a piece of samples to a stream. A packet has a number, by which the program finds it again in g_packets.
static void add_packet()
{
	s_media_packet packet;
	uint32_t slot = take_number() % k_slots, samples = take_number() % k_slots, offset = take_number(), number, context;

	packet.data = g_samples[samples].data + offset;
	packet.size = take_number();
	number = take_number() % k_packets;
	packet.completed = &g_packets[number].completed;
	packet.status = &g_packets[number].status;
	context = take_number();
	packet.context = g_has_function[slot] ? (void *)(size_t)context : g_events[context % k_events];
	packet.time = 0;
	result(g_streams[slot]->add_packet(&packet, 0));
	result(g_packets[number].completed);
	result(g_packets[number].status);
}

// The first byte of a buffer's samples: places in it are given as distances from there.
static byte *start_of(s_buffer *buffer)
{
	void *first = 0;
	dword size;

	IDirectSoundBuffer_Lock(buffer, 0, 0, &first, &size, 0, 0, DSBLOCK_ENTIREBUFFER);
	return (byte *)first;
}

static void lock_buffer()
{
	s_buffer *buffer = take_buffer();
	dword offset = take_number(), size = take_number(), flags = take_number(), sizes[2] = { 0, 0 };
	void *pieces[2] = { 0, 0 };

	result(IDirectSoundBuffer_Lock(buffer, offset, size, &pieces[0], &sizes[0], &pieces[1], &sizes[1], flags));
	for (uint32_t i = 0; i < 2; i++)
	{
		result(pieces[i] ? (uint32_t)((byte *)pieces[i] - start_of(buffer)) : k_none);
		result(sizes[i]);
	}
}

static void load_effects()
{
	s_effect_map map;
	s_effects_layout *description = 0;
	uint32_t flags = take_number(), code_count, data_count;

	map.reverb = take_number();
	map.unknown_4 = k_effect_none;
	g_system.file = take_bytes(&g_system.file_size);
	memcpy(&code_count, g_system.file + k_program_code_count, 4);
	memcpy(&data_count, g_system.file + k_program_data_count, 4);
	g_states = k_program_code + code_count * 4;
	g_table = g_states + data_count * 4;
	g_table_size = 8 + ((const s_effects_layout *)(g_system.file + g_table))->count * sizeof(s_effect_entry);
	// nothing shall be left of an older image, whose table lay at another place
	if (g_shared_memory[_shared_effects].address != 0)
		memset((byte *)g_shared_memory[_shared_effects].address + k_program_code, 0, g_shared_memory[_shared_effects].size - k_program_code);
	result(XAudioDownloadEffectsImage("effects", &map, flags, (void **)&description));
	result(description != 0);
	if (description)
	{
		result(description->count);
		result(description->scratch_size);
		for (dword i = 0; i < description->count; i++)
		{
			const s_effect_entry *entry = &description->entries[i];

			result(entry->code - APU_BASE);
			result(SHORT_ADDRESS(entry->state) - APU_BASE);
			result(entry->second_data_address - APU_BASE);
			result(entry->scratch - description->entries[0].scratch);
			// and it is an address of our memory
			result((size_t)(FROM_SHORT_ADDRESS(byte, entry->scratch) - g_chip.memory) < k_chip_memory_size);
		}
	}
}

static void get_effect()
{
	static byte data[0x1000];
	dword effect = take_number(), offset = take_number(), size = take_number() % sizeof(data);

	memset(data, 0, size);
	result(IDirectSound_GetEffectData(g_device, effect, offset, data, size));
	result_bytes(data, size);
}

static void set_effect()
{
	dword effect = take_number(), offset = take_number(), flags = take_number();
	uint32_t size;
	byte *data = take_block(&size);

	result(IDirectSound_SetEffectData(g_device, effect, offset, data, size, flags));
	free(data);
}

static void set_effect_units()
{
	static byte out[0x200];
	dword effect = take_number(), wants_out = take_number();
	uint32_t size;
	byte *data = take_block(&size);

	memset(out, 0, sizeof(out));
	result(XAudioSetEffectData(effect, (const s_effect_description *)data, wants_out ? (s_effect_result *)out : 0));
	result_bytes(out, sizeof(out));
	free(data);
}

// ---- the sound of a movie: src/bink/sound_output.c, which plays it through a buffer that goes round

static bink::s_track g_track;                     // the sound track that plays

// What sound_output.c takes from other files of src/bink: memory and the time in milliseconds. Repeated reads can advance the clock.
extern "C" unsigned long __stdcall movie_get_time(void)
{
	LARGE_INTEGER now;

	KeQuerySystemTime(&now);
	return (uint32_t)(kernel_time() / k_100ns_per_millisecond);
}

extern "C" void *__stdcall movie_memory_allocate(unsigned long size) { return ExAllocatePoolWithTag(size, k_program_tag); }
extern "C" void __stdcall movie_memory_free(void *block) { ExFreePool(block); }

// Where the track is, and what it knows of its buffer.
static void put_track()
{
	const bink::s_track_output *output = (const bink::s_track_output *)g_track.output;

	result(g_track.on);
	result(g_track.ran_dry);
	result(output->playing);
	result(output->paused);
	result(output->position);
	result(output->available);
	result(output->last_play);
	result(output->last_write);
	result(output->last_time);
}

// What stands in the memory of the buffer that goes round, as a checksum.
static void put_ring()
{
	const bink::s_track_output *output = (const bink::s_track_output *)g_track.output;
	const byte *data = (const byte *)output->memory;
	uint32_t sum = 0;

	for (uint32_t i = 0; i < output->size; i++)
		sum = sum * 31 + data[i];
	result(sum);
}

// Returns whether the track is there.
static bool open_movie()
{
	static bink::s_movie movie;
	bool is_open = false;
	uint32_t own_device = take_number(), rate = take_number(), bits = take_number(), channels = take_number();
	bink::open_track open = bink::sound_output_system(own_device ? 0 : g_device);

	movie.frame_rate = take_number();
	movie.frame_rate_divisor = take_number();
	movie.frame_count = take_number();
	result(open != 0);
	if (open)
		is_open = open(&g_track, rate, bits, channels, 0, &movie) != 0;
	result(is_open);
	result(g_track.wanted_size);
	return is_open;
}

// Hands samples over as movie.c does: as long as the track takes some and there are any.
static void feed_movie()
{
	uint32_t size, at = 0;
	byte *samples = take_block(&size), *to;
	bink::u32 room;

	while (at < size && g_track.ready(&g_track) && g_track.lock(&g_track, &to, &room))
	{
		if (room > size - at)
			room = size - at;
		memcpy(to, samples + at, room);
		at += room;
		g_track.unlock(&g_track, room);
	}
	free(samples);
	result(at);
}

enum e_disturbance
{
	_disturb_ignore_stops, _disturb_overwrite_encoder, _disturb_fail_encoder, _disturb_use_up_memory, _disturb_file, _disturb_defer_output,
	_disturb_begin_output, _disturb_watch_buffer
};

extern KINTERRUPT g_output_interrupt;             // of the library: that of the codec
void __stdcall output_dpc(PKDPC, void *output, void *, void *);

// Has the library tell when a buffer comes to some places, when it has passed its end, and when it stops: no public function can ask for that. With
// k_only_stop in `slot` it tells only the last.
#define k_only_stop 0x100
static void watch_buffer(uint32_t slot)
{
	c_buffer_settings *settings = static_cast<c_buffer *>(g_buffers[slot % k_slots])->buffer_settings;
	const dword size = settings->play_length;
	const s_position_event events[] = { { size / 2, g_events[1] }, { k_dsbpn_offsetstop, g_events[2] }, { size / 5, g_events[3] }, { size, g_events[4] },
		{ size / 2, g_events[5] } };

	if (slot & k_only_stop)
		result(settings->set_position_events(1, events + 1));
	else
		result(settings->set_position_events(sizeof(events) / sizeof(events[0]), events));
}

// Has the console do what a game cannot ask for.
static void disturb()
{
	uint32_t what = take_number(), value = take_number();
	c_output *output = (c_output *)g_output_interrupt.ServiceContext;

	switch (what)
	{
	case _disturb_ignore_stops:                   // voices go on that are stopped or released, or end again
		g_chip.ignores_stops = value;
		break;
	case _disturb_overwrite_encoder:
		g_chip.window[k_encoder_guard / 4] = value;
		break;
	case _disturb_fail_encoder:                   // it stops with an error
		g_chip.window[APU_INTERRUPTS / 4] |= k_interrupt_encoder;
		kernel_pass_time(0);
		break;
	case _disturb_use_up_memory:                  // after so many more allocations; k_none = never
		g_allocations_left = value;
		break;
	case _disturb_file:                           // the file with the effects has this trouble, an e_file_trouble
		g_system.file_trouble = value;
		break;
	case _disturb_defer_output:                   // the interrupt of the output only counts, and a deferred procedure goes on to the next block
		KeInitializeDpc(&output->dpc, output_dpc, output);
		output->flags &= ~k_output_at_once;
		break;
	case _disturb_begin_output:                   // the output goes on so many bytes behind the beginning of its block
		output->channels[_output_analog]->start(value);
		break;
	case _disturb_watch_buffer:
		watch_buffer(value);
		break;
	}
}

// Each handler reads only the arguments of a call it recognizes. A false return leaves the message untouched.

// Read each vector before its apply flag. Argument evaluation order depends on the compiler.
static bool call_listener(uint32_t call)
{
	float x, y, z, top_x, top_y, top_z;

	switch (call)
	{
	case _call_distance_factor:
		x = take_float();
		result(IDirectSound_SetDistanceFactor(g_device, x, take_number()));
		break;
	case _call_doppler_factor:
		x = take_float();
		result(IDirectSound_SetDopplerFactor(g_device, x, take_number()));
		break;
	case _call_rolloff_factor:
		x = take_float();
		result(IDirectSound_SetRolloffFactor(g_device, x, take_number()));
		break;
	case _call_orientation:
		x = take_float(), y = take_float(), z = take_float();
		top_x = take_float(), top_y = take_float(), top_z = take_float();
		result(IDirectSound_SetOrientation(g_device, x, y, z, top_x, top_y, top_z, take_number()));
		break;
	case _call_position:
		x = take_float(), y = take_float(), z = take_float();
		result(IDirectSound_SetPosition(g_device, x, y, z, take_number()));
		break;
	default:
		return false;
	}
	return true;
}

static bool call_device(uint32_t call)
{
	dword speakers = 0, bin;
	s_device_caps caps;

	switch (call)
	{
	case _call_console:
		g_system.speakers = take_number();
		HalBootSMCVideoMode = take_number();
		g_forced_speaker_configuration = take_number();
		g_chip.codec_is_dead = take_number();
		break;
	case _call_use_3d: DirectSoundUseLightHRTF4Channel(); break;
	case _call_create_device:
		result(DirectSoundCreate(0, &g_device, 0));
		result(g_device != 0);
		break;
	case _call_release_device:
		result(IDirectSound_Release(g_device));
		if (take_number())
			g_device = 0;
		break;
	case _call_caps:
		memset(&caps, 0, sizeof(caps));           // after the shutdown the library leaves it as it is
		result(IDirectSound_GetCaps(g_device, &caps));
		result_bytes(&caps, sizeof(caps));
		break;
	case _call_speakers:
		result(IDirectSound_GetSpeakerConfig(g_device, &speakers));
		result(speakers);
		break;
	case _call_mixbin_headroom:
		bin = take_number();
		result(IDirectSound_SetMixBinHeadroom(g_device, bin, take_number()));
		break;
	case _call_start_group: result(IDirectSound_SynchPlayback(g_device)); break;
	case _call_commit: result(IDirectSound_CommitDeferredSettings(g_device)); break;
	case _call_work: DirectSoundDoWork(); break;
	case _call_pass_time: kernel_pass_time(take_number()); break;
	case _call_shut_down: kernel_shut_down(); break;
	case _call_disturb: disturb(); break;
	case _call_load_effects: load_effects(); break;
	case _call_get_effect: get_effect(); break;
	case _call_set_effect: set_effect(); break;
	case _call_set_effect_units: set_effect_units(); break;
	default:
		return call_listener(call);
	}
	return true;
}

static bool call_buffer_settings(uint32_t call)
{
	s_buffer *buffer;
	s_voice_levels levels;
	float x, y, z;
	dword volume, apply;

	switch (call)
	{
	case _call_buffer_volume:
		buffer = take_buffer();
		result(IDirectSoundBuffer_SetVolume(buffer, (long)take_number()));
		break;
	case _call_buffer_rate:
		buffer = take_buffer();
		result(sound_buffer_set_rate(buffer, take_number()));
		break;
	case _call_buffer_filter:
		buffer = take_buffer();
		result(IDirectSoundBuffer_SetFilter(buffer, take_number() ? take_record<s_filter>() : 0));
		break;
	case _call_buffer_headroom:
		buffer = take_buffer();
		result(IDirectSoundBuffer_SetHeadroom(buffer, take_number()));
		break;
	case _call_buffer_mixbins:
		buffer = take_buffer();
		result(IDirectSoundBuffer_SetMixBins(buffer, take_mixbins()));
		break;
	case _call_buffer_mixbin_volumes:
		buffer = take_buffer();
		result(IDirectSoundBuffer_SetMixBinVolumes(buffer, take_mixbins()));
		break;
	case _call_buffer_levels:
		memset(&levels, 0, sizeof(levels));
		result(IDirectSoundBuffer_GetVoiceProperties(take_buffer(), &levels));
		result_bytes(&levels, sizeof(levels));
		break;
	case _call_buffer_place:
		buffer = take_buffer();
		x = take_float(), y = take_float(), z = take_float();
		result(IDirectSoundBuffer_SetPosition(buffer, x, y, z, take_number()));
		break;
	case _call_buffer_cone_volume:
		buffer = take_buffer();
		volume = take_number();
		result(IDirectSoundBuffer_SetConeOutsideVolume(buffer, (long)volume, take_number()));
		break;
	case _call_buffer_max_distance:
		buffer = take_buffer();
		x = take_float();
		result(IDirectSoundBuffer_SetMaxDistance(buffer, x, take_number()));
		break;
	case _call_buffer_min_distance:
		buffer = take_buffer();
		x = take_float();
		result(IDirectSoundBuffer_SetMinDistance(buffer, x, take_number()));
		break;
	case _call_buffer_doppler:
		buffer = take_buffer();
		x = take_float();
		result(IDirectSoundBuffer_SetDopplerFactor(buffer, x, take_number()));
		break;
	case _call_buffer_rolloff:
		buffer = take_buffer();
		x = take_float();
		result(IDirectSoundBuffer_SetRolloffFactor(buffer, x, take_number()));
		break;
	case _call_buffer_reverb:
		buffer = take_buffer();
		apply = take_number();
		result(IDirectSoundBuffer_SetI3DL2Source(buffer, take_record<s_voice_reverb_values>(), apply));
		break;
	default:
		return false;
	}
	return true;
}

static bool call_buffer(uint32_t call)
{
	dword status = 0, play_cursor = 0, write_cursor = 0;
	uint32_t offset, size;
	s_buffer *buffer;
	qword time;
	uint32_t slot;

	switch (call)
	{
	case _call_samples:
		slot = take_number() % k_slots;
		g_samples[slot].data = take_bytes(&g_samples[slot].size);
		break;
	case _call_create_buffer: create_buffer(); break;
	case _call_buffer_release:
		slot = take_number() % k_slots;
		result(g_buffers[slot] ? IDirectSoundBuffer_Release(g_buffers[slot]) : k_none);
		g_buffers[slot] = 0;
		break;
	case _call_buffer_data:
		buffer = take_buffer();
		slot = take_number();
		offset = take_number();
		size = take_number();
		result(IDirectSoundBuffer_SetBufferData(buffer, slot == k_none ? 0 : g_samples[slot % k_slots].data + offset, size));
		break;
	case _call_buffer_fill:                       // writes samples into a buffer with memory of its own
	{
		byte *samples;

		buffer = take_buffer();
		offset = take_number();
		samples = take_block(&size);
		memcpy(start_of(buffer) + offset, samples, size);
		free(samples);
		break;
	}
	case _call_buffer_play:
		buffer = take_buffer();
		result(IDirectSoundBuffer_Play(buffer, 0, 0, take_number()));
		break;
	case _call_buffer_stop:
		result(sound_buffer_stop(take_buffer()));
		break;
	case _call_buffer_stop_at:
		buffer = take_buffer();
		time = take_time();
		result(IDirectSoundBuffer_StopEx(buffer, time, take_number()));
		break;
	case _call_buffer_pause:
		buffer = take_buffer();
		result(IDirectSoundBuffer_Pause(buffer, take_number()));
		break;
	case _call_buffer_status:
		result(IDirectSoundBuffer_GetStatus(take_buffer(), &status));
		result(status);
		break;
	case _call_buffer_get_position:
		result(sound_buffer_get_play_position(take_buffer(), &play_cursor, &write_cursor));
		result(play_cursor);
		result(write_cursor);
		break;
	case _call_buffer_set_position:
		buffer = take_buffer();
		result(IDirectSoundBuffer_SetCurrentPosition(buffer, take_number()));
		break;
	case _call_buffer_lock: lock_buffer(); break;
	default:
		return call_buffer_settings(call);
	}
	return true;
}

static bool call_stream_settings(uint32_t call)
{
	c_media_object *stream;
	s_voice_levels levels;
	uint32_t slot;

	switch (call)
	{
	case _call_stream_volume:
		stream = take_stream();
		result(IDirectSoundStream_SetVolume(stream, (long)take_number()));
		break;
	case _call_stream_pitch:
		stream = take_stream();
		result(IDirectSoundStream_SetPitch(stream, (long)take_number()));
		break;
	case _call_stream_oscillator:
		stream = take_stream();
		result(IDirectSoundStream_SetLFO(stream, take_record<s_oscillator>()));
		break;
	case _call_stream_envelope:
		stream = take_stream();
		result(IDirectSoundStream_SetEG(stream, take_record<s_envelope>()));
		break;
	case _call_stream_filter:
		stream = take_stream();
		result(IDirectSoundStream_SetFilter(stream, take_number() ? take_record<s_filter>() : 0));
		break;
	case _call_stream_headroom:
		stream = take_stream();
		result(IDirectSoundStream_SetHeadroom(stream, take_number()));
		break;
	case _call_stream_mixbins:
		stream = take_stream();
		result(IDirectSoundStream_SetMixBins(stream, take_mixbins()));
		break;
	case _call_stream_mixbin_volumes:
		stream = take_stream();
		result(IDirectSoundStream_SetMixBinVolumes(stream, take_mixbins()));
		break;
	case _call_stream_output:
		stream = take_stream();
		slot = take_number();
		result(IDirectSoundStream_SetOutputBuffer(stream, slot == k_none ? 0 : g_buffers[slot % k_slots]));
		break;
	case _call_stream_levels:
		memset(&levels, 0, sizeof(levels));
		result(IDirectSoundStream_GetVoiceProperties(take_stream(), &levels));
		result_bytes(&levels, sizeof(levels));
		break;
	default:
		return false;
	}
	return true;
}

static bool call_stream(uint32_t call)
{
	dword status = 0;
	c_media_object *stream;
	s_media_info info;
	qword time;
	uint32_t slot;

	switch (call)
	{
	case _call_create_stream: create_stream(); break;
	case _call_stream_share:
		stream = take_stream();
		result(stream->add_reference());
		result(stream->release());
		break;
	case _call_stream_release:
		slot = take_number() % k_slots;
		result(g_streams[slot] ? g_streams[slot]->release() : k_none);
		g_streams[slot] = 0;
		break;
	case _call_stream_info:
		memset(&info, 0, sizeof(info));
		result(take_stream()->get_info(&info));
		result_bytes(&info, sizeof(info));
		break;
	case _call_stream_status:
		result(take_stream()->get_status(&status));
		result(status);
		break;
	case _call_stream_packet: add_packet(); break;
	case _call_stream_end: result(take_stream()->end_after_packets()); break;
	case _call_stream_flush: result(take_stream()->flush()); break;
	case _call_stream_flush_at:
		stream = take_stream();
		time = take_time();
		result(IDirectSoundStream_FlushEx(stream, time, take_number()));
		break;
	case _call_stream_pause:
		stream = take_stream();
		result(IDirectSoundStream_Pause(stream, take_number()));
		break;
	default:
		return call_stream_settings(call);
	}
	return true;
}

// The sound of a movie.
#define k_movie_bins 9                            // one more than a track can have
static bool call_movie(uint32_t call)
{
	bink::u32 bins[k_movie_bins];
	bink::s32 bin_volumes[k_movie_bins];
	uint32_t i;

	switch (call)
	{
	case _call_movie_open:
		if (open_movie())
		{
			put_track();
			put_ring();
		}
		break;
	case _call_movie_feed:
		feed_movie();
		put_track();
		break;
	case _call_movie_volume:
		g_track.set_volume(&g_track, (long)take_number());
		break;
	case _call_movie_pan:
		g_track.set_pan(&g_track, (long)take_number());
		break;
	case _call_movie_mixbins:
	case _call_movie_mixbin_volumes:              // k_movie_bins mix bins, and for the second call their volumes; then how many of them count
		for (i = 0; i < k_movie_bins; i++)
			bins[i] = take_number();
		for (i = 0; i < k_movie_bins && call == _call_movie_mixbin_volumes; i++)
			bin_volumes[i] = (long)take_number();
		if (call == _call_movie_mixbins)
			g_track.set_mixbins(&g_track, bins, take_number());
		else
			g_track.set_mixbin_volumes(&g_track, bins, bin_volumes, take_number());
		break;
	case _call_movie_turn_on:
		result(g_track.turn_on(&g_track, take_number()));
		put_track();
		put_ring();
		break;
	case _call_movie_pause:
		result(g_track.pause(&g_track, take_number()));
		put_track();
		break;
	case _call_movie_close:
		g_track.close(&g_track);
		break;
	default:
		return false;
	}
	return true;
}

static void run_call(uint32_t call)
{
	if (!call_device(call) && !call_buffer(call) && !call_stream(call) && !call_movie(call))
		give_up("there is no such call");
}

int main()
{
	uint32_t call;

	round_as_the_console();
	values_read_or_end();
	system_start();
	for (int i = 1; i < k_events; i++)
		g_events[i] = kernel_make_event(NotificationEvent);
	make_programs();
	while (read_number(&call))
	{
#ifndef k_around_the_original
		if (call == (uint32_t)k_compare_values)
		{
			compare_values();
			continue;
		}
#endif
		g_result_count = 0;
		run_call(call);
		put_words(call, g_results, g_result_count);
		put_writes(call);
		put_memory(call);
		put_effects(call);
	}
	return 0;
}
