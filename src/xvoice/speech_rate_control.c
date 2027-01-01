// Decides how many bits a superframe and its frames may have: begin with rate_control_plan_superframe, at the end. The
// encoder must fill its packets evenly, though different classes of speech can cost different numbers of bits. It saves bits
// in a buffer of several packets. Each class of speech has a list of modes, and a level is the place in it. The encoder adjusts
// the levels according to how full it expects the buffer to be.
// encoder_cut_superframes, which divides the input into superframes, is here too.
// @flags /O1 /Oi
#include "wmav_functions.h"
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

// Which modes each class of speech may use at a bit rate, cheapest first, and which of them fits the rate on average (see s_wmav_mode_set).
extern const s_rate_entry g_speech_rate_modes[7];

// The states of rate_control_adjust_levels
enum e_adjust_step
{
	// the work has ended:
	_adjust_at_lowest,
	_adjust_done,
	_adjust_no_change,                                    // the step does not change the bits
	// more bits:
	_adjust_measure_raise,                                // what the next levels would cost
	_adjust_raise_music = 4,
	_adjust_raise = 7,
	// fewer bits:
	_adjust_lower = 5,
	_adjust_lower_music = 6
};

// Tells in `all_silent` whether all parts of frame i are so quiet that the cheapest mode will do; `parts` is the first part of the superframe.
#define IS_ALL_SILENT(parts) \
	all_silent = 1; \
	for (j = 0; j < encoder->frame_parts; j++) \
	{ \
		if (parts[encoder->frame_parts * i + j].energy >= k_silent_part_energy) \
		{ \
			all_silent = 0; \
			break; \
		} \
	}

// Steps of rate_control_choose_modes. Frame i gets a richer mode if most_frame_bits has room for it:
#define RAISE_TO(mode) \
	if (modes[i] < mode && encoder->most_frame_bits[i] >= mode_bits[mode].bits) \
		modes[i] = mode;
// It has only one mode to try:
#define CHOOSE_ONE \
	encoder->mode_choices[i].count = 1; \
	encoder->mode_choices[i].modes[0] = (word)modes[i];
// It may try the next richer mode too, if most_frame_bits has room for it:
#define ADD_CHOICE(mode, richer) \
	if (modes[i] == mode && encoder->most_frame_bits[i] >= mode_bits[richer].bits) \
	{ \
		encoder->mode_choices[i].count = 2; \
		encoder->mode_choices[i].modes[1] = richer; \
	}
// It gets this mode if frame_bits is less than the mode needs, and most_frame_bits has room for it:
#define RAISE_FROM_BITS(mode) \
	if (encoder->frame_bits[i] < mode_bits[mode].bits && encoder->most_frame_bits[i] >= mode_bits[mode].bits) \
		modes[i] = mode;
// The rule of three bit rates for all frames of the superframe: as far as most_frame_bits has room for it, a voiced frame gets at least `mode`,
// a transition at least `richer`, or else `mode`. Ends the function if a frame has an unknown class.
#define RAISE_FRAMES(richer, mode) \
	for (i = 0; i < encoder->superframe_frames; i++) \
	{ \
		switch (encoder->frame_types[i]) \
		{ \
		case k_class_silence: \
		case k_class_unvoiced: \
			break; \
		case k_class_transition: \
			RAISE_TO(richer) \
			else \
				RAISE_TO(mode) \
			break; \
		case k_class_voiced: \
			RAISE_TO(mode) \
			break; \
		default: \
			return k_wmav_unexpected; \
		} \
		CHOOSE_ONE \
	}

// Works out how many bits a part, a packet and the buffer have, and takes the modes that the bit rate allows from the table.
// Returns k_wmav_fail if the table does not have the sample rate with this bit rate, or if the rate control is not allocated.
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
		if (encoder->samples_per_second == g_speech_rate_modes[row].samples_per_second
			&& encoder->bytes_per_second * 8 == g_speech_rate_modes[row].bits_per_second)
		{
			entry = &g_speech_rate_modes[row];
			break;
		}
	}
	if (entry == 0)
		return k_wmav_fail;
	for (i = 0; i < k_classes; i++)
		control->sets[i] = entry->sets[i];
	control->bits_per_part = (int)(((float)encoder->frame_samples / (encoder->frame_parts * encoder->samples_per_second))
		* (encoder->bytes_per_second * 8) + 0.2f);
	parts = encoder->packet_superframes * encoder->superframe_frames * encoder->frame_parts;
	header = encoder->header_bits;
	control->packet_bits = control->bits_per_part * parts;
	// The buffer: as many packets as the decoder may wait for, without their heads
	control->buffer_bits = (encoder->lookahead_packets + encoder->buffer_packets + 1) * (control->bits_per_part * parts - header);
	control->music_block_samples = (dword)encoder->music_samples / encoder->music_superframe_blocks;
	control->bits_per_sample = (1.0f / encoder->samples_per_second) * (encoder->bytes_per_second * 8);
	// Below lowest_pitched_level voiced parts would use the modes of silence and noise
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

// Goes back to the levels that fit the bit rate on average. Always returns k_wmav_ok.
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

// Estimates how many bits a superframe of speech takes with the given levels. With `by_frame` it uses the classes of the frames, which
// encoder_classify_frames has found; without it the classes of the parts, each for its share of a frame. One bit comes on top, for the one
// that encoder_encode_speech writes at the end. On the way it adds the parts of each class to the counts of the rate control.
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
			// as in the original: `part->energy` is the energy of the first part each time, not that of part[i]; this build never
			// gets here, because only a stream with music sets silence_at_music_level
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
				IS_ALL_SILENT(part)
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

// Tells whether a class has a mode at a level; the lists end with k_no_mode.
#define HAS_LEVEL(type, level) (level < k_set_modes && control->sets[type].modes[level] != k_no_mode)

// Changes levels[] step by step toward `low` and returns the resulting bit count. To add bits it raises voiced parts
// and transitions. To save bits it lowers classes with the richest mode first, then those sharing the transition mode.
// What a superframe of music may take (music_bits) goes the same way. A raise of speech that would go beyond `high` is not made.
// A raise of music may go beyond it; then `high` is returned. The numbers of the superframes are not used, since
// rate_control_expected_bits has counted the parts.
// @retail 0x33fab3
int rate_control_adjust_levels(s_wmav_encoder *encoder, int *levels, int first, int last_superframe, int bits, int low, int high)
{
	int mode_to_lower = 0;                   // first the richest mode, then that of the transitions
	int result = bits;
	int bits_before_speech = bits;
	int bits_before_step = bits;
	int current_bits = bits;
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
		mode_to_lower = control->sets[k_class_silence].modes[levels[k_class_silence]];
		for (i = 1; i < k_classes; i++)
		{
			mode = control->sets[i].modes[levels[i]];
			if (mode_to_lower <= mode)
				mode_to_lower = mode;
		}
	}
	// The samples of speech that the counts cover
	total = 0;
	samples = encoder->frame_samples / encoder->frame_parts;
	for (i = 0; i < k_classes; i++)
		total += control->counts[i] * samples;
	if (total == 0)
		total = samples;
	// More bits: measure, raise speech, raise music, and again. Fewer bits: lower speech, lower music, and again
	state = first_state;
	while (state != _adjust_at_lowest)
	{
		switch (state)
		{
		case _adjust_at_lowest:                         // the loop ends first
			goto done;
		case _adjust_done:
			goto done;
		case _adjust_no_change:
			goto done;
		case _adjust_measure_raise:
			added = 0;
			for (i = 0; i < k_classes; i++)   // Measure the extra bits for voiced and transition parts before raising either level.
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
					if (HAS_LEVEL(i, level))
					{
						mode_bits_changed[i] = (mode_bits[control->sets[i].modes[level]].bits - mode_bits[control->sets[i].modes[levels[i]]].bits) / encoder->frame_parts;
						added += control->counts[i] * mode_bits_changed[i];
					}
					break;
				}
			}
			current_bits += added;
			if (current_bits - bits_before_step == 0)
			{
				state = _adjust_no_change;
				result = current_bits;
			}
			// Too much: the levels stay
			else if (current_bits > high)
			{
				state = _adjust_done;
				result = bits_before_step;
			}
			else
				state = _adjust_raise;
			bits_before_step = current_bits;
			break;
		case _adjust_raise:
			for (i = 0; i < k_classes; i++)
			{
				switch (i)
				{
				case k_class_voiced:
				case k_class_transition:
					level = levels[i] + 1;
					if (HAS_LEVEL(i, level))
						levels[i] = level;
					break;
				}
			}
			if (current_bits > low)
			{
				state = _adjust_done;
				result = current_bits;
			}
			else
				state = _adjust_raise_music;
			break;
		// Music gets as many bits more for each sample as speech got
		case _adjust_raise_music:
			added = (int)((float)(current_bits - bits_before_speech) / total * (dword)encoder->music_samples);
			control->music_bits += added;
			current_bits += control->music_count * added;
			if (current_bits <= low && current_bits <= high)
				state = _adjust_measure_raise;
			else
			{
				state = _adjust_done;
				result = current_bits;
				if (result >= high)
					result = high;
			}
			bits_before_step = current_bits;
			bits_before_speech = current_bits;
			break;
		// One level down for each class whose mode is `mode_to_lower`
		case _adjust_lower:
			for (i = 0; i < k_classes; i++)
			{
				mode_bits_changed[i] = 0;
				mode = control->sets[i].modes[levels[i]];
				if (mode == mode_to_lower)
				{
					level = levels[i] - 1;
					if (level >= 0)
					{
						mode_bits_changed[i] = (mode_bits[control->sets[i].modes[levels[i]]].bits - mode_bits[control->sets[i].modes[level]].bits) / encoder->frame_parts;
						levels[i] = level;
						current_bits -= control->counts[i] * mode_bits_changed[i];
					}
				}
			}
			// As in the original the loop takes each mode in turn without comparing them.
			// It leaves the mode of the last class, transition, in `mode_to_lower`. The
			// next step down uses that mode even if another mode is richer.
			mode_to_lower = control->sets[k_class_silence].modes[levels[k_class_silence]];
			for (i = 1; i < k_classes; i++)
				mode_to_lower = control->sets[i].modes[levels[i]];
			if (current_bits < low)
			{
				state = _adjust_done;
				result = current_bits;
			}
			else if (mode_to_lower == control->sets[k_class_silence].modes[0])
			{
				state = _adjust_at_lowest;
				result = current_bits;
			}
			else if (current_bits - bits_before_step == 0)
			{
				state = _adjust_no_change;
				result = current_bits;
			}
			else
				state = _adjust_lower_music;
			bits_before_step = current_bits;
			break;
		// And as many bits fewer for music
		case _adjust_lower_music:
			added = (int)((float)(bits_before_speech - current_bits) / total * (dword)encoder->music_samples);
			control->music_bits -= added;
			current_bits -= control->music_count * added;
			if (current_bits < low)
			{
				state = _adjust_done;
				result = current_bits;
			}
			else
				state = _adjust_lower;
			bits_before_speech = current_bits;
			bits_before_step = current_bits;
			break;
		default:
			state = _adjust_at_lowest;
			break;
		}
	}
done:               // Stop here when the adjustment is complete or a higher level adds no bits.
	return result;
}

// Hands the type of the last of `count` superframes on to superframes[-1], the one in front of the next packet, and also
// whether speech begins or ends in it.
// @retail 0x33fe36
void encoder_keep_last_superframe(s_wmav_encoder *encoder, int count)
{
	encoder->superframes[-1].type = encoder->superframes[count - 1].type;
	encoder->superframes[-1].is_transition = encoder->superframes[count - 1].is_transition;
}

// Works out at a superframe of music how many bytes of the music encoder's buffer count as full already (music_buffer_bytes).
// Does nothing for speech. Returns k_wmav_fail if the superframe before is of an unknown type.
// @retail 0x33fe5c
HRESULT encoder_update_music_buffer_bytes(s_wmav_encoder *encoder, int superframe)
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

// Estimates how many bits the superframes from `first` to `last` - 1 take with the given levels; one of music takes
// music_bits. With `by_frame` it goes by the classes of the frames (frame_types), which are known for one superframe only, so there must be no
// second one; without it by those of the parts. The counts of parts and of music superframes in the rate control begin at 0 here.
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

// Chooses for each frame of a superframe the modes to try, and works out the bits that it should take (frame_bits), the most it may take
// (most_frame_bits, with `extra` bits more for each part), and what it and the frames before it may take together if the frames after it get
// what they should (frame_bit_limits; encoder_encode_speech takes off the bits of each frame that is done). Returns k_wmav_unexpected for a
// bit rate that has no rules here; the classes of the frames must be valid.
// @retail 0x33ffbb
HRESULT rate_control_choose_modes(s_wmav_encoder *encoder, int superframe, int extra)
{
	s_wmav_rate_control *control = encoder->rate_control;
	int first = encoder->superframes[superframe].input_position / encoder->frame_samples * encoder->frame_parts;
	s_wmav_part *first_part = &encoder->part_analyses[first];
	const s_wmav_bits *mode_bits = encoder->mode_bits;
	dword modes[k_most_superframe_frames], most_modes[k_most_superframe_frames];             // of each frame: at its level, and at most_levels
	dword bits_from[k_most_superframe_frames], most_bits_from[k_most_superframe_frames];     // of this frame and all after it
	int i, j, type, all_silent, part, base, expected, most_expected, limit;

	// 1. The modes at both levels, and their bits
	for (i = 0; i < encoder->superframe_frames; i++)
	{
		type = encoder->frame_types[i];
		modes[i] = control->sets[type].modes[control->levels[type]];
		most_modes[i] = control->sets[type].modes[control->most_levels[type]];
		if (type == k_class_silence && encoder->silence_at_music_level)
		{
			IS_ALL_SILENT(first_part)
			if (all_silent)
				modes[i] = most_modes[i] = control->silence_mode;
		}
		encoder->frame_bits[i] = mode_bits[modes[i]].bits;
		encoder->most_frame_bits[i] = encoder->frame_parts * extra + mode_bits[most_modes[i]].bits;
	}
	// 2. Each bit rate has its own rules for frames with pitch: mostly a richer mode than that of the level, or a second one, if
	// most_frame_bits allows it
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
				// as in the original the part whose loudness counts at 500 bytes a second is looked up from the start of the
				// packet, not of the superframe, so it always belongs to the first superframe; it does no harm, because
				// encoder_list_modes makes a new list of modes for these frames
				part = encoder->frame_parts * i;
				if (encoder->bytes_per_second == 625)
				{
					RAISE_FROM_BITS(_mode_8k_line_4x7)
				}
				else if (encoder->part_analyses[part].energy > (encoder->pitch_analysis.noise_level * 0.2) + encoder->pitch_analysis.speech_level * 0.8)
				{
					RAISE_FROM_BITS(_mode_8k_line_4x7)
				}
				else if (encoder->part_analyses[part].energy > (encoder->pitch_analysis.noise_level * 0.4) + encoder->pitch_analysis.speech_level * 0.6)
				{
					RAISE_FROM_BITS(_mode_8k_line_2x10)
				}
				break;
			case k_class_voiced:
				if (encoder->frame_bits[i] >= mode_bits[_mode_8k_line_2x10].bits && encoder->most_frame_bits[i] >= mode_bits[_mode_8k_line_4x7].bits)
					modes[i] = _mode_8k_line_4x7;
				break;
			default:
				return k_wmav_unexpected;
			}
			CHOOSE_ONE
		}
	}
	else if (encoder->samples_per_second == 8000 && encoder->bytes_per_second == 1000)
	{
		for (i = 0; i < encoder->superframe_frames; i++)   // Voiced and transition frames may try a second mode.
		{
			CHOOSE_ONE
			if (encoder->frame_types[i] == k_class_voiced || encoder->frame_types[i] == k_class_transition)
			{
				ADD_CHOICE(_mode_8k_lags_4x5, _mode_8k_lags_4x7)
				ADD_CHOICE(_mode_8k_lags_4x7, _mode_8k_lags_4x10)
				ADD_CHOICE(_mode_8k_lags_4x10, _mode_8k_lags_8x7)
			}
		}
	}
	else if (encoder->samples_per_second == 11025 && encoder->bytes_per_second == 1250)
	{
		RAISE_FRAMES(_mode_11k_lags_4x5, _mode_11k_lags_2x5)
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
				RAISE_TO(_mode_16k_lags_2x7)
				else
					RAISE_TO(_mode_16k_lags_2x5)
				break;
			default:
				return k_wmav_unexpected;
			}
			CHOOSE_ONE
		}
	}
	else if (encoder->samples_per_second == 16000 && encoder->bytes_per_second == 2000)
	{
		RAISE_FRAMES(_mode_16k_lags_4x5, _mode_16k_lags_2x5)
	}
	else if (encoder->samples_per_second == 22050 && encoder->bytes_per_second == 2500)
	{
		RAISE_FRAMES(_mode_22k_lags_4x5, _mode_22k_lags_2x5)
	}
	else
		return k_wmav_unexpected;
	// 3. The bits of each frame together with those after it
	for (i = encoder->superframe_frames - 1; i >= 0; i--)
	{
		bits_from[i] = encoder->frame_bits[i];
		most_bits_from[i] = encoder->most_frame_bits[i];
		if (i < encoder->superframe_frames - 1)
		{
			bits_from[i] += bits_from[i + 1];
			most_bits_from[i] += most_bits_from[i + 1];
		}
	}
	// 4. The limits: this superframe may also use the difference between the most that the superframes after it could take and what they
	// should take
	base = encoder->left_bits + encoder->buffer_bits;
	expected = rate_control_expected_bits(encoder, control->levels, superframe + 1, encoder->ready_superframes, 0) + base;
	most_expected = rate_control_expected_bits(encoder, control->most_levels, superframe + 1, encoder->ready_superframes, 0) + base;
	limit = most_bits_from[0] - expected + most_expected;
	encoder->frame_bit_limits[encoder->superframe_frames - 1] = limit;
	for (i = encoder->superframe_frames - 2; i >= 0; i--)
		encoder->frame_bit_limits[i] = limit - bits_from[i + 1];
	return k_wmav_ok;
}

// Cuts the input into superframes. Returns how many can be coded now, those that fit with four parts to
// spare and begin in this packet's worth of samples. planned_superframes also counts those that begin in the
// lookahead. If a stream without any input is flushed, there is one superframe of which no sample counts.
// All superframes are speech here: last_type never becomes music, so the first branch of the loop never runs. The compiler
// left it out, but counted with it: `count` and `samples` get a second value there. What is in it, a superframe that
// follows music, is a guess.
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
	// Give the first frame a predecessor. With no input, mark one speech superframe ready.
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
			encoder->superframes[0].music_offset = k_no_music_offset;
			encoder->planned_superframes = 1;
			return encoder->ready_superframes = 1;
		}
		encoder->superframes[0].is_transition = 0;
		encoder->superframes[0].music_offset = k_no_music_offset;
	}
	encoder->superframes[0].input_position = input_position;
	encoder->superframes[0].output_position = output_position;
	encoder->superframes[0].type = k_superframe_speech;
	encoder->superframes[0].music_offset = k_no_music_offset;
	encoder->superframes[0].is_transition = 0;
	while (input_position < encoder->input_end)   // Stop when the input ends or too little lookahead remains.
	{
		if (last_type == k_superframe_music)
		{
			samples = encoder->music_samples;
			for (i = 0; i < samples; i++)
				encoder->filtered[input_position + i] = encoder->input[input_position + i] * ((float)i / samples)
					+ encoder->raw_input[input_position + i] * (1.0f - (float)i / samples);
			for (i = 0; i < count; i++)
				encoder->superframes[i].music_offset += samples;
			count = i;
			continue;
		}
		// The analysis needs four parts after a superframe too
		if (input_position + samples + part_samples * 4 > encoder->input_size - encoder->history)
			break;
		output_position += samples;
		input_position += samples;
		encoder->superframes[count].output_position = input_position - samples;
		encoder->superframes[count + 1].input_position = input_position;
		encoder->superframes[count + 1].output_position = output_position;
		encoder->superframes[count].samples = samples;
		// Nothing tells these two numbers apart, both are below 0. If the input ends within the superframe, its samples are counted
		encoder->superframes[count].short_samples = k_superframe_full;
		encoder->superframes[count + 1].short_samples = k_superframe_to_come;
		if (encoder->superframes[count].input_position + encoder->superframes[count].samples > encoder->input_end)
			encoder->superframes[count].short_samples = encoder->input_end - encoder->superframes[count].input_position;
		if (encoder->superframes[count].samples != 0)
			count++;
		else
			encoder->superframes[count].input_position = encoder->superframes[count].output_position;
		encoder->superframes[count].type = k_superframe_speech;
		encoder->superframes[count].music_offset = k_no_music_offset;
		encoder->superframes[count].is_transition = 0;
		last_type = k_superframe_speech;
	}
	// How many begin before the end of the lookahead, and before the end of the packet
	encoder->planned_superframes = 0;
	while (encoder->superframes[encoder->planned_superframes].input_position < (encoder->lookahead_packets + 1) * packet_samples
		&& encoder->planned_superframes < count)
		encoder->planned_superframes++;
	i = 0;
	while (encoder->superframes[i].input_position < packet_samples && i < encoder->planned_superframes)
		i++;
	return encoder->ready_superframes = i;
}

// A step of rate_control_plan_superframe: lowers most_levels if the superframes up to `end` would take more than `high` bits with them.
#define LIMIT_MOST_LEVELS(end, by_frame) \
	bits = rate_control_expected_bits(encoder, control->most_levels, superframe, end, by_frame) + waiting_bits; \
	if (bits > high) \
	{ \
		rate_control_adjust_levels(encoder, control->most_levels, superframe, end, bits, high, high); \
		extra = 0; \
	}

// Chooses the levels and modes of a superframe of speech before it is coded; returns the result of rate_control_choose_modes.
// The levels aim at a buffer that is filled between 50 and 80 percent, beyond the bits of one packet, and at no more than 99
// percent when this packet is done. All of this rests on estimates, and at the lowest level nothing more can be saved. For a
// superframe of music it only works out speech_share.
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
		float most_saved_bits, one_packet;           // the two parts of the buffer: what can be saved up, and the packet that goes out

		// 1. The levels at which the superframes of packet and lookahead fill the buffer well
		rate_control_reset_levels(encoder);
		waiting_bits = encoder->buffer_bits + encoder->left_bits;
		bits = rate_control_expected_bits(encoder, control->levels, superframe, encoder->planned_superframes, 0) + waiting_bits;
		most_saved_bits = (float)(control->buffer_bits - control->packet_bits);
		one_packet = (float)control->packet_bits;
		high = (int)(most_saved_bits * 0.8f + one_packet);
		low = (int)(most_saved_bits * 0.5f + one_packet);
		// Without the bits that go out with the packets of the lookahead
		if (input_count > (dword)encoder->packet_samples)
			bits -= (int)(int64)((dword)(encoder->superframes[encoder->planned_superframes].input_position - encoder->packet_samples)
				* control->bits_per_sample);
		if (bits < low)
			rate_control_adjust_levels(encoder, control->levels, superframe, encoder->planned_superframes, bits, low, high);
		else if (bits > high)
		{
			rate_control_adjust_levels(encoder, control->levels, superframe, encoder->planned_superframes, bits, high, high);
			if ((dword)control->levels[k_class_voiced] < (dword)control->lowest_pitched_level
				|| (dword)control->levels[k_class_transition] < (dword)control->lowest_pitched_level)
				control->levels[k_class_voiced] = control->levels[k_class_transition] = control->lowest_pitched_level;
		}
		// 2. most_levels: from the same estimate the levels go up as long as that adds bits and the buffer stays within `high`; if it is there
		// already, they are the levels of step 1. What is left is shared (`extra`) by the parts with pitch and by the superframes of music, each
		// with as many shares as it is parts long; but rate_control_choose_modes allows it to every part
		if (bits < high)
		{
			most_bits = rate_control_adjust_levels(encoder, control->most_levels, superframe, encoder->planned_superframes, bits, high, high);
			count = (int)((float)(dword)(encoder->music_samples * control->music_count) / part_samples
				+ (control->counts[k_class_voiced] + control->counts[k_class_transition]));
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
		// 3. The superframes of this packet must not make the buffer overflow. The levels may fill it up to 99 percent for the last one, whose
		// classes are known by frame, and up to 90 percent for the others. If they go beyond that, they are lowered, and is_tight tells
		// encoder_list_modes to stay within the limits. For most_levels it is 99 percent in both cases
		encoder->is_tight = 0;
		most_saved_bits = (float)(control->buffer_bits - control->packet_bits);
		one_packet = (float)control->packet_bits;
		high = (int)(most_saved_bits * 0.99f + one_packet);
		limit = (int)(most_saved_bits * 0.9f + one_packet);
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
				LIMIT_MOST_LEVELS(superframe + 1, 1)
			}
		}
		else
		{
			bits = rate_control_expected_bits(encoder, control->levels, superframe, encoder->ready_superframes, 0) + waiting_bits;
			if (bits > limit)
			{
				rate_control_adjust_levels(encoder, control->levels, superframe, encoder->ready_superframes, bits, limit, limit);
				if ((dword)control->levels[k_class_voiced] < (dword)control->lowest_pitched_level
					|| (dword)control->levels[k_class_transition] < (dword)control->lowest_pitched_level)
				{
					// Rather modes with pitch, if the last tenth has room for them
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
				LIMIT_MOST_LEVELS(encoder->ready_superframes, 0)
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
		float speech_share, share_after_music;

		// The share of speech in what is planned from here on, or, if that is more, of all that comes after the music in front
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
		share_after_music = (float)(1.0f - (float)music / (float)samples);
		encoder->speech_share = MAX(speech_share, share_after_music);
	}
	return k_wmav_ok;
}
