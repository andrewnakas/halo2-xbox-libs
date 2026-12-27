// How many bits a superframe and its frames may have: begin with rate_control_plan_superframe, at the end. encoder_cut_superframes divides the
// input into superframes.
// @flags /O1 /Oi
#include "wmav_lib.h"
#include "layout_checks.h"

typedef struct s_rate_entry         // 0xe8 bytes: modes allowed at one bit rate
{
	dword samples_per_second;
	dword bits_per_second;
	s_wmav_mode_set sets[4];
} s_rate_entry;
CHECK_SIZE(s_rate_entry, 0xe8);

void *memset(void *, int, unsigned int);
void *memcpy(void *, const void *, unsigned int);

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

extern const s_rate_entry g_speech_rate_modes[7];

// Works out how many bits there are, and takes the modes that the bit rate allows from the table. k_wmav_fail if it has no such
// bit rate.
// @retail 0x33f70f
HRESULT rate_control_init(s_wmav_encoder *encoder)
{
	s_wmav_rate_control *control = encoder->rate_control;
	const s_rate_entry *entry = 0;
	int i, parts, mode, other, header;
	dword k;

	if (control == 0)
		return k_wmav_fail;
	for (k = 0; k < 7; k++)
	{
		if (encoder->samples_per_second == g_speech_rate_modes[k].samples_per_second && encoder->bytes_per_second * 8 == g_speech_rate_modes[k].bits_per_second)
		{
			entry = &g_speech_rate_modes[k];
			break;
		}
	}
	if (entry == 0)
		return k_wmav_fail;
	for (i = 0; i < 4; i++)
		control->sets[i] = entry->sets[i];
	control->bits_per_part = (int)(((float)encoder->frame_samples / (encoder->frame_parts * encoder->samples_per_second)) * (encoder->bytes_per_second * 8) + 0.2f);
	parts = encoder->packet_superframes * encoder->superframe_frames * encoder->frame_parts;
	header = encoder->header_bits;
	control->packet_bits = control->bits_per_part * parts;
	control->buffer_bits = (encoder->lookahead_packets + encoder->buffer_packets + 1) * (control->bits_per_part * parts - header);
	control->music_block_samples = (dword)encoder->music_samples / encoder->field_924c;
	control->bits_per_sample = (1.0f / encoder->samples_per_second) * (encoder->bytes_per_second * 8);
	mode = control->sets[0].modes[control->sets[0].level];
	other = control->sets[1].modes[control->sets[1].level];
	for (i = control->sets[2].level; i > 0; i--)
		if (control->sets[2].modes[i - 1] == mode || control->sets[2].modes[i - 1] == other)
			break;
	control->lowest_pitched_level = i;
	control->silence_mode = mode;
	if (encoder->field_4724)
		control->sets[0].level = control->sets[0].music_level;
	if (encoder->field_4728)
		control->sets[1].level = control->sets[1].music_level;
	return k_wmav_ok;
}

// Goes back to the levels that fit the bit rate on average.
// @retail 0x33f8c3
HRESULT rate_control_reset_levels(s_wmav_encoder *encoder)
{
	s_wmav_rate_control *control = encoder->rate_control;
	int i;

	for (i = 0; i < 4; i++)
		control->levels[i] = control->most_levels[i] = control->sets[i].level;
	control->music_bits = (int)((dword)encoder->music_samples * control->bits_per_sample);
	return k_wmav_ok;
}

// About how many bits a superframe of speech takes with the given levels. by_frame: the classes of its frames are known,
// otherwise those of the parts stand in. Counts the parts of each class on the way.
// @retail 0x33f910
int rate_control_superframe_bits(s_wmav_encoder *encoder, const int *levels, int superframe, int by_frame)
{
	int bits = 0;
	int part_samples = encoder->frame_samples / encoder->frame_parts;
	int first = encoder->superframes[superframe].input_position / part_samples;
	s_wmav_part *part = &encoder->part_analyses[first];
	s_wmav_rate_control *control = encoder->rate_control;
	const s_wmav_bits *mode_bits = encoder->mode_bits;
	int i, j, type, silent;

	if (by_frame == 0)
	{
		for (i = 0; i < encoder->superframe_frames * encoder->frame_parts; i++)
		{
			type = part[i].type;
			bits += mode_bits[control->sets[type].modes[levels[type]]].bits;
			control->counts[type]++;
			if (type == k_class_silence && encoder->field_4724 && part->energy < 30.0)
			{
				bits += mode_bits[control->silence_mode].bits - mode_bits[control->sets[0].modes[levels[0]]].bits;
				control->silent_count++;
				control->counts[0]--;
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
			if (type == k_class_silence && encoder->field_4724)
			{
				silent = 1;
				for (j = 0; j < encoder->frame_parts; j++)
				{
					if (part[encoder->frame_parts * i + j].energy >= 30.0)
					{
						silent = 0;
						break;
					}
				}
				if (silent)
				{
					bits += mode_bits[control->silence_mode].bits - mode_bits[control->sets[0].modes[levels[0]]].bits;
					control->silent_count += encoder->frame_parts;
					control->counts[0] -= encoder->frame_parts;
				}
			}
		}
	}
	return bits + 1;
}

// Raises the levels of voiced parts and transitions while the bits are below `low`, or lowers all of them, the richest first,
// while they are above. Returns the bits that result.
// @retail 0x33fab3
int rate_control_adjust_levels(s_wmav_encoder *encoder, int *levels, int first, int last_superframe, int bits, int low, int high)
{
	int richest = 0;
	int result = bits;
	int start = bits;
	int last = bits;
	int current = bits;
	const s_wmav_bits *mode_bits = encoder->mode_bits;
	s_wmav_rate_control *control = encoder->rate_control;
	int first_state = 1;
	int state;
	int gains[4];
	int i, mode, total, samples, change, level;

	if (bits < low)
		first_state = 3;
	else if (bits > low)
	{
		first_state = 5;
		richest = control->sets[0].modes[levels[0]];
		for (i = 1; i < 4; i++)
		{
			mode = control->sets[i].modes[levels[i]];
			if (richest <= mode)
				richest = mode;
		}
	}
	total = 0;
	samples = encoder->frame_samples / encoder->frame_parts;
	for (i = 0; i < 4; i++)
		total += control->counts[i] * samples;
	if (total == 0)
		total = samples;
	state = first_state;
	while (state != 0)
	{
		switch (state)
		{
		case 0:
			goto done;
		case 1:
			goto done;
		case 2:
			goto done;
		case 3:
			change = 0;
			for (i = 0; i < 4; i++)
			{
				switch (i)
				{
				case 0:
				case 1:
					gains[i] = 0;
					break;
				case 2:
				case 3:
					level = levels[i] + 1;
					if (level < 12 && control->sets[i].modes[level] != -1)
					{
						gains[i] = (mode_bits[control->sets[i].modes[level]].bits - mode_bits[control->sets[i].modes[levels[i]]].bits) / encoder->frame_parts;
						change += control->counts[i] * gains[i];
					}
					break;
				}
			}
			current += change;
			if (current - last == 0)
			{
				state = 2;
				result = current;
			}
			else if (current > high)
			{
				state = 1;
				result = last;
			}
			else
				state = 7;
			last = current;
			break;
		case 7:
			for (i = 0; i < 4; i++)
			{
				switch (i)
				{
				case 2:
				case 3:
					level = levels[i] + 1;
					if (level < 12 && control->sets[i].modes[level] != -1)
						levels[i] = level;
					break;
				}
			}
			if (current > low)
			{
				state = 1;
				result = current;
			}
			else
				state = 4;
			break;
		case 4:
			change = (int)((float)(current - start) / total * (dword)encoder->music_samples);
			control->music_bits += change;
			current += control->music_count * change;
			if (current <= low && current <= high)
				state = 3;
			else
			{
				state = 1;
				result = current;
				if (result >= high)
					result = high;
			}
			last = current;
			start = current;
			break;
		case 5:
			for (i = 0; i < 4; i++)
			{
				gains[i] = 0;
				mode = control->sets[i].modes[levels[i]];
				if (mode == richest)
				{
					level = levels[i] - 1;
					if (level >= 0)
					{
						gains[i] = (mode_bits[control->sets[i].modes[levels[i]]].bits - mode_bits[control->sets[i].modes[level]].bits) / encoder->frame_parts;
						levels[i] = level;
						current -= control->counts[i] * gains[i];
					}
				}
			}
			richest = control->sets[0].modes[levels[0]];
			for (i = 1; i < 4; i++)
				richest = control->sets[i].modes[levels[i]];
			if (current < low)
			{
				state = 1;
				result = current;
			}
			else if (richest == control->sets[0].modes[0])
			{
				state = 0;
				result = current;
			}
			else if (current - last == 0)
			{
				state = 2;
				result = current;
			}
			else
				state = 6;
			last = current;
			break;
		case 6:
			change = (int)((float)(start - current) / total * (dword)encoder->music_samples);
			control->music_bits -= change;
			current -= control->music_count * change;
			if (current < low)
			{
				state = 1;
				result = current;
			}
			else
				state = 5;
			start = current;
			last = current;
			break;
		default:
			state = 0;
			break;
		}
	}
done:
	return result;
}

// Hands the last superframe of the list on as the first of the next packet.
// @retail 0x33fe36
void encoder_keep_last_superframe(s_wmav_encoder *encoder, int count)
{
	encoder->superframes[-1].type = encoder->superframes[count - 1].type;
	encoder->superframes[-1].is_transition = encoder->superframes[count - 1].is_transition;
}

// At a superframe of music: how many bytes of the music encoder's buffer count as full.
// @retail 0x33fe5c
HRESULT encoder_music_buffer_room(s_wmav_encoder *encoder, int superframe)
{
	int bytes = (int)((dword)encoder->packet_samples * encoder->rate_control->bits_per_sample) >> 3;
	int left, count, used;

	if (encoder->superframes[superframe].type == k_superframe_music)
	{
		left = encoder->left_bits + encoder->header_bits + encoder->buffer_bits;
		if (encoder->superframes[superframe - 1].type == k_superframe_music)
		{
			if (superframe == 0)
				if ((int)((dword)encoder->buffer_bits >> 3) < encoder->music_buffer_bytes)
					encoder->music_buffer_bytes = encoder->buffer_bits >> 3;
		}
		else if (encoder->superframes[superframe - 1].type == k_superframe_speech)
		{
			used = encoder->music_buffer_size;
			count = (encoder->lookahead_packets + encoder->buffer_packets + 1) * bytes;
			if (used >= count)
				count++;
			encoder->music_buffer_bytes = (left >> 3) - (int)((float)(left >> 3) / count * used);
			encoder->music_buffer_bytes = MAX(encoder->music_buffer_bytes, 0);
			encoder->music_buffer_bytes = MIN(encoder->music_buffer_bytes, encoder->most_music_buffer_bytes);
		}
		else
			return k_wmav_fail;
	}
	return k_wmav_ok;
}

// About how many bits the superframes from first to last take with the given levels. Music takes music_bits for each
// superframe.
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

// Sets the modes to try for each frame of a superframe, the bits it shall take and the most it may. k_wmav_unexpected for a class
// or a bit rate that is not foreseen.
// @retail 0x33ffbb
HRESULT rate_control_choose_modes(s_wmav_encoder *encoder, int superframe, int extra)
{
	s_wmav_rate_control *control = encoder->rate_control;
	int part = encoder->superframes[superframe].input_position / encoder->frame_samples * encoder->frame_parts;
	s_wmav_part *first_part = &encoder->part_analyses[part];
	const s_wmav_bits *mode_bits = encoder->mode_bits;
	dword modes[3], low_modes[3];
	int i, j, type, silent, base, wanted, lowest;

	for (i = 0; i < encoder->superframe_frames; i++)
	{
		type = encoder->frame_types[i];
		modes[i] = control->sets[type].modes[control->levels[type]];
		low_modes[i] = control->sets[type].modes[control->most_levels[type]];
		if (type == k_class_silence && encoder->field_4724)
		{
			silent = 1;
			for (j = 0; j < encoder->frame_parts; j++)
			{
				if (first_part[encoder->frame_parts * i + j].energy >= 30.0)
				{
					silent = 0;
					break;
				}
			}
			if (silent)
				modes[i] = low_modes[i] = control->silence_mode;
		}
		encoder->frame_bits[i] = mode_bits[modes[i]].bits;
		encoder->most_frame_bits[i] = encoder->frame_parts * extra + mode_bits[low_modes[i]].bits;
	}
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
				part = encoder->frame_parts * i;
				if (encoder->bytes_per_second == 625)
				{
					if (encoder->frame_bits[i] < mode_bits[12].bits && encoder->most_frame_bits[i] >= mode_bits[12].bits)
						modes[i] = 12;
				}
				else if (encoder->part_analyses[part].energy > (encoder->pitch_analysis.noise_level * 0.2) + encoder->pitch_analysis.speech_level * 0.8)
				{
					if (encoder->frame_bits[i] < mode_bits[12].bits && encoder->most_frame_bits[i] >= mode_bits[12].bits)
						modes[i] = 12;
				}
				else if (encoder->part_analyses[part].energy > (encoder->pitch_analysis.noise_level * 0.4) + encoder->pitch_analysis.speech_level * 0.6)
				{
					if (encoder->frame_bits[i] < mode_bits[7].bits && encoder->most_frame_bits[i] >= mode_bits[7].bits)
						modes[i] = 7;
				}
				break;
			case k_class_voiced:
				if (encoder->frame_bits[i] >= mode_bits[7].bits && encoder->most_frame_bits[i] >= mode_bits[12].bits)
					modes[i] = 12;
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
				if (modes[i] == 10 && encoder->most_frame_bits[i] >= mode_bits[13].bits)
				{
					encoder->mode_choices[i].count = 2;
					encoder->mode_choices[i].modes[1] = 13;
				}
				if (modes[i] == 13 && encoder->most_frame_bits[i] >= mode_bits[15].bits)
				{
					encoder->mode_choices[i].count = 2;
					encoder->mode_choices[i].modes[1] = 15;
				}
				if (modes[i] == 15 && encoder->most_frame_bits[i] >= mode_bits[16].bits)
				{
					encoder->mode_choices[i].count = 2;
					encoder->mode_choices[i].modes[1] = 16;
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
				if (modes[i] < 23 && encoder->most_frame_bits[i] >= mode_bits[23].bits)
					modes[i] = 23;
				else if (modes[i] < 20 && encoder->most_frame_bits[i] >= mode_bits[20].bits)
					modes[i] = 20;
				break;
			case k_class_voiced:
				if (modes[i] < 20 && encoder->most_frame_bits[i] >= mode_bits[20].bits)
					modes[i] = 20;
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
				if (modes[i] < 29 && encoder->most_frame_bits[i] >= mode_bits[29].bits)
					modes[i] = 29;
				else if (modes[i] < 28 && encoder->most_frame_bits[i] >= mode_bits[28].bits)
					modes[i] = 28;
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
				if (modes[i] < 31 && encoder->most_frame_bits[i] >= mode_bits[31].bits)
					modes[i] = 31;
				else if (modes[i] < 28 && encoder->most_frame_bits[i] >= mode_bits[28].bits)
					modes[i] = 28;
				break;
			case k_class_voiced:
				if (modes[i] < 28 && encoder->most_frame_bits[i] >= mode_bits[28].bits)
					modes[i] = 28;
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
				if (modes[i] < 39 && encoder->most_frame_bits[i] >= mode_bits[39].bits)
					modes[i] = 39;
				else if (modes[i] < 36 && encoder->most_frame_bits[i] >= mode_bits[36].bits)
					modes[i] = 36;
				break;
			case k_class_voiced:
				if (modes[i] < 36 && encoder->most_frame_bits[i] >= mode_bits[36].bits)
					modes[i] = 36;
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

	for (i = encoder->superframe_frames - 1; i >= 0; i--)
	{
		modes[i] = encoder->frame_bits[i];
		low_modes[i] = encoder->most_frame_bits[i];
		if (i < encoder->superframe_frames - 1)
		{
			modes[i] += modes[i + 1];
			low_modes[i] += low_modes[i + 1];
		}
	}
	base = encoder->left_bits + encoder->buffer_bits;
	wanted = rate_control_expected_bits(encoder, control->levels, superframe + 1, encoder->ready_superframes, 0) + base;
	lowest = rate_control_expected_bits(encoder, control->most_levels, superframe + 1, encoder->ready_superframes, 0) + base;
	lowest = low_modes[0] - wanted + lowest;
	encoder->frame_bit_limits[encoder->superframe_frames - 1] = lowest;
	for (i = encoder->superframe_frames - 2; i >= 0; i--)
		encoder->frame_bit_limits[i] = lowest - modes[i + 1];
	return k_wmav_ok;
}

// Cuts the input into superframes and returns how many of them can be coded now.
// All superframes are speech here. The loop's code shows that a branch for the other kind stood in it: count and samples have a
// second value there, so no pointer runs along, and the compiler had numbered about a hundred expressions before the first use
// of count. The branch never runs and left no code behind, so what stands in it (a superframe that follows music) is a guess.
// @retail 0x34077e
int encoder_cut_superframes(s_wmav_encoder *encoder)
{
	int part = encoder->frame_samples / encoder->frame_parts;
	int samples = encoder->superframe_length;
	int first = encoder->input_position;
	int end = encoder->output_position;
	int superframe = encoder->packet_samples;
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
	encoder->superframes[0].input_position = first;
	encoder->superframes[0].output_position = end;
	encoder->superframes[0].type = k_superframe_speech;
	encoder->superframes[0].music_offset = -1;
	encoder->superframes[0].is_transition = 0;
	while (first < encoder->input_end)
	{
		if (last_type == k_superframe_music)
		{
			samples = encoder->music_samples;
			for (i = 0; i < samples; i++)
				encoder->filtered[first + i] = encoder->input[first + i] * ((float)i / samples) + encoder->raw_input[first + i] * (1.0f - (float)i / samples);
			for (i = 0; i < count; i++)
				encoder->superframes[i].music_offset += samples;
			count = i;
			continue;
		}
		if (first + samples + part * 4 > encoder->input_size - encoder->history)
			break;
		end += samples;
		first += samples;
		encoder->superframes[count].output_position = first - samples;
		encoder->superframes[count + 1].input_position = first;
		encoder->superframes[count + 1].output_position = end;
		encoder->superframes[count].samples = samples;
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
	encoder->planned_superframes = 0;
	while (encoder->superframes[encoder->planned_superframes].input_position < (encoder->lookahead_packets + 1) * superframe && encoder->planned_superframes < count)
		encoder->planned_superframes++;
	i = 0;
	while (encoder->superframes[i].input_position < superframe && i < encoder->planned_superframes)
		i++;
	return encoder->ready_superframes = i;
}

// Before a superframe is coded: chooses the levels for it, so that the bits in the buffer stay between half and four fifths of
// what may be saved up, and never above 99 percent.
// @retail 0x3409e7
HRESULT rate_control_plan_superframe(s_wmav_encoder *encoder, int superframe)
{
	s_wmav_superframe *info = &encoder->superframes[superframe];

	if (info->type == k_superframe_speech)
	{
		dword input_count = encoder->input_count;
		int part_samples = encoder->frame_samples / encoder->frame_parts;
		s_wmav_rate_control *control = encoder->rate_control;
		int base, bits, low, high, extra, count, reached, limit;
		float range, bottom;

		rate_control_reset_levels(encoder);
		base = encoder->buffer_bits + encoder->left_bits;
		bits = rate_control_expected_bits(encoder, control->levels, superframe, encoder->planned_superframes, 0) + base;
		range = (float)(control->buffer_bits - control->packet_bits);
		bottom = (float)control->packet_bits;
		high = (int)(range * 0.8f + bottom);
		low = (int)(range * 0.5f + bottom);
		if (input_count > (dword)encoder->packet_samples)
			bits -= (int)((dword)(encoder->superframes[encoder->planned_superframes].input_position - encoder->packet_samples) * control->bits_per_sample);
		if (bits < low)
			rate_control_adjust_levels(encoder, control->levels, superframe, encoder->planned_superframes, bits, low, high);
		else if (bits > high)
		{
			rate_control_adjust_levels(encoder, control->levels, superframe, encoder->planned_superframes, bits, high, high);
			if ((dword)control->levels[2] < (dword)control->lowest_pitched_level || (dword)control->levels[3] < (dword)control->lowest_pitched_level)
				control->levels[2] = control->levels[3] = control->lowest_pitched_level;
		}
		if (bits < high)
		{
			reached = rate_control_adjust_levels(encoder, control->most_levels, superframe, encoder->planned_superframes, bits, high, high);
			count = (int)((float)(dword)(encoder->music_samples * control->music_count) / part_samples + (control->counts[2] + control->counts[3]));
			if (count != 0)
				extra = (high - reached) / count;
			else
				extra = 0;
		}
		else
		{
			memcpy(control->most_levels, control->levels, sizeof(control->levels));
			extra = 0;
		}
		encoder->is_tight = 0;
		range = (float)(control->buffer_bits - control->packet_bits);
		bottom = (float)control->packet_bits;
		high = (int)(range * 0.99f + bottom);
		limit = (int)(range * 0.9f + bottom);
		if (superframe == encoder->ready_superframes - 1)
		{
			bits = rate_control_expected_bits(encoder, control->levels, superframe, superframe + 1, 1) + base;
			if (bits > high)
			{
				rate_control_adjust_levels(encoder, control->levels, superframe, superframe + 1, bits, high, high);
				memcpy(control->most_levels, control->levels, sizeof(control->levels));
				encoder->is_tight = 1;
				extra = 0;
			}
			else
			{
				bits = rate_control_expected_bits(encoder, control->most_levels, superframe, superframe + 1, 1) + base;
				if (bits > high)
				{
					rate_control_adjust_levels(encoder, control->most_levels, superframe, superframe + 1, bits, high, high);
					extra = 0;
				}
			}
		}
		else
		{
			bits = rate_control_expected_bits(encoder, control->levels, superframe, encoder->ready_superframes, 0) + base;
			if (bits > limit)
			{
				rate_control_adjust_levels(encoder, control->levels, superframe, encoder->ready_superframes, bits, limit, limit);
				if ((dword)control->levels[2] < (dword)control->lowest_pitched_level || (dword)control->levels[3] < (dword)control->lowest_pitched_level)
				{
					int levels[4];

					memcpy(levels, control->levels, sizeof(levels));
					levels[2] = levels[3] = control->lowest_pitched_level;
					bits = rate_control_expected_bits(encoder, levels, superframe, encoder->ready_superframes, 0) + base;
					if (bits <= high)
						memcpy(control->levels, levels, sizeof(levels));
				}
				memcpy(control->most_levels, control->levels, sizeof(control->levels));
				encoder->is_tight = 1;
				extra = 0;
			}
			else
			{
				bits = rate_control_expected_bits(encoder, control->most_levels, superframe, encoder->ready_superframes, 0) + base;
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
		int seen = 0;
		int i;
		int total;
		float speech_part, not_music;

		for (i = superframe; i < encoder->planned_superframes; i++)
		{
			if (encoder->superframes[i].type == k_superframe_speech)
			{
				speech += encoder->superframe_frames * encoder->frame_samples;
				seen = 1;
			}
			else if (seen == 0)
				music += encoder->music_samples;
		}
		total = encoder->superframes[encoder->planned_superframes].input_position - info->input_position;
		speech_part = (float)((float)speech / (float)total);
		not_music = (float)(1.0f - (float)music / (float)total);
		encoder->speech_share = MAX(speech_part, not_music);
	}
	return k_wmav_ok;
}
