// Decides in which modes a frame may be coded: the codes that name the modes (encoder_make_mode_codes), the list to try for a
// frame (encoder_list_modes), when to stop trying, and which mode wins. The names of the modes are explained at
// e_encoder_mode in wmav_lib.h.
// @flags /O1 /Oi
#include "wmav_functions.h"
#include "layout_checks.h"

typedef struct { word count; word modes[k_most_mode_choices]; } s_mode_row;
CHECK_SIZE(s_mode_row, 0x8);

void *memset(void *, int, unsigned int);
double fabs(double);
#pragma intrinsic(memset, fabs)

#define CHANGE(a, b) (fabs((a) - (b)) / MAX(a, b))

#define k_unused_pick 9999                                // never tried, because the count says how many are valid

extern const word g_mode_codes[k_mode_tree_entries]; // three codes for each length, 00, 01 or 10 behind a row of ones, and the fourth of the longest
extern const word g_encoder_mode_count;                   // rows of g_encoder_modes
extern const s_wmav_speech_mode g_encoder_modes[];

// The modes to try, by the richest one that the bits allow: at 625 and at 500 bytes a second. For a voiced frame both lists are the same
extern const s_mode_row g_voiced_mode_lists_625[_mode_11k_silence];
extern const s_mode_row g_transition_mode_lists_625[_mode_11k_silence];
extern const s_mode_row g_voiced_mode_lists_500[_mode_11k_silence];
extern const s_mode_row g_transition_mode_lists_500[_mode_11k_silence];

// Ends encoder_make_mode_codes if all codes of a length are given out: three, or four of the longest.
#define CHECK_CODES_LEFT(code_length) \
	if (code_length == k_mode_tree_depth - 1) \
	{ \
		if (counts[code_length] == 4) \
			return k_wmav_fail; \
	} \
	else if (counts[code_length] == 3) \
		return k_wmav_fail;

// The rows of `table` from `from` on, in front of `to`, get no code.
#define CLEAR_MODE_CODES(from, to) \
	for (i = from; i < to; i++) \
	{ \
		table[i].code = -1; \
		table[i].code_width = 0; \
		table[i].bits = 0; \
	}

// Makes the codes of the modes from their lengths, and works out how many bits a frame has in each mode. `modes` has the lengths by a mode's
// number in the stream; `table` has a row for each row of g_encoder_modes. Modes of other sample rates get the code -1; a mode of this sample
// rate without a number in the stream keeps its row as it was. Returns k_wmav_bad_format for an unknown sample rate, k_wmav_fail if too many
// modes have codes of one length.
// @retail 0x341cc5
HRESULT encoder_make_mode_codes(s_wmav_bits *table, const s_wmav_mode_bits *modes, dword samples_per_second)
{
	word counts[k_mode_tree_depth];
	word codes[k_tree_modes];
	word first, last;
	word i;

	switch (samples_per_second)
	{
	case 8000:
		first = _mode_8k_silence;
		last = _mode_11k_silence;
		break;
	case 11025:
		first = _mode_11k_silence;
		last = _mode_16k_silence;
		break;
	case 16000:
		first = _mode_16k_silence;
		last = _mode_22k_silence;
		break;
	case 22050:
		first = _mode_22k_silence;
		last = g_encoder_mode_count;
		break;
	default:
		return k_wmav_bad_format;
	}
	// 1. The modes of other sample rates
	CLEAR_MODE_CODES(0, first)
	CLEAR_MODE_CODES(last, g_encoder_mode_count)
	// 2. The codes by number: three codes for each length, four for the longest one
	memset(counts, 0, sizeof(counts));
	for (i = 0; i < k_tree_modes; i++)
	{
		CHECK_CODES_LEFT(modes[i].length)
		codes[i] = g_mode_codes[(word)(counts[modes[i].length] + modes[i].length * 3)];
		counts[modes[i].length]++;
	}
	// 3. The codes and bits by row
	memset(counts, 0, sizeof(counts));
	for (i = first; i < last; i++)
	{
		if (i >= g_encoder_mode_count)
			return k_wmav_fail;
		// a mode without a number has 0xffff, which only the second test finds: a word is never -1
		if (g_encoder_modes[i].number != -1 && g_encoder_modes[i].number < k_tree_modes)
		{
			table[i].code_width = (modes[g_encoder_modes[i].number].length + 1) * 2;
			CHECK_CODES_LEFT(modes[g_encoder_modes[i].number].length)
			table[i].code = codes[g_encoder_modes[i].number];
			counts[modes[g_encoder_modes[i].number].length]++;
			table[i].bits = table[i].code_width + g_encoder_modes[i].bits;
		}
	}
	return k_wmav_ok;
}

// Chooses the mode that is taken; returns its place in the list `choice` and in `searches`. At 8000 Hz and 500 or 625 bytes a
// second it is the one with the fewest bits that sounds good enough, or the one that sounds best if none does. At 8000 Hz and
// 1000 bytes a second it is the first one if several were tried, in all other formats the last one.
// @retail 0x34d4e1
word encoder_pick_mode(s_wmav_encoder *encoder, s_wmav_search **searches, s_wmav_mode_choice *choice)
{
	short i;
	short tested = 0;
	short last = 0;
	short result, best, cheapest;
	short fewest_bits;
	float best_ratio;
	s_wmav_bits *bits = encoder->mode_bits;

	// how many modes were tried, and which was the last
	for (i = 0; i < choice->count; i++)
	{
		if (choice->tested[i])
		{
			tested++;
			last = i;
		}
	}
	result = last;
	if (encoder->samples_per_second == 8000)
	{
		if (encoder->bytes_per_second == 1000)
			result = tested == 1 ? last : 0;
		// the one that sounds best, and the one with the fewest bits among those that sound good enough
		if (encoder->bytes_per_second == 500 || encoder->bytes_per_second == 625)
		{
			if (tested == 1)
				result = last;
			else
			{
				best = last;
				cheapest = last;
				best_ratio = searches[last]->signal_to_noise;
				fewest_bits = 0x7fff;
				for (i = 0; i < choice->count; i++)
				{
					if (choice->tested[i])
					{
						if (best_ratio < searches[i]->signal_to_noise)
						{
							best_ratio = searches[i]->signal_to_noise;
							best = i;
						}
						if (searches[i]->signal_to_noise > encoder->enough_signal_to_noise && (int)bits[choice->modes[i]].bits < fewest_bits)
						{
							cheapest = i;
							fewest_bits = (short)bits[choice->modes[i]].bits;
						}
					}
				}
				if (searches[cheapest]->signal_to_noise <= encoder->enough_signal_to_noise)
					result = best;
				else
					result = cheapest;
			}
		}
	}
	return result;
}

// Notes that a mode was tried and tells whether the next one must be tried too (1) or not (0). It goes to the end of the
// list, except at 8000 Hz and 1000 bytes a second, where it stops if the first of two sounds good enough.
// @retail 0x34d60e
int encoder_try_next_mode(s_wmav_encoder *encoder, word tried, s_wmav_search **searches, s_wmav_mode_choice *choice)
{
	choice->tested[tried] = 1;
	if (encoder->samples_per_second == 8000 && encoder->bytes_per_second == 1000 && tried == 0 && choice->count == 2)
	{
		if (searches[0]->signal_to_noise > encoder->enough_signal_to_noise)
			choice->count = 1;
	}
	{
		int more = 0;

		if (tried != choice->count - 1)
			more = 1;
		return more;
	}
}

// Two steps of encoder_list_modes. `best` gets the richest mode of the table for which `too_many`, a comparison of its bits, is not yet true:
#define FIND_RICHEST(too_many) \
	best = _mode_8k_silence; \
	for (i = 0; i < _mode_11k_silence; i++) \
	{ \
		if (table[i].count != 0) \
		{ \
			if (too_many) \
				break; \
			best = i; \
		} \
	}
// The richest mode of the table that the limit of the frame allows becomes the only one to try:
#define TAKE_RICHEST_WITHIN_LIMIT \
	FIND_RICHEST((dword)encoder->frame_bit_limits[frame] < bits[i].bits) \
	encoder->mode_choices[frame].count = 1; \
	encoder->mode_choices[frame].modes[0] = best;
// The frame gets the list of modes in a row of the table:
#define TAKE_ROW(row) \
	encoder->mode_choices[frame].count = row.count; \
	encoder->mode_choices[frame].modes[0] = row.modes[0]; \
	encoder->mode_choices[frame].modes[1] = row.modes[1]; \
	encoder->mode_choices[frame].modes[2] = row.modes[2];

// Lists the modes to try for a voiced or transition frame, and sets the signal to noise ratio that is good enough. They depend on how loud
// the frame is, on the bits it may take, and on jumps of the pitch. It does so only at 8000 Hz with 500 or 625 bytes a second; other frames
// keep the list of rate_control_choose_modes, and only `tested` is cleared for them.
// @retail 0x34d66d
void encoder_list_modes(s_wmav_encoder *encoder, int superframe, short frame)
{
	int frame_class, best, i, choice, at_625, pitch_jumps, wanted_bits, first_part;     // best: the richest mode that the frame may use
	s_wmav_bits *bits;
	word picks[k_most_mode_choices];
	word count;
	s_wmav_part *parts;
	float level, enough, enough_high;          // enough: signal to noise in dB for a frame of middle loudness, enough_high: for a loud one
	const s_mode_row *table;

	bits = encoder->mode_bits;
	for (i = 0; i < k_most_mode_choices; i++)
		encoder->mode_choices[frame].tested[i] = 0;
	if (encoder->samples_per_second != 8000)
		return;
	if (encoder->bytes_per_second != 500 && encoder->bytes_per_second != 625)
		return;
	frame_class = encoder->frame_types[frame];
	switch (frame_class)
	{
	case k_class_silence:
	case k_class_unvoiced:
		return;
	case k_class_voiced:
	case k_class_transition:
		first_part = (encoder->superframes[superframe].input_position / encoder->frame_samples + frame) * encoder->frame_parts;
		parts = &encoder->part_analyses[first_part];
		// 1. How loud the frame is, from the level of noise (0) to that of speech (1)
		level = (MAX(parts[0].energy,
				parts[1].energy) - encoder->pitch_analysis.noise_level) / (encoder->pitch_analysis.speech_level - encoder->pitch_analysis.noise_level);
		// 2. The table for the bit rate and the class, and the signal to noise ratios that are good enough
		if (encoder->bytes_per_second == 625)
		{
			table = frame_class == k_class_voiced ? g_voiced_mode_lists_625 : g_transition_mode_lists_625;
			enough = 10.0f;
			enough_high = 12.0f;
			at_625 = 1;
		}
		else
		{
			table = frame_class == k_class_voiced ? g_voiced_mode_lists_500 : g_transition_mode_lists_500;
			enough = 8.0f;
			at_625 = 0;
			enough_high = 10.0f;
		}
		// 3. The list, by the loudness. A quiet frame: cheap modes
		if (level < 0.5f)
		{
			if (frame_class == k_class_voiced)
			{
				encoder->mode_choices[frame].count = 1;
				encoder->mode_choices[frame].modes[0] = _mode_8k_line_windows;
				best = _mode_8k_line_windows;
			}
			else
			{
				encoder->mode_choices[frame].count = 2;
				encoder->mode_choices[frame].modes[0] = _mode_8k_line_windows;
				encoder->mode_choices[frame].modes[1] = _mode_8k_line_2x7;
				best = _mode_8k_line_2x7;
			}
			encoder->enough_signal_to_noise = 6.0f;
		}
		// One in between: the richest mode that frame_bits allows
		else if (level < 0.7f)
		{
			FIND_RICHEST(encoder->frame_bits[frame] < bits[i].bits)
			if (best < _mode_8k_line_windows)
				best = _mode_8k_line_windows;
			TAKE_ROW(table[best])
			encoder->enough_signal_to_noise = enough;
		}
		else
		{
			// A loud frame: if most_frame_bits is enough for one of these modes, all or a part of what it has more than frame_bits
			wanted_bits = encoder->frame_bits[frame];
			if (encoder->most_frame_bits[frame] >= bits[_mode_8k_lags_4x7].bits)
				wanted_bits = encoder->most_frame_bits[frame];
			else if (encoder->most_frame_bits[frame] >= bits[_mode_8k_lags_4x5].bits)
				wanted_bits = (int)((encoder->most_frame_bits[frame] - encoder->frame_bits[frame]) * 0.8f + encoder->frame_bits[frame]);
			else if (encoder->most_frame_bits[frame] >= bits[_mode_8k_line_2x10].bits)
				wanted_bits = (int)((encoder->most_frame_bits[frame] - encoder->frame_bits[frame]) * 0.5f + encoder->frame_bits[frame]);
			pitch_jumps = 0;
			if (encoder->last_frame_type == k_class_voiced || encoder->last_frame_type == k_class_transition)
			{
				if (CHANGE(encoder->last_frame_pitch, encoder->frame_pitches[frame]) > 0.1f
					|| CHANGE(encoder->last_frame_pitch, encoder->part_analyses[first_part].pitch) > 0.1f
					|| CHANGE(encoder->part_analyses[first_part].pitch, encoder->part_analyses[first_part + 1].pitch) > 0.1f)
				{
					pitch_jumps = 1;
					if (!at_625)
						wanted_bits = encoder->most_frame_bits[frame];
				}
			}
			FIND_RICHEST(wanted_bits < (int)bits[i].bits)
			if (best < _mode_8k_line_windows)
				best = _mode_8k_line_windows;
			// A pitch that jumps needs more parts, or a lag for each of them
			if (pitch_jumps == 1 && at_625)
			{
				if (best < _mode_8k_lags_4x5 && bits[_mode_8k_lags_4x5].bits < (dword)encoder->frame_bit_limits[frame])
					best = _mode_8k_lags_4x5;
				else if (best < _mode_8k_line_4x5 && bits[_mode_8k_line_4x5].bits < (dword)encoder->frame_bit_limits[frame])
					best = _mode_8k_line_4x5;
				else if (best < _mode_8k_line_2x10 && bits[_mode_8k_line_2x10].bits < (dword)encoder->frame_bit_limits[frame])
					best = _mode_8k_line_2x10;
				else if (best < _mode_8k_line_2x7 && bits[_mode_8k_line_2x7].bits < (dword)encoder->frame_bit_limits[frame])
					best = _mode_8k_line_2x7;
			}
			TAKE_ROW(table[best])
			encoder->enough_signal_to_noise = enough_high;
		}
		// 4. The limit of the frame. If the buffer is nearly full, only the modes of the list within it stay, or if there are none the richest one
		// of the table that fits. Else the list stays, unless `best`, whose row it is, is above the limit
		if (encoder->is_tight == 1)
		{
			count = 0;
			for (i = 0; i < k_most_mode_choices; i++)
				picks[i] = k_unused_pick;
			for (choice = 0; choice < encoder->mode_choices[frame].count; choice++)
			{
				if (bits[encoder->mode_choices[frame].modes[choice]].bits <= (dword)encoder->frame_bit_limits[frame])
					picks[count++] = encoder->mode_choices[frame].modes[choice];
			}
			if (count == 0)
			{
				TAKE_RICHEST_WITHIN_LIMIT
			}
			else
			{
				encoder->mode_choices[frame].count = count;
				encoder->mode_choices[frame].modes[0] = picks[0];
				encoder->mode_choices[frame].modes[1] = picks[1];
				encoder->mode_choices[frame].modes[2] = picks[2];
			}
		}
		else if (bits[best].bits > (dword)encoder->frame_bit_limits[frame])
		{
			TAKE_RICHEST_WITHIN_LIMIT
		}
		break;
	}
}
