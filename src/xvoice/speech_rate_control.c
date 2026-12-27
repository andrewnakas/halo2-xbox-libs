// How many bits a superframe and its frames may have: begin with rate_control_plan_superframe, at the end. encoder_cut_superframes divides the
// input into superframes.
// @flags /O1 /Oi
#include "wmav_lib.h"
#include "layout_checks.h"

typedef struct s_rate_entry         // 0xe8 bytes: modes allowed at one bit rate
{
	dword samples_per_second;
	dword bits_per_second;
	s_wmav_mode_set sets[k_classes];
} s_rate_entry;
CHECK_SIZE(s_rate_entry, 0xe8);

void *memset(void *, int, unsigned int);
void *memcpy(void *, const void *, unsigned int);

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

extern const s_rate_entry g_speech_rate_modes[7];

// The steps of rate_control_adjust_levels
enum e_adjust_step
{
	// the work is over:
	_adjust_at_lowest,
	_adjust_done,
	_adjust_no_change,                                    // no level can go on
	// more bits:
	_adjust_measure_raise,                                // what the next levels would cost
	_adjust_raise_music = 4,
	_adjust_raise = 7,
	// fewer bits:
	_adjust_lower = 5,
	_adjust_lower_music = 6
};

// Works out how many bits a part, a packet and the buffer have, and takes the modes that the bit rate allows from the table. k_wmav_fail if
// the table has no such bit rate, or without memory for the rate control.
// @retail 0x33f70f
HRESULT rate_control_init(s_wmav_encoder *encoder)
{
	s_wmav_rate_control *control = encoder->rate_control;
	const s_rate_entry *entry = 0;
	int i, parts, silence_mode, unvoiced_mode, header;
	dword row;

	if (control == 0)
		return k_wmav_fail;
	for (row = 0; row < sizeof(g_speech_rate_modes) / sizeof(g_speech_rate_modes[0]); row++)
	{
		if (encoder->samples_per_second == g_speech_rate_modes[row].samples_per_second && encoder->bytes_per_second * 8 == g_speech_rate_modes[row].bits_per_second)
		{
			entry = &g_speech_rate_modes[row];
			break;
		}
	}
	if (entry == 0)
		return k_wmav_fail;
	for (i = 0; i < k_classes; i++)
		control->sets[i] = entry->sets[i];
	control->bits_per_part = (int)(((float)encoder->frame_samples / (encoder->frame_parts * encoder->samples_per_second)) * (encoder->bytes_per_second * 8) + 0.2f);
	parts = encoder->packet_superframes * encoder->superframe_frames * encoder->frame_parts;
	header = encoder->header_bits;
	control->packet_bits = control->bits_per_part * parts;
	// what the decoder may wait for: so many packets without their heads
	control->buffer_bits = (encoder->lookahead_packets + encoder->buffer_packets + 1) * (control->bits_per_part * parts - header);
	control->music_block_samples = (dword)encoder->music_samples / encoder->music_superframe_blocks;
	control->bits_per_sample = (1.0f / encoder->samples_per_second) * (encoder->bytes_per_second * 8);
	// below this level voiced parts would use the modes of silence and noise
	silence_mode = control->sets[k_class_silence].modes[control->sets[k_class_silence].level];
	unvoiced_mode = control->sets[k_class_unvoiced].modes[control->sets[k_class_unvoiced].level];
	for (i = control->sets[k_class_voiced].level; i > 0; i--)
		if (control->sets[k_class_voiced].modes[i - 1] == silence_mode || control->sets[k_class_voiced].modes[i - 1] == unvoiced_mode)
			break;
	control->lowest_pitched_level = i;
	control->silence_mode = silence_mode;
	if (encoder->silence_at_music_level)
		control->sets[k_class_silence].level = control->sets[k_class_silence].music_level;
	if (encoder->unvoiced_at_music_level)
		control->sets[k_class_unvoiced].level = control->sets[k_class_unvoiced].music_level;
	return k_wmav_ok;
}

// Goes back to the levels that fit the bit rate on average. Always k_wmav_ok.
// @retail 0x33f8c3
HRESULT rate_control_reset_levels(s_wmav_encoder *encoder)
{
	s_wmav_rate_control *control = encoder->rate_control;
	int i;

	for (i = 0; i < k_classes; i++)
		control->levels[i] = control->most_levels[i] = control->sets[i].level;
	control->music_bits = (int)((dword)encoder->music_samples * control->bits_per_sample);
	return k_wmav_ok;
}

// About how many bits a superframe of speech takes with the given levels, rounded up. by_frame: encoder_classify_frames has found the
// classes of its frames; otherwise those of the parts stand in, each for a share of a frame. Adds the parts of each class to the counts of
// the rate control on the way.
// @retail 0x33f910
int rate_control_superframe_bits(s_wmav_encoder *encoder, const int *levels, int superframe, int by_frame)
{
	int bits = 0;
	int part_samples = encoder->frame_samples / encoder->frame_parts;
	int first_part = encoder->superframes[superframe].input_position / part_samples;
	s_wmav_part *part = &encoder->part_analyses[first_part];
	s_wmav_rate_control *control = encoder->rate_control;
	const s_wmav_bits *mode_bits = encoder->mode_bits;
	int i, j, type, all_silent;

	if (by_frame == 0)
	{
		for (i = 0; i < encoder->superframe_frames * encoder->frame_parts; i++)
		{
			type = part[i].type;
			bits += mode_bits[control->sets[type].modes[levels[type]]].bits;
			control->counts[type]++;
			// as in the original: `part->energy` is the energy of the first part each time, not of part[i]
			if (type == k_class_silence && encoder->silence_at_music_level && part->energy < k_silent_part_energy)
			{
				bits += mode_bits[control->silence_mode].bits - mode_bits[control->sets[k_class_silence].modes[levels[k_class_silence]]].bits;
				control->silent_count++;
				control->counts[k_class_silence]--;
			}
		}
		bits /= encoder->frame_parts;
	}
	else
	{
		for (i = 0; i < encoder->superframe_frames; i++)
		{
			type = encoder->frame_types[i];
			bits += mode_bits[control->sets[type].modes[levels[type]]].bits;
			control->counts[type] += encoder->frame_parts;
			if (type == k_class_silence && encoder->silence_at_music_level)
			{
				all_silent = 1;
				for (j = 0; j < encoder->frame_parts; j++)
				{
					if (part[encoder->frame_parts * i + j].energy >= k_silent_part_energy)
					{
						all_silent = 0;
						break;
					}
				}
				if (all_silent)
				{
					bits += mode_bits[control->silence_mode].bits - mode_bits[control->sets[k_class_silence].modes[levels[k_class_silence]]].bits;
					control->silent_count += encoder->frame_parts;
					control->counts[k_class_silence] -= encoder->frame_parts;
				}
			}
		}
	}
	return bits + 1;
}

// Raises the levels of voiced parts and transitions while the bits are below `low`, or lowers those of all classes that have the richest
// mode, step by step, while they are above; a raise that would go beyond `high` is not made. What a superframe of music may take goes the
// same way. Changes levels[], returns the bits that result. The numbers of the superframes are not used, since the parts were counted by
// rate_control_expected_bits.
// @retail 0x33fab3
int rate_control_adjust_levels(s_wmav_encoder *encoder, int *levels, int first, int last_superframe, int bits, int low, int high)
{
	int richest = 0;
	int result = bits;
	int before_speech = bits;
	int before_step = bits;
	int current = bits;
	const s_wmav_bits *mode_bits = encoder->mode_bits;
	s_wmav_rate_control *control = encoder->rate_control;
	int first_state = _adjust_done;
	int state;
	int mode_bits_changed[k_classes];
	int i, mode, total, samples, added, level;

	if (bits < low)
		first_state = _adjust_measure_raise;
	else if (bits > low)
	{
		first_state = _adjust_lower;
		richest = control->sets[k_class_silence].modes[levels[k_class_silence]];
		for (i = 1; i < k_classes; i++)
		{
			mode = control->sets[i].modes[levels[i]];
			if (richest <= mode)
				richest = mode;
		}
	}
	// samples of speech that the counts stand for
	total = 0;
	samples = encoder->frame_samples / encoder->frame_parts;
	for (i = 0; i < k_classes; i++)
		total += control->counts[i] * samples;
	if (total == 0)
		total = samples;
	state = first_state;
	while (state != _adjust_at_lowest)
	{
		switch (state)
		{
		case _adjust_at_lowest:
			goto done;
		case _adjust_done:
			goto done;
		case _adjust_no_change:
			goto done;
		case _adjust_measure_raise:
			added = 0;
			for (i = 0; i < k_classes; i++)
			{
				switch (i)
				{
				case k_class_silence:
				case k_class_unvoiced:
					mode_bits_changed[i] = 0;
					break;
				case k_class_voiced:
				case k_class_transition:
					level = levels[i] + 1;
					if (level < k_set_modes && control->sets[i].modes[level] != k_no_mode)
					{
						mode_bits_changed[i] = (mode_bits[control->sets[i].modes[level]].bits - mode_bits[control->sets[i].modes[levels[i]]].bits) / encoder->frame_parts;
						added += control->counts[i] * mode_bits_changed[i];
					}
					break;
				}
			}
			current += added;
			if (current - before_step == 0)
			{
				state = _adjust_no_change;
				result = current;
			}
			// too much: the levels stay
			else if (current > high)
			{
				state = _adjust_done;
				result = before_step;
			}
			else
				state = _adjust_raise;
			before_step = current;
			break;
		case _adjust_raise:
			for (i = 0; i < k_classes; i++)
			{
				switch (i)
				{
				case k_class_voiced:
				case k_class_transition:
					level = levels[i] + 1;
					if (level < k_set_modes && control->sets[i].modes[level] != k_no_mode)
						levels[i] = level;
					break;
				}
			}
			if (current > low)
			{
				state = _adjust_done;
				result = current;
			}
			else
				state = _adjust_raise_music;
			break;
		// music gets as many bits more as speech got for each sample
		case _adjust_raise_music:
			added = (int)((float)(current - before_speech) / total * (dword)encoder->music_samples);
			control->music_bits += added;
			current += control->music_count * added;
			if (current <= low && current <= high)
				state = _adjust_measure_raise;
			else
			{
				state = _adjust_done;
				result = current;
				if (result >= high)
					result = high;
			}
			before_step = current;
			before_speech = current;
			break;
		// one level down for each class whose mode is the richest one
		case _adjust_lower:
			for (i = 0; i < k_classes; i++)
			{
				mode_bits_changed[i] = 0;
				mode = control->sets[i].modes[levels[i]];
				if (mode == richest)
				{
					level = levels[i] - 1;
					if (level >= 0)
					{
						mode_bits_changed[i] = (mode_bits[control->sets[i].modes[levels[i]]].bits - mode_bits[control->sets[i].modes[level]].bits) / encoder->frame_parts;
						levels[i] = level;
						current -= control->counts[i] * mode_bits_changed[i];
					}
				}
			}
			// as in the original: no comparison here, so `richest` becomes the mode of the last class (transition)
			richest = control->sets[k_class_silence].modes[levels[k_class_silence]];
			for (i = 1; i < k_classes; i++)
				richest = control->sets[i].modes[levels[i]];
			if (current < low)
			{
				state = _adjust_done;
				result = current;
			}
			else if (richest == control->sets[k_class_silence].modes[0])
			{
				state = _adjust_at_lowest;
				result = current;
			}
			else if (current - before_step == 0)
			{
				state = _adjust_no_change;
				result = current;
			}
			else
				state = _adjust_lower_music;
			before_step = current;
			break;
		// and as many bits fewer for music
		case _adjust_lower_music:
			added = (int)((float)(before_speech - current) / total * (dword)encoder->music_samples);
			control->music_bits -= added;
			current -= control->music_count * added;
			if (current < low)
			{
				state = _adjust_done;
				result = current;
			}
			else
				state = _adjust_lower;
			before_speech = current;
			before_step = current;
			break;
		default:
			state = _adjust_at_lowest;
			break;
		}
	}
done:
	return result;
}

// Hands type and transition of the last of `count` superframes on as those of the superframe in front of the next packet, superframes[-1].
// @retail 0x33fe36
void encoder_keep_last_superframe(s_wmav_encoder *encoder, int count)
{
	encoder->superframes[-1].type = encoder->superframes[count - 1].type;
	encoder->superframes[-1].is_transition = encoder->superframes[count - 1].is_transition;
}

// At a superframe of music: works out music_buffer_bytes, how many bytes of the music encoder's buffer count as full already. k_wmav_fail
// if the superframe before is of no known type. Nothing happens for speech.
// @retail 0x33fe5c
HRESULT encoder_music_buffer_room(s_wmav_encoder *encoder, int superframe)
{
	int packet_bytes = (int)((dword)encoder->packet_samples * encoder->rate_control->bits_per_sample) >> 3;
	int waiting_bits, buffer_bytes, music_size;

	if (encoder->superframes[superframe].type == k_superframe_music)
	{
		waiting_bits = encoder->left_bits + encoder->header_bits + encoder->buffer_bits;
		if (encoder->superframes[superframe - 1].type == k_superframe_music)
		{
			// music goes on: at the start of a packet not more than what waits in the buffer
			if (superframe == 0)
				if ((int)((dword)encoder->buffer_bits >> 3) < encoder->music_buffer_bytes)
					encoder->music_buffer_bytes = encoder->buffer_bits >> 3;
		}
		else if (encoder->superframes[superframe - 1].type == k_superframe_speech)
		{
			// music begins: what waits, less the share that the music encoder's own buffer has of the whole one
			music_size = encoder->music_buffer_size;
			buffer_bytes = (encoder->lookahead_packets + encoder->buffer_packets + 1) * packet_bytes;
			if (music_size >= buffer_bytes)
				buffer_bytes++;
			encoder->music_buffer_bytes = (waiting_bits >> 3) - (int)((float)(waiting_bits >> 3) / buffer_bytes * music_size);
			encoder->music_buffer_bytes = MAX(encoder->music_buffer_bytes, 0);
			encoder->music_buffer_bytes = MIN(encoder->music_buffer_bytes, encoder->most_music_buffer_bytes);
		}
		else
			return k_wmav_fail;
	}
	return k_wmav_ok;
}

// About how many bits the superframes from first to last - 1 take with the given levels. Music takes music_bits for each superframe. The
// counts of parts and of music superframes in the rate control begin at 0 here.
// @retail 0x33ff42
int rate_control_expected_bits(s_wmav_encoder *encoder, const int *levels, int first, int last, int by_frame)
{
	int total = 0;
	s_wmav_rate_control *control = encoder->rate_control;
	int i;

	control->music_count = 0;
	memset(control->counts, 0, sizeof(control->counts));
	control->silent_count = 0;
	for (i = first; i < last; i++)
	{
		if (encoder->superframes[i].type == k_superframe_speech)
			total += rate_control_superframe_bits(encoder, levels, i, by_frame);
		else
		{
			total += encoder->rate_control->music_bits;
			control->music_count++;
		}
	}
	return total;
}

// For each frame of a superframe: the modes to try, the bits it shall take (frame_bits), the most it may take (most_frame_bits, with
// `extra` bits more for each part) and what is left for it if the frames behind it get what they shall (frame_bit_limits).
// k_wmav_unexpected for a class or a bit rate that is not foreseen.
// @retail 0x33ffbb
HRESULT rate_control_choose_modes(s_wmav_encoder *encoder, int superframe, int extra)
{
	s_wmav_rate_control *control = encoder->rate_control;
	int first = encoder->superframes[superframe].input_position / encoder->frame_samples * encoder->frame_parts;
	s_wmav_part *first_part = &encoder->part_analyses[first];
	const s_wmav_bits *mode_bits = encoder->mode_bits;
	// for each frame the mode at its level and at most_levels; at the end the sums of the bits from each frame on
	dword modes[3], most_modes[3];
	int i, j, type, all_silent, base, expected, limit;

	for (i = 0; i < encoder->superframe_frames; i++)
	{
		type = encoder->frame_types[i];
		modes[i] = control->sets[type].modes[control->levels[type]];
		most_modes[i] = control->sets[type].modes[control->most_levels[type]];
		if (type == k_class_silence && encoder->silence_at_music_level)
		{
			all_silent = 1;
			for (j = 0; j < encoder->frame_parts; j++)
			{
				if (first_part[encoder->frame_parts * i + j].energy >= k_silent_part_energy)
				{
					all_silent = 0;
					break;
				}
			}
			if (all_silent)
				modes[i] = most_modes[i] = control->silence_mode;
		}
		encoder->frame_bits[i] = mode_bits[modes[i]].bits;
		encoder->most_frame_bits[i] = encoder->frame_parts * extra + mode_bits[most_modes[i]].bits;
	}
	// Each bit rate has its own rules for frames with pitch: a richer mode than the level's one if most_frame_bits allows it
	if (encoder->samples_per_second == 8000 && (encoder->bytes_per_second == 500 || encoder->bytes_per_second == 625))
	{
		for (i = 0; i < encoder->superframe_frames; i++)
		{
			switch (encoder->frame_types[i])
			{
			case k_class_silence:
			case k_class_unvoiced:
				break;
			case k_class_transition:
				// as in the original: counted from the start of the packet, not of the superframe. It does no harm: encoder_list_modes
				// makes a new list for these frames.
				first = encoder->frame_parts * i;
				if (encoder->bytes_per_second == 625)
				{
					if (encoder->frame_bits[i] < mode_bits[_mode_8k_line_4x7].bits && encoder->most_frame_bits[i] >= mode_bits[_mode_8k_line_4x7].bits)
						modes[i] = _mode_8k_line_4x7;
				}
				else if (encoder->part_analyses[first].energy > (encoder->pitch_analysis.noise_level * 0.2) + encoder->pitch_analysis.speech_level * 0.8)
				{
					if (encoder->frame_bits[i] < mode_bits[_mode_8k_line_4x7].bits && encoder->most_frame_bits[i] >= mode_bits[_mode_8k_line_4x7].bits)
						modes[i] = _mode_8k_line_4x7;
				}
				else if (encoder->part_analyses[first].energy > (encoder->pitch_analysis.noise_level * 0.4) + encoder->pitch_analysis.speech_level * 0.6)
				{
					if (encoder->frame_bits[i] < mode_bits[_mode_8k_line_2x10].bits && encoder->most_frame_bits[i] >= mode_bits[_mode_8k_line_2x10].bits)
						modes[i] = _mode_8k_line_2x10;
				}
				break;
			case k_class_voiced:
				if (encoder->frame_bits[i] >= mode_bits[_mode_8k_line_2x10].bits && encoder->most_frame_bits[i] >= mode_bits[_mode_8k_line_4x7].bits)
					modes[i] = _mode_8k_line_4x7;
				break;
			default:
				return k_wmav_unexpected;
			}
			encoder->mode_choices[i].count = 1;
			encoder->mode_choices[i].modes[0] = (word)modes[i];
		}
	}
	else if (encoder->samples_per_second == 8000 && encoder->bytes_per_second == 1000)
	{
		for (i = 0; i < encoder->superframe_frames; i++)
		{
			encoder->mode_choices[i].count = 1;
			encoder->mode_choices[i].modes[0] = (word)modes[i];
			if (encoder->frame_types[i] == k_class_voiced || encoder->frame_types[i] == k_class_transition)
			{
				if (modes[i] == _mode_8k_lags_4x5 && encoder->most_frame_bits[i] >= mode_bits[_mode_8k_lags_4x7].bits)
				{
					encoder->mode_choices[i].count = 2;
					encoder->mode_choices[i].modes[1] = _mode_8k_lags_4x7;
				}
				if (modes[i] == _mode_8k_lags_4x7 && encoder->most_frame_bits[i] >= mode_bits[_mode_8k_lags_4x10].bits)
				{
					encoder->mode_choices[i].count = 2;
					encoder->mode_choices[i].modes[1] = _mode_8k_lags_4x10;
				}
				if (modes[i] == _mode_8k_lags_4x10 && encoder->most_frame_bits[i] >= mode_bits[_mode_8k_lags_8x7].bits)
				{
					encoder->mode_choices[i].count = 2;
					encoder->mode_choices[i].modes[1] = _mode_8k_lags_8x7;
				}
			}
		}
	}
	else if (encoder->samples_per_second == 11025 && encoder->bytes_per_second == 1250)
	{
		for (i = 0; i < encoder->superframe_frames; i++)
		{
			switch (encoder->frame_types[i])
			{
			case k_class_silence:
			case k_class_unvoiced:
				break;
			case k_class_transition:
				if (modes[i] < _mode_11k_lags_4x5 && encoder->most_frame_bits[i] >= mode_bits[_mode_11k_lags_4x5].bits)
					modes[i] = _mode_11k_lags_4x5;
				else if (modes[i] < _mode_11k_lags_2x5 && encoder->most_frame_bits[i] >= mode_bits[_mode_11k_lags_2x5].bits)
					modes[i] = _mode_11k_lags_2x5;
				break;
			case k_class_voiced:
				if (modes[i] < _mode_11k_lags_2x5 && encoder->most_frame_bits[i] >= mode_bits[_mode_11k_lags_2x5].bits)
					modes[i] = _mode_11k_lags_2x5;
				break;
			default:
				return k_wmav_unexpected;
			}
			encoder->mode_choices[i].count = 1;
			encoder->mode_choices[i].modes[0] = (word)modes[i];
		}
	}
	else if (encoder->samples_per_second == 16000 && encoder->bytes_per_second == 1500)
	{
		for (i = 0; i < encoder->superframe_frames; i++)
		{
			switch (encoder->frame_types[i])
			{
			case k_class_silence:
			case k_class_unvoiced:
				break;
			case k_class_voiced:
			case k_class_transition:
				if (modes[i] < _mode_16k_lags_2x7 && encoder->most_frame_bits[i] >= mode_bits[_mode_16k_lags_2x7].bits)
					modes[i] = _mode_16k_lags_2x7;
				else if (modes[i] < _mode_16k_lags_2x5 && encoder->most_frame_bits[i] >= mode_bits[_mode_16k_lags_2x5].bits)
					modes[i] = _mode_16k_lags_2x5;
				break;
			default:
				return k_wmav_unexpected;
			}
			encoder->mode_choices[i].count = 1;
			encoder->mode_choices[i].modes[0] = (word)modes[i];
		}
	}
	else if (encoder->samples_per_second == 16000 && encoder->bytes_per_second == 2000)
	{
		for (i = 0; i < encoder->superframe_frames; i++)
		{
			switch (encoder->frame_types[i])
			{
			case k_class_silence:
			case k_class_unvoiced:
				break;
			case k_class_transition:
				if (modes[i] < _mode_16k_lags_4x5 && encoder->most_frame_bits[i] >= mode_bits[_mode_16k_lags_4x5].bits)
					modes[i] = _mode_16k_lags_4x5;
				else if (modes[i] < _mode_16k_lags_2x5 && encoder->most_frame_bits[i] >= mode_bits[_mode_16k_lags_2x5].bits)
					modes[i] = _mode_16k_lags_2x5;
				break;
			case k_class_voiced:
				if (modes[i] < _mode_16k_lags_2x5 && encoder->most_frame_bits[i] >= mode_bits[_mode_16k_lags_2x5].bits)
					modes[i] = _mode_16k_lags_2x5;
				break;
			default:
				return k_wmav_unexpected;
			}
			encoder->mode_choices[i].count = 1;
			encoder->mode_choices[i].modes[0] = (word)modes[i];
		}
	}
	else if (encoder->samples_per_second == 22050 && encoder->bytes_per_second == 2500)
	{
		for (i = 0; i < encoder->superframe_frames; i++)
		{
			switch (encoder->frame_types[i])
			{
			case k_class_silence:
			case k_class_unvoiced:
				break;
			case k_class_transition:
				if (modes[i] < _mode_22k_lags_4x5 && encoder->most_frame_bits[i] >= mode_bits[_mode_22k_lags_4x5].bits)
					modes[i] = _mode_22k_lags_4x5;
				else if (modes[i] < _mode_22k_lags_2x5 && encoder->most_frame_bits[i] >= mode_bits[_mode_22k_lags_2x5].bits)
					modes[i] = _mode_22k_lags_2x5;
				break;
			case k_class_voiced:
				if (modes[i] < _mode_22k_lags_2x5 && encoder->most_frame_bits[i] >= mode_bits[_mode_22k_lags_2x5].bits)
					modes[i] = _mode_22k_lags_2x5;
				break;
			default:
				return k_wmav_unexpected;
			}
			encoder->mode_choices[i].count = 1;
			encoder->mode_choices[i].modes[0] = (word)modes[i];
		}
	}
	else
		return k_wmav_unexpected;

	// the bits of each frame and of those behind it
	for (i = encoder->superframe_frames - 1; i >= 0; i--)
	{
		modes[i] = encoder->frame_bits[i];
		most_modes[i] = encoder->most_frame_bits[i];
		if (i < encoder->superframe_frames - 1)
		{
			modes[i] += modes[i + 1];
			most_modes[i] += most_modes[i + 1];
		}
	}
	// what the superframes behind this one would take at most, less what they shall take, may be used here
	base = encoder->left_bits + encoder->buffer_bits;
	expected = rate_control_expected_bits(encoder, control->levels, superframe + 1, encoder->ready_superframes, 0) + base;
	limit = rate_control_expected_bits(encoder, control->most_levels, superframe + 1, encoder->ready_superframes, 0) + base;
	limit = most_modes[0] - expected + limit;
	encoder->frame_bit_limits[encoder->superframe_frames - 1] = limit;
	for (i = encoder->superframe_frames - 2; i >= 0; i--)
		encoder->frame_bit_limits[i] = limit - modes[i + 1];
	return k_wmav_ok;
}

// Cuts the input into superframes and returns how many of them can be coded now, those that begin in this packet; planned_superframes
// counts those that begin in the lookahead too. The first superframe without any input (a flush of an empty stream) has no samples that
// count.
// All superframes are speech here. The loop's code shows that a branch for the other kind stood in it: count and samples have a second
// value there, so no pointer runs along, and the compiler had numbered about a hundred expressions before the first use of count. The
// branch never runs and left no code behind, so what stands in it (a superframe that follows music) is a guess.
// @retail 0x34077e
int encoder_cut_superframes(s_wmav_encoder *encoder)
{
	int part_samples = encoder->frame_samples / encoder->frame_parts;
	int samples = encoder->superframe_length;
	int input_position = encoder->input_position;
	int output_position = encoder->output_position;
	int packet_samples = encoder->packet_samples;
	int count = 0;
	int last_type = k_superframe_speech;
	int i;

	if (encoder->state == k_encoder_new)
	{
		encoder->superframes[-1].type = (byte)encoder->first_type;
		if (encoder->input_end == 0)
		{
			encoder->superframes[0].input_position = 0;
			encoder->superframes[0].output_position = 0;
			encoder->superframes[1].input_position = 0;
			encoder->superframes[1].output_position = 0;
			encoder->superframes[0].samples = samples;
			encoder->superframes[0].short_samples = 0;
			encoder->superframes[0].type = k_superframe_speech;
			encoder->superframes[0].is_transition = 0;
			encoder->superframes[0].music_offset = -1;
			encoder->planned_superframes = 1;
			return encoder->ready_superframes = 1;
		}
		encoder->superframes[0].is_transition = 0;
		encoder->superframes[0].music_offset = -1;
	}
	encoder->superframes[0].input_position = input_position;
	encoder->superframes[0].output_position = output_position;
	encoder->superframes[0].type = k_superframe_speech;
	encoder->superframes[0].music_offset = -1;
	encoder->superframes[0].is_transition = 0;
	while (input_position < encoder->input_end)
	{
		if (last_type == k_superframe_music)
		{
			samples = encoder->music_samples;
			for (i = 0; i < samples; i++)
				encoder->filtered[input_position + i] = encoder->input[input_position + i] * ((float)i / samples) + encoder->raw_input[input_position + i] * (1.0f - (float)i / samples);
			for (i = 0; i < count; i++)
				encoder->superframes[i].music_offset += samples;
			count = i;
			continue;
		}
		// four parts behind a superframe must be there too
		if (input_position + samples + part_samples * 4 > encoder->input_size - encoder->history)
			break;
		output_position += samples;
		input_position += samples;
		encoder->superframes[count].output_position = input_position - samples;
		encoder->superframes[count + 1].input_position = input_position;
		encoder->superframes[count + 1].output_position = output_position;
		encoder->superframes[count].samples = samples;
		// -1: full; the input may end within it
		encoder->superframes[count].short_samples = -1;
		encoder->superframes[count + 1].short_samples = -2;
		if (encoder->superframes[count].input_position + encoder->superframes[count].samples > encoder->input_end)
			encoder->superframes[count].short_samples = encoder->input_end - encoder->superframes[count].input_position;
		if (encoder->superframes[count].samples != 0)
			count++;
		else
			encoder->superframes[count].input_position = encoder->superframes[count].output_position;
		encoder->superframes[count].type = k_superframe_speech;
		encoder->superframes[count].music_offset = -1;
		encoder->superframes[count].is_transition = 0;
		last_type = k_superframe_speech;
	}
	// how many begin before the end of the lookahead, and of the packet
	encoder->planned_superframes = 0;
	while (encoder->superframes[encoder->planned_superframes].input_position < (encoder->lookahead_packets + 1) * packet_samples && encoder->planned_superframes < count)
		encoder->planned_superframes++;
	i = 0;
	while (encoder->superframes[i].input_position < packet_samples && i < encoder->planned_superframes)
		i++;
	return encoder->ready_superframes = i;
}

// Before a superframe is coded: chooses the levels for it, so that the bits in the buffer stay between half and four fifths of what may be
// saved up, and never above 99 percent; then rate_control_choose_modes chooses its modes. Hands the error of that on. For music it only
// works out speech_share.
// @retail 0x3409e7
HRESULT rate_control_plan_superframe(s_wmav_encoder *encoder, int superframe)
{
	s_wmav_superframe *current = &encoder->superframes[superframe];

	if (current->type == k_superframe_speech)
	{
		dword input_count = encoder->input_count;
		int part_samples = encoder->frame_samples / encoder->frame_parts;
		s_wmav_rate_control *control = encoder->rate_control;
		int waiting_bits, bits, low, high, extra, count, most_bits, limit;
		float saved_bits, one_packet;

		// 1. The levels at which the superframes of packet and lookahead fill the buffer well
		rate_control_reset_levels(encoder);
		waiting_bits = encoder->buffer_bits + encoder->left_bits;
		bits = rate_control_expected_bits(encoder, control->levels, superframe, encoder->planned_superframes, 0) + waiting_bits;
		saved_bits = (float)(control->buffer_bits - control->packet_bits);
		one_packet = (float)control->packet_bits;
		high = (int)(saved_bits * 0.8f + one_packet);
		low = (int)(saved_bits * 0.5f + one_packet);
		// the bits that go out with the packets of the lookahead
		if (input_count > (dword)encoder->packet_samples)
			bits -= (int)((dword)(encoder->superframes[encoder->planned_superframes].input_position - encoder->packet_samples) * control->bits_per_sample);
		if (bits < low)
			rate_control_adjust_levels(encoder, control->levels, superframe, encoder->planned_superframes, bits, low, high);
		else if (bits > high)
		{
			rate_control_adjust_levels(encoder, control->levels, superframe, encoder->planned_superframes, bits, high, high);
			if ((dword)control->levels[k_class_voiced] < (dword)control->lowest_pitched_level || (dword)control->levels[k_class_transition] < (dword)control->lowest_pitched_level)
				control->levels[k_class_voiced] = control->levels[k_class_transition] = control->lowest_pitched_level;
		}
		// 2. most_levels: the richest modes with which the buffer is not overfull; what is left is shared by the parts with pitch
		if (bits < high)
		{
			most_bits = rate_control_adjust_levels(encoder, control->most_levels, superframe, encoder->planned_superframes, bits, high, high);
			count = (int)((float)(dword)(encoder->music_samples * control->music_count) / part_samples + (control->counts[k_class_voiced] + control->counts[k_class_transition]));
			if (count != 0)
				extra = (high - most_bits) / count;
			else
				extra = 0;
		}
		else
		{
			memcpy(control->most_levels, control->levels, sizeof(control->levels));
			extra = 0;
		}
		// 3. The buffer must not overflow by the superframes of this packet: 99 percent for the last one, whose classes are known by frame,
		// 90 percent for the others
		encoder->is_tight = 0;
		saved_bits = (float)(control->buffer_bits - control->packet_bits);
		one_packet = (float)control->packet_bits;
		high = (int)(saved_bits * 0.99f + one_packet);
		limit = (int)(saved_bits * 0.9f + one_packet);
		if (superframe == encoder->ready_superframes - 1)
		{
			bits = rate_control_expected_bits(encoder, control->levels, superframe, superframe + 1, 1) + waiting_bits;
			if (bits > high)
			{
				rate_control_adjust_levels(encoder, control->levels, superframe, superframe + 1, bits, high, high);
				memcpy(control->most_levels, control->levels, sizeof(control->levels));
				encoder->is_tight = 1;
				extra = 0;
			}
			else
			{
				bits = rate_control_expected_bits(encoder, control->most_levels, superframe, superframe + 1, 1) + waiting_bits;
				if (bits > high)
				{
					rate_control_adjust_levels(encoder, control->most_levels, superframe, superframe + 1, bits, high, high);
					extra = 0;
				}
			}
		}
		else
		{
			bits = rate_control_expected_bits(encoder, control->levels, superframe, encoder->ready_superframes, 0) + waiting_bits;
			if (bits > limit)
			{
				rate_control_adjust_levels(encoder, control->levels, superframe, encoder->ready_superframes, bits, limit, limit);
				if ((dword)control->levels[k_class_voiced] < (dword)control->lowest_pitched_level || (dword)control->levels[k_class_transition] < (dword)control->lowest_pitched_level)
				{
					// rather modes with pitch, if the last tenth has room for them
					int levels[k_classes];

					memcpy(levels, control->levels, sizeof(levels));
					levels[k_class_voiced] = levels[k_class_transition] = control->lowest_pitched_level;
					bits = rate_control_expected_bits(encoder, levels, superframe, encoder->ready_superframes, 0) + waiting_bits;
					if (bits <= high)
						memcpy(control->levels, levels, sizeof(levels));
				}
				memcpy(control->most_levels, control->levels, sizeof(control->levels));
				encoder->is_tight = 1;
				extra = 0;
			}
			else
			{
				bits = rate_control_expected_bits(encoder, control->most_levels, superframe, encoder->ready_superframes, 0) + waiting_bits;
				if (bits > high)
				{
					rate_control_adjust_levels(encoder, control->most_levels, superframe, encoder->ready_superframes, bits, high, high);
					extra = 0;
				}
			}
		}
		return rate_control_choose_modes(encoder, superframe, extra);
	}
	else
	{
		int music = 0;
		int speech = 0;
		int speech_seen = 0;
		int i;
		int samples;
		float speech_share, share_behind_music;

		for (i = superframe; i < encoder->planned_superframes; i++)
		{
			if (encoder->superframes[i].type == k_superframe_speech)
			{
				speech += encoder->superframe_frames * encoder->frame_samples;
				speech_seen = 1;
			}
			else if (speech_seen == 0)
				music += encoder->music_samples;
		}
		samples = encoder->superframes[encoder->planned_superframes].input_position - current->input_position;
		speech_share = (float)((float)speech / (float)samples);
		share_behind_music = (float)(1.0f - (float)music / (float)samples);
		encoder->speech_share = MAX(speech_share, share_behind_music);
	}
	return k_wmav_ok;
}
