// The decoder of a sound track: begin with track_decoder_decode, at the end, and track_decode_block. A block of samples was
// packed as its spectrum, by a cosine transform (k_track_cosine) or a real Fourier transform. A line is one value of the
// spectrum; lines form bands whose level is packed once. Blocks overlap by 1/16 of their length, where the end of one is
// blended with the start of the next.
//
// The data of a block, for each channel: the first two lines as numbers of 29 bits, the level of each band with 8 bits, and
// then the other lines (track_read_lines). It ends at a whole word of 32 bits.
// @flags /O2 /QIfist
#include "bink_bits.h"
#include "layout_checks.h"

double __cdecl sqrt(double);
void *__cdecl memcpy(void *, const void *, unsigned int);
void *__cdecl memset(void *, int, unsigned int);
#pragma intrinsic(sqrt)


// src/bink/fft.c: the number of values, the direction, the values, and two tables that are filled the first time
// @symbol rdft 0x371d60
// @symbol ddct 0x371ea0
void __stdcall rdft(u32 count, s32 sign, float *data, s32 *work, float *table);
void __stdcall ddct(u32 count, s32 sign, float *data, s32 *work, float *table);

typedef struct s_track_decoder     // 0x34 bytes
{
	u32 transform_size;            // 0x0: lines of a block, and samples; of both channels if they are transformed as one
	float scale;                   // 0x4: what the results of the transform are multiplied with
	u32 size;                      // 0x8: bytes of a decoded block
	u32 blend_size;                // 0xc: bytes that two blocks share
	u32 channels;                  // 0x10: that are transformed by themselves
	s16 *out;                      // 0x14: the decoded block
	s32 first;                     // 0x18: no block was decoded yet
	u32 band_count;                // 0x1c
	u32 *bands;                    // 0x20: where each band ends, in pairs of lines
	s32 *work;                     // 0x24: tables of the transform
	float *table;                  // 0x28
	s16 *blend;                    // 0x2c: the end of the last block
	s32 type;                      // 0x30: k_track_cosine or 0
} s_track_decoder;
CHECK_SIZE(s_track_decoder, 0x34);

#define k_band_count 25
#define k_lines_at_once 8            // so many lines or a multiple of them share their number of bits

// lengths of runs, in groups of 8 lines
static u8 g_line_run_lengths[16] = { 2, 3, 4, 5, 6, 8, 9, 10, 11, 12, 13, 14, 15, 16, 32, 64 };
static u32 g_band_ends[k_band_count] =       // in Hz
{
	0, 100, 200, 300, 400, 510, 630, 770, 920, 1080, 1270, 1480, 1720, 2000, 2320, 2700, 3150, 3700, 4400, 5300, 6400, 7700, 9500, 12000,
	15500
};
extern float g_band_levels[256];           // 10 ^ (0.0664 * i)
static float g_float_scales[24] =          // 2 ^ (i - 23)
{
	1.1920928955078125e-07f, 2.384185791015625e-07f, 4.76837158203125e-07f, 9.5367431640625e-07f, 1.9073486328125e-06f, 3.814697265625e-06f, 7.62939453125e-06f, 1.52587890625e-05f,
	3.0517578125e-05f, 6.103515625e-05f, 0.0001220703125f, 0.000244140625f, 0.00048828125f, 0.0009765625f, 0.001953125f, 0.00390625f,
	0.0078125f, 0.015625f, 0.03125f, 0.0625f, 0.125f, 0.25f, 0.5f, 1.0f
};

// cuts to what a sample can hold
#define TO_SAMPLE(value) ((value) >= 32767 ? 32767 : (value) <= -32768 ? -32768 : (s16)(value))

// Turns `count` values into 16-bit samples: multiplies with `scale` and cuts to what fits.
// @retail 0x3e4680
static void track_write_mono(s16 *out, float scale, const float *in, u32 count)
{
	s32 value;

	while (count)
	{
		value = (s32)(__int64)(scale * in[0]);
		*out++ = TO_SAMPLE(value);
		in++;
		count--;
	}
}

// The same for two channels that lie one behind the other; the samples alternate.
// @retail 0x3e46d0
static void track_write_stereo(s16 *out, float scale, const float *in, u32 count)
{
	s32 value;
	u32 i;

	for (i = count; i != 0; i--)
	{
		value = (s32)(__int64)(scale * in[0]);
		*out++ = TO_SAMPLE(value);
		value = (s32)(__int64)(scale * in[count]);
		*out++ = TO_SAMPLE(value);
		in++;
	}
}

// Reads the lines of a block from the third one on. A run of 8 to 512 lines shares the number of bits that each line takes,
// 0 for a run of zeros; each line is multiplied with the level of its band.
// @retail 0x3e4750
static void track_read_lines(float *out, u32 count, s_bits *stream, const float *levels, const u32 *bands)
{
	float level = 0.0f, minus_level = 0.0f;
	u32 band = 0;
	u32 at, end, size, value, sign;
	float *to;
	BITS_LOCALS;

	BITS_LOAD(stream);
	while (bands[band] * 2 < 2)
	{
		level = levels[band];
		minus_level = -level;
		band++;
	}
	to = out + 2;
	at = 2;
	while (at < count)
	{
		BITS_GET_1(value);
		if (value)
		{
			BITS_GET(value, u32, 4, 15);
			end = at + g_line_run_lengths[value] * k_lines_at_once;
		}
		else
			end = at + k_lines_at_once;
		if (end > count)
			end = count;
		BITS_GET(size, u32, 4, 15);
		if (size == 0)
		{
			at = end - at;
			memset(to, 0, at * 4);
			to += at;
			at = end;
			while (at > bands[band] * 2)
			{
				level = levels[band];
				minus_level = -level;
				band++;
			}
		}
		else
		{
			while (at < end)
			{
				if (at == bands[band] * 2)
				{
					level = levels[band];
					minus_level = -level;
					band++;
				}
				BITS_GET(value, u32, size, BITS_MASK(size));
				if (value)
				{
					BITS_GET_1(sign);
					*to++ = (s32)value * (sign ? minus_level : level);
				}
				else
					*to++ = 0.0f;
				at++;
			}
		}
	}
	BITS_STORE(stream);
}

// Reads a number of 29 bits: 5 for the exponent, 23 for the value, and the highest one for the sign.
#define GET_FLOAT(result, stream) \
	{ \
		BITS_GET_FROM(stream, value, u32, 29, 0x1fffffff); \
		line = (s32)((value & ~0x10000000) >> 5) * g_float_scales[value & 31]; \
		if (value & 0x10000000) \
			line = -line; \
		result = line; \
	}

// Decodes a block of all channels into 16-bit samples. Returns the number of bytes it took from `in`, a multiple of 4. As in the
// original nothing checks where the data ends.
// @retail 0x3e4a40
static u32 track_decode_block(u32 transform_size, float scale, u32 channels, s32 *work, float *table, s16 *out, u8 *in, u32 band_count,
	const u32 *bands, s32 type)
{
	float levels[k_band_count + 1];
	float lines[0x1000];
	s_bits stream;
	float *to;
	float line;
	u32 i, j, value;

	BITS_START(stream, in);
	if (type & k_track_cosine)
	{
		// two bits without a meaning here
		stream.bits = *stream.from >> 2;
		stream.left = 30;
		stream.from++;
	}
	to = lines;
	for (i = 0; i < channels; i++)
	{
		GET_FLOAT(to[0], stream);
		GET_FLOAT(to[1], stream);
		for (j = 0; j < band_count; j++)
		{
			BITS_GET_FROM(stream, value, u32, 8, 255);
			levels[j] = g_band_levels[value];
		}
		track_read_lines(to, transform_size, &stream, levels, bands);
		if (type & k_track_cosine)
			ddct(transform_size, 1, to, work, table);
		else
			rdft(transform_size, -1, to, work, table);
		to += transform_size;
	}
	if (channels == 1)
		track_write_mono(out, scale, lines, transform_size);
	else
		track_write_stereo(out, scale, lines, transform_size);
	return (u32)(((u8 *)stream.from - (u8 *)stream.start) * 8) >> 3;
}

// Makes the decoder of a sound track. The sample rate decides how long its blocks are: 2,048 samples from 44,100 Hz on,
// 1,024 from 22,050 Hz on, else 512. With k_track_cosine each channel is transformed by itself, else both channels as one with
// twice the rate. Returns 0 if there is no memory. track_decoder_close frees it.
// @retail 0x3e4e00
void *__stdcall track_decoder_open(u32 rate, u32 channels, s32 type)
{
	s_track_decoder *decoder;
	u32 *bands;
	s32 *work;
	float *table;
	s16 *blend, *out;
	u32 size, bytes, half, count, i;

	if (rate >= 44100)
		size = 2048;
	else if (rate >= 22050)
		size = 1024;
	else
		size = 512;
	bytes = size * channels * 2;
	if (!(type & k_track_cosine))
	{
		// the samples of both channels alternate, and are transformed as if they were one channel
		rate *= channels;
		size *= channels;
		channels = 1;
	}
	half = size >> 1;
	rate = (rate + 1) >> 1;
	for (i = 0; i < k_band_count; i++)
	{
		if (g_band_ends[i] >= rate)          // no more bands than half the sample rate allows
			break;
	}
	count = i;
	movie_memory_reserve(&bands, (count + 1) * 4);
	movie_memory_reserve(&work, ((u32)sqrt((float)half) + 2) * 4);
	if (type & k_track_cosine)
		movie_memory_reserve(&table, size * 5 * 4 / 4);
	else
		movie_memory_reserve(&table, half * 4 - 1);
	movie_memory_reserve(&blend, bytes >> 1);
	movie_memory_reserve(&out, bytes);
	decoder = (s_track_decoder *)movie_memory_allocate_reserved(sizeof(s_track_decoder));
	if (decoder == 0)
		return 0;
	memset(decoder, 0, sizeof(*decoder));
	decoder->bands = bands;
	decoder->work = work;
	decoder->table = table;
	decoder->blend = blend;
	decoder->out = out;
	decoder->type = type;
	decoder->channels = channels;
	decoder->band_count = count;
	decoder->transform_size = size;
	decoder->size = bytes;
	decoder->blend_size = bytes >> 4;
	decoder->scale = 2.0f / (float)sqrt((float)size);
	for (i = 0; i < count; i++)
	{
		decoder->bands[i] = g_band_ends[i] * half / rate;
		if (decoder->bands[i] == 0)
			decoder->bands[i] = 1;
	}
	decoder->bands[i] = half;
	decoder->work[0] = 0;
	decoder->first = 1;
	return decoder;
}

// Decodes one block. `data` and `size` get the samples and their number of bytes, `in_end` the place behind the block's
// data; each of the three may be null. The samples stand in the decoder's own memory until the next call. The first 1/16 of a
// block is blended with the last 1/16 of the one before, which was held back for that.
// @retail 0x3e5030
void __stdcall track_decoder_decode(void *handle, u8 **data, u32 *size, u8 *in, u8 **in_end)
{
	s_track_decoder *decoder = (s_track_decoder *)handle;
	u32 used, count, i;

	used = track_decode_block(decoder->transform_size, decoder->scale, decoder->channels, decoder->work, decoder->table, decoder->out, in,
		decoder->band_count, decoder->bands, decoder->type);
	if (decoder->first)
		decoder->first = 0;
	else
	{
		count = decoder->blend_size >> 1;
		for (i = 0; i < count; i++)
			decoder->out[i] = (s16)((decoder->blend[i] * (count - i) + decoder->out[i] * i) / count);
	}
	memcpy(decoder->blend, (u8 *)decoder->out + (decoder->size - decoder->blend_size), decoder->blend_size);
	if (size != 0)
		*size = decoder->size - decoder->blend_size;
	if (data != 0)
		*data = (u8 *)decoder->out;
	if (in_end != 0)
		*in_end = in + used;
}

// Frees the decoder of a sound track. Null is allowed.
// @retail 0x3e5100
void __stdcall track_decoder_close(void *decoder)
{
	movie_memory_free(decoder);
}
