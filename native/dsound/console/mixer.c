// The mixer of the made-up chip, see mixer.h. The way of a sample: mixer_hear finds it in the memory, turns it into a number from -1 to 1, and calculates what
// lies between it and its neighbors; mixer_voice sends it through filters and envelope and adds it to the mix bins with their volumes; mixer_frame makes left
// and right of the mix bins.
#include <math.h>
#include <string.h>
#include "mixer.h"
typedef uint32_t dword;
typedef uint16_t word;
typedef uint8_t byte;
#include "../../../include/dsound_registers.h"       // that of the console, not the copy with chip_registers.h

#define k_returns_page 0x7ff                  // the entry of the voices' page table for what the effects return: include/dsound_hardware.h
#define k_bin_steps 8388608.0f                // a mix bin has 24 bits: its numbers go from -1 to just below 1 in steps of one part in so many

// Between two samples, see weigh
#define k_points 8                            // samples around a place, from which the sound there is calculated:
#define k_points_before 3                     // these, the one where the voice is, and four behind it
#define k_weight_steps 65536.0                // the weight of each is a whole number of steps of one part in so many

// The routes of a voice, each into a mix bin with a volume of its own, see volume_factor
#define k_volumes 8                           // routes
#define k_volume_steps 64                     // of a volume in a decibel. It has 12 bits and says how far a sound lies below full strength
#define k_silent 0xfff                        // the volume with which the library switches a route off
#define k_softest 48                          // decibels: up to here the volumes are those of whole decibels, and straight lines between them;
#define k_nothing 63                          // from there one straight line leads to silence here

// One unit of the depth of an oscillator
#define k_oscillator_volume 8                 // in 1/64 of a decibel for the volume,
#define k_oscillator_edge 256                 // and for the frequency of a filter in units of which 4096 double it

// Voices in space, see hear_with_ear
#define k_first_voices 64                     // those that can be placed in space
#define k_routes_to_an_ear 2                  // the first routes lead to the left ear, the next ones to the right one
#define k_routes_to_ears (2 * k_routes_to_an_ear)
#define k_taps 31                             // of the filter for an ear
#define k_whole_tap 2048.0f                   // the unit of a tap is one part in so many, see tap_size
#define k_latest 42                           // samples: a sound comes to one ear so much later than to the other at most
#define k_history 128                         // samples that a filter for an ear can look back: a frame, its taps, and the delay

// Bits of APU_VOICE_FORMAT
#define k_format_headroom(format) ((format) >> 13 & 7)                  // of a voice that plays a mix bin, like that of a bin. The library always sets 0
#define k_format_reads_mixbin 0x4000000       // plays the last mix bin, not samples
#define k_format_stereo       0x8000000
#define k_format_size_shift   28
enum { k_samples_8 = 0, k_samples_16 = 5, k_samples_packed = 10, k_samples_24 = 14 };          // there; 24 bits lie in four bytes

// and of APU_VOICE_MODES
#define k_filter_mode(modes)  ((modes) >> 16 & 3)
#define k_filter_low_pass     1               // k_filter_mode: a low-pass filter for each channel,
#define k_filter_peaking      2               // an equalizer for each, which makes the tones near a frequency louder or softer,
#define k_filter_both         3               // or both for a sound of one channel, one after the other. Two channels pass it unchanged, and so does a voice
                                              // in space
#define k_filter_quality(modes) ((modes) >> 18 & 7)                      // how narrow the equalizer is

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

// What the library can change while a voice plays. In each frame all of it moves on a straight line from the old values to the new ones (on_line), so that
// nothing clicks.
typedef struct s_mixer_values
{
	float level;                              // of the envelope
	float factors[k_volumes];                 // for the volume of each route
	float steps[2], damping[2];               // of the filters that the game sets, see low_pass,
	float gains[2], share;                    // and peaking: two filters, for two channels, or one after the other
	float poles[2];                           // of the two filters of a voice in space, see one_pole
	float taps[2][k_taps];                    // of the filter for each ear
	float later;                              // samples by which the left ear hears a sound later than the right one; below 0 it is the right one
} s_mixer_values;

typedef struct s_mixer_voice
{
	float heard[2][k_chip_frame];             // of this frame: left and right, or one channel in the first
	float row[2][k_points];                   // of each channel: the samples around the place where the voice is, in the order in which it plays them
	uint32_t known;                           // how many of them are there, from the one where the voice is on; the others are silence
	s_chip_place next;                        // of the sample behind these
	s_block blocks[2];                        // compressed blocks that were unpacked: an even one and an odd one,
	uint32_t piece;                           // of this piece
	float low[2], band[2];                    // the state of the filters that the game sets: what is below their frequency, and what is near it
	float direct, reverb;                     // those of a voice in space: of what is heard directly, and of what goes to the reverb
	float history[k_history];                 // of a voice in space: the last samples, for the filters of the ears
	uint32_t history_at;
	s_mixer_values values;                    // at the end of the last frame,
	uint32_t has_values;                      // if there was one
} s_mixer_voice;

void (*g_mixer_effects)(float bins[k_mixbins][k_chip_frame]);
static s_mixer_voice g_voices[k_chip_voices];
static float g_bins[k_mixbins][k_chip_frame];
static float g_decibels[k_softest + 1];       // the factor for each whole number of decibels below full strength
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

// Says where the samples are that a voice plays at a place. Returns whether it has two channels.
static int open_source(uint32_t number, const s_chip_place *place, s_source *source)
{
	const uint32_t *registers = chip_voice_registers(number);
	uint32_t format = registers[k_voice_format], piece = chip_piece(number, place), size = format >> k_format_size_shift;
	s_mixer_voice *voice = &g_voices[number];

	if (piece != voice->piece)
	{
		voice->piece = piece;
		voice->blocks[0].is_valid = voice->blocks[1].is_valid = 0;
	}
	if (piece)                                // see c_hardware_stream::piece_bits
	{
		static const uint8_t bytes[4] = { 1, 2, 0, 4 };
		const uint32_t *of_piece = (const uint32_t *)chip_at(piece);

		source->address = of_piece[0];
		source->through_table = 0;
		source->bytes = bytes[of_piece[1] >> 16 & 3];
		source->bits = 32;
		source->channels = (of_piece[1] >> 18 & 31) + 1;
		return of_piece[1] >> 23 & 1;
	}
	source->address = registers[k_voice_samples];
	source->through_table = 1;
	source->bytes = size == k_samples_8 ? 1 : size == k_samples_16 ? 2 : size == k_samples_packed ? 0 : 4;
	source->bits = size == k_samples_24 ? 24 : 32;
	source->channels = (format >> 16 & 31) + 1;
	return (format & k_format_stereo) != 0;
}

// Reads the samples that are still missing in the row of a voice, as far as they are there already: behind the end of a loop or of a piece of a stream those
// with which the voice will go on.
static void look_ahead(uint32_t number)
{
	s_mixer_voice *voice = &g_voices[number];

	while (voice->known < k_points - k_points_before && chip_find_sample(number, &voice->next))
	{
		s_source source;
		int stereo = open_source(number, &voice->next, &source), channel;

		for (channel = 0; channel <= stereo; channel++)
			voice->row[channel][k_points_before + voice->known] = take_sample(voice, &source, channel, voice->next.position);
		voice->known++;
		voice->next.position++;
	}
}

// Calculates how much each sample of a row counts at a place behind the fourth one, by the formula of Lagrange: the curve through all eight of them, whose
// parts are as high as 1 at one sample and 0 at all others. `fraction`: how far the place is on its way to the next sample, in 1/65536.
static void weigh(uint32_t fraction, float weights[k_points])
{
	// for each sample 1 over the distances from it to all others, multiplied
	static const double products[k_points] = { 1.0 / -5040, 1.0 / 720, 1.0 / -240, 1.0 / 144, 1.0 / -144, 1.0 / 240, 1.0 / -720, 1.0 / 5040 };
	double x = fraction / 65536.0, before[k_points], behind = 1.0;
	int i;

	before[0] = 1.0;                          // the distances from the place to the samples in front of sample i, multiplied
	for (i = 1; i < k_points; i++)
		before[i] = before[i - 1] * (x - (i - 1 - k_points_before));
	for (i = k_points - 1; i >= 0; i--)       // and `behind`: to those behind it
	{
		// rounded to the nearest step: no weight lies below -1, so with two more the number is above 0, and what is behind its point can go
		weights[i] = (float)((int32_t)((before[i] * behind * products[i] + 2.0) * k_weight_steps + 0.5) / k_weight_steps - 2.0);
		behind *= x - (i - k_points_before);
	}
}

void mixer_hear(uint32_t number, uint32_t t, const s_chip_place *place, uint32_t moved, uint32_t fraction)
{
	s_mixer_voice *voice = &g_voices[number];
	float weights[k_points];
	int channel, i;

	for (; moved; moved--)
	{
		for (channel = 0; channel < 2; channel++)
		{
			memmove(voice->row[channel], voice->row[channel] + 1, (k_points - 1) * sizeof(float));
			voice->row[channel][k_points - 1] = 0.0f;
		}
		voice->known -= voice->known != 0;
		look_ahead(number);
	}
	if (t == 0)
	{
		// What was read ahead in the last frame may not come: the library can give the voice another position, or samples to one that has run out of them, and
		// what the effects return is written anew for each frame (write_returns). What the voice has played just now stays in front of the samples that come
		voice->known = 0;
		voice->next = *place;
		for (channel = 0; channel < 2; channel++)
			memset(&voice->row[channel][k_points_before], 0, (k_points - k_points_before) * sizeof(float));
	}
	look_ahead(number);
	if (fraction)
		weigh(fraction, weights);
	for (channel = 0; channel < 2; channel++)
	{
		const float *row = voice->row[channel];
		float sum = fraction ? 0.0f : row[k_points_before];

		for (i = 0; i < k_points && fraction; i++)
			sum += weights[i] * row[i];
		voice->heard[channel][t] = sum;
	}
}

// ---- volumes and filters

// Returns the factor for a volume, see k_volume_steps.
static float volume_factor(uint32_t volume)
{
	uint32_t decibels = volume / k_volume_steps;
	float rest = volume % k_volume_steps / (float)k_volume_steps, from, to;

	if (decibels >= k_nothing)
		return 0.0f;
	if (decibels >= k_softest)
		return g_decibels[k_softest] * (k_nothing - decibels - rest) / (k_nothing - k_softest);
	from = g_decibels[decibels];
	to = g_decibels[decibels + 1];
	return from + (to - from) * rest;
}

// Takes the eight volumes of a voice out of their three registers, see PACKED_VOLUMES in src/dsound/hardware_voice_sound.cpp, as factors. `louder`: how much
// the first oscillator adds to each at the moment, in the same unit.
static void unpack_volumes(const uint32_t *registers, int32_t louder, float factors[k_volumes])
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
	{
		int32_t volume = (int32_t)values[i] - louder;

		factors[i] = values[i] == k_silent ? 0.0f : volume_factor(volume < 0 ? 0 : volume);
	}
}

// Returns the number of one of the eight mix bins of a voice, see c_hardware_voice::compute_mixbins.
static uint32_t mixbin_of(const uint32_t *registers, uint32_t i)
{
	return i < 6 ? registers[k_voice_mixbins] >> (i * 5 + (i >= 3)) & 31 : registers[k_voice_format] >> (i - 6) * 5 & 31;
}

// Returns where a value is at sample `t` of a frame in which it goes from one number to another. The last sample has the new one.
static float on_line(float from, float to, int t) { return from == to ? to : from + (to - from) * (t + 1) / k_chip_frame; }

// A low-pass filter with resonance, a state variable filter. `i`: which of the voice's two filters. Of its values, see new_values, `steps` is twice the sine of
// half the angle that the frequency has in one sample, and without resonance `damping` is 1.
static void low_pass(float *samples, s_mixer_voice *voice, const s_mixer_values *to, int i)
{
	float *low = &voice->low[i], *band = &voice->band[i];
	int t;

	for (t = 0; t < k_chip_frame; t++)
	{
		float step = on_line(voice->values.steps[i], to->steps[i], t), damping = on_line(voice->values.damping[i], to->damping[i], t);

		*low += step * *band;
		*band += step * (samples[t] - *low - damping * *band);
		samples[t] = *low;
	}
}

// An equalizer, which adds to a sound `gains` times the tones near its frequency: the band of a state variable filter as above, whose damping is `share`.
// That times the band is as loud as the sound where the filter has its frequency, so there the sound gets (1 + gain) times as loud.
static void peaking(float *samples, s_mixer_voice *voice, const s_mixer_values *to, int i)
{
	float share = to->share;
	int t;

	for (t = 0; t < k_chip_frame; t++)
	{
		float step = on_line(voice->values.steps[i], to->steps[i], t), band = voice->band[i];

		voice->low[i] += step * band;
		voice->band[i] += step * (samples[t] - voice->low[i] - share * band);
		samples[t] += on_line(voice->values.gains[i], to->gains[i], t) * share * band;
	}
}

// One of the two low-pass filters of a voice in space: `from` and `to` say how much of the last result stays in the next one. 0 changes nothing (low_pass_pole
// in src/dsound/reverb.cpp).
static void one_pole(const float *in, float *out, float *state, float from, float to)
{
	int t;

	for (t = 0; t < k_chip_frame; t++)
	{
		float pole = on_line(from, to, t);

		out[t] = *state = in[t] * (1.0f - pole) + *state * pole;
	}
}

// Returns what a tap of a filter for an ear counts: 1 would leave a sample as it is. Its eight bits are a small floating point number: the sign, an exponent
// of three bits, and a mantissa of four.
static float tap_size(uint32_t tap)
{
	uint32_t exponent = tap >> 4 & 7, mantissa = tap & 15;
	float size = (exponent ? (16 + mantissa) << (exponent - 1) : mantissa) / k_whole_tap;

	return tap & 0x80 ? -size : size;
}

// Returns what a filter of 31 taps gives for a sample and those in front of it.
static float filtered(const float *taps, const float *sample)
{
	float sum = 0.0f;
	int i;

	for (i = 0; i < k_taps; i++)
		sum += taps[i] * sample[-i];
	return sum;
}

// The same `later` samples later. That is a whole number, unless it moves to another one in this frame.
static float filtered_later(const float *taps, const float *sample, float later)
{
	int whole = later > 0.0f ? (int)later : 0;
	float rest = later > 0.0f ? later - whole : 0.0f, sum = filtered(taps, sample - whole);

	return rest == 0.0f ? sum : sum + (filtered(taps, sample - whole - 1) - sum) * rest;
}

// What the left (0) or the right ear (1) hears of a voice in space, from the last samples in `history`: 31 of them, each with a factor, and for the
// ear that is turned away from the sound later ones. See c_hardware_voice::update_head_filter.
static void hear_with_ear(const s_mixer_voice *voice, const s_mixer_values *to, uint32_t ear, float *out)
{
	const float *old_taps = voice->values.taps[ear], *taps = to->taps[ear];
	int changes = memcmp(old_taps, taps, sizeof(to->taps[ear])) != 0, t;
	float last[k_history];                    // the same samples in a row, the oldest first
	uint32_t i;

	for (i = 0; i < k_history; i++)
		last[i] = voice->history[(voice->history_at + i) % k_history];
	for (t = 0; t < k_chip_frame; t++)
	{
		const float *now = &last[k_history - k_chip_frame + t];
		float later = on_line(voice->values.later, to->later, t) * (ear == 0 ? 1.0f : -1.0f);

		out[t] = filtered_later(taps, now, later);
		if (changes)                          // a straight line from what the old filter gives
			out[t] = on_line(filtered_later(old_taps, now, later), out[t], t);
	}
}

static int is_silence(const float *samples)
{
	static const float silence[k_chip_frame];

	return memcmp(samples, silence, sizeof(silence)) == 0;
}

// Adds 32 samples to the sum in a mix bin. Each bin has a headroom from 0 to 7, which leaves room for the sounds that come together there. The register
// behind those of the 32 mix bins, APU_HEADROOM_32, changes nothing. `from` and `to`: the factor for the volume.
static void add_to_bin(uint32_t bin, const float *samples, float from, float to)
{
	uint32_t headroom = g_chip.window[APU_MIXBIN_HEADROOM / 4 + bin] & k_headroom_mask;
	float share = 1.0f / (1 << headroom);         // each unit halves the sound: a guess, see docs/NATIVE_SOUND.md
	int t;

	if ((from == 0.0f && to == 0.0f) || is_silence(samples))
		return;
	g_filled |= 1u << bin;
	for (t = 0; t < k_chip_frame; t++)
		g_bins[bin][t] += samples[t] * on_line(from, to, t) * share;
}

// Returns a number as a mix bin can hold it: cut off where it is too large, and behind the last of its 24 bits.
static float in_24_bits(float number)
{
	float steps = number * k_bin_steps;
	int32_t whole;

	steps = steps < -k_bin_steps ? -k_bin_steps : steps > k_bin_steps - 1.0f ? k_bin_steps - 1.0f : steps;
	whole = (int32_t)steps;
	return (whole - (whole > steps)) / k_bin_steps;
}

// Plays a voice in space. Its routes lead to the left ear (0 and 1), to the right ear (2 and 3), and past both (the others, which the library uses for what
// goes to the reverb). Which mix bins they lead into does not matter for that, nor does APU_SPACE_MIXBINS, where the library notes those of the first four.
static void play_in_space(s_mixer_voice *voice, const uint32_t *registers, const s_mixer_values *to)
{
	float direct[k_chip_frame], reverb[k_chip_frame], ears[2][k_chip_frame];
	uint32_t i, t;

	one_pole(voice->heard[0], direct, &voice->direct, voice->values.poles[0], to->poles[0]);
	one_pole(voice->heard[0], reverb, &voice->reverb, voice->values.poles[1], to->poles[1]);
	for (t = 0; t < k_chip_frame; t++)
		voice->history[voice->history_at++ % k_history] = direct[t];
	for (i = 0; i < 2; i++)
		hear_with_ear(voice, to, i, ears[i]);
	for (i = 0; i < k_volumes; i++)
		add_to_bin(mixbin_of(registers, i), i < k_routes_to_ears ? ears[i / k_routes_to_an_ear] : reverb, voice->values.factors[i], to->factors[i]);
}

// Takes the values that the library has set for a voice out of the registers. A frequency of a filter counts 4096 for each doubling, and 0 is 8,000 Hz. Beside
// it stands the damping of a low-pass filter, where 32768 is no resonance, or the gain of an equalizer, where 8192 adds the whole band once more. The game
// makes these of hertz and decibels. The pole of a voice in space is a part of 65536. The first oscillator moves the volumes and the frequencies.
static void new_values(uint32_t number, const uint32_t *registers, s_mixer_values *values)
{
	const uint32_t *filters = &registers[k_voice_filter_0], *ears = g_chip.head_filters[registers[k_voice_head_filter] % (2 * k_chip_voices)];
	uint32_t in_space = number < k_first_voices, ear, i;
	int32_t later = (int32_t)ears[15] >> 25, oscillator = chip_oscillator(number, 0);
	int32_t louder = (int8_t)registers[k_voice_lfo_amount] * k_oscillator_volume * oscillator / k_oscillator_full;
	int32_t higher = (int8_t)(registers[k_voice_lfo_amount] >> 16) * k_oscillator_edge * oscillator / k_oscillator_full;

	values->level = g_chip.voices[number].level / (float)k_envelope_full;
	unpack_volumes(registers, louder, values->factors);
	for (i = 0; i < 2; i++)
	{
		uint32_t coefficients = filters[in_space ? 0 : i];
		int32_t frequency = (int16_t)coefficients;

		if (higher)                           // not beyond 8,000 Hz: there the filter would no longer come to rest
			frequency = frequency + higher < 0 ? frequency + higher : frequency > 0 ? frequency : 0;
		values->steps[i] = powf(2.0f, frequency / 4096.0f);
		values->damping[i] = (coefficients >> 16) / 32768.0f;
		values->gains[i] = (int16_t)(coefficients >> 16) / 8192.0f;
		values->poles[i] = (filters[1] >> i * 16 & 0xffff) / 65536.0f;
	}
	values->share = 1.0f / (1 << k_filter_quality(registers[k_voice_modes]));
	if (!in_space)
		return;
	for (ear = 0; ear < 2; ear++)
	{
		for (i = 0; i < k_taps; i++)
			values->taps[ear][i] = tap_size(ears[i / 2] >> (i % 2 * 16 + ear * 8) & 0xff);
	}
	values->later = (float)(later > k_latest ? k_latest : later < -k_latest ? -k_latest : later);
}

void mixer_voice(uint32_t number)
{
	s_mixer_voice *voice = &g_voices[number];
	const uint32_t *registers = chip_voice_registers(number);
	uint32_t format = registers[k_voice_format], mode = k_filter_mode(registers[k_voice_modes]), stereo = format & k_format_stereo ? 1 : 0, i, t;
	uint32_t in_space = number < k_first_voices;
	s_mixer_values values;

	memset(&values, 0, sizeof(values));
	new_values(number, registers, &values);
	if (!voice->has_values)                   // it begins with the values that it has
	{
		float level = voice->values.level;    // but not with that of the envelope: see mixer_start

		voice->values = values;
		voice->values.level = level;
		voice->has_values = 1;
	}
	if (format & k_format_reads_mixbin)       // the voices that play into it came before this one
	{
		for (t = 0; t < k_chip_frame; t++)
			voice->heard[0][t] = in_24_bits(g_bins[k_mixbins - 1][t]) / (1 << k_format_headroom(format));
		memset(g_bins[k_mixbins - 1], 0, sizeof(g_bins[0]));
	}

	// 1. The filter that the game has set, and the envelope
	for (i = 0; i <= stereo; i++)
	{
		if (mode == k_filter_low_pass)
			low_pass(voice->heard[i], voice, &values, i);
		else if (mode == k_filter_peaking)
			peaking(voice->heard[i], voice, &values, i);
		else if (mode == k_filter_both && !in_space && !stereo)
		{
			low_pass(voice->heard[0], voice, &values, 0);
			peaking(voice->heard[0], voice, &values, 1);
		}
		for (t = 0; t < k_chip_frame; t++)
			voice->heard[i][t] *= on_line(voice->values.level, values.level, t);
	}

	// 2. The volumes. The left channel goes to the first, third .. of the voice's mix bins, the right one to the others; one channel goes to all
	if (in_space)
		play_in_space(voice, registers, &values);
	else
	{
		for (i = 0; i < k_volumes; i++)
			add_to_bin(mixbin_of(registers, i), voice->heard[i & stereo], voice->values.factors[i], values.factors[i]);
	}
	voice->values = values;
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
			samples[t] = (int32_t)(in_24_bits(g_bins[bin][t]) * k_bin_steps);
	}
}

void mixer_frame(void)
{
	uint32_t t, side, bin;

	for (bin = 0; bin < k_mixbins; bin++)
	{
		for (t = 0; t < k_chip_frame && (g_filled >> bin & 1); t++)
			g_bins[bin][t] = in_24_bits(g_bins[bin][t]);
	}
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
	g_voices[number].values.level = g_chip.voices[number].level / (float)k_envelope_full;
}

void mixer_reset(void)
{
	int i;

	memset(g_voices, 0, sizeof(g_voices));
	memset(g_bins, 0, sizeof(g_bins));
	g_filled = g_returned = 0;
	for (i = 0; i <= k_softest; i++)
		g_decibels[i] = (float)pow(10.0, i / -20.0);
}
