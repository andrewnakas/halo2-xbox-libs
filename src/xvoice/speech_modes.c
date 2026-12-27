// The modes in which a frame may be coded: the codes that name them, the list to try for a frame, when to stop, and which one wins.
// @flags /O1 /Oi
#include "wmav_lib.h"
#include "layout_checks.h"

typedef struct { word count; word modes[3]; } s_mode_row;
CHECK_SIZE(s_mode_row, 0x8);

void *memset(void *, int, unsigned int);
double fabs(double);
#pragma intrinsic(memset, fabs)

#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define CHANGE(a, b) (fabs((a) - (b)) / MAX(a, b))

#define k_code_lengths 8                                  // of the codes of modes: 2, 4 .. 16 bits; three codes each, four of the longest

extern const word g_mode_codes[k_code_lengths][3];    // codes of a mode by its length
extern const word g_encoder_mode_count;          // number of modes
extern const s_wmav_speech_mode g_encoder_modes[];

// The modes to try, by the richest one that the bits allow: at 625 and at 500 bytes a second
extern const s_mode_row g_voiced_mode_lists_625[_mode_11k_silence];
extern const s_mode_row g_transition_mode_lists_625[_mode_11k_silence];
extern const s_mode_row g_voiced_mode_lists_500[_mode_11k_silence];
extern const s_mode_row g_transition_mode_lists_500[_mode_11k_silence];

// From the lengths of the modes' codes to the codes, and the bits of a frame in each mode; `modes` has the lengths by a mode's number,
// `table` receives a row for each row of g_encoder_modes. Modes of other sample rates get the code -1. k_wmav_bad_format for an unknown
// sample rate, k_wmav_fail if too many modes have codes of one length.
// @retail 0x341cc5
HRESULT encoder_make_mode_codes(s_wmav_bits *table, const s_wmav_mode_bits *modes, dword samples_per_second)
{
	word counts[k_code_lengths];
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
	// modes of other sample rates
	for (i = 0; i < first; i++)
	{
		table[i].code = -1;
		table[i].code_width = 0;
		table[i].bits = 0;
	}
	for (i = last; i < g_encoder_mode_count; i++)
	{
		table[i].code = -1;
		table[i].code_width = 0;
		table[i].bits = 0;
	}
	// the codes by number: three codes for each length, four for the longest one
	memset(counts, 0, sizeof(counts));
	for (i = 0; i < k_tree_modes; i++)
	{
		if (modes[i].length == k_code_lengths - 1)
		{
			if (counts[k_code_lengths - 1] == 4)
				return k_wmav_fail;
		}
		else if (counts[modes[i].length] == 3)
			return k_wmav_fail;
		codes[i] = ((const word *)g_mode_codes)[(word)(counts[modes[i].length] + modes[i].length * 3)];
		counts[modes[i].length]++;
	}
	// and by row
	memset(counts, 0, sizeof(counts));
	for (i = first; i < last; i++)
	{
		if (i >= g_encoder_mode_count)
			return k_wmav_fail;
		if (g_encoder_modes[i].number != -1 && g_encoder_modes[i].number < k_tree_modes)
		{
			table[i].code_width = (modes[g_encoder_modes[i].number].length + 1) * 2;
			if (modes[g_encoder_modes[i].number].length == k_code_lengths - 1)
			{
				if (counts[modes[g_encoder_modes[i].number].length] == 4)
					return k_wmav_fail;
			}
			else if (counts[modes[g_encoder_modes[i].number].length] == 3)
				return k_wmav_fail;
			table[i].code = codes[g_encoder_modes[i].number];
			counts[modes[g_encoder_modes[i].number].length]++;
			table[i].bits = table[i].code_width + g_encoder_modes[i].bits;
		}
	}
	return k_wmav_ok;
}

// Which of the tried modes is taken. At 500 and 625 bytes a second the shortest one that sounds good enough, else the one that
// sounds best; at 1000 the first one if several were tried; the last one for all other formats.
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

// Notes that a mode was tried, and whether another one shall be: not after the last one, and at 1000 bytes a second not if the
// first of two sounds good enough.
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

// Sets the modes to try for a voiced or transition frame, and the signal to noise ratio that is good enough, from its loudness, the bits it
// may take and jumps of the pitch. Only at 8000 Hz with 500 or 625 bytes a second; other frames keep the list of rate_control_choose_modes.
// @retail 0x34d66d
void encoder_list_modes(s_wmav_encoder *encoder, int superframe, short frame)
{
	int best, i, choice, at_625, pitch_jumps, wanted_bits, first_part;     // best: first the class of the frame, then the richest mode it may use
	s_wmav_bits *bits;
	word picks[3];
	word count;
	s_wmav_part *parts;
	float level, enough, enough_high;
	const s_mode_row *table;

	bits = encoder->mode_bits;
	for (i = 0; i < 3; i++)
		encoder->mode_choices[frame].tested[i] = 0;
	if (encoder->samples_per_second != 8000)
		return;
	if (encoder->bytes_per_second != 500 && encoder->bytes_per_second != 625)
		return;
	best = encoder->frame_types[frame];
	switch (best)
	{
	case k_class_silence:
	case k_class_unvoiced:
		return;
	case k_class_voiced:
	case k_class_transition:
		first_part = (encoder->superframes[superframe].input_position / encoder->frame_samples + frame) * encoder->frame_parts;
		parts = &encoder->part_analyses[first_part];
		// loudness of the frame, from the level of noise (0) to that of speech (1)
		level = (MAX(parts[0].energy,
				parts[1].energy) - encoder->pitch_analysis.noise_level) / (encoder->pitch_analysis.speech_level - encoder->pitch_analysis.noise_level);
		if (encoder->bytes_per_second == 625)
		{
			table = best == k_class_voiced ? g_voiced_mode_lists_625 : g_transition_mode_lists_625;
			enough = 10.0f;
			enough_high = 12.0f;
			at_625 = 1;
		}
		else
		{
			table = best == k_class_voiced ? g_voiced_mode_lists_500 : g_transition_mode_lists_500;
			enough = 8.0f;
			at_625 = 0;
			enough_high = 10.0f;
		}
		// a quiet frame: cheap modes
		if (level < 0.5f)
		{
			if (best == k_class_voiced)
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
		// a middle one: the richest mode that frame_bits allows
		else if (level < 0.7f)
		{
			best = _mode_8k_silence;
			for (i = 0; i < _mode_11k_silence; i++)
			{
				if (table[i].count != 0)
				{
					if (encoder->frame_bits[frame] < bits[i].bits)
						break;
					best = i;
				}
			}
			if (best < _mode_8k_line_windows)
				best = _mode_8k_line_windows;
			encoder->mode_choices[frame].count = table[best].count;
			encoder->mode_choices[frame].modes[0] = table[best].modes[0];
			encoder->mode_choices[frame].modes[1] = table[best].modes[1];
			encoder->mode_choices[frame].modes[2] = table[best].modes[2];
			encoder->enough_signal_to_noise = enough;
		}
		else
		{
			// a loud one: rather up to most_frame_bits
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
			best = _mode_8k_silence;
			for (i = 0; i < _mode_11k_silence; i++)
			{
				if (table[i].count != 0)
				{
					if (wanted_bits < (int)bits[i].bits)
						break;
					best = i;
				}
			}
			if (best < _mode_8k_line_windows)
				best = _mode_8k_line_windows;
			// a pitch that jumps needs more parts, or a lag for each of them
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
			encoder->mode_choices[frame].count = table[best].count;
			encoder->mode_choices[frame].modes[0] = table[best].modes[0];
			encoder->mode_choices[frame].modes[1] = table[best].modes[1];
			encoder->mode_choices[frame].modes[2] = table[best].modes[2];
			encoder->enough_signal_to_noise = enough_high;
		}
		// The buffer is nearly full: only modes within the limit of the frame, in the worst case the richest one of the table that fits
		if (encoder->is_tight == 1)
		{
			count = 0;
			for (i = 0; i < 3; i++)
				picks[i] = 9999;
			for (choice = 0; choice < encoder->mode_choices[frame].count; choice++)
			{
				if (bits[encoder->mode_choices[frame].modes[choice]].bits <= (dword)encoder->frame_bit_limits[frame])
					picks[count++] = encoder->mode_choices[frame].modes[choice];
			}
			if (count == 0)
			{
				best = _mode_8k_silence;
				for (i = 0; i < _mode_11k_silence; i++)
				{
					if (table[i].count != 0)
					{
						if ((dword)encoder->frame_bit_limits[frame] < bits[i].bits)
							break;
						best = i;
					}
				}
				encoder->mode_choices[frame].count = 1;
				encoder->mode_choices[frame].modes[0] = best;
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
			best = _mode_8k_silence;
			for (i = 0; i < _mode_11k_silence; i++)
			{
				if (table[i].count != 0)
				{
					if ((dword)encoder->frame_bit_limits[frame] < bits[i].bits)
						break;
					best = i;
				}
			}
			encoder->mode_choices[frame].count = 1;
			encoder->mode_choices[frame].modes[0] = best;
		}
		break;
	}
}
