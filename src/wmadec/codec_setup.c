// Sets up a codec for the format of a stream: sizes of frames and blocks, bands, noise, memory, and which functions do the work. Begin
// with codec_set_up, at the end.
// @flags /O1 /Oi /Ob1
#include "wmadec_lib.h"

double __cdecl sqrt(double);
#pragma intrinsic(sqrt)

extern const word g_critical_bands[k_critical_bands];   // the upper edges of the critical bands in Hz (the Bark scale)
extern dword g_transform_without_sse;                   // nothing sets it, so SSE is used

#define k_alignment      32                     // bytes: the spectra begin at a multiple of it, as fourier_transform_sse needs (16)
#define k_smallest_block 128                    // samples; no stream has smaller blocks

// Turns a number into an integer and cuts the fraction off. The processor gives 0x80000000 for a number that does not fit.
// @retail 0x3901a2
dword __stdcall float_truncate(float value)
{
	__asm cvttss2si eax, value
}

// Makes the edges of the bands: the numbers of the lines at which they begin, and the end of the last one. Version 1 has only edges for
// blocks that are whole frames; they follow the critical bands of hearing. In version 2 each block size has edges of its own: fixed ones
// for some sample rates and sizes, while the others follow the critical bands too. There all edges are multiples of 4.
// @retail 0x38b555
void __stdcall codec_set_band_edges(s_codec *codec)
{
	long *edges = codec->all_band_edges;
	float period = 1.0f / codec->sample_rate;
	long band, size_index, edge_count, double_block, edge, is_known;
	float scale;

	// line i stands for the frequency i * sample_rate / double_block
	if (codec->version == 1)
	{
		edges[0] = 0;
		for (band = 0; band < k_critical_bands; band++)      // Stop at the first rounded edge beyond the frame.
		{
			edge = float_truncate(g_critical_bands[band] * codec->double_frame * period + 0.5f);
			edges[band + 1] = edge;
			if (edge > codec->double_frame / 2)
			{
				edges[band + 1] = codec->double_frame / 2;
				codec->band_counts[0] = band + 1;
				break;
			}
		}
	}
	else
	{
		for (size_index = 0; size_index < codec->size_count; size_index++)      // One row per size, largest block first.
		{
			edges[0] = 0;
			double_block = codec->double_frame / (1 << size_index);       // the edges below are for blocks of half as many lines
			is_known = 1;
			// the fixed edges, by sample rate and block size
			if (codec->sample_rate >= 44100)
			{
				if (double_block == 0x400)
				{
					codec->band_counts[size_index] = 17;
					edges[1] = 5;
					edges[2] = 12;
					edges[3] = 18;
					edges[4] = 25;
					edges[5] = 34;
					edges[6] = 46;
					edges[7] = 54;
					edges[8] = 63;
					edges[9] = 86;
					edges[10] = 102;
					edges[11] = 123;
					edges[12] = 149;
					edges[13] = 179;
					edges[14] = 221;
					edges[15] = 279;
					edges[16] = 360;
					edges[17] = 512;
				}
				else if (double_block == 0x200)
				{
					codec->band_counts[size_index] = 15;
					edges[1] = 5;
					edges[2] = 11;
					edges[3] = 17;
					edges[4] = 23;
					edges[5] = 31;
					edges[6] = 37;
					edges[7] = 43;
					edges[8] = 51;
					edges[9] = 62;
					edges[10] = 74;
					edges[11] = 89;
					edges[12] = 110;
					edges[13] = 139;
					edges[14] = 180;
					edges[15] = 256;
				}
				else if (double_block == 0x100)
				{
					codec->band_counts[size_index] = 12;
					edges[1] = 4;
					edges[2] = 9;
					edges[3] = 12;
					edges[4] = 16;
					edges[5] = 21;
					edges[6] = 26;
					edges[7] = 37;
					edges[8] = 45;
					edges[9] = 55;
					edges[10] = 70;
					edges[11] = 90;
					edges[12] = 128;
				}
				else
					is_known = 0;
			}
			else if (codec->sample_rate >= 32000)
			{
				if (double_block == 0x400)
				{
					codec->band_counts[size_index] = 16;
					edges[1] = 6;
					edges[2] = 13;
					edges[3] = 20;
					edges[4] = 29;
					edges[5] = 41;
					edges[6] = 55;
					edges[7] = 74;
					edges[8] = 101;
					edges[9] = 141;
					edges[10] = 170;
					edges[11] = 205;
					edges[12] = 246;
					edges[13] = 304;
					edges[14] = 384;
					edges[15] = 496;
					edges[16] = 512;
				}
				else if (double_block == 0x200)
				{
					codec->band_counts[size_index] = 15;
					edges[1] = 5;
					edges[2] = 10;
					edges[3] = 15;
					edges[4] = 20;
					edges[5] = 28;
					edges[6] = 37;
					edges[7] = 50;
					edges[8] = 70;
					edges[9] = 85;
					edges[10] = 102;
					edges[11] = 123;
					edges[12] = 152;
					edges[13] = 192;
					edges[14] = 248;
					edges[15] = 256;
				}
				else if (double_block == 0x100)
				{
					codec->band_counts[size_index] = 11;
					edges[1] = 4;
					edges[2] = 9;
					edges[3] = 14;
					edges[4] = 19;
					edges[5] = 25;
					edges[6] = 35;
					edges[7] = 51;
					edges[8] = 76;
					edges[9] = 96;
					edges[10] = 124;
					edges[11] = 128;
				}
				else
					is_known = 0;
			}
			else if (codec->sample_rate >= 22050)
			{
				if (double_block == 0x200)
				{
					codec->band_counts[size_index] = 14;
					edges[1] = 5;
					edges[2] = 12;
					edges[3] = 18;
					edges[4] = 25;
					edges[5] = 34;
					edges[6] = 46;
					edges[7] = 63;
					edges[8] = 86;
					edges[9] = 102;
					edges[10] = 123;
					edges[11] = 149;
					edges[12] = 179;
					edges[13] = 221;
					edges[14] = 256;
				}
				else if (double_block == 0x100)
				{
					codec->band_counts[size_index] = 10;
					edges[1] = 5;
					edges[2] = 11;
					edges[3] = 17;
					edges[4] = 23;
					edges[5] = 31;
					edges[6] = 43;
					edges[7] = 62;
					edges[8] = 89;
					edges[9] = 110;
					edges[10] = 128;
				}
				else
					is_known = 0;
			}
			else
				is_known = 0;
			if (is_known == 0)
			{
				// The critical bands to the nearest multiple of 4; those that would have no line are left out. The last edge
				// becomes the end of the block. The last band would have no line if the edge before it were there already; at the
				// seven sample rates that asf_get_info allows it never is.
				edge_count = 1;
				scale = double_block * period;
				band = 0;
				do
				{
					edge = float_truncate((g_critical_bands[band++] * scale + 2.0f) * 0.25f) << 2;
					if (edge > edges[edge_count - 1])
					{
						edges[edge_count] = edge;
						edge_count++;
					}
				} while (band < k_critical_bands && edges[edge_count - 1] <= double_block / 2);
				edges[edge_count - 1] = double_block / 2;
				codec->band_counts[size_index] = edge_count - 1;
			}
			else
			{
				for (band = 0; band < codec->band_counts[size_index]; band++)      // to the nearest multiple of 4
					edges[band + 1] = (edges[band + 1] + 2) / 4 * 4;
			}
			edges += k_band_edges;
		}
	}
	codec->band_edges = codec->all_band_edges;      // Start with the whole frame. A shorter block will select its own row.
	codec->band_count = codec->band_counts[0];
}

// Where the noise begins at each sample rate, as a part of `half`, the highest frequency that there is. A stream with fewer bits has it
// begin lower, except at 11,025 and 44,100. With many bits there is no noise at 8,000, 22,050 and 44,100. codec_set_up_noise chooses one of
// these for each version in its own way.
#define NOISE_AT_44100 \
	{ \
		if (codec->bits_per_line >= 0.61f) \
			codec->has_noise = 0; \
		else \
			codec->noise_frequency = half * 0.4f; \
	}

#define NOISE_AT_22050 \
	{ \
		if (codec->bits_per_line >= 1.16f) \
			codec->has_noise = 0; \
		else if (codec->bits_per_line >= 0.72f) \
			codec->noise_frequency = half * 0.7f; \
		else \
			codec->noise_frequency = half * 0.6f; \
	}

#define NOISE_AT_16000 \
	{ \
		if (codec->bits_per_sample <= 0.5f) \
			codec->noise_frequency = half * 0.3f; \
		else \
		{ \
			codec->unused_noise_setting = 3; \
			codec->noise_frequency = half * 0.5f; \
		} \
	}

#define NOISE_AT_11025 \
	{ \
		codec->noise_frequency = half * 0.7f; \
		if (codec->bits_per_sample >= 0.9f) \
			codec->unused_noise_setting = 3; \
	}

#define NOISE_AT_8000 \
	{ \
		if (codec->bits_per_sample <= 0.625f) \
			codec->noise_frequency = half * 0.5f; \
		else if (codec->bits_per_sample <= 0.75f) \
			codec->noise_frequency = half * 0.65f; \
		else \
			codec->has_noise = 0; \
	}

#define NOISE_AT_OTHER_RATES \
	{ \
		if (codec->bits_per_sample >= 0.8f) \
			codec->noise_frequency = half * 0.75f; \
		else if (codec->bits_per_sample >= 0.6f) \
			codec->noise_frequency = half * 0.6f; \
		else \
			codec->noise_frequency = half * 0.5f; \
	}

// Decides by sample rate and bit rate whether noise takes the place of values that were left out, and from which frequency on. If it does
// this also allocates the memory for the noise bands and finds the first band that can be one, for each block size. Returns 0, or
// E_OUTOFMEMORY; what is there by then is not freed, see decoder_open.
// @retail 0x390507
long __stdcall codec_set_up_noise(s_codec *codec)
{
	long rate = codec->sample_rate;
	float half = codec->sample_rate * 0.5f;              // the highest frequency that there is
	float scale;
	long *edges;
	long i, j, line;

	// version 1 asks for the usual sample rates themselves, version 2 for ranges
	codec->has_noise = 1;
	codec->noise_frequency = half;
	if (codec->version == 1)
	{
		if (rate == 22050)
			NOISE_AT_22050
		else if (rate == 44100)
			NOISE_AT_44100
		else if (rate == 16000)
			NOISE_AT_16000
		else if (rate == 11025)
			NOISE_AT_11025
		else if (rate == 8000)
			NOISE_AT_8000
		else
			NOISE_AT_OTHER_RATES
	}
	else
	{
		if (rate >= 44100)
			NOISE_AT_44100
		else if (rate >= 22050)
			NOISE_AT_22050
		else if (rate >= 16000)
			NOISE_AT_16000
		else if (rate >= 11025)
			NOISE_AT_11025
		else if (rate >= 8000)
			NOISE_AT_8000
		else
			NOISE_AT_OTHER_RATES
	}
	if (codec->has_noise)
	{
		// for each block size the first noise band; for each band of a channel whether it is one, its gain and its level
		codec->noise_bands = (long *)decoder_allocate_memory(codec->size_count * sizeof(long));
		if (codec->noise_bands == 0)
			return E_OUTOFMEMORY;
		codec->all_noise_flags = (byte *)decoder_allocate_memory(codec->channel_count * codec->band_count);
		if (codec->all_noise_flags == 0)
			return E_OUTOFMEMORY;
		codec->all_band_gains = (long *)decoder_allocate_memory(codec->channel_count * codec->band_count * sizeof(long));
		if (codec->all_band_gains == 0)
			return E_OUTOFMEMORY;
		codec->all_unused_band_values = (dword *)decoder_allocate_memory(codec->channel_count * codec->band_count * sizeof(long));
		if (codec->all_unused_band_values == 0)
			return E_OUTOFMEMORY;
		codec->all_band_levels = (float *)decoder_allocate_memory(codec->channel_count * codec->band_count * sizeof(float));
		if (codec->all_band_levels == 0)
			return E_OUTOFMEMORY;
		// The first band that can be a noise band is the one in which noise_frequency lies.
		// In version 1 `i` is the band index. In version 2 it is the block size index.
		scale = 1.0f / codec->sample_rate;
		edges = codec->all_band_edges;
		i = 0;
		if (codec->version == 1)
		{
			// Stop at the first upper edge above the noise threshold. Without one, version 1 disables noise.
			for (; i < codec->band_counts[0]; i++)
			{
				if (g_critical_bands[i] > (long)float_truncate(codec->noise_frequency))
				{
					codec->noise_bands[0] = i;
					break;
				}
			}
			if (i == codec->band_counts[0])
				codec->has_noise = 0;
		}
		else
		{
			// For each block size, use the last band unless an earlier one reaches past the threshold.
			for (; i < codec->size_count; i++)
			{
				codec->noise_bands[i] = codec->band_counts[i] - 1;
				line = float_truncate(codec->noise_frequency * ((codec->double_frame / (1 << i)) * scale) + 0.5f);
				for (j = 1; j < codec->band_counts[i]; j++)
				{
					if (edges[j] > line)
					{
						codec->noise_bands[i] = j - 1;
						break;
					}
				}
				edges += k_band_edges;
			}
		}
		codec->noise_band = codec->noise_bands[0];
	}
	return 0;
}

// Allocates the memory of a codec whose format is known, and calculates bands and noise on the way. Returns 0, or E_OUTOFMEMORY;
// what is there by then is not freed, see decoder_open.
// @retail 0x38c5d1
long __stdcall codec_allocate(s_codec *codec)
{
	long result;
	long channels = codec->channel_count;
	long samples = codec->frame_samples * channels;
	long size = codec->sample_size * samples;
	long signs_size = codec->sample_size * channels + samples / 8;  // a bit for each sample, and a word for each channel in reserve

	// the channels, and the memory where blocks overlap, with the bits for the signs after it
	codec->channels = (s_channel *)decoder_allocate_memory(channels * sizeof(s_channel));
	if (codec->channels == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	size += signs_size;
	codec->overlap_memory = (short *)decoder_allocate_memory(size);
	if (codec->overlap_memory == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	memset(codec->overlap_memory, 0, size);
	// the spectra, one for each channel
	codec->spectra = (float *)decoder_allocate_aligned(codec->channel_count * codec->block_samples * sizeof(float), k_alignment);
	if (codec->spectra == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	memset(codec->spectra, 0, codec->channel_count * codec->block_samples * sizeof(float));
	// the bands of each block size, the exponents of each band, and the noise
	codec->band_counts = (long *)decoder_allocate_memory(codec->size_count * sizeof(long));
	if (codec->band_counts == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	codec->all_band_edges = (long *)decoder_allocate_memory(codec->size_count * k_band_edges * sizeof(long));
	if (codec->all_band_edges == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	// The band edges determine how many exponents each channel needs.
	codec_set_band_edges(codec);
	codec->all_exponents = (long *)decoder_allocate_memory(codec->channel_count * codec->band_count * sizeof(long));
	if (codec->all_exponents == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	if (codec->version == 1)
		codec->scale = (float)sqrt(2.0 / codec->block_samples);
	result = codec_set_up_noise(codec);
	if (result < 0)
		goto done;
	// without exponents each line has a weight of its own
	if (codec->has_exponents == 0 && codec->all_weights == 0)
	{
		codec->all_weights = (float *)decoder_allocate_memory(codec->channel_count * codec->block_samples * sizeof(float));
		if (codec->all_weights == 0)
		{
			result = E_OUTOFMEMORY;
			goto done;
		}
	}
	// Use the shared window tables for all block sizes.
	codec->windows[_window_2048] = g_window_2048;
	codec->windows[_window_1024] = g_window_1024;
	codec->windows[_window_512] = g_window_512;
	codec->windows[_window_256] = g_window_256;
	codec->windows[_window_128] = g_window_128;
	codec->windows[_window_64] = g_window_64;
	// As in the original this points to the beginning of a table, though falling_window is the end of one: the fading out in front of the very
	// first block reads what stands in front of the table. Nothing is heard of it, because the lines of that block are still 0.
	codec->falling_window = g_window_1024;
done:
	// A failed allocation leaves earlier buffers attached to the codec.
	return result;
}

// Sets up a codec for a format: what the options say, the sizes of frames and blocks, the memory, which code trees and which functions do
// the work. sample_rate is in samples and byte_rate in bytes per second, superframe_size in bytes; frame_samples counts one channel.
// Returns 0, k_decoder_unsupported for more than two channels or if must_be_zero is not 0, or E_OUTOFMEMORY.
// As in the original the test for the channel count sets only an upper limit. This function
// needs one or two channels and at least 128 samples in a frame. See decoder_set_up.
// @retail 0x38caf0
long __stdcall codec_set_up(s_codec *codec, dword version, long frame_samples, dword sample_rate, word channels,
	dword byte_rate, dword superframe_size, word options, word must_be_zero)
{
	long result;
	long n, size, k;

	// what the options say, and into how many blocks a frame can be cut
	codec->version = version;
	codec->has_exponents = options & k_option_exponents;
	codec->has_weights_by_block = options & k_option_weights_by_block;
	if (channels <= 2)
	{
		codec->has_superframe_headers = (options >> 1) & 1;   // k_option_superframe_headers
		codec->has_block_sizes = codec->has_superframe_headers && (options & k_option_block_sizes);
		if (codec->has_block_sizes)
		{
			codec->max_blocks = (options >> k_option_doublings_shift) & k_option_doublings;
			if ((long)byte_rate / channels >= 4000)              // bytes per second for each channel
				codec->max_blocks = 8 << codec->max_blocks;
			else
				codec->max_blocks = 2 << codec->max_blocks;
		}
		else
			codec->max_blocks = 1;
		if (codec->max_blocks > frame_samples / k_smallest_block)
			codec->max_blocks = frame_samples / k_smallest_block;
		if (codec->has_exponents == 0)
			codec->noise_level = k_noise_share_filters;
		else
			codec->noise_level = k_noise_share;
		if (must_be_zero == 0)
		{
			codec->sample_rate = sample_rate;
			codec->channel_count = channels;
			codec->sample_size = k_bytes_per_sample;
			codec->block_samples = frame_samples;
			// with two channels bits_per_line is 1.6 times bits_per_sample
			codec->bits_per_line = codec->bits_per_sample = (long)byte_rate * 8.0f / (long)(channels * sample_rate);
			if (channels > 1)
				codec->bits_per_line *= 1.6f;
			// the shape of a frame, first as a single block that has neighbors of its own size
			codec->double_frame = frame_samples * 2;
			codec->frame_samples = frame_samples;
			codec->half_frame = frame_samples / 2;
			codec->double_block = codec->double_frame;
			codec->block_size = codec->frame_samples;
			codec->half_block = codec->half_frame;
			codec->rise_begin = 0;
			codec->fall_begin = codec->frame_samples;
			codec->fall_end = codec->double_frame;
			codec->rise_end = codec->frame_samples;
			// the smallest block, and how many sizes there are from the whole frame down to it
			codec->smallest_double = codec->double_frame / codec->max_blocks;
			codec->smallest_block = codec->frame_samples / codec->max_blocks;
			codec->smallest_half = codec->half_frame / codec->max_blocks;
			GET_LOG(k, codec->max_blocks);
			codec->size_count = k + 1;
			GET_LOG(n, codec->block_samples);
			codec->frame_bits = n;
			// the lines that have values: not the upper 9%, and in version 1 not the first three
			if (version == 1)
				codec->frame_first_line = 3;
			else
				codec->frame_first_line = 0;
			codec->last_line = codec->frame_last_line = frame_samples - frame_samples * 9 / 100;
			codec->first_line = codec->frame_first_line;
			// Choose the code trees by sample rate and the number of bits available per line.
			codec->tree_index = k_tree_high;
			if (codec->bits_per_line < 0.72f)
			{
				if ((long)sample_rate >= 32000)
					codec->tree_index = k_tree_low;
			}
			else if (codec->bits_per_line < 1.16f)
			{
				if ((long)sample_rate >= 32000)
					codec->tree_index = k_tree_middle;
			}
			result = codec_allocate(codec);
			if (result < 0)
				goto done;
			// The header of a superframe. The width of its last field, carry_bits + 3, follows from the size of a frame: the field can hold two
			// to four times as many bits as a frame of one channel has on average.
			codec->superframe_bits = superframe_size << 3;
			size = round_float(codec->frame_samples * codec->bits_per_sample * 0.125f);      // bytes of a frame of one channel
			GET_LOG(n, size);
			codec->superframe_number = 0;
			codec->carry_bits = n + 2;
			codec->header_bits = codec->carry_bits + k_fixed_header_bits;
			codec->header_dwords = codec->header_bits / 32;
			codec->header_bits_rest = codec->header_bits % 32;
			make_root_tables(codec);
			// the functions that do the work
			if (codec->has_exponents == 1)
				codec->dequantize = codec->has_noise ? channel_make_spectrum : 0;     // 0: block_decode_directly needs none
			else
				codec->dequantize = codec_dequantize_low_rate;
			codec->frame_count = 0;
			codec->write_samples = write_samples;                // is replaced below
			codec->transform = inverse_transform;
			codec->fourier_transform = g_transform_without_sse ? fourier_transform : fourier_transform_sse;
			codec->write_samples = write_samples_16;
			if (codec->channel_count == 2)
				codec->write_samples = stereo_write_samples_16;
		}
		else
			result = k_decoder_unsupported;
	}
	else
		result = k_decoder_unsupported;
done:
	// An allocation failure skips the header calculations and the choice of output functions.
	return result;
}
