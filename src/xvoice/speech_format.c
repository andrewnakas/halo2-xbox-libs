// Knows the formats of the speech codec: looks rates, mode codes and post filters up in the tables, fills a format in and
// checks one. Begin with speech_encoder_init_format, which makes a format for the encoder; speech_encoder_set_up has it
// checked by speech_check_format. The decoder does not use this file.
// @flags /O1 /Oi
#include "wmav_functions.h"

#define k_sample_rates 4                                  // that the codec knows
#define ROW_COUNT(table) (sizeof(table) / sizeof(table[0]))

extern const s_wmav_rates g_speech_rates[k_sample_rates];
extern const s_wmav_postfilter g_speech_post_filters_8k[4], g_speech_post_filters_11k[2], g_speech_post_filters_16k[4], g_speech_post_filters_22k[2];
extern const s_wmav_mode_tree g_speech_mode_trees_8k[4], g_speech_mode_trees_11k[2], g_speech_mode_trees_16k[4], g_speech_mode_trees_22k[2];
extern const s_wmav_speech_mode g_encoder_modes[];

// The rest of a function that looks a row up: `result` becomes the first row for the sample rate and the bit rate. A row that is made for
// speech only counts if `mode` says so, the others count in every mode.
#define FIND_ROW(tables) \
	switch (samples_per_second) \
	{ \
	case 22050: \
		list = tables##_22k; \
		count = ROW_COUNT(tables##_22k); \
		break; \
	case 16000: \
		list = tables##_16k; \
		count = ROW_COUNT(tables##_16k); \
		break; \
	case 11025: \
		list = tables##_11k; \
		count = ROW_COUNT(tables##_11k); \
		break; \
	case 8000: \
		list = tables##_8k; \
		count = ROW_COUNT(tables##_8k); \
		break; \
	default: \
		return 0; \
	} \
	for (i = 0; i < count; i++) \
	{ \
		if (list[i].bits_per_second == bytes_per_second * 8) \
		{ \
			if (mode == k_wmav_speech_only && list[i].speech_only == 1) \
			{ \
				result = &list[i]; \
				break; \
			} \
			if (list[i].speech_only == 0) \
			{ \
				result = &list[i]; \
				break; \
			} \
		} \
	}

// Finds the rows of a format in all three tables; without one of them the function ends.
#define FIND_ROWS(samples_per_second, channels, bytes_per_second, mode) \
	rate = speech_find_rate(samples_per_second, channels, bytes_per_second); \
	if (rate == 0) \
		return k_wmav_bad_format; \
	postfilter = speech_find_post_filter(samples_per_second, bytes_per_second, mode); \
	if (postfilter == 0) \
		return k_wmav_bad_format; \
	tree = speech_find_mode_tree(samples_per_second, bytes_per_second, mode); \
	if (tree == 0) \
		return k_wmav_bad_format;

// The samples of the longest lookahead that a rate allows.
#define MOST_LOOKAHEAD_SAMPLES(rate, format) \
	(rate->most_lookahead_packets * format->packet_superframes * format->superframe_frames * format->frame_samples)

// Writes the lengths of the modes' codes, a number of three bits each; a code has twice that number of bits and two more.
#define PACK_CODE_LENGTHS(to) \
	for (i = 0; i < k_tree_modes; i++) \
	{ \
		bits_put((byte *)to, position, tree->modes[i].length, 3); \
		position += 3; \
	}

// Finds the row of a sample rate, count of channels and bit rate. Returns null if there is none.
// @retail 0x33d3e5
const s_wmav_rate *speech_find_rate(dword samples_per_second, int channels, dword bytes_per_second)
{
	const s_wmav_rate *result = 0;
	const s_wmav_rates *rates;
	const s_wmav_rate *list;
	word i, count;

	for (i = 0; i < k_sample_rates; i++)
	{
		rates = &g_speech_rates[i];
		if (rates->samples_per_second == samples_per_second && rates->channels == channels)
			break;
		rates = 0;
	}
	if (rates == 0)
		return 0;
	list = rates->rates;
	count = rates->count;
	for (i = 0; i < count; i++)
	{
		if (list[i].bits_per_second == bytes_per_second * 8)
		{
			result = &list[i];
			break;
		}
	}
	return result;
}

// Finds the settings of the post filter for a sample rate and bit rate, as FIND_ROW says. Returns null if there are none.
// @retail 0x33d450
const s_wmav_postfilter *speech_find_post_filter(dword samples_per_second, dword bytes_per_second, int mode)
{
	const s_wmav_postfilter *result = 0;
	const s_wmav_postfilter *list;
	word i, count;

	FIND_ROW(g_speech_post_filters)
	return result;
}

// Finds the lengths of the modes' codes for a sample rate and bit rate, as FIND_ROW says. Returns null if there are none.
// @retail 0x33d4db
const s_wmav_mode_tree *speech_find_mode_tree(dword samples_per_second, dword bytes_per_second, int mode)
{
	const s_wmav_mode_tree *result = 0;
	const s_wmav_mode_tree *list;
	word i, count;

	FIND_ROW(g_speech_mode_trees)
	return result;
}

// Returns how many bits a number of samples takes at a bit rate, rounded up.
// @retail 0x33d566
dword speech_samples_to_bits(dword samples, dword samples_per_second, dword bits_per_second)
{
	return (dword)(((int64)samples * bits_per_second + samples_per_second - 1) / samples_per_second);
}

// Checks whether the tables have a stream with these values. Returns k_wmav_ok or k_wmav_bad_argument. A null pointer stands for any
// value. The only mode that passes is k_wmav_speech_only, since this build has no music.
// @retail 0x33d5a1
HRESULT speech_check_config(dword *samples_per_second, word *channels, dword *bytes_per_second, word *packet_size, word *buffer_packets, int *mode)
{
	int samples_ok = 1;
	int channels_ok = 1;
	int bytes_ok = 1;
	int packet_ok = 1;
	int buffer_ok = 1;
	int mode_ok = 1;
	word i, j;

	for (i = 0; i < k_sample_rates; i++)
	{
		const s_wmav_rates *rates = &g_speech_rates[i];

		if (samples_per_second != 0)
			samples_ok = rates->samples_per_second == *samples_per_second;
		if (channels != 0)
			channels_ok = rates->channels == *channels;
		if (samples_ok && channels_ok)
		{
			const s_wmav_rate *list = rates->rates;
			word count = rates->count;

			for (j = 0; j < count; j++)
			{
				if (bytes_per_second != 0)
				{
					if (list[j].bits_per_second == *bytes_per_second * 8)
						bytes_ok = 1;
					else
						bytes_ok = 0;
				}
				if (packet_size != 0)
					packet_ok = list[j].packet_size == *packet_size;
				if (buffer_packets != 0)
					buffer_ok = *buffer_packets >= 1 && *buffer_packets <= list[j].most_buffer_packets;
				if (mode != 0)
					mode_ok = *mode == k_wmav_speech_only;
				if (bytes_ok && packet_ok && buffer_ok && mode_ok)
					return k_wmav_ok;
			}
		}
	}
	return k_wmav_bad_argument;
}

// Computes how many bits the decoder's buffer must hold: the given number of packets and two superframes of the largest size.
// Returns k_wmav_fail for a sample rate that is not in the tables.
// @retail 0x33d6d9
HRESULT speech_decoder_buffer_bits(dword samples_per_second, dword bytes_per_second, dword packet_size, word packets, word frames,
	word music_samples, int speech_only, dword *out)
{
	int richest_mode, music_head_bits;
	dword speech_bits, music_bits;
	dword packet_bits;

	switch (samples_per_second)
	{
	case 22050:
		richest_mode = _mode_22k_lags_4x10;
		music_head_bits = 6;
		break;
	case 16000:
		richest_mode = _mode_16k_lags_4x10;
		music_head_bits = 5;
		break;
	case 11025:
		richest_mode = _mode_11k_lags_4x10;
		music_head_bits = 5;
		break;
	case 8000:
		richest_mode = _mode_8k_lags_8x10;
		music_head_bits = 5;
		break;
	default:
		return k_wmav_fail;
	}
	// Speech: a flag, and the frames in the richest mode, with 17 bits more for each (the longest code of a mode has 16). Music: its samples at
	// the full bit rate, with a head. Both are rounded up to bytes
	speech_bits = (g_encoder_modes[richest_mode].bits + 17) * frames + 1;
	music_bits = 0;
	if (speech_only == 0)
		music_bits = speech_samples_to_bits(music_samples, samples_per_second, bytes_per_second * 8) + music_head_bits + 2;
	speech_bits = (speech_bits + 7) / 8 * 8;
	music_bits = (music_bits + 7) / 8 * 8;
	packet_bits = packets * packet_size * 8;
	*out = packet_bits + (speech_bits > music_bits ? speech_bits : music_bits) * 2;
	return k_wmav_ok;
}

// Fills a format in from the tables. Returns k_wmav_bad_format if a row is missing, or if buffer_packets is above the
// most_lookahead_packets of the rate; the format may be filled in part then.
// @retail 0x33d783
HRESULT speech_fill_format(s_wmav_format *format, dword samples_per_second, int channels, dword bytes_per_second, int buffer_packets, int mode)
{
	const s_wmav_rate *rate;
	const s_wmav_postfilter *postfilter;
	const s_wmav_mode_tree *tree;
	int i, position;

	FIND_ROWS(samples_per_second, channels, bytes_per_second, mode)
	// the numbers
	format->samples_per_second = samples_per_second;
	format->channels = (word)channels;
	format->bytes_per_second = bytes_per_second;
	format->mode = mode;
	format->buffer_packets = (word)buffer_packets;
	format->packet_size = rate->packet_size;
	format->frame_samples = rate->layout->frame_samples;
	format->superframe_frames = rate->layout->superframe_frames;
	format->packet_superframes = rate->layout->packet_superframes;
	format->frame_parts = rate->layout->frame_parts;
	format->lookahead_samples = MOST_LOOKAHEAD_SAMPLES(rate, format);
	format->field_24 = 0;
	format->sample_bytes = 2;
	format->lookahead_packets = (word)buffer_packets;
	if ((word)buffer_packets > rate->most_lookahead_packets)
		return k_wmav_bad_format;
	// the flags
	format->flags = 0;
	format->flags |= postfilter->enabled;
	format->flags |= postfilter->by_part << k_wmav_by_part_bit;
	format->flags |= postfilter->shape << k_wmav_shape_bit;
	format->flags |= postfilter->tilt << k_wmav_tilt_bit;
	format->flags |= (mode != k_wmav_speech_only) << k_wmav_music_bit | postfilter->high_pass << k_wmav_high_pass_bit;
	format->flags |= (rate->analysis->order == 16) << k_wmav_order_16_bit;
	format->flags |= rate->analysis->prediction_kind << k_wmav_prediction_bit;
	format->flags |= (word)buffer_packets << k_wmav_buffer_bit | k_wmav_flag_music_options | k_wmav_flag_20
		| rate->analysis->mean_kind << k_wmav_mean_bit;
	format->flags |= postfilter->step_code << k_wmav_step_bit;
	// the lengths of the codes for the modes
	format->mode_tree[0] = 0;
	format->mode_tree[1] = 0;
	position = 0;
	PACK_CODE_LENGTHS(format->mode_tree)
	// the size of the decoder's buffer
	format->music_options = 0;
	if (speech_decoder_buffer_bits(format->samples_per_second, format->bytes_per_second, format->packet_size,
		format->lookahead_packets + format->buffer_packets + 1,
		format->superframe_frames, 0, format->mode == k_wmav_speech_only, &format->decoder_buffer_bits))
		return k_wmav_bad_format;
	return k_wmav_ok;
}

// Checks a format. Returns k_wmav_ok if speech_fill_format makes the same one for its rate, mode and buffer; the tag, field_24 and the
// highest eight bits of the flags are not looked at. Returns k_wmav_fail for a difference or for values that speech_check_config refuses,
// k_wmav_bad_format if the tables have no row for it.
// @retail 0x33d985
HRESULT speech_check_format(s_wmav_format *format)
{
	const s_wmav_rate *rate;
	const s_wmav_postfilter *postfilter;
	const s_wmav_mode_tree *tree;
	const s_wmav_analysis *analysis;
	dword bits[2];
	int i, position;
	dword size;

	if (!speech_check_config(&format->samples_per_second, &format->channels, &format->bytes_per_second, &format->packet_size,
		&format->buffer_packets, &format->mode))
	{
		FIND_ROWS(format->samples_per_second, format->channels, format->bytes_per_second, format->mode)
		if (format->packet_size == rate->packet_size
			&& format->frame_samples == rate->layout->frame_samples
			&& format->superframe_frames == rate->layout->superframe_frames
			&& format->packet_superframes == rate->layout->packet_superframes
			&& format->frame_parts == rate->layout->frame_parts
			&& format->lookahead_samples == MOST_LOOKAHEAD_SAMPLES(rate, format)
			&& format->sample_bytes == 2
			&& format->lookahead_packets == format->buffer_packets
			&& format->buffer_packets <= rate->most_lookahead_packets
			&& (format->flags & k_wmav_flag_post_filter) == postfilter->enabled
			&& ((format->flags >> k_wmav_by_part_bit) & 1) == postfilter->by_part
			&& (word)((format->flags >> k_wmav_shape_bit) & 0xf) == postfilter->shape
			&& ((format->flags >> k_wmav_tilt_bit) & 1) == postfilter->tilt
			&& (word)((format->flags >> k_wmav_high_pass_bit) & 0xf) == postfilter->high_pass
			&& ((format->flags >> k_wmav_music_bit) & 1) == (dword)(format->mode != k_wmav_speech_only))
		{
			analysis = rate->analysis;
			if (((format->flags >> k_wmav_order_16_bit) & 1) == (dword)(analysis->order == 16)
				&& (word)((format->flags >> k_wmav_prediction_bit) & 1) == analysis->prediction_kind
				&& (word)((format->flags >> k_wmav_mean_bit) & 1) == analysis->mean_kind
				&& (word)((format->flags >> k_wmav_buffer_bit) & 0xf) == format->buffer_packets
				&& (format->flags & k_wmav_flag_music_options)
				&& (format->flags & k_wmav_flag_20)
				&& (word)((format->flags >> k_wmav_step_bit) & 7) == postfilter->step_code)
			{
				// The lengths of the modes' codes, packed as speech_fill_format does it
				position = 0;
				bits[0] = 0;
				bits[1] = 0;
				PACK_CODE_LENGTHS(bits)
				if (format->mode_tree[0] == bits[0]
					&& format->mode_tree[1] == bits[1]
					&& format->music_options == 0)
				{
					if (speech_decoder_buffer_bits(format->samples_per_second, format->bytes_per_second, format->packet_size,
							format->buffer_packets + format->lookahead_packets + 1,
						format->superframe_frames, 0, format->mode == k_wmav_speech_only, &size))
						return k_wmav_bad_format;
					return format->decoder_buffer_bits != size ? k_wmav_fail : k_wmav_ok;
				}
			}
		}
	}
	return k_wmav_fail;
}

// Fills a format in for the encoder, all but the tag: who hands the format to speech_decoder_init sets that to k_wmav_tag. Returns
// k_wmav_bad_argument for values that speech_check_config refuses; else the result of speech_fill_format.
// @retail 0x337ece
HRESULT __stdcall speech_encoder_init_format(s_wmav_format *format, dword samples_per_second, word channels, dword bytes_per_second,
	word buffer_packets, int mode)
{
	HRESULT result = speech_check_config(&samples_per_second, &channels, &bytes_per_second, 0, &buffer_packets, &mode);

	if (result == 0)
		result = speech_fill_format(format, samples_per_second, channels, bytes_per_second, buffer_packets, mode);
	return result;
}

// Clears the table of the music encoder's functions: this build has no music encoder.
// @retail 0x33d589
void encoder_clear_music_functions(s_wmav_encoder_functions *functions)
{
	functions->create = 0;
	functions->field_4 = 0;
	functions->init = 0;
	functions->field_c = 0;
	functions->field_10 = 0;
	functions->free = 0;
}
