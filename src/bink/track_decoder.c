// The decoder of a sound track: begin with track_decoder_decode, at the end, and track_decode_block. A block of samples was
// packed as its spectrum, by a cosine transform (k_track_cosine) or a real Fourier transform. A line is one value of the
// spectrum. Neighboring lines form bands, and the level of a band, by which its lines are multiplied, is packed once. Blocks
// overlap by 1/16 of their length: there the end of one is blended with the start of the next.
//
// With the cosine transform each channel is a spectrum of its own, and its lines go from the lowest frequency to the highest. With
// the Fourier transform the samples of both channels alternate, and together they are one spectrum: its first two lines are the
// lowest and the highest frequency, and each further pair is the real and the imaginary part of one frequency, in rising order.
//
// The data of a block: two bits that are skipped, only with the cosine transform;
// then for each spectrum the first two lines as numbers of 29 bits, the level of each band with 8 bits, and the other lines
// (track_read_lines). It ends at a whole word of 32 bits.
// @flags /O2 /QIfist
#include "bink_bits.h"
#include "layout_checks.h"

double __cdecl sqrt(double);
void *__cdecl memcpy(void *, const void *, unsigned int);
void *__cdecl memset(void *, int, unsigned int);
#pragma intrinsic(sqrt)

// src/bink/fft.c: the number of values, the direction, the values, which are replaced by the result, and two tables, which are
// filled the first time, when work[0] is 0
// @symbol rdft 0x371d60
// @symbol ddct 0x371ea0
void __stdcall rdft(u32 count, s32 sign, float *data, s32 *work, float *table);
void __stdcall ddct(u32 count, s32 sign, float *data, s32 *work, float *table);

typedef struct s_track_decoder     // 0x34 bytes
{
	u32 transform_size;            // 0x0: lines of a spectrum, and as many samples
	float scale;                   // 0x4: what the results of the transform are multiplied with
	u32 size;                      // 0x8: bytes of a decoded block, all channels
	u32 blend_size;                // 0xc: bytes that two blocks share
	u32 spectrum_count;            // 0x10: of a block: with the Fourier transform 1, else the channels of the track
	s16 *out;                      // 0x14: the decoded block
	s32 first;                     // 0x18: no block was decoded yet
	u32 band_count;                // 0x1c
	u32 *bands;                    // 0x20: where each band starts, in pairs of lines; after them where the last one ends
	s32 *work;                     // 0x24: the first table of the transform
	float *table;                  // 0x28: and the second
	s16 *blend;                    // 0x2c: the end of the last block, blend_size bytes
	s32 type;                      // 0x30: k_track_cosine or 0
} s_track_decoder;
CHECK_SIZE(s_track_decoder, 0x34);

#define k_band_count 25
#define k_lines_at_once 8            // the length of a run is a multiple of this
#define k_most_block 2048            // samples of one channel in the longest block
#define k_most_channels 2

// Lengths of runs, in groups of 8 lines.
static u8 g_line_run_lengths[16] = { 2, 3, 4, 5, 6, 8, 9, 10, 11, 12, 13, 14, 15, 16, 32, 64 };

// Where each band starts, in Hz: the limits of the critical bands of hearing (Bark scale).
static u32 g_band_starts[k_band_count] =
{
	0, 100, 200, 300, 400, 510, 630, 770, 920, 1080, 1270, 1480, 1720, 2000, 2320, 2700, 3150, 3700, 4400, 5300, 6400, 7700, 9500, 12000,
	15500
};
extern float g_band_levels[256];             // the level for each packed number i: 10 ^ (0.0664 * i)
static float g_float_scales[24] =            // 2 ^ (i - 23), for GET_FLOAT
{
	1.1920928955078125e-07f, 2.384185791015625e-07f, 4.76837158203125e-07f, 9.5367431640625e-07f,
	1.9073486328125e-06f, 3.814697265625e-06f, 7.62939453125e-06f, 1.52587890625e-05f,
	3.0517578125e-05f, 6.103515625e-05f, 0.0001220703125f, 0.000244140625f, 0.00048828125f, 0.0009765625f, 0.001953125f, 0.00390625f,
	0.0078125f, 0.015625f, 0.03125f, 0.0625f, 0.125f, 0.25f, 0.5f, 1.0f
};

// Limits `value` to the largest and the smallest number that a sample can hold.
#define TO_SAMPLE(value) ((value) >= 32767 ? 32767 : (value) <= -32768 ? -32768 : (s16)(value))

// Writes what the transform of one spectrum gave as 16-bit samples: multiplies each value by `scale` and limits it to what fits.
// With the Fourier transform and two channels the samples of the two alternate in it already.
// @retail 0x3e4680
static void track_write_samples(s16 *out, float scale, const float *in, u32 count)
{
	s32 value;

	while (count)
	{
		value = (s32)ROUNDED(scale * in[0]);
		*out++ = TO_SAMPLE(value);
		in++;
		count--;
	}
}

// Writes what the transforms of two channels gave as 16-bit samples, which alternate in `out`: multiplies each value by `scale` and
// limits it to what fits. `in` holds `count` values of the first channel, and after them as many of the second.
// @retail 0x3e46d0
static void track_write_alternating(s16 *out, float scale, const float *in, u32 count)
{
	s32 value;
	u32 i;

	for (i = count; i != 0; i--)
	{
		value = (s32)ROUNDED(scale * in[0]);
		*out++ = TO_SAMPLE(value);
		value = (s32)ROUNDED(scale * in[count]);
		*out++ = TO_SAMPLE(value);
		in++;
	}
}

// Reads the lines of a spectrum from the third one on; the spectrum has `count` lines. Multiplies each by the level of its band.
// The lines come in runs of 8 to 512, and all of a run take the same number of bits; with 0 bits they are all 0. A line that is
// not 0 has one more bit for its sign. A run that is longer than what is left ends with the spectrum.
// @retail 0x3e4750
static void track_read_lines(float *out, u32 count, s_bits *stream, const float *levels, const u32 *bands)
{
	float level = 0.0f, minus_level = 0.0f;
	u32 band = 0;
	u32 at, end, zeros, size, value, sign;
	float *to;
	BITS_LOCALS;

	BITS_LOAD(stream);
	// the level of a band that has begun before the third line; track_decoder_open makes none that does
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
		// where the run ends, and its number of bits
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
			zeros = end - at;
			memset(to, 0, zeros * sizeof(float));
			to += zeros;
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

// Reads a number of 29 bits: the lowest 5 are the exponent, then come 23 for the value, and the highest one is the sign. An
// exponent above 23 is looked up past the end of the table, see track_decode_block.
#define k_float_sign 0x10000000
#define GET_FLOAT(result, stream) \
	{ \
		BITS_GET_FROM(stream, value, u32, 29, BITS_MASK(29)); \
		line = (s32)((value & ~k_float_sign) >> 5) * g_float_scales[value & 31]; \
		if (value & k_float_sign) \
			line = -line; \
		result = line; \
	}

// Decodes a block of all channels into 16-bit samples. The parameters are the fields of s_track_decoder. Returns the number of
// bytes that it took from `in`, a multiple of 4. As in the original nothing checks where the data ends, or whether the exponents
// of its numbers are in g_float_scales: a damaged file is read past its end, or gives wrong sound.
// @retail 0x3e4a40
static u32 track_decode_block(u32 transform_size, float scale, u32 spectrum_count, s32 *work, float *table, s16 *out, u8 *in,
	u32 band_count, const u32 *bands, s32 type)
{
	float levels[k_band_count + 1];
	float lines[k_most_channels * k_most_block];
	s_bits stream;
	float *to;
	float line;
	u32 i, j, value;

	BITS_START(stream, in);
	if (type & k_track_cosine)
	{
		// skips two bits
		stream.bits = *stream.from >> 2;
		stream.left = 30;
		stream.from++;
	}
	to = lines;
	for (i = 0; i < spectrum_count; i++)
	{
		GET_FLOAT(to[0], stream);
		GET_FLOAT(to[1], stream);
		for (j = 0; j < band_count; j++)
		{
			BITS_GET_FROM(stream, value, u32, 8, 255);
			levels[j] = g_band_levels[value];
		}
		track_read_lines(to, transform_size, &stream, levels, bands);
		// from the spectrum back to samples; these signs mean the inverse transform
		if (type & k_track_cosine)
			ddct(transform_size, 1, to, work, table);
		else
			rdft(transform_size, -1, to, work, table);
		to += transform_size;
	}
	if (spectrum_count == 1)
		track_write_samples(out, scale, lines, transform_size);
	else
		track_write_alternating(out, scale, lines, transform_size);
	return (u32)(((u8 *)stream.from - (u8 *)stream.start) * 8) >> 3;
}

// Makes the decoder of a sound track with `rate` samples a second; `type` is k_track_cosine or 0. The rate decides how long its
// blocks are, for each channel: 2,048 samples from 44,100 Hz on, 1,024 from 22,050 Hz on, else 512. Returns 0 if there is no
// memory. track_decoder_close frees it.
// @retail 0x3e4e00
void *__stdcall track_decoder_open(u32 rate, u32 channels, s32 type)
{
	s_track_decoder *decoder;
	u32 *bands;
	s32 *work;
	float *table;
	s16 *blend, *out;
	u32 size, bytes, line_pairs, half_rate, count, i;

	if (rate >= 44100)
		size = k_most_block;
	else if (rate >= 22050)
		size = k_most_block / 2;
	else
		size = k_most_block / 4;
	bytes = size * channels * 2;
	if (!(type & k_track_cosine))
	{
		// both channels count as one with twice the rate
		rate *= channels;
		size *= channels;
		channels = 1;
	}
	line_pairs = size >> 1;
	half_rate = (rate + 1) >> 1;          // the highest frequency that such samples can hold: the spectrum goes up to it
	for (i = 0; i < k_band_count; i++)
	{
		if (g_band_starts[i] >= half_rate)
			break;
	}
	count = i;
	movie_memory_reserve(&bands, (count + 1) * sizeof(u32));
	// the tables as large as the FFT package wants them: size * 5 / 4 numbers for the cosine transform, size / 2 for the other;
	// that the second is one byte short does no harm, because the sizes are rounded up
	movie_memory_reserve(&work, ((u32)ROUNDED(sqrt((float)line_pairs)) + 2) * sizeof(s32));
	if (type & k_track_cosine)
		movie_memory_reserve(&table, size * 5 * sizeof(float) / 4);
	else
		movie_memory_reserve(&table, line_pairs * sizeof(float) - 1);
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
	decoder->spectrum_count = channels;
	decoder->band_count = count;
	decoder->transform_size = size;
	decoder->size = bytes;
	decoder->blend_size = bytes >> 4;
	decoder->scale = 2.0f / (float)sqrt((float)size);
	for (i = 0; i < count; i++)
	{
		decoder->bands[i] = g_band_starts[i] * line_pairs / half_rate;
		if (decoder->bands[i] == 0)
			decoder->bands[i] = 1;
	}
	decoder->bands[i] = line_pairs;
	decoder->work[0] = 0;
	decoder->first = 1;
	return decoder;
}

// Decodes the block at `in`. `data` and `size` get the samples and their number of bytes, `in_end` the place after the block's
// data; each of the three may be null. The samples are in the decoder's own memory until the next call. The first 1/16 of a
// block, but for the very first one, is blended with the last 1/16 of the one before, which was held back for that; so each call
// gives 15/16 of a block.
// @retail 0x3e5030
void __stdcall track_decoder_decode(void *handle, u8 **data, u32 *size, u8 *in, u8 **in_end)
{
	s_track_decoder *decoder = (s_track_decoder *)handle;
	u32 used, count, i;

	used = track_decode_block(decoder->transform_size, decoder->scale, decoder->spectrum_count, decoder->work, decoder->table,
		decoder->out, in, decoder->band_count, decoder->bands, decoder->type);
	if (decoder->first)
		decoder->first = 0;
	else
	{
		// samples of all channels. The sum below is calculated without a sign, but because `count` is a power of two, the quotient,
		// always rounded down, is right for negative sums, too, once it is cut to 16 bits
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
