// Pulses on five tracks, places 0, 5, 10 .., 1, 6, 11 .. and so on: pulse_code_search finds and writes them (the work is done in
// speech_pulse_search.c), pulses_decode makes the code vector from what was read.
// @flags /O1 /Oi
#include "wmav_lib.h"
#include "layout_checks.h"

typedef struct                  // 0xb90 bytes: twenty times the s_pulses of tracks_search, of which the first one holds the result
{
	short positions[20];         // 0x0
	short count;                 // 0x28
	int signs[729];              // 0x2c
} s_found_pulses;
CHECK_SIZE(s_found_pulses, 0xb90);

void float_clear(float *values, short count);
void pulse_from_code(short code, short tracks, short pulses, short *positions, short *signs);
int tracks_search(const float *target, const float *impulse, short count, float *code, float *gain, short **tracks, short *track_counts,
	short number, short *pulse_counts, short *keep_counts, short *candidates);
int pulse_to_code(short *positions, short *signs, short step, int count, short *index);
void packet_put_numbers(byte *packet, const void *values, int low, int high, short count);

// Finds the 5, 7 or 10 pulses on five tracks that fit the target best and writes their code. k_wmav_unexpected for a part that
// has not 80, 40 or 20 samples; else hands the error of a step on.
// @retail 0x359873
int pulse_code_search(const float *target, const float *filter, short pulse_count, short count, float *out, float *gain, byte *packet, short effort)
{
	short tracks[5][20];
	s_found_pulses found;
	short *track_list[5];
	short sizes[5];
	short kept[5];
	short codes[5];
	short pulses[5];
	short signs[2];
	short positions[2];
	int result = 0;
	short i, k;

	kept[0] = 3;
	kept[1] = 3;
	kept[2] = 3;
	switch (effort)
	{
	case 1:
		for (i = 0; i < 5; i++)
			kept[i] = 1;
		break;
	case 2:
		for (i = 0; i < 3; i++)
			kept[i] = 2;
		kept[3] = kept[4] = 1;
		break;
	case 3:
		for (i = 0; i < 3; i++)
			kept[i] = 3;
		kept[3] = kept[4] = 2;
		break;
	case 4:
		for (i = 0; i < 5; i++)
			kept[i] = 3;
		break;
	default:
		for (i = 0; i < 5; i++)
			kept[i] = 3;
		break;
	}
	for (i = 0; i < 5; i++)
	{
		track_list[i] = tracks[i];
		sizes[i] = count / 5;
		for (k = 0; k < sizes[i]; k++)
			tracks[i][k] = i + k * 5;
	}
	if (pulse_count == 5)
	{
		pulses[0] = pulses[1] = pulses[2] = pulses[3] = pulses[4] = 1;
		result = tracks_search(target, filter, count, out, gain, track_list, sizes, 5, pulses, kept, found.positions);
		if (result != 0)
			return result;
		if (*gain < 0.0f)
		{
			for (i = 0; i < found.count; i++)
				found.signs[i] = -found.signs[i];
			for (i = 0; i < count; i++)
				out[i] *= -1.0f;
			*gain = -*gain;
		}
		for (i = 0; i < 5; i++)
		{
			positions[0] = (found.positions[i] - i) / 5;
			signs[0] = (short)found.signs[i];
			result = pulse_to_code(positions, signs, sizes[i], 1, &codes[i]);
			if (result != 0)
				break;
		}
	}
	else if (pulse_count == 7)
	{
		pulses[0] = pulses[1] = 2;
		pulses[2] = pulses[3] = pulses[4] = 1;
		result = tracks_search(target, filter, count, out, gain, track_list, sizes, 5, pulses, kept, found.positions);
		if (result != 0)
			return result;
		if (*gain < 0.0f)
		{
			for (i = 0; i < found.count; i++)
				found.signs[i] = -found.signs[i];
			for (i = 0; i < count; i++)
				out[i] *= -1.0f;
			*gain = -*gain;
		}
		for (i = 0; i < 2; i++)
		{
			positions[0] = (found.positions[i * 2] - i) / 5;
			positions[1] = (found.positions[i * 2 + 1] - i) / 5;
			signs[0] = (short)found.signs[i * 2];
			signs[1] = (short)found.signs[i * 2 + 1];
			result = pulse_to_code(positions, signs, sizes[i], 2, &codes[i]);
			if (result != 0)
				break;
		}
		if (result != 0)
			return result;
		for (i = 2; i < 5; i++)
		{
			positions[0] = (found.positions[i + 2] - i) / 5;
			signs[0] = (short)found.signs[i + 2];
			result = pulse_to_code(positions, signs, sizes[i], 1, &codes[i]);
			if (result != 0)
				break;
		}
	}
	else if (pulse_count == 10)
	{
		pulses[0] = pulses[1] = pulses[2] = pulses[3] = pulses[4] = 2;
		result = tracks_search(target, filter, count, out, gain, track_list, sizes, 5, pulses, kept, found.positions);
		if (result != 0)
			return result;
		if (*gain < 0.0f)
		{
			for (i = 0; i < found.count; i++)
				found.signs[i] = -found.signs[i];
			for (i = 0; i < count; i++)
				out[i] *= -1.0f;
			*gain = -*gain;
		}
		for (i = 0; i < 5; i++)
		{
			positions[0] = (found.positions[i * 2] - i) / 5;
			positions[1] = (found.positions[i * 2 + 1] - i) / 5;
			signs[0] = (short)found.signs[i * 2];
			signs[1] = (short)found.signs[i * 2 + 1];
			result = pulse_to_code(positions, signs, sizes[i], 2, &codes[i]);
			if (result != 0)
				break;
		}
	}
	if (result != 0)
		return result;
	if (count == 80)
	{
		if (pulse_count == 5)
			packet_put_numbers(packet, codes, 0, 0x1f, 5);
		if (pulse_count == 7)
		{
			packet_put_numbers(packet, codes, 0, 0x1ff, 2);
			packet_put_numbers(packet, &codes[2], 0, 0x1f, 3);
		}
		else if (pulse_count == 10)
			packet_put_numbers(packet, codes, 0, 0x1ff, 5);
	}
	else if (count == 40)
	{
		if (pulse_count == 5)
			packet_put_numbers(packet, codes, 0, 0xf, 5);
		else if (pulse_count == 7)
		{
			packet_put_numbers(packet, codes, 0, 0x7f, 2);
			packet_put_numbers(packet, &codes[2], 0, 0xf, 3);
		}
		else if (pulse_count == 10)
			packet_put_numbers(packet, codes, 0, 0x7f, 5);
	}
	else if (count == 20)
	{
		if (pulse_count == 5)
			packet_put_numbers(packet, codes, 0, 7, 5);
		if (pulse_count == 7)
		{
			packet_put_numbers(packet, codes, 0, 0x1f, 2);
			packet_put_numbers(packet, &codes[2], 0, 7, 3);
		}
		else if (pulse_count == 10)
			packet_put_numbers(packet, codes, 0, 0x1f, 5);
	}
	else
		return k_wmav_unexpected;
	return 0;
}

// A code vector from places and signs of pulses.
// @retail 0x351dda
void pulses_decode(word pulses, word count, float *out, const short *codes)
{
	short positions[2];
	short signs[2];
	short i;
	short tracks = count / 5;

	float_clear(out, count);
	for (i = 0; i < pulses - 5; i++)
	{
		pulse_from_code(codes[i], tracks, 2, positions, signs);
		out[i + positions[0] * 5] += signs[0];
		out[i + positions[1] * 5] += signs[1];
	}
	for (i = pulses - 5; i < 5; i++)
	{
		pulse_from_code(codes[i], tracks, 1, positions, signs);
		out[i + positions[0] * 5] += signs[0];
	}
}

// From the code of one or two pulses to places and signs.
// @retail 0x3522c4
void pulse_from_code(short code, short tracks, short pulses, short *positions, short *signs)
{
	short bits = 0;
	short n = 1;
	short a, b, sign;

	while (n < tracks)
	{
		n *= 2;
		bits++;
	}
	if (pulses == 2)
	{
		b = code & (tracks - 1);
		positions[1] = b;
		a = (code >> bits) & (tracks - 1);
		positions[0] = a;
		sign = code >> (bits * 2) == 1 ? 1 : -1;
		if (a < b)
		{
			signs[0] = sign;
			signs[1] = -sign;
		}
		else
		{
			signs[0] = sign;
			signs[1] = sign;
		}
	}
	else
	{
		positions[0] = code & (tracks - 1);
		signs[0] = code >> bits == 1 ? 1 : -1;
	}
}
