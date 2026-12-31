// The mixer of the made-up chip, see mixer.h. The way of a sample: mixer_hear finds it in the memory and turns it into a number from -1 to 1;
// mixer_voice sends it through envelope and filters and adds it to the mix bins with their volumes; mixer_frame makes left and right of the mix bins.
#include <math.h>
#include <string.h>
#include "mixer.h"
typedef uint32_t dword;
typedef uint16_t word;
typedef uint8_t byte;
#include "../../../include/dsound_registers.h"       // that of the console, not the copy with chip_registers.h

#define k_returns_page 0x7ff                  // the entry of the voices' page table for what the effects return: include/dsound_hardware.h
#define k_volumes 8                           // mix bins into which a voice plays
#define k_silent 0xfff                        // a volume of 12 bits: how many 1/64 of a decibel it lies below full strength
#define k_first_voices 64                     // those that can be placed in space
#define k_taps 31                             // of the filter for an ear
#define k_history 128                         // samples that a filter for an ear can look back: its taps, and 63 for the delay
#define k_ear_scale (1.0f / 256.0f)           // of a tap; nothing shows the true one

#define k_format_reads_mixbin 0x4000000       // of APU_VOICE_FORMAT: plays the last mix bin, not samples
#define k_format_loops        0x2000000
#define k_format_stereo       0x8000000
#define k_format_size_shift   28
enum { k_samples_8 = 0, k_samples_16 = 5, k_samples_packed = 10, k_samples_24 = 14 };          // there; 24 bits lie in four bytes
#define k_filter_mode(modes)  ((modes) >> 16 & 3)
#define k_filter_low_pass     1               // k_filter_mode: a low-pass filter for each channel. 2 is an equalizer for each, which is missing here,
#define k_filter_both         3               // and 3 is both for a sound of one channel, one after the other; two channels pass it unchanged

// Where the samples of a voice lie, and in which form.
typedef struct s_source
{
	uint32_t address;                         // for a buffer as the chip's page table shows it, for a stream a physical one
	uint32_t through_table;
	uint32_t channels;                        // that lie side by side
	uint32_t bytes;                           // of a sample; 0 = compressed
	uint32_t bits;                            // of a sample of four bytes: 24 or 32
} s_source;

// Compressed samples come in blocks of 64 for each channel.
typedef struct s_block { uint32_t number, is_valid; float samples[2][64]; } s_block;

typedef struct s_mixer_voice
{
	float heard[2][k_chip_frame];             // of this frame: left and right, or one channel in the first
	s_block blocks[2];                        // compressed blocks that were unpacked: an even one and an odd one,
	uint32_t piece;                           // of this piece
	float low[2], band[2];                    // the low-pass filter of each channel
	float direct, reverb;                     // those of a voice in space: of what is heard directly, and of what goes to the reverb
	float history[k_history];                 // of a voice in space: the last samples, for the filters of the ears
	uint32_t history_at;
	float level;                              // of the envelope at the end of the last frame
} s_mixer_voice;

void (*g_mixer_effects)(float bins[k_mixbins][k_chip_frame]);
static s_mixer_voice g_voices[k_chip_voices];
static float g_bins[k_mixbins][k_chip_frame];
static uint32_t g_filled;                     // a bit for each mix bin into which something has played in this frame
static uint32_t g_returned;                   // and for each whose sum write_returns has written the last time

// How loud each mix bin is on the left and on the right. On the console the program of the effects makes this mix, for up to six speakers.
static const float g_bin_sides[10][2] = {
	{ 1.0f, 0.0f }, { 0.0f, 1.0f },           // front left and right
	{ 0.7f, 0.7f }, { 0.7f, 0.7f },           // center, low frequencies
	{ 1.0f, 0.0f }, { 0.0f, 1.0f },           // back left and right
	{ 1.0f, 0.0f }, { 0.0f, 1.0f },           // sounds in space, front
	{ 1.0f, 0.0f }, { 0.0f, 1.0f },           // and rear
};

// ---- samples out of the memory

static const uint8_t *source_at(const s_source *source, uint32_t offset)
{
	uint32_t address = source->address + offset;

	if (source->through_table)
	{
		uint32_t table = g_chip.window[APU_PAGES_ADDRESS / 4];

		address = *(const uint32_t *)chip_at(table + (address >> 12) * 8) + (address & 0xfff);
	}
	return chip_at(address);
}

// Unpacks a block of IMA ADPCM, a public format: for each channel the first sample and a number for the size of the steps, then 4 bits for the step to
// each of the other 63, 8 of one channel after 8 of the other. The last 4 bits belong to no sample.
static void unpack_block(const s_source *source, uint32_t number, float samples[2][64])
{
	static const int8_t index_changes[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };
	static const int16_t steps[89] = { 7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107,
		118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552,
		1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899,
		15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767 };
	uint32_t start = number * 36 * source->channels, channel, i;

	for (channel = 0; channel < source->channels && channel < 2; channel++)
	{
		int value = (int16_t)(*source_at(source, start + channel * 4) | *source_at(source, start + channel * 4 + 1) << 8);
		int index = *source_at(source, start + channel * 4 + 2);

		for (i = 0; i < 64; i++)
		{
			uint32_t place = start + source->channels * 4 + i / 8 * 4 * source->channels + channel * 4 + i % 8 / 2;
			int code = *source_at(source, place) >> (i & 1) * 4 & 15, step, change;

			samples[channel][i] = value / 32768.0f;
			index = index < 0 ? 0 : index > 88 ? 88 : index;
			step = steps[index];
			change = step >> 3;
			if (code & 4)
				change += step;
			if (code & 2)
				change += step >> 1;
			if (code & 1)
				change += step >> 2;
			value += code & 8 ? -change : change;
			value = value < -32768 ? -32768 : value > 32767 ? 32767 : value;
			index += index_changes[code & 7];
		}
	}
}

// Returns sample `position` of a channel, 0 or 1, as a number from -1 to 1.
static float take_sample(s_mixer_voice *voice, const s_source *source, uint32_t channel, uint32_t position)
{
	const uint8_t *at;

	if (source->bytes == 0)
	{
		s_block *block = &voice->blocks[position / 64 & 1];

		if (!block->is_valid || block->number != position / 64)
		{
			block->is_valid = 1;
			block->number = position / 64;
			unpack_block(source, position / 64, block->samples);
		}
		return block->samples[channel][position % 64];
	}
	at = source_at(source, (position * source->channels + channel) * source->bytes);
	switch (source->bytes)
	{
	case 1:                                   // from 0 to 255
		return (*at - 128) / 128.0f;
	case 2:
		return (int16_t)(at[0] | at[1] << 8) / 32768.0f;
	default:
		return (int32_t)((at[0] | at[1] << 8 | at[2] << 16 | (uint32_t)at[3] << 24) << (32 - source->bits)) / 2147483648.0f;
	}
}

void mixer_hear(uint32_t number, uint32_t t, uint32_t piece, uint32_t position, uint32_t fraction)
{
	const uint32_t *registers = chip_voice_registers(number);
	uint32_t format = registers[k_voice_format], last = registers[k_voice_last_sample], stereo, channel, next = position + 1;
	s_mixer_voice *voice = &g_voices[number];
	s_source source;

	if (piece)                                // see c_hardware_stream::piece_bits
	{
		static const uint8_t bytes[4] = { 1, 2, 0, 4 };
		const uint32_t *of_piece = (const uint32_t *)chip_at(piece);

		source.address = of_piece[0];
		source.through_table = 0;
		source.bytes = bytes[of_piece[1] >> 16 & 3];
		source.bits = 32;
		source.channels = (of_piece[1] >> 18 & 31) + 1;
		stereo = of_piece[1] >> 23 & 1;
		last = (of_piece[1] & 0xffff) - 1;
	}
	else
	{
		uint32_t size = format >> k_format_size_shift;

		source.address = registers[k_voice_samples];
		source.through_table = 1;
		source.bytes = size == k_samples_8 ? 1 : size == k_samples_16 ? 2 : size == k_samples_packed ? 0 : 4;
		source.bits = size == k_samples_24 ? 24 : 32;
		source.channels = (format >> 16 & 31) + 1;
		stereo = format & k_format_stereo;
	}
	if (next > last)
		next = !piece && (format & k_format_loops) ? registers[k_voice_loop_start] : last;
	if (piece != voice->piece)
	{
		voice->piece = piece;
		voice->blocks[0].is_valid = voice->blocks[1].is_valid = 0;
	}
	for (channel = 0; channel < (stereo ? 2u : 1u); channel++)
	{
		float from = take_sample(voice, &source, channel, position), to = take_sample(voice, &source, channel, next);

		voice->heard[channel][t] = from + (to - from) * (fraction / 65536.0f);
	}
}

// ---- volumes and filters

// Takes the eight volumes of a voice out of their three registers, see PACKED_VOLUMES in src/dsound/hardware_voice_sound.cpp, as factors.
static void unpack_volumes(const uint32_t *registers, float factors[k_volumes])
{
	uint32_t values[k_volumes] = { 0 }, i;

	for (i = 0; i < 3; i++)
	{
		uint32_t packed = registers[k_voice_volumes + i];

		values[2 * i] = packed >> 4 & 0xfff;
		values[2 * i + 1] = packed >> 20;
		values[6] |= (packed & 15) << 4 * i;
		values[7] |= (packed >> 16 & 15) << 4 * i;
	}
	for (i = 0; i < k_volumes; i++)
		factors[i] = values[i] == k_silent ? 0.0f : powf(10.0f, values[i] / -64.0f / 20.0f);
}

// Returns the number of one of the eight mix bins of a voice, see c_hardware_voice::compute_mixbins.
static uint32_t mixbin_of(const uint32_t *registers, uint32_t i)
{
	return i < 6 ? registers[k_voice_mixbins] >> (i * 5 + (i >= 3)) & 31 : registers[k_voice_format] >> (i - 6) * 5 & 31;
}

// A low-pass filter with resonance, a state variable filter. `frequency`: 4096 for each doubling, 0 = 8,000 Hz; it stands for twice the sine of half
// the angle that the frequency has in one sample. `damping`: 32768 = no resonance. The game makes both of hertz and decibels.
static void low_pass(float *samples, float *low, float *band, uint32_t frequency, uint32_t damping)
{
	float f = powf(2.0f, (int16_t)frequency / 4096.0f), d = damping / 32768.0f;
	int t;

	for (t = 0; t < k_chip_frame; t++)
	{
		*low += f * *band;
		*band += f * (samples[t] - *low - d * *band);
		samples[t] = *low;
	}
}

// The low-pass filter of a voice in space: `pole` is a part of 65536, 0 changes nothing (low_pass_pole in src/dsound/reverb.cpp).
static void one_pole(const float *in, float *out, float *state, uint32_t pole)
{
	float p = pole / 65536.0f;
	int t;

	for (t = 0; t < k_chip_frame; t++)
		out[t] = *state = in[t] * (1.0f - p) + *state * p;
}

// What the left (0) or the right ear (1) hears of a voice in space, from the last samples in `history`: 31 of them, each with a factor, and for the
// ear that is turned away from the sound later ones. See c_hardware_voice::update_head_filter.
static void hear_with_ear(const s_mixer_voice *voice, const uint32_t *filter, uint32_t ear, float *out)
{
	int32_t delay = (int32_t)filter[15] >> 25;                    // above 0 the left ear hears it later, below 0 the right one
	uint32_t late = ear == 0 ? (delay > 0 ? delay : 0) : (delay < 0 ? -delay : 0), t, i;

	for (t = 0; t < k_chip_frame; t++)
	{
		uint32_t now = voice->history_at + t - k_chip_frame - late;
		float sum = 0.0f;

		for (i = 0; i < k_taps; i++)
		{
			uint32_t tap = filter[i / 2] >> (i % 2 * 16 + ear * 8) & 0xff;             // the highest bit is the sign

			sum += (tap & 0x80 ? -(float)(tap & 0x7f) : (float)tap) * voice->history[(now - i) % k_history];
		}
		out[t] = sum * k_ear_scale;
	}
}

static void add_to_bin(uint32_t bin, const float *samples, float factor)
{
	int t;

	if (factor == 0.0f)
		return;
	g_filled |= 1u << bin;
	for (t = 0; t < k_chip_frame; t++)
		g_bins[bin][t] += samples[t] * factor;
}

// Plays a voice in space: each ear hears it in its own way, and the reverb gets it as well. Four mix bins are for the ears, the first two of them for the
// left one.
static void play_in_space(s_mixer_voice *voice, const uint32_t *registers, const float factors[k_volumes])
{
	uint32_t bins_of_ears = g_chip.window[APU_SPACE_MIXBINS / 4], filters = registers[k_voice_filter_1], i, t;
	float direct[k_chip_frame], reverb[k_chip_frame], ears[2][k_chip_frame];

	one_pole(voice->heard[0], direct, &voice->direct, filters & 0xffff);
	one_pole(voice->heard[0], reverb, &voice->reverb, filters >> 16);
	for (t = 0; t < k_chip_frame; t++)
		voice->history[voice->history_at++ % k_history] = direct[t];
	for (i = 0; i < 2; i++)
		hear_with_ear(voice, g_chip.head_filters[registers[k_voice_head_filter] % (2 * k_chip_voices)], i, ears[i]);
	for (i = 0; i < k_volumes; i++)
	{
		uint32_t bin = mixbin_of(registers, i), ear_bin;

		for (ear_bin = 0; ear_bin < 4 && (bins_of_ears >> ear_bin * 8 & 0xff) != bin; ear_bin++) {}
		add_to_bin(bin, ear_bin < 4 ? ears[ear_bin / 2] : reverb, factors[i]);
	}
}

void mixer_voice(uint32_t number)
{
	s_mixer_voice *voice = &g_voices[number];
	const uint32_t *registers = chip_voice_registers(number);
	uint32_t format = registers[k_voice_format], modes = registers[k_voice_modes], stereo = format & k_format_stereo ? 1 : 0, i, t;
	uint32_t in_space = number < k_first_voices;
	float factors[k_volumes], level = g_chip.voices[number].level / (float)k_envelope_full;

	if (format & k_format_reads_mixbin)       // the voices that play into it came before this one
	{
		memcpy(voice->heard[0], g_bins[k_mixbins - 1], sizeof(voice->heard[0]));
		memset(g_bins[k_mixbins - 1], 0, sizeof(g_bins[0]));
	}

	// 1. The filter that the game has set, and the envelope, whose level changes on a straight line in the frame
	for (i = 0; i <= stereo; i++)
	{
		uint32_t coefficients = registers[(in_space ? 0 : i) + k_voice_filter_0];

		if (k_filter_mode(modes) == k_filter_low_pass || (k_filter_mode(modes) == k_filter_both && !in_space && !stereo))
			low_pass(voice->heard[i], &voice->low[i], &voice->band[i], coefficients & 0xffff, coefficients >> 16);
		for (t = 0; t < k_chip_frame; t++)
			voice->heard[i][t] *= voice->level + (level - voice->level) * (t + 1) / k_chip_frame;
	}
	voice->level = level;

	// 2. The volumes. The left channel goes to the first, third .. of the voice's mix bins, the right one to the others; one channel goes to all
	unpack_volumes(registers, factors);
	if (in_space)
		play_in_space(voice, registers, factors);
	else
	{
		for (i = 0; i < k_volumes; i++)
			add_to_bin(mixbin_of(registers, i), voice->heard[i & stereo], factors[i]);
	}
	memset(voice->heard, 0, sizeof(voice->heard));
}

// Writes the sums of the mix bins that the effects return into the memory from which buffers play them: 32 samples of 24 bits for each, in four bytes. The
// library has entered that memory into the page table when it started the chip. A sum of nothing is written only once, after the last one with a sound.
static void write_returns(void)
{
	uint32_t page = *(const uint32_t *)chip_at(g_chip.window[APU_PAGES_ADDRESS / 4] + k_returns_page * 8), bin, t;
	uint32_t filled = g_mixer_effects ? ~0u : g_filled, wanted = filled | g_returned;

	g_returned = filled;
	if (!page)
		return;
	for (bin = k_mixbin_returns; bin < k_mixbins - 1; bin++)
	{
		if (!(wanted >> bin & 1))
			continue;
		int32_t *samples = (int32_t *)chip_at(page + (bin - k_mixbin_returns) * k_chip_frame * 4);

		for (t = 0; t < k_chip_frame; t++)
		{
			float sample = g_bins[bin][t] < -1.0f ? -1.0f : g_bins[bin][t] > 0.9999999f ? 0.9999999f : g_bins[bin][t];

			samples[t] = (int32_t)(sample * 8388608.0f);
		}
	}
}

void mixer_frame(void)
{
	uint32_t t, side, bin;

	if (g_mixer_effects)
		g_mixer_effects(g_bins);
	write_returns();
	for (t = 0; t < k_chip_frame; t++)
	{
		for (side = 0; side < 2; side++)
		{
			float sum = 0.0f;

			for (bin = 0; bin < sizeof(g_bin_sides) / sizeof(g_bin_sides[0]); bin++)
				sum += g_bins[bin][t] * g_bin_sides[bin][side];
			sum = sum < -1.0f ? -1.0f : sum > 1.0f ? 1.0f : sum;
			g_chip.sound[g_chip.frames % k_chip_sound][t][side] = (int16_t)(sum * 32767.0f);
		}
	}
	memset(g_bins, 0, sizeof(g_bins));
	g_filled = 0;
}

void mixer_start(uint32_t number)
{
	memset(&g_voices[number], 0, sizeof(g_voices[number]));
	g_voices[number].level = g_chip.voices[number].level / (float)k_envelope_full;
}

void mixer_reset(void)
{
	memset(g_voices, 0, sizeof(g_voices));
	memset(g_bins, 0, sizeof(g_bins));
	g_filled = g_returned = 0;
}
