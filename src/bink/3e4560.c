// The movie player's clock, and its sound decoder: opening a track, reading the packed spectrum of a block,
// turning it into samples and blending the start of a block with the end of the one before.
// @flags /O2 /QIfist
#include "bink_lib.h"

int __cdecl abs(int);
double __cdecl sqrt(double);
void *__cdecl memcpy(void *, const void *, unsigned int);
void *__cdecl memset(void *, int, unsigned int);
#pragma intrinsic(sqrt, abs)

s32 __stdcall QueryPerformanceFrequency(__int64 *frequency);
s32 __stdcall QueryPerformanceCounter(__int64 *count);
u32 __stdcall function_3314b0(void);

void __stdcall function_36d220(void *pointer, u32 size);
void *__stdcall function_36d310(u32 size);
void __stdcall function_371d60(u32 count, s32 sign, float *data, s32 *work, float *table);
void __stdcall function_371ea0(u32 count, s32 sign, float *data, s32 *work, float *table);

typedef short s16;

typedef struct s_bits              // a stream of bits, lowest first
{
	u32 bits;                      // 0x0
	const u32 *from;               // 0x4
	u32 left;                      // 0x8: in `bits`
} s_bits;

#define MASK(count) (0xffffffff >> (32 - (count)))

#define GET_BITS(value, stream, count, mask) \
	if ((stream).left >= (count)) \
	{ \
		value = (stream).bits & (mask); \
		(stream).bits >>= (count); \
		(stream).left -= (count); \
	} \
	else \
	{ \
		u32 next = *(stream).from; \
		value = ((next << (stream).left) | (stream).bits) & (mask); \
		(stream).bits = next >> ((count) - (stream).left); \
		(stream).left += 32 - (count); \
		(stream).from++; \
	}

#define GET_BIT(value, stream) \
	if ((stream).left != 0) \
	{ \
		value = (stream).bits & 1; \
		(stream).bits >>= 1; \
		(stream).left--; \
	} \
	else \
	{ \
		value = *(stream).from; \
		(stream).bits = value; \
		(stream).from++; \
		(stream).bits >>= 1; \
		(stream).left = 31; \
		value &= 1; \
	}

typedef struct s_sound_decoder     // 0x34 bytes
{
	u32 transform_size;            // 0x0
	float scale;                   // 0x4
	u32 size;                      // 0x8: bytes of a decoded block
	u32 blend_size;                // 0xc: bytes that two blocks share
	u32 channels;                  // 0x10
	s16 *out;                      // 0x14
	s32 first;                     // 0x18
	u32 band_count;                // 0x1c
	u32 *bands;                    // 0x20: where each band ends
	s32 *work;                     // 0x24
	float *table;                  // 0x28
	s16 *blend;                    // 0x2c
	s32 type;                      // 0x30
} s_sound_decoder;

static s32 data_570a10 = 1;        // the clock was not read yet
static s32 data_570a14;            // correction of the fast clock
static __int64 data_484ae8;        // its frequency, 0 when there is none
static __int64 data_484ae0;        // its first reading
static u32 data_484ad8;            // the last result
static u32 data_484af0;            // the slow clock at that time

static u8 data_570a18[16] = { 2, 3, 4, 5, 6, 8, 9, 10, 11, 12, 13, 14, 15, 16, 32, 64 };   // lengths of runs
static u32 data_570a28[25] =       // where the bands end, in Hz
{
	0, 100, 200, 300, 400, 510, 630, 770, 920, 1080, 1270, 1480, 1720, 2000, 2320, 2700, 3150, 3700, 4400, 5300, 6400, 7700, 9500, 12000,
	15500
};
extern float data_570a90[256];     // 10 ^ (0.0664 * i)
extern float data_570e90[32];      // 2 ^ (i - 23)

// milliseconds
u32 __stdcall function_3e4560(void)
{
	__int64 now;
	u32 ticks, time;
	s32 slow, fast, behind;

	if (data_570a10)
	{
		data_570a10 = 0;
		if (QueryPerformanceFrequency(&data_484ae8))
		{
			QueryPerformanceCounter(&data_484ae0);
			data_484ad8 = 0;
			data_484af0 = function_3314b0();
			return 0;
		}
		data_484ae8 = 0;
	}
	else if (data_484ae8 != 0)
	{
		QueryPerformanceCounter(&now);
		ticks = function_3314b0();
		time = (u32)((unsigned __int64)((now - data_484ae0) * 1000) / (unsigned __int64)data_484ae8) + data_570a14;
		slow = ticks - data_484af0;
		fast = time - data_484ad8;
		if (abs(slow - fast) > 200)
		{
			behind = slow - fast;
			data_570a14 += behind;
			time += behind;
		}
		if (time - data_484ad8 > 0xc0000000)
			return data_484ad8;
		data_484af0 = ticks;
		data_484ad8 = time;
		return time;
	}
	return function_3314b0();
}

#define TO_SAMPLE(value) ((value) >= 32767 ? 32767 : (value) <= -32768 ? -32768 : (s16)(value))

static void convert_mono_3e4680(s16 *out, float scale, const float *in, u32 count)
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

static void convert_stereo_3e46d0(s16 *out, float scale, const float *in, u32 count)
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

// reads the lines of a block: groups of 8 or a run of groups, each with its number of bits
static void read_lines_3e4750(float *out, u32 count, s_bits *stream, const float *levels, const u32 *bands)
{
	s_bits in = *stream;
	float level = 0.0f, minus_level = 0.0f;
	u32 band = 0;
	u32 at, end, size, value, sign, mask;

	while (bands[band] * 2 < 2)
	{
		level = levels[band];
		minus_level = -level;
		band++;
	}
	out += 2;
	at = 2;
	while (at < count)
	{
		GET_BIT(value, in);
		if (value)
		{
			GET_BITS(value, in, 4, 15);
			end = at + data_570a18[value] * 8;
		}
		else
			end = at + 8;
		if (end > count)
			end = count;
		GET_BITS(size, in, 4, 15);
		if (size == 0)
		{
			memset(out, 0, (end - at) * 4);
			out += end - at;
			at = end;
			while (bands[band] * 2 < at)
			{
				level = levels[band];
				minus_level = -level;
				band++;
			}
		}
		else
		{
			mask = MASK(size);
			while (at < end)
			{
				if (at == bands[band] * 2)
				{
					level = levels[band];
					minus_level = -level;
					band++;
				}
				GET_BITS(value, in, size, mask);
				if (value)
				{
					GET_BIT(sign, in);
					if (sign)
						*out = (s32)value * minus_level;
					else
						*out = (s32)value * level;
				}
				else
					*out = 0.0f;
				out++;
				at++;
			}
		}
	}
	*stream = in;
}

#define GET_FLOAT(result, stream) \
	{ \
		GET_BITS(value, stream, 29, 0x1fffffff); \
		result = (s32)((value & ~0x10000000) >> 5) * data_570e90[value & 31]; \
		if (value & 0x10000000) \
			result = -result; \
	}

// decodes a block; returns the bytes it took
static u32 decode_3e4a40(u32 transform_size, float scale, u32 channels, s32 *work, float *table, s16 *out, u8 *in, u32 band_count,
	const u32 *bands, s32 type)
{
	float levels[25];
	float lines[0x1000];
	s_bits stream;
	float *to = lines;
	u32 i, j, value;

	stream.bits = 0;
	stream.from = (const u32 *)in;
	stream.left = 0;
	if (type & 1)
	{
		stream.bits = *stream.from >> 2;
		stream.from++;
		stream.left = 30;
	}
	for (i = 0; i < channels; i++)
	{
		GET_FLOAT(to[0], stream);
		GET_FLOAT(to[1], stream);
		for (j = 0; j < band_count; j++)
		{
			GET_BITS(value, stream, 8, 255);
			levels[j] = data_570a90[value];
		}
		read_lines_3e4750(to, transform_size, &stream, levels, bands);
		if (type & 1)
			function_371ea0(transform_size, 1, to, work, table);
		else
			function_371d60(transform_size, -1, to, work, table);
		to += transform_size;
	}
	if (channels == 1)
		convert_mono_3e4680(out, scale, lines, transform_size);
	else
		convert_stereo_3e46d0(out, scale, lines, transform_size);
	return (u32)(((u8 *)stream.from - in) * 8) >> 3;
}

void *__stdcall function_3e4e00(u32 rate, u32 channels, s32 type)
{
	s_sound_decoder *decoder;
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
	if (!(type & 1))
	{
		rate *= channels;
		size *= channels;
		channels = 1;
	}
	half = size >> 1;
	rate = (rate + 1) >> 1;
	for (count = 0; count < 25; count++)
	{
		if (data_570a28[count] >= rate)
			break;
	}
	function_36d220(&bands, (count + 1) * 4);
	function_36d220(&work, ((u32)sqrt((float)half) + 2) * 4);
	if (type & 1)
		function_36d220(&table, size * 5 * 4 / 4);
	else
		function_36d220(&table, half * 4 - 1);
	function_36d220(&blend, bytes >> 1);
	function_36d220(&out, bytes);
	decoder = (s_sound_decoder *)function_36d310(sizeof(s_sound_decoder));
	if (decoder == 0)
		return 0;
	memset(decoder, 0, sizeof(*decoder));
	decoder->bands = bands;
	decoder->work = work;
	decoder->table = table;
	decoder->blend = blend;
	decoder->out = out;
	decoder->channels = channels;
	decoder->type = type;
	decoder->band_count = count;
	decoder->transform_size = size;
	decoder->size = bytes;
	decoder->blend_size = bytes >> 4;
	decoder->scale = 2.0f / (float)sqrt((float)size);
	for (i = 0; i < count; i++)
	{
		decoder->bands[i] = data_570a28[i] * half / rate;
		if (decoder->bands[i] == 0)
			decoder->bands[i] = 1;
	}
	decoder->bands[i] = half;
	decoder->work[0] = 0;
	decoder->first = 1;
	return decoder;
}

void __stdcall function_3e5030(void *handle, u8 **data, u32 *size, u8 *in, u8 **in_end)
{
	s_sound_decoder *decoder = (s_sound_decoder *)handle;
	u32 used, count, i;

	used = decode_3e4a40(decoder->transform_size, decoder->scale, decoder->channels, decoder->work, decoder->table, decoder->out, in,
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

void __stdcall function_3e5100(void *decoder)
{
	function_36d420(decoder);
}
