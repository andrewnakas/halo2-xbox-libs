// Output and setup: silent blocks, the memory of the decoder, the end of a block (what may be handed out, the state of
// the window), the setup for a stream, and the reader of bits.
// @flags /O1 /Oi /Ob1
#include "wmadec_lib.h"

double __cdecl sqrt(double);
#pragma intrinsic(sqrt)

extern const float data_3971c8[], data_3991c8[], data_39a1c8[], data_39a9c8[], data_39adc8[], data_39afc8[];
extern const dword data_392830[33];     // the lowest n bits
extern dword data_563560;               // not 0 = the transform must do without SSE

long __stdcall prvInverseQuantizeLowRate_XDS(s_codec *codec, s_channel *channel, long *values);
long __stdcall function_38ea85(s_codec *codec, short *to, short *count, dword size);

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define LOG2(r, x) for (r = 0; (dword)(x) >> r > 1; r++)

// is there a value in the block that is not zero?
void __stdcall function_38c519(short *values, long count, s_channel *channel, dword status)
{
	long i;

	channel->field_28 = 0;
	if (status == 3 && channel->is_coded && values != 0)
	{
		for (i = 0; i < count; i++)
		{
			if (values[i] != 0)
			{
				channel->field_28 = 1;
				break;
			}
		}
	}
}

void __stdcall function_38c557(float *spectrum, long count, s_channel *channel, dword status)
{
	long *values = (long *)spectrum;
	long i;

	channel->field_28 = 0;
	if (status == 3 && channel->is_coded && values != 0)
	{
		for (i = 0; i < count; i++)
		{
			if (values[i] != 0)
			{
				channel->field_28 = 1;
				break;
			}
		}
	}
}

// memory aligned to a power of two; the byte in front of it says how far it was moved
void *__stdcall function_38c594(dword size, dword alignment)
{
	byte *memory = (byte *)function_38b185(size + alignment);
	byte *aligned;
	long n;

	if (memory == 0)
		return 0;
	LOG2(n, alignment);
	aligned = (byte *)((dword)(memory + alignment) & (0xffffffff << n));
	aligned[-1] = (byte)((byte)aligned - (byte)memory);
	return aligned;
}

long __stdcall function_38c5d1(s_codec *codec)
{
	long result;
	long channels = codec->channel_count;
	long samples = codec->frame_samples * channels;
	long size = codec->sample_size * samples;
	long overlap = codec->sample_size * channels + samples / 8;

	codec->channels = (s_channel *)function_38b185(channels * sizeof(s_channel));
	if (codec->channels == 0)
	{
		result = 0x8007000e;
		goto done;
	}
	size += overlap;
	codec->samples = (short *)function_38b185(size);
	if (codec->samples == 0)
	{
		result = 0x8007000e;
		goto done;
	}
	memset(codec->samples, 0, size);
	codec->spectra = (float *)function_38c594(codec->channel_count * codec->block_samples * sizeof(float), 32);
	if (codec->spectra == 0)
	{
		result = 0x8007000e;
		goto done;
	}
	memset(codec->spectra, 0, codec->channel_count * codec->block_samples * sizeof(float));
	codec->band_counts = (long *)function_38b185(codec->size_count * sizeof(long));
	if (codec->band_counts == 0)
	{
		result = 0x8007000e;
		goto done;
	}
	codec->all_band_edges = (long *)function_38b185(codec->size_count * 26 * sizeof(long));
	if (codec->all_band_edges == 0)
	{
		result = 0x8007000e;
		goto done;
	}
	function_38b555(codec);
	codec->field_3a8 = (long *)function_38b185(codec->channel_count * codec->field_350 * sizeof(long));
	if (codec->field_3a8 == 0)
	{
		result = 0x8007000e;
		goto done;
	}
	if (codec->field_44 == 1)
		codec->scale = (float)sqrt(2.0 / codec->block_samples);
	result = function_390507(codec);
	if (result < 0)
		goto done;
	if (codec->field_334 == 0 && codec->field_3e4 == 0)
	{
		codec->field_3e4 = (long *)function_38b185(codec->channel_count * codec->block_samples * sizeof(long));
		if (codec->field_3e4 == 0)
		{
		result = 0x8007000e;
		goto done;
	}
	}
	codec->windows[0] = data_3971c8;
	codec->windows[1] = data_3991c8;
	codec->windows[2] = data_39a1c8;
	codec->windows[3] = data_39a9c8;
	codec->windows[4] = data_39adc8;
	codec->windows[5] = data_39afc8;
	codec->old_window = data_3991c8;
done:
	return result;
}

// the end of a block: rewinds the channels, and moves them over the samples that are not to be handed out
void __stdcall function_38c773(s_codec *codec, word *count)
{
	s_channel *channel;
	short i;
	long n, position, end, limit, moved;
	word dropped, left;
	long is_partial;
	float a, b, sine, cosine, x, y;

	for (i = 0; i < codec->channel_count; i++)
	{
		channel = &codec->channels[i];
		channel->spectrum_middle = channel->output + codec->block_samples / 2;
		channel->position = 0;
		channel->field_48 = channel->samples;
	}
	*count = (word)codec->field_9c;
	n = codec->field_384 - codec->field_380;
	if (n > 0)
	{
		*count -= (word)(n >> 1);
		for (i = 0; i < codec->channel_count; i++)
		{
			channel = &codec->channels[i];
			channel->spectrum_middle += n >> 1;
			channel->position += (short)(n >> 1);
		}
	}
	n = codec->field_384 - codec->field_388;
	if (n > 0)
		*count += (word)(n >> 1);
	if (codec->status == 3)
		function_38c440(codec);
	else if (codec->field_50 == 1)
		codec->samples_to_drop = codec->field_9c;
	codec->field_50 = 0;
	if (codec->samples_to_drop == 0)
		return;
	if (codec->samples_to_drop >= *count)
	{
		dropped = *count;
		*count = 0;
		is_partial = 0;
	}
	else
	{
		dropped = (word)codec->samples_to_drop;
		is_partial = 1;
		*count -= dropped;
	}
	for (i = 0; i < codec->channel_count; i++)
	{
		channel = &codec->channels[i];
		position = channel->position;
		left = (word)MIN(codec->field_390 - position, dropped);
		end = dropped + position;
		moved = 0;
		if (position < codec->field_a0)
		{
			limit = MIN(end, codec->field_a0);
			moved = limit - position;
			position += moved;
		}
		if (position < codec->field_390)
		{
			limit = MIN(end, codec->field_390);
			limit -= position;
			moved -= limit;
			position += limit;
		}
		if (position < codec->field_394)
		{
			limit = MIN(end, codec->field_394);
			moved += position - limit;
		}
		channel->spectrum_middle += moved;
		channel->field_48 += left * codec->channel_count;
		channel->position += dropped;
		if (is_partial)
		{
			n = MIN(codec->field_380, codec->field_384);
			sine = channel->sine;
			cosine = channel->cosine;
			switch (n / left)
			{
			case 1:
				a = 1.0f;
				b = 0.0f;
				break;
			case 2:
				a = 0.707106769f;
				b = 0.707106769f;
				break;
			}
			x = a * cosine;
			y = b * sine;
			channel->sine = x + y;
			channel->cosine = b * cosine - a * sine;
			channel->old_sine = x - y;
			channel->old_cosine = b * cosine + a * sine;
		}
	}
	if (is_partial)
	{
		position = codec->channels[0].position;
		if (position < codec->field_390)
		{
			left = (word)MIN(codec->field_390 - position, dropped);
			codec->window += left;
		}
	}
	codec->samples_to_drop -= dropped;
	if (codec->status == 3)
		codec->status = 1;
}

long __stdcall function_38ca0c(s_codec *codec, short *to, short *count, dword size)
{
	long result;
	long i;

	for (i = 0; i < codec->channel_count; i++)
		result = function_38baf0(codec, &codec->channels[i], to + i, count, size);
	return result;
}

long __stdcall function_38ca58(s_codec *codec, word *count, short *to, dword size)
{
	dword left = *count;
	dword n;
	short done;

	do
	{
		n = size / 2 / codec->channel_count;
		if (left < n)
			n = left;
		done = (short)n;
		if (n >= 0x7fff)
			done = 0x7fff;
		codec->field_3f8(codec, to, &done, 0);
		left -= done;
		if (done == 0)
			break;
		if (codec->samples_to_drop != 0)
			function_38c4c0(codec, (word *)&done, codec->channel_count, (byte *)to);
	} while (done == 0 && left != 0);
	if (codec->status == 3)
		codec->status = 1;
	*count = done;
	return 0;
}

long __stdcall function_38caf0(s_codec *codec, dword version, long frame_samples, dword sample_rate, word channels,
	dword byte_rate, dword block_size, word options, word field_28)
{
	long result;
	long n, half, size, k;

	codec->field_44 = version;
	codec->field_334 = options & 1;
	codec->field_6c = options & 0x20;
	if (channels <= 2)
	{
		codec->has_packet_headers = (options >> 1) & 1;
		codec->field_68 = codec->has_packet_headers && (options & 4);
		if (codec->field_68)
		{
			codec->max_blocks = (options >> 3) & 3;
			if ((long)byte_rate / channels >= 4000)
				codec->max_blocks = 8 << codec->max_blocks;
			else
				codec->max_blocks = 2 << codec->max_blocks;
		}
		else
			codec->max_blocks = 1;
		if (codec->max_blocks > frame_samples / 128)
			codec->max_blocks = frame_samples / 128;
		if (codec->field_334 == 0)
			codec->field_340 = 0.04f;
		else
			codec->field_340 = 0.02f;
		if (field_28 == 0)
		{
			codec->sample_rate = sample_rate;
			codec->channel_count = channels;
			codec->sample_size = 2;
			codec->block_samples = frame_samples;
			codec->bits_per_line = codec->bits_per_sample = (long)byte_rate * 8.0f / (long)(channels * sample_rate);
			if (channels > 1)
				codec->bits_per_line *= 1.6f;
			codec->field_318 = frame_samples * 2;
			codec->frame_samples = frame_samples;
			codec->field_320 = frame_samples / 2;
			codec->field_98 = codec->field_318;
			codec->field_9c = codec->frame_samples;
			codec->field_a0 = codec->field_320;
			codec->field_38c = 0;
			codec->field_394 = codec->frame_samples;
			codec->field_398 = codec->field_318;
			codec->field_390 = codec->frame_samples;
			codec->field_84 = codec->field_318 / codec->max_blocks;
			codec->field_88 = codec->frame_samples / codec->max_blocks;
			codec->field_8c = codec->field_320 / codec->max_blocks;
			LOG2(k, codec->max_blocks);
			codec->size_count = k + 1;
			LOG2(n, codec->block_samples);
			codec->frame_bits = n;
			if (version == 1)
				codec->frame_first_line = 3;
			else
				codec->frame_first_line = 0;
			codec->last_line = codec->frame_last_line = frame_samples - frame_samples * 9 / 100;
			codec->first_line = codec->frame_first_line;
			codec->table_index = 3;
			if (codec->bits_per_line < 0.72f)
			{
				if ((long)sample_rate >= 32000)
					codec->table_index = 1;
			}
			else if (codec->bits_per_line < 1.16f)
			{
				if ((long)sample_rate >= 32000)
					codec->table_index = 2;
			}
			result = function_38c5d1(codec);
			if (result < 0)
				goto done;
			codec->packet_bits = block_size << 3;
			size = round_float(codec->frame_samples * codec->bits_per_sample * 0.125f);
			LOG2(n, size);
			codec->packet_number = 0;
			codec->field_8 = n + 2;
			codec->field_0c = codec->field_8 + 11;
			codec->field_10 = codec->field_0c / 32;
			codec->field_14 = codec->field_0c % 32;
			function_391a1c(codec);
			if (codec->field_334 == 1)
				codec->dequantize = codec->field_30 ? function_39091b : 0;
			else
				codec->dequantize = prvInverseQuantizeLowRate_XDS;
			codec->frame_count = 0;
			codec->field_3f8 = function_38ca0c;
			codec->transform = function_3913cd;
			codec->field_400 = data_563560 ? function_390ef1 : function_3911d1;
			codec->field_3f8 = function_38f400;
			if (codec->channel_count == 2)
				codec->field_3f8 = function_38ea85;
		}
		else
			result = 0x80040000;
	}
	else
		result = 0x80040000;
done:
	return result;
}

void __stdcall function_38ce1a(s_bit_reader *bits, dword has_packet_headers)
{
	bits->read = 0;
	bits->context = 0;
	bits->decoder = 0;
	bits->packet_header = 0;
	bits->packet = 0;
	bits->packet_size = 0;
	bits->data = 0;
	bits->size = 0;
	bits->bits = 0;
	bits->bits_left = 0;
	bits->number = 15;
	bits->has_packet_headers = has_packet_headers;
	bits->is_first = 1;
}

void __stdcall function_38ce55(s_bit_reader *bits)
{
	bits->bits = 0;
	bits->bits_left = 0;
	bits->size = 0;
	bits->is_first = 1;
}

// the size of a packet's header in bits
static __forceinline byte header_bits(s_codec *codec)
{
	if (codec->has_packet_headers)
		return (byte)(codec->field_8 + 11);
	return 0;
}

#define READ_DWORD(p) ((((((p)[0] << 8 | (p)[1]) << 8) | (p)[2]) << 8) | (p)[3])

// asks for more data, reads the header of a new packet and fills the bits
long __stdcall function_38ce6e(s_bit_reader *bits, dword *left)
{
	long result;
	long skip = 0;
	long is_new, number;
	byte n, value;

	result = bits->read(&bits->data, (dword *)&bits->size, bits->context, bits->buffer);
	if (result < 0)
		goto done;
	bits->data = bits->buffer;
	is_new = result == 3;
	if (bits->size == 0)
	{
		bits->decoder->is_at_end = 1;
		*left = 0;
		result = 0;
		goto done;
	}
	bits->decoder->is_at_end = 0;
	if (is_new)
	{
		bits->packet = bits->data;
		bits->packet_size = bits->size;
	}
	if (bits->has_packet_headers == 0)
	{
		if (is_new)
			bits->packet_header = (bits->packet_header + 1) & 0x3ff;
	}
	else if (is_new)
	{
		n = header_bits(bits->decoder->codec);
		skip = n % 8;
		bits->packet_header = 0;
		bits->packet_header = READ_DWORD(bits->data);
		bits->data += n >> 3;
		bits->size -= n >> 3;
		number = bits->number;
		bits->number = bits->packet_header >> 28;
		if (bits->is_first == 0)
		{
			number = bits->number - number;
			if (number != 1 && number + 16 != 1)
			{
				*left = 0;
				bits->data = bits->packet + 4;
				bits->size = bits->packet_size - 4;
				bits->bits = bits->packet_header;
				bits->bits_left = 32 - n;
				result = 0x80040001;
				goto done;
			}
		}
		else
			bits->is_first = 0;
	}
	while (bits->size > 0 && bits->bits_left <= 24)
	{
		value = *bits->data++;
		bits->size--;
		bits->bits = (bits->bits << (8 - skip)) | ((byte)(value << skip) >> skip);
		bits->bits_left += 8 - skip;
		skip = 0;
	}
	*left = bits->size;
done:
	return result;
}

// back to the start of the packet, behind its header
void __stdcall function_38cffa(s_bit_reader *bits)
{
	byte n = header_bits(bits->decoder->codec);
	long skip = n % 8;
	byte value;

	bits->data = bits->packet + (n >> 3);
	bits->size = bits->packet_size - (n >> 3);
	value = *bits->data++;
	bits->size--;
	bits->bits = (byte)(value << skip) >> skip;
	bits->bits_left = 8 - skip;
}

#define FILL_BITS(bits) \
	while (bits->bits_left <= 24 && bits->size > 0) \
	{ \
		bits->bits <<= 8; \
		bits->bits |= *bits->data++; \
		bits->bits_left += 8; \
		bits->size--; \
	}

// the next bits, at the upper end of the value, without reading them
long __stdcall function_38d059(s_bit_reader *bits, dword count, dword *value)
{
	long result = 0;
	dword left;

	FILL_BITS(bits)
	if (bits->bits_left <= 24 && bits->size <= 0)
	{
		result = function_38ce6e(bits, &left);
		if (result < 0)
			return result;
	}
	if (bits->bits_left < count)
		count = bits->bits_left;
	*value = bits->bits >> (byte)((byte)bits->bits_left - (byte)count) << (32 - count);
	return result;
}

long __stdcall function_38d0da(s_bit_reader *bits, dword count, dword *value)
{
	long result = 0;
	dword left;

	FILL_BITS(bits)
	if (bits->bits_left <= 24 && bits->size <= 0)
	{
		result = function_38ce6e(bits, &left);
		if (result < 0)
			return result;
	}
	if (bits->bits_left < count)
		return 0x80040004;
	*value = bits->bits >> (byte)((byte)bits->bits_left - (byte)count) << (32 - count);
	return result;
}

// are there so many bits?
long __stdcall function_38d15e(s_bit_reader *bits, dword count)
{
	long result = 0;
	dword left;

	if (count > bits->bits_left + bits->size * 8)
	{
		FILL_BITS(bits)
		result = function_38ce6e(bits, &left);
		if (result < 0)
			return result;
	}
	if (count > bits->bits_left + bits->size * 8)
		return 0x80040004;
	return result;
}

// skips bits
long __stdcall function_38d1cd(s_bit_reader *bits, dword count)
{
	long result = 0;
	dword left;

	FILL_BITS(bits)
	if (bits->bits_left <= 24 && bits->size <= 0)
	{
		result = function_38ce6e(bits, &left);
		if (result < 0)
			return result;
	}
	if (count <= bits->bits_left)
		bits->bits_left -= count;
	else
		result = 0x80040004;
	return result;
}

// the rest of a value that began in the last bytes of the data
long __stdcall function_38d23f(s_bit_reader *bits, dword high, dword count, dword *value)
{
	long result;
	dword left;

	bits->bits = 0;
	bits->bits_left = 0;
	while (bits->size > 0)
	{
		bits->bits <<= 8;
		bits->bits |= *bits->data++;
		bits->size--;
		bits->bits_left += 8;
	}
	result = function_38ce6e(bits, &left);
	if (result >= 0 && left != 0)
	{
		while (bits->bits_left < count)
		{
			bits->bits <<= 8;
			bits->bits |= *bits->data++;
			bits->size--;
			bits->bits_left += 8;
		}
	}
	high <<= count;
	high |= (bits->bits >> (bits->bits_left - count)) & data_392830[count];
	bits->bits_left -= count;
	*value = high;
	return result;
}

// reads a value
long __stdcall function_38d2e5(s_bit_reader *bits, dword count, dword *value)
{
	long result;
	byte *data;
	dword left, part, rest, all;

	if (bits->bits_left <= 24 && bits->size <= 0)
	{
		result = function_38ce6e(bits, &left);
		if (result < 0)
			return result;
	}
	if ((dword)(bits->size << 3) < count && bits->bits_left + bits->size * 8 < count)
	{
		*value = 0;
		return 0x80040004;
	}
	if (count <= bits->bits_left)
	{
		bits->bits_left -= count;
		*value = (bits->bits >> bits->bits_left) & data_392830[count];
		return 0;
	}
	part = data_392830[bits->bits_left] & bits->bits;
	rest = count - bits->bits_left;
	if (bits->size >= 4)
	{
		data = bits->data;
		all = READ_DWORD(data);
		bits->bits = all;
		bits->size -= 4;
		bits->data = data + 4;
		bits->bits_left = 32 - rest;
		*value = (all >> (32 - rest)) | (part << rest);
		result = 0;
	}
	else
		result = function_38d23f(bits, part, rest, value);
	return result;
}

#define SAVE_1 \
	{ \
		value = *--window; \
		value = (float)(value * (double)*--spectrum); \
		wide = value; \
		value = (float)wide; \
		sample = round_float(value); \
		if (sample < -65536) \
			sample = -65536; \
		else if (sample > 65535) \
			sample = 65535; \
		*to = (short)sample; \
		to += channels; \
		signs = (signs << 1) | ((sample >> 31) & 1); \
	}

#define SAVE_2 \
	{ \
		wide = -*--window; \
		value = (float)wide; \
		value *= *spectrum++; \
		sample = round_float(value); \
		if (sample < -65536) \
			sample = -65536; \
		else if (sample > 65535) \
			sample = 65535; \
		*to = (short)sample; \
		to += channels; \
		signs = (signs << 1) | ((sample >> 31) & 1); \
	}

#define TIMES_16(x) x x x x x x x x x x x x x x x x

// windows the second half of a block and keeps it: the low 16 bits of each value go to the samples, the signs to the overlap
long __stdcall function_38d3c3(s_codec *codec, s_channel *channel, long unused)
{
	long channels = codec->channel_count;
	long signs = 0;
	dword sign_count = 0;
	long end = codec->field_398;
	long position = channel->position;
	float *spectrum = channel->spectrum_middle;
	const float *window = codec->old_window;
	short *overlap = channel->overlap;
	short *to = channel->samples;
	long n = codec->field_a0 * 3 - position;
	long i, rest, sample;
	float value;
	double wide;

	if (n < 0)
		n = 0;
	rest = n & 15;
	n >>= 4;
	for (i = 0; i < n; i++)
	{
		TIMES_16(SAVE_1)
		position += 16;
		sign_count = 0;
		*overlap++ = (short)signs;
	}
	for (; rest > 0; rest++, position++)
	{
		SAVE_1
		sign_count++;
		if (sign_count >= 16)
		{
			*overlap++ = (short)signs;
			sign_count = 0;
		}
	}
	n = end - position;
	if (n < 0)
		n = 0;
	rest = n & 15;
	n >>= 4;
	for (i = n; i > 0; i--)
	{
		TIMES_16(SAVE_2)
		position++;
		sign_count = 0;
		*overlap++ = (short)signs;
	}
	for (i = rest; i > 0; i--)
	{
		SAVE_2
		sign_count++;
		if (sign_count >= 16)
		{
			*overlap++ = (short)signs;
			sign_count = 0;
		}
		position++;
	}
	channel->position = (short)position;
	return 0;
}
