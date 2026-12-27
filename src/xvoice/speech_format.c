// What formats the speech codec knows: the tables of rates, modes and post filters are searched here, and a format is filled in or checked.
// speech_encoder_init_format makes one for the encoder; speech_check_format looks at the one that a stream brings.
// @flags /O1 /Oi
#include "wmav_lib.h"

extern const s_wmav_rates g_speech_rates[4];
extern const s_wmav_postfilter g_speech_post_filters_8k[4], g_speech_post_filters_11k[2], g_speech_post_filters_16k[4], g_speech_post_filters_22k[2];
extern const s_wmav_mode_tree g_speech_mode_trees_8k[4], g_speech_mode_trees_11k[2], g_speech_mode_trees_16k[4], g_speech_mode_trees_22k[2];
extern const int g_encoder_mode_costs[][9];

// The row of a sample rate, channel count and bit rate; null if there is none.
// @retail 0x33d3e5
const s_wmav_rate *speech_find_rate(dword samples_per_second, int channels, dword bytes_per_second)
{
	const s_wmav_rate *result = 0;
	const s_wmav_rates *rates;
	const s_wmav_rate *list;
	word i, count;

	for (i = 0; i < 4; i++)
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

// The post filter's row for a sample rate and bit rate; null if there is none.
// @retail 0x33d450
const s_wmav_postfilter *speech_find_post_filter(dword samples_per_second, dword bytes_per_second, int mode)
{
	const s_wmav_postfilter *result = 0;
	const s_wmav_postfilter *list;
	word i, count;

	switch (samples_per_second)
	{
	case 22050:
		list = g_speech_post_filters_22k;
		count = 2;
		break;
	case 16000:
		list = g_speech_post_filters_16k;
		count = 4;
		break;
	case 11025:
		list = g_speech_post_filters_11k;
		count = 2;
		break;
	case 8000:
		list = g_speech_post_filters_8k;
		count = 4;
		break;
	default:
		return 0;
	}
	for (i = 0; i < count; i++)
	{
		if (list[i].bits_per_second == bytes_per_second * 8)
		{
			if (mode == k_wmav_speech_only && list[i].speech_only == 1)
			{
				result = &list[i];
				break;
			}
			if (list[i].speech_only == 0)
			{
				result = &list[i];
				break;
			}
		}
	}
	return result;
}

// The lengths of the modes' codes for a sample rate and bit rate; null if there is none.
// @retail 0x33d4db
const s_wmav_mode_tree *speech_find_mode_tree(dword samples_per_second, dword bytes_per_second, int mode)
{
	const s_wmav_mode_tree *result = 0;
	const s_wmav_mode_tree *list;
	word i, count;

	switch (samples_per_second)
	{
	case 22050:
		list = g_speech_mode_trees_22k;
		count = 2;
		break;
	case 16000:
		list = g_speech_mode_trees_16k;
		count = 4;
		break;
	case 11025:
		list = g_speech_mode_trees_11k;
		count = 2;
		break;
	case 8000:
		list = g_speech_mode_trees_8k;
		count = 4;
		break;
	default:
		return 0;
	}
	for (i = 0; i < count; i++)
	{
		if (list[i].bits_per_second == bytes_per_second * 8)
		{
			if (mode == k_wmav_speech_only && list[i].speech_only == 1)
			{
				result = &list[i];
				break;
			}
			if (list[i].speech_only == 0)
			{
				result = &list[i];
				break;
			}
		}
	}
	return result;
}

// How many bits a number of samples has at a bit rate, rounded up.
// @retail 0x33d566
dword speech_samples_to_bits(dword samples, dword samples_per_second, dword bits_per_second)
{
	return (dword)(((int64)samples * bits_per_second + samples_per_second - 1) / samples_per_second);
}

// k_wmav_ok if the tables have a row with these values, else k_wmav_bad_argument. A null pointer stands for any value; the mode can only be
// k_wmav_speech_only.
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

	for (i = 0; i < 4; i++)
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

// How many bits the decoder's buffer must hold: the given number of packets, and two superframes at their largest. k_wmav_fail
// for a sample rate that is not in the tables.
// @retail 0x33d6d9
HRESULT speech_decoder_buffer_bits(dword samples_per_second, dword bytes_per_second, dword packet_size, word packets, word frames,
	word music_samples, int speech_only, dword *out)
{
	int richest_mode, music_head_bits;
	dword speech_bits, music_bits; dword packet_bits;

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
	// the frames in the richest mode, with the longest code of a mode; both kinds rounded up to bytes
	speech_bits = (g_encoder_mode_costs[richest_mode][0] + 17) * frames + 1;
	music_bits = 0;
	if (speech_only == 0)
		music_bits = speech_samples_to_bits(music_samples, samples_per_second, bytes_per_second * 8) + music_head_bits + 2;
	speech_bits = (speech_bits + 7) / 8 * 8;
	music_bits = (music_bits + 7) / 8 * 8;
	packet_bits = packets * packet_size * 8;
	*out = packet_bits + (speech_bits > music_bits ? speech_bits : music_bits) * 2;
	return k_wmav_ok;
}

// Fills in a format from the tables. k_wmav_bad_format if they have no such row.
// @retail 0x33d783
HRESULT speech_fill_format(s_wmav_format *format, dword samples_per_second, int channels, dword bytes_per_second, int buffer_packets, int mode)
{
	const s_wmav_rate *rate;
	const s_wmav_postfilter *postfilter;
	const s_wmav_mode_tree *tree;
	int i, position;

	rate = speech_find_rate(samples_per_second, channels, bytes_per_second);
	if (rate == 0)
		return k_wmav_bad_format;
	postfilter = speech_find_post_filter(samples_per_second, bytes_per_second, mode);
	if (postfilter == 0)
		return k_wmav_bad_format;
	tree = speech_find_mode_tree(samples_per_second, bytes_per_second, mode);
	if (tree == 0)
		return k_wmav_bad_format;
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
	format->lookahead_samples = rate->most_lookahead_packets * format->packet_superframes * format->superframe_frames * format->frame_samples;
	format->field_24 = 0;
	format->sample_bytes = 2;
	format->lookahead_packets = (word)buffer_packets;
	if ((word)buffer_packets > rate->most_lookahead_packets)
		return k_wmav_bad_format;
	format->flags = 0;
	format->flags |= postfilter->enabled;
	format->flags |= postfilter->by_part << 1;
	format->flags |= postfilter->shape << 2;
	format->flags |= postfilter->tilt << 6;
	format->flags |= (mode != k_wmav_speech_only) << 11 | postfilter->high_pass << 7;
	format->flags |= (rate->analysis->order == 16) << 12;
	format->flags |= rate->analysis->prediction_kind << 13;
	format->flags |= ((word)buffer_packets | 0x30) << 15 | rate->analysis->mean_kind << 14;
	format->flags |= postfilter->step_code << 21;
	format->mode_tree[0] = 0;
	format->mode_tree[1] = 0;
	position = 0;
	for (i = 0; i < k_tree_modes; i++)
	{
		bits_put((byte *)format->mode_tree, position, tree->modes[i].length, 3);
		position += 3;
	}
	format->field_30 = 0;
	if (speech_decoder_buffer_bits(format->samples_per_second, format->bytes_per_second, format->packet_size, format->lookahead_packets + format->buffer_packets + 1,
		format->superframe_frames, 0, format->mode == k_wmav_speech_only, &format->decoder_buffer_bits))
		return k_wmav_bad_format;
	return k_wmav_ok;
}

// k_wmav_ok if speech_fill_format could have made the format, else k_wmav_fail or, if the tables have no such stream, k_wmav_bad_format.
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

	if (!speech_check_config(&format->samples_per_second, &format->channels, &format->bytes_per_second, &format->packet_size, &format->buffer_packets, &format->mode))
	{
		rate = speech_find_rate(format->samples_per_second, format->channels, format->bytes_per_second);
		if (rate == 0)
			return k_wmav_bad_format;
		postfilter = speech_find_post_filter(format->samples_per_second, format->bytes_per_second, format->mode);
		if (postfilter == 0)
			return k_wmav_bad_format;
		tree = speech_find_mode_tree(format->samples_per_second, format->bytes_per_second, format->mode);
		if (tree == 0)
			return k_wmav_bad_format;
		if (format->packet_size == rate->packet_size
			&& format->frame_samples == rate->layout->frame_samples
			&& format->superframe_frames == rate->layout->superframe_frames
			&& format->packet_superframes == rate->layout->packet_superframes
			&& format->frame_parts == rate->layout->frame_parts
			&& format->lookahead_samples == rate->most_lookahead_packets * format->packet_superframes * format->superframe_frames * format->frame_samples
			&& format->sample_bytes == 2
			&& format->lookahead_packets == format->buffer_packets
			&& format->buffer_packets <= rate->most_lookahead_packets
			&& (format->flags & k_wmav_flag_post_filter) == postfilter->enabled
			&& ((format->flags >> 1) & 1) == postfilter->by_part
			&& (word)((format->flags >> 2) & 0xf) == postfilter->shape
			&& ((format->flags >> 6) & 1) == postfilter->tilt
			&& (word)((format->flags >> 7) & 0xf) == postfilter->high_pass
			&& ((format->flags >> 11) & 1) == (dword)(format->mode != k_wmav_speech_only))
		{
			analysis = rate->analysis;
			if (((format->flags >> 12) & 1) == (dword)(analysis->order == 16)
				&& (word)((format->flags >> 13) & 1) == analysis->prediction_kind
				&& (word)((format->flags >> 14) & 1) == analysis->mean_kind
				&& (word)((format->flags >> 15) & 0xf) == format->buffer_packets
				&& (format->flags & k_wmav_flag_field_30)
				&& (format->flags & k_wmav_flag_20)
				&& (word)((format->flags >> 21) & 7) == postfilter->step_code)
			{
				// the lengths of the modes' codes, as speech_fill_format packs them
				position = 0;
				bits[0] = 0;
				bits[1] = 0;
				for (i = 0; i < k_tree_modes; i++)
				{
					bits_put((byte *)bits, position, tree->modes[i].length, 3);
					position += 3;
				}
				if (format->mode_tree[0] == bits[0]
					&& format->mode_tree[1] == bits[1]
					&& format->field_30 == 0)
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

// Fills in a format for the encoder. k_wmav_bad_argument if the tables have no such stream.
// @retail 0x337ece
HRESULT __stdcall speech_encoder_init_format(s_wmav_format *format, dword samples_per_second, word channels, dword bytes_per_second, word buffer_packets, int mode)
{
	HRESULT result = speech_check_config(&samples_per_second, &channels, &bytes_per_second, 0, &buffer_packets, &mode);

	if (result == 0)
		result = speech_fill_format(format, samples_per_second, channels, bytes_per_second, buffer_packets, mode);
	return result;
}

// Clears the entries of the music encoder: this build has none.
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
