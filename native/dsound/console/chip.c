// chip_write applies register writes immediately. chip_go_to advances the clock in 32-sample frames.
// Follow play_frame to play_voice. With g_chip.mixes set, play_voice sends samples to mixer.c. See chip.h for the interface.
#include <string.h>
#include "chip.h"
#include "mixer.h"
typedef uint32_t dword;
typedef uint16_t word;
typedef uint8_t byte;
#include "../../../include/dsound_registers.h"       // that of the console, not the copy with chip_registers.h

// Each mask tests one APU_VOICE_FORMAT bit. k_format_mixes in dsound_hardware.h also sets other fields.
#define k_format_stays   0x800000             // the voice stays in its list when it has no more samples
#define k_format_stream  0x1000000            // plays the parts of a stream
#define k_format_loops   0x2000000
#define k_format_mixes    0x4000000            // the voice plays the mix bin into which other voices play: it has no samples and no position
#define k_state_new      0x100000             // in k_voice_state: the chip has not begun with the voice yet
#define k_position_mask  0xffffff
#define k_pieces_per_part 16

// The release of an envelope, see release_level. For each unit of its time, which has 16 frames,
#define k_release_line 11                     // the level sinks on a curve for so many frames,
#define k_release_end  15                     // and is 0 after so many

#define k_oscillator_pitch 32                 // one unit of the depth of an oscillator, in those of a pitch: 4096 for an octave
#define k_pitch_of_e   5909                   // that makes a sound e times as fast, where 4096 make it twice as fast: see chip_step

#define APU_UNKNOWN_SWITCHES 0x3ff10          // see u_control in src/dsound/hardware.cpp
#define k_guard_is_whole 0xcccccc             // at k_encoder_guard, as long as nothing has overwritten the program

// At k_program_command: orders to the program of the effects, and the size of the image that comes with the library
#define k_command_copy        2
#define k_command_start       3
#define k_default_image_size  0x5cc

#ifndef k_chip_has_a_place                    // else the linker is told where it lies: `symbols` in native/build.py
s_chip g_chip __attribute__((aligned(4096)));
#endif

#define REGISTER(offset) g_chip.window[(offset) / 4]

// ---- memory

static uint32_t *dword_at(uint32_t physical) { return (uint32_t *)chip_at(physical & ~3u); }

uint32_t *chip_voice_registers(uint32_t voice) { return dword_at(REGISTER(APU_VOICES_ADDRESS) + voice * 0x80); }

// FNV-1a over the bytes the chip sees, in physical address order.
uint32_t chip_sum(uint32_t physical, uint32_t size)
{
	uint32_t sum = 2166136261u, i;

	for (i = 0; i < size; i++)
		sum = (sum ^ *chip_at(physical + i)) * 16777619u;
	return sum;
}

// The memory of the first signal processor at an offset in it, through its page table.
static uint32_t *effects_memory(uint32_t offset)
{
	return dword_at(*dword_at(REGISTER(APU_EFFECTS_PAGES_ADDRESS) + (offset >> 12) * 8) + (offset & 0xfff));
}

// ---- reports to the library

static void interrupt(uint32_t bits) { REGISTER(APU_INTERRUPTS) |= bits; }

// Writes notification `which` of a voice, as s_notification has it: the state in the last byte, and before it whether the envelope still runs.
static void notify(uint32_t voice, uint32_t which, uint32_t envelope_runs)
{
	uint8_t *notification = chip_at(REGISTER(APU_NOTIFICATIONS_ADDRESS) + (2 + voice * 4 + which) * 16);

	notification[14] = (uint8_t)envelope_runs;
	notification[15] = 1;
	interrupt(k_interrupt_voices);
}

// Stops the front end at the method that says which voice has ended, if there is one to be reported and the last one was dealt with.
static void report_ended(void)
{
	if (g_chip.ended_count && !(REGISTER(APU_FRONT_END) & k_front_end_stopped))
	{
		REGISTER(APU_TRAPPED_METHOD) = k_method_voice_ended;
		REGISTER(APU_TRAPPED_VALUE) = g_chip.ended[0];
		REGISTER(APU_FRONT_END) |= k_front_end_trapped | k_front_end_stopped;
		memmove(g_chip.ended, g_chip.ended + 1, --g_chip.ended_count * sizeof(g_chip.ended[0]));
		interrupt(k_interrupt_front_end);
	}
}

static void end_voice(uint32_t number)
{
	g_chip.voices[number].runs = 0;
	notify(number, 3, 0);
	if (g_chip.ended_count < k_chip_voices)
		g_chip.ended[g_chip.ended_count++] = number;
}

uint32_t chip_interrupts(void)
{
	uint32_t pending = REGISTER(APU_INTERRUPTS) & REGISTER(APU_INTERRUPTS_ENABLED) & ~(uint32_t)k_interrupt_any, lines = 0;

	if (pending && (REGISTER(APU_INTERRUPTS_ENABLED) & 1))
		lines |= 1u << k_processor_interrupt;
	if (*(uint32_t *)&g_chip.codec[k_codec_global_status] & k_global_status_interrupts)
		lines |= 1u << k_codec_interrupt;
	return lines;
}

// ---- voices

// Returns by how much the position grows with each sample at 48,000 a second, in 1/65536 of a sample: 65536 for pitch 0, and twice as much for
// each 4096 more.
uint32_t chip_step(int32_t pitch)
{
	// 2 to the power of 1/2, 1/4, .. 1/4096, with 30 bits behind the point
	static const uint32_t roots[12] = { 1518500250, 1276901417, 1170923762, 1121280436, 1097253708, 1085434106, 1079572136, 1076653033, 1075196443,
		1074468888, 1074105294, 1073923544 };
	int32_t octave = pitch >> 12;
	uint64_t step = 1u << 30;
	uint32_t i;

	for (i = 0; i < 12; i++)
	{
		if (pitch & 0x800 >> i)
			step = step * roots[i] >> 30;
	}
	return (uint32_t)(octave >= 0 ? step << octave >> 14 : step >> (14 - octave));
}

static void set_envelope_phase(s_chip_voice *voice, uint32_t phase)
{
	voice->phase = phase;
	voice->phase_frames = 0;
	voice->level_before = voice->level;
}

// Moves the two oscillators of a voice on by a frame. Each waits for its delay, and then turns by its speed in every frame.
static void move_oscillators(s_chip_voice *voice, const uint32_t *registers)
{
	uint32_t i;

	for (i = 0; i < 2; i++)
	{
		if (voice->waits[i])
			voice->waits[i]--;
		else
			voice->turns[i] = (voice->turns[i] + (registers[k_voice_lfo_delta] >> (12 + i * 10) & 0x3ff)) & 0xffff;
	}
}

// An oscillator goes up and down on straight lines, and begins in the middle, on its way up.
int32_t chip_oscillator(uint32_t number, uint32_t which)
{
	int32_t turn = (int32_t)g_chip.voices[number].turns[which];

	return turn < k_oscillator_full ? turn : turn < 3 * k_oscillator_full ? 2 * k_oscillator_full - turn : turn - 4 * k_oscillator_full;
}

// Returns the pitch of a voice in this frame: the one that the library has set, moved by both oscillators.
static int32_t pitch_of(uint32_t number, const uint32_t *registers)
{
	int32_t pitch = (int32_t)registers[k_voice_next_and_pitch] >> 16;

	pitch += (int8_t)(registers[k_voice_lfo_amount] >> 8) * k_oscillator_pitch * chip_oscillator(number, 0) / k_oscillator_full;
	pitch += (int8_t)(registers[k_voice_lfo_amount] >> 24) * k_oscillator_pitch * chip_oscillator(number, 1) / k_oscillator_full;
	return pitch < INT16_MIN ? INT16_MIN : pitch > INT16_MAX ? INT16_MAX : pitch;
}

// Returns the level of an envelope whose release has begun to sink `t` frames ago. It sinks as a bell dies away, by the same share of itself in each frame:
// after 2 * `release` frames the e-th part is left, 0.37. From k_release_line * `release` frames on a straight line leads to 0.
static uint32_t release_level(uint32_t level, uint32_t release, uint32_t t)
{
	uint32_t line = k_release_line * release, end = k_release_end * release, curved = t < line ? t : line;

	if (t >= end)
		return 0;
	level = (uint32_t)((uint64_t)level * chip_step(-(int32_t)(curved * k_pitch_of_e / (2 * release))) >> 16);
	return t < line ? level : level * (end - t) / (end - line);
}

// Moves the envelope for the volume on by a frame. Its times count in 16 frames, 512 samples. In each phase but the release the level moves on a straight line.
static void move_envelope(s_chip_voice *voice, const uint32_t *registers)
{
	uint32_t attack = registers[k_voice_envelope_2_attack] & 0xfff, delay = registers[k_voice_envelope_2_attack] >> 12 & 0xfff;
	uint32_t decay = registers[k_voice_envelope_2_decay] & 0xfff, hold = registers[k_voice_envelope_2_decay] >> 12 & 0xfff;
	uint32_t release = registers[k_voice_lfo_delta] & 0xfff;
	uint32_t sustain = (registers[k_voice_envelope_2_decay] >> 24) * k_envelope_full / 255;
	uint32_t length, to, now;

	switch (voice->phase)
	{
	case _envelope_delay:   length = delay * 16;   to = 0;               break;
	case _envelope_attack:  length = attack * 16;  to = k_envelope_full; break;
	case _envelope_hold:    length = hold * 16;    to = k_envelope_full; break;
	case _envelope_decay:   length = decay * 16;   to = sustain;         break;
	case _envelope_release:                       // it holds its level for one frame, and then begins to sink
		now = voice->phase_frames++;
		if (now > 0)
			voice->level = release_level(voice->level_before, release, now);
		if (now > 0 && now >= k_release_end * release)
			set_envelope_phase(voice, _envelope_ended);
		return;
	default:
		return;               // it stays at its level
	}
	now = ++voice->phase_frames;
	if (now < length)
		voice->level = (uint32_t)(voice->level_before + ((int64_t)to - voice->level_before) * now / length);
	else
	{
		voice->level = to;
		set_envelope_phase(voice, voice->phase + 1);
	}
}

// A part packs the first piece index above its 8-bit count. Each piece has two registers.
static uint32_t piece_address(uint32_t part, uint32_t index)
{
	return REGISTER(APU_PIECES_ADDRESS) + ((part >> 8) + index) * 8;
}

// Return whether this part still has samples. Store the physical address of the current pair of registers in *piece.
static int stream_plays(const s_chip_voice *voice, const uint32_t *registers, uint32_t *piece)
{
	uint32_t part = registers[k_voice_part_0 + voice->part];

	*piece = piece_address(part, voice->piece);
	return voice->part_waits[voice->part] && voice->piece < (part & 0xff);
}

// Goes on to the next piece of a stream; after the last one of a part, to the other part.
static void next_piece(uint32_t number, s_chip_voice *voice, const uint32_t *registers)
{
	if (++voice->piece >= (registers[k_voice_part_0 + voice->part] & 0xff))
	{
		voice->part_waits[voice->part] = 0;
		notify(number, voice->part, voice->phase != _envelope_ended);
		voice->part ^= 1;
		voice->piece = 0;
	}
}

// Returns where a buffer goes on that has come to a position behind its last sample and plays a loop.
static uint32_t back_in_loop(const uint32_t *registers, uint32_t position)
{
	uint32_t start = registers[k_voice_loop_start], last = registers[k_voice_last_sample];

	return last >= start ? start + (position - last - 1) % (last - start + 1) : start;
}

uint32_t chip_piece(uint32_t number, const s_chip_place *place)
{
	const uint32_t *registers = chip_voice_registers(number);

	if (!(registers[k_voice_format] & k_format_stream))
		return 0;
	return piece_address(registers[k_voice_part_0 + place->part], place->piece);
}

int chip_find_sample(uint32_t number, s_chip_place *place)
{
	const s_chip_voice *voice = &g_chip.voices[number];
	const uint32_t *registers = chip_voice_registers(number);

	if (!(registers[k_voice_format] & k_format_stream))
	{
		if (place->position > registers[k_voice_last_sample])
		{
			if (!(registers[k_voice_format] & k_format_loops))
				return 0;
			place->position = back_in_loop(registers, place->position);
		}
		return 1;
	}
	for (;;)
	{
		if (!voice->part_waits[place->part])
			return 0;
		if (place->piece >= (registers[k_voice_part_0 + place->part] & 0xff))
		{
			if (place->part != voice->part)       // behind the other part comes this one, but with new pieces that are not there yet
				return 0;
			place->part ^= 1;
			place->piece = 0;
			continue;
		}
		uint32_t length = *dword_at(chip_piece(number, place) + 4) & 0xffff;
		if (place->position < length)
			return 1;
		place->position -= length;
		place->piece++;
	}
}

// Plays up to 32 samples of a voice. The mixer hears each position if mixing is on. A mix bin voice skips the sample loop.
static void play_voice(uint32_t number)
{
	s_chip_voice *voice = &g_chip.voices[number];
	uint32_t *registers = chip_voice_registers(number);
	uint32_t format = registers[k_voice_format], position = registers[k_voice_position] & k_position_mask;
	uint32_t step, previous_step, t, piece = 0;

	registers[k_voice_state] &= ~(uint32_t)k_state_new;
	if (voice->stops && !g_chip.ignores_stops)
	{
		end_voice(number);
		return;
	}
	if (voice->paused)
		return;
	move_envelope(voice, registers);
	step = chip_step(pitch_of(number, registers));
	// Interpolate the sample step across this frame, from the previous step or the current one on the first frame.
	previous_step = voice->step ? voice->step : step;
	voice->step = step;
	for (t = 0; t < k_chip_frame && voice->runs && !(format & k_format_mixes); t++)
	{
		if ((format & k_format_stream) && !stream_plays(voice, registers, &piece))
		{
			if (!(format & k_format_stays))
				end_voice(number);
			voice->moved = 0;     // it waits for the next part
			break;
		}
		if (g_chip.mixes)
		{
			const s_chip_place place = { position, voice->part, voice->piece };

			mixer_hear(number, t, &place, voice->moved, voice->fraction);
		}
		voice->fraction += (uint32_t)(previous_step + ((int64_t)step - previous_step) * (t + 1) / k_chip_frame);
		voice->moved = voice->fraction >> 16;
		position += voice->moved;
		voice->fraction &= 0xffff;
		if (format & k_format_stream)
		{
			while (stream_plays(voice, registers, &piece) && position >= (*dword_at(piece + 4) & 0xffff))
			{
				position -= *dword_at(piece + 4) & 0xffff;
				next_piece(number, voice, registers);
			}
		}
		else if (position > registers[k_voice_last_sample])
		{
			if (format & k_format_loops)
				position = back_in_loop(registers, position);
			else
				end_voice(number);
		}
	}
	registers[k_voice_position] = position;
	if (g_chip.mixes)
		mixer_voice(number);
	move_oscillators(voice, registers);
	if (voice->phase == _envelope_ended && voice->runs && !(format & k_format_stays) && !g_chip.ignores_stops)
		end_voice(number);
}

// Play each linked list. Rotate the reported position among the first four entries to model an interrupt during playback.
// A short list can end before that position. In that case both registers report no voice.
static void play_lists(void)
{
	uint32_t list, count, number, next;

	for (list = 0; list < k_chip_lists; list++)
	{
		uint32_t registers = list * APU_LIST_STRIDE;
		uint32_t current = k_voice_number_none, following = k_voice_number_none;

		number = REGISTER(APU_LIST_TOP + registers);
		for (count = 0; number < k_chip_voices && count < k_chip_voices; count++, number = next)
		{
			next = chip_voice_registers(number)[k_voice_next_and_pitch] & k_voice_number_mask;
			if (count == g_chip.frames % 4)
			{
				current = number;
				following = next;
			}
			if (g_chip.voices[number].runs)
				play_voice(number);
			if (next == number)
				break;
		}
		REGISTER(APU_LIST_CURRENT + registers) = current;
		REGISTER(APU_LIST_NEXT + registers) = following;
	}
}

// Puts a voice into a list, at the place that APU_VOICE_PLACE has named, and starts it. `value`: what was written to APU_VOICE_START, the number of the
// voice and, in the highest four bits, the mode of its envelope.
static void start_voice(uint32_t value)
{
	uint32_t number = value & (k_chip_voices - 1), place = REGISTER(APU_VOICE_PLACE), *registers = chip_voice_registers(number), *link;
	uint32_t next;
	s_chip_voice *voice = &g_chip.voices[number];

	if ((place & k_voice_number_mask) == k_voice_number_none)
	{
		uint32_t *top = &REGISTER(APU_LIST_TOP + ((place >> 16 & 3) - 1) % k_chip_lists * APU_LIST_STRIDE);

		next = *top;
		*top = number;
	}
	else
	{
		link = &chip_voice_registers(place & (k_chip_voices - 1))[k_voice_next_and_pitch];
		next = *link & k_voice_number_mask;
		*link = (*link & ~(uint32_t)k_voice_number_mask) | number;
	}
	registers[k_voice_next_and_pitch] = (registers[k_voice_next_and_pitch] & ~(uint32_t)k_voice_number_mask) | (next & k_voice_number_mask);
	registers[k_voice_state] |= k_state_new;
	registers[k_voice_position] = 0;
	voice->runs = 1;
	voice->stops = voice->fraction = voice->step = voice->moved = voice->part = voice->piece = 0;
	voice->waits[0] = registers[k_voice_lfo_delay] & 0x7fff;
	voice->waits[1] = registers[k_voice_lfo_delay] >> 16 & 0x7fff;
	voice->turns[0] = voice->turns[1] = 0;
	voice->envelope_mode = value >> 28;
	voice->level = voice->envelope_mode ? 0 : k_envelope_full;
	set_envelope_phase(voice, voice->envelope_mode == 0 ? _envelope_sustain : voice->envelope_mode == 1 ? _envelope_delay : _envelope_attack);
	mixer_start(number);
}

// Writes a register of the voice that APU_VOICE names. Returns 0 if the offset is not that of such a register.
static int write_voice(uint32_t offset, uint32_t value)
{
	static const struct { uint32_t offset, place; } places[] = {
		{ APU_VOICE_MIXBINS, k_voice_mixbins }, { APU_VOICE_FORMAT, k_voice_format },
		{ APU_VOICE_ENVELOPE_2_ATTACK, k_voice_envelope_2_attack }, { APU_VOICE_ENVELOPE_2_DECAY, k_voice_envelope_2_decay },
		{ APU_VOICE_ENVELOPE_ATTACK, k_voice_envelope_attack }, { APU_VOICE_ENVELOPE_DECAY, k_voice_envelope_decay },
		{ APU_VOICE_MODES, k_voice_modes }, { APU_VOICE_HEAD_FILTER, k_voice_head_filter },
		{ APU_VOICE_PART_0, k_voice_part_0 }, { APU_VOICE_PART_1, k_voice_part_1 },
		{ APU_VOICE_VOLUMES_0, k_voice_volumes }, { APU_VOICE_VOLUMES_1, k_voice_volumes + 1 }, { APU_VOICE_VOLUMES_2, k_voice_volumes + 2 },
		{ APU_VOICE_LFO_DELAY, k_voice_lfo_delay }, { APU_VOICE_LFO_DELTA, k_voice_lfo_delta }, { APU_VOICE_LFO_AMOUNT, k_voice_lfo_amount },
		{ APU_VOICE_FILTER_0, k_voice_filter_0 }, { APU_VOICE_FILTER_1, k_voice_filter_1 }, { APU_VOICE_SAMPLES, k_voice_samples },
		{ APU_VOICE_LOOP_START, k_voice_loop_start }, { APU_VOICE_LAST_SAMPLE, k_voice_last_sample }, { APU_VOICE_POSITION, k_voice_position },
		{ APU_VOICE_PITCH, k_voice_next_and_pitch } };
	uint32_t number = REGISTER(APU_VOICE) & (k_chip_voices - 1), i;
	uint32_t *registers = chip_voice_registers(number);

	for (i = 0; i < sizeof(places) / sizeof(places[0]); i++)
	{
		if (places[i].offset != offset)
			continue;
		if (offset == APU_VOICE_PITCH)         // the low half stays: it is the voice after this one
			value = (value & ~(uint32_t)k_voice_number_mask) | (registers[k_voice_next_and_pitch] & k_voice_number_mask);
		registers[places[i].place] = value;
		if (offset == APU_VOICE_POSITION)
			g_chip.voices[number].fraction = g_chip.voices[number].moved = 0;
		if (offset == APU_VOICE_PART_0 || offset == APU_VOICE_PART_1)
			g_chip.voices[number].part_waits[offset == APU_VOICE_PART_1] = (value & 0xff) != 0;
		return 1;
	}
	return 0;
}

// ---- the signal processors

// Carries out an order of the library to the program of the effects, if there is one.
static void run_effects(void)
{
	uint32_t *command, code_count, i;

	if (REGISTER(APU_EFFECTS_RESET) != k_signal_processor_runs || !REGISTER(APU_EFFECTS_PAGE_COUNT))
		return;
	command = effects_memory(k_program_command);
	code_count = *effects_memory(k_program_code_count);
	if (*command == k_command_copy)
	{
		uint32_t to = k_effects_states / 4 + *effects_memory(k_program_to), from = *effects_memory(k_program_from);

		for (i = 0; i < *effects_memory(k_program_data_count); i++)
			g_chip.window[(to + i) % (k_chip_window_size / 4)] = *effects_memory(from + i * 4);
	}
	else if (*command == k_command_start)      // the code goes behind the library's own, the data to the start of its memory
	{
		for (i = 0; i < code_count; i++)
			g_chip.window[(APU_EFFECTS_CODE + k_default_image_size) / 4 + i] = *effects_memory(k_program_code + i * 4);
		for (i = 0; i < *effects_memory(k_program_data_count); i++)
			g_chip.window[k_effects_states / 4 + i] = *effects_memory(k_program_code + (code_count + i) * 4);
	}
	*command = 0;
}

// ---- the codec, whose bus master plays the rings

// Its two channels, _output_analog and _output_digital: where their registers begin, as in g_channel_registers (src/dsound/output.cpp), and their bits in
// the register k_codec_global_status.
static const struct { uint32_t registers, interrupt; } k_channels[2] = { { 0x10, 0x40 }, { 0x70, 0x10 } };

static uint8_t *codec_channel(uint32_t index) { return &g_chip.codec[k_codec_channels + k_channels[index].registers]; }

// Advance each running output by up to 32 stereo pairs of 16-bit samples. Signal each completed block and wrap after the last.
static void play_codec(void)
{
	uint32_t index;

	for (index = 0; index < 2; index++)
	{
		uint8_t *channel = codec_channel(index);
		uint32_t *left = &g_chip.blocks_left[index];

		if (!(channel[k_channel_control] & k_channel_control_run))
			continue;
		if (*left == 0)
			*left = (dword_at(*(uint32_t *)&channel[k_channel_blocks] + channel[k_channel_current] * 8)[1] & 0xffff) * 2;
		*left = *left > k_chip_frame * 4 ? *left - k_chip_frame * 4 : 0;
		if (*left == 0)
		{
			channel[k_channel_current] = channel[k_channel_current] == channel[k_channel_last] ? 0 : (uint8_t)(channel[k_channel_current] + 1);
			channel[k_channel_status] |= k_channel_status_block_done;
			*(uint32_t *)&g_chip.codec[k_codec_global_status] |= k_channels[index].interrupt;
		}
	}
}

static void write_codec(uint32_t offset, uint32_t value, uint32_t size)
{
	uint8_t *place = &g_chip.codec[offset];
	uint32_t old = 0, index;

	memcpy(&old, place, size);
	if (offset == k_codec_global_status)       // a bit that is written is cleared
		value = old & ~value;
	if (offset == k_codec_global_control && !g_chip.codec_is_dead && (value & k_global_control_run))
		*(uint32_t *)&g_chip.codec[k_codec_global_status] |= k_global_status_ready;
	for (index = 0; index < 2; index++)
	{
		uint32_t channel = (uint32_t)(codec_channel(index) - g_chip.codec);

		if (offset == channel + k_channel_status)
			value = old & ~(value & ~(uint32_t)k_channel_status_stopped);
		if (offset == channel + k_channel_control)
		{
			if (value & k_channel_control_reset)      // is done at once
			{
				memset(&g_chip.codec[channel], 0, 0x10);
				g_chip.blocks_left[index] = 0;
				value = 0;
			}
			g_chip.codec[channel + k_channel_status] = value & k_channel_control_run ? 0 : k_channel_status_stopped;
		}
	}
	memcpy(place, &value, size);
}

// ---- what the library calls

uint32_t chip_read(uint32_t address, uint32_t size)
{
	uint32_t value = 0;

	if (address - APU_BASE < k_chip_window_size)
	{
		value = REGISTER(address - APU_BASE);
		if (address - APU_BASE == APU_INTERRUPTS && (chip_interrupts() & 1u << k_processor_interrupt))
			value |= k_interrupt_any;
	}
	else if (address - k_codec_base < k_chip_codec_size)
		memcpy(&value, &g_chip.codec[address - k_codec_base], size);
	return value;
}

void chip_write(uint32_t address, uint32_t value, uint32_t size)
{
	uint32_t offset = address - APU_BASE;

	if (offset == APU_UNKNOWN_SWITCHES)        // only bits 0 and 3 mean something
		value &= 9;
	if (g_chip.log_count < k_chip_log_size)
	{
		g_chip.log[g_chip.log_count][0] = address;
		g_chip.log[g_chip.log_count][1] = size;
		g_chip.log[g_chip.log_count][2] = value;
	}
	g_chip.log_count++;
	if (address - k_codec_base < k_chip_codec_size)
	{
		write_codec(address - k_codec_base, value, size);
		return;
	}
	if (offset >= k_chip_window_size || write_voice(offset, value))
		return;
	if (offset == APU_INTERRUPTS)              // a bit that is written is cleared
	{
		REGISTER(offset) &= ~value;
		return;
	}
	REGISTER(offset) = value;
	if (offset - APU_HEAD_FILTER_VALUES <= APU_HEAD_FILTER_LAST - APU_HEAD_FILTER_VALUES)
		g_chip.head_filters[REGISTER(APU_HEAD_FILTER) % (2 * k_chip_voices)][(offset - APU_HEAD_FILTER_VALUES) / 4] = value;
	else if (offset - APU_PIECE_ADDRESS < 64 * 8)
		*dword_at(REGISTER(APU_PIECES_ADDRESS) + REGISTER(APU_PIECE) * 8 + offset - APU_PIECE_ADDRESS) = value;
	else
	{
		switch (offset)
		{
		case APU_VOICE_START:
			start_voice(value);
			break;
		case APU_VOICE_STOP:
			g_chip.voices[value & (k_chip_voices - 1)].stops = 1;
			break;
		case APU_VOICE_RELEASE:
			set_envelope_phase(&g_chip.voices[value & (k_chip_voices - 1)], _envelope_release);
			break;
		case APU_VOICE_PAUSE:
			g_chip.voices[value & (k_chip_voices - 1)].paused = (value & k_voice_paused) != 0;
			break;
		case APU_RUN:
			if (value == 0)                    // the start of a new device: the last one has switched the voices off, and nothing in the library
				REGISTER(APU_VOICES_ON) = 1;   // switches them on again, so a chip has to do that itself
			break;
		case APU_FRONT_END:
			if (!(value & k_front_end_stopped))
				REGISTER(offset) &= ~(uint32_t)k_front_end_trapped;
			report_ended();
			break;
		case APU_HOLD:
			if (!(value & 1) && REGISTER(APU_MARK_ADDRESS))
				*dword_at(REGISTER(APU_MARK_ADDRESS)) = REGISTER(APU_MARK_VALUE);
			break;
		case APU_ASK_NOTIFICATION:
			chip_at(REGISTER(APU_NOTIFICATIONS_ADDRESS))[15] = 1;
			break;
		case APU_PAGE_ADDRESS:
			*dword_at(REGISTER(APU_PAGES_ADDRESS) + REGISTER(APU_PAGE) * 8) = value;
			break;
		case APU_ENCODER_RESET:
			if (value == k_signal_processor_runs)
				REGISTER(k_encoder_guard) = k_guard_is_whole;
			break;
		}
	}
}

static void play_frame(void)
{
	g_chip.frames++;
	if ((REGISTER(APU_RUN) & k_run_on) && REGISTER(APU_VOICES_ON))
	{
		play_lists();
		report_ended();
		if (g_chip.mixes)
			mixer_frame();
	}
	run_effects();
	play_codec();
}

// While the library waits in an empty loop the chip goes on alone (chip_wait). Then it is ahead, and waits here for the others.
void chip_go_to(uint64_t time)
{
	if (time < g_chip.time)
		return;
	g_chip.time = time;
	while (CHIP_FRAME_TIME(g_chip.frames + 1) <= time)
		play_frame();
}

void chip_wait(void)
{
	chip_go_to(CHIP_FRAME_TIME(g_chip.frames + 1));
}

void chip_reset(void)
{
	memset(&g_chip, 0, sizeof(g_chip));
	REGISTER(APU_QUEUE_ROOM) = k_queue_size;   // always: nothing waits in the queue
	REGISTER(APU_VOICES_ON) = 1;
	REGISTER(APU_FRONT_END) = k_front_end_stopped;
	mixer_reset();
}
