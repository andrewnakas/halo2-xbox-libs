// Pulses on five tracks, places 0, 5, 10 .., 1, 6, 11 .. and so on: pulse_code_search finds and writes them (the work is done in
// speech_pulse_search.c), pulses_decode makes the code vector from what was read.
// @flags /O1 /Oi
#include "wmav_lib.h"
#include "layout_checks.h"

#define k_tracks 5
#define k_most_places 20                                  // on a track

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

// Finds the 5, 7 or 10 pulses on five tracks that fit the target best and writes their code; with 7 the first two tracks have two pulses.
// `out` gets the code vector, `gain` its gain, never negative. `effort`, 1 to 4, says how many combinations are kept from track to track.
// k_wmav_unexpected for a part that has not 80, 40 or 20 samples; else hands the error of a step on.
// @retail 0x359873
int pulse_code_search(const float *target, const float *filter, short pulse_count, short count, float *out, float *gain, byte *packet, short effort)
{
	short tracks[k_tracks][k_most_places];
	s_found_pulses found;
	short *track_list[k_tracks];
	short track_sizes[k_tracks];
	short kept[k_tracks];
	short codes[k_tracks];
	short pulses[k_tracks];
	short signs[2];
	short positions[2];
	int result = 0;
	short i, j;

	// how many combinations to keep behind each track; the value of the last one is not used
	kept[0] = 3;
	kept[1] = 3;
	kept[2] = 3;
	switch (effort)
	{
	case 1:
		for (i = 0; i < k_tracks; i++)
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
		for (i = 0; i < k_tracks; i++)
			kept[i] = 3;
		break;
	default:
		for (i = 0; i < k_tracks; i++)
			kept[i] = 3;
		break;
	}
	for (i = 0; i < k_tracks; i++)
	{
		track_list[i] = tracks[i];
		track_sizes[i] = count / k_tracks;
		for (j = 0; j < track_sizes[i]; j++)
			tracks[i][j] = i + j * k_tracks;
	}
	// The search. A negative gain turns all signs around; then each track gets its code, the place counted along the track.
	if (pulse_count == 5)
	{
		pulses[0] = pulses[1] = pulses[2] = pulses[3] = pulses[4] = 1;
		result = tracks_search(target, filter, count, out, gain, track_list, track_sizes, k_tracks, pulses, kept, found.positions);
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
		for (i = 0; i < k_tracks; i++)
		{
			positions[0] = (found.positions[i] - i) / k_tracks;
			signs[0] = (short)found.signs[i];
			result = pulse_to_code(positions, signs, track_sizes[i], 1, &codes[i]);
			if (result != 0)
				break;
		}
	}
	else if (pulse_count == 7)
	{
		pulses[0] = pulses[1] = 2;
		pulses[2] = pulses[3] = pulses[4] = 1;
		result = tracks_search(target, filter, count, out, gain, track_list, track_sizes, k_tracks, pulses, kept, found.positions);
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
			positions[0] = (found.positions[i * 2] - i) / k_tracks;
			positions[1] = (found.positions[i * 2 + 1] - i) / k_tracks;
			signs[0] = (short)found.signs[i * 2];
			signs[1] = (short)found.signs[i * 2 + 1];
			result = pulse_to_code(positions, signs, track_sizes[i], 2, &codes[i]);
			if (result != 0)
				break;
		}
		if (result != 0)
			return result;
		for (i = 2; i < k_tracks; i++)
		{
			positions[0] = (found.positions[i + 2] - i) / k_tracks;
			signs[0] = (short)found.signs[i + 2];
			result = pulse_to_code(positions, signs, track_sizes[i], 1, &codes[i]);
			if (result != 0)
				break;
		}
	}
	else if (pulse_count == 10)
	{
		pulses[0] = pulses[1] = pulses[2] = pulses[3] = pulses[4] = 2;
		result = tracks_search(target, filter, count, out, gain, track_list, track_sizes, k_tracks, pulses, kept, found.positions);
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
		for (i = 0; i < k_tracks; i++)
		{
			positions[0] = (found.positions[i * 2] - i) / k_tracks;
			positions[1] = (found.positions[i * 2 + 1] - i) / k_tracks;
			signs[0] = (short)found.signs[i * 2];
			signs[1] = (short)found.signs[i * 2 + 1];
			result = pulse_to_code(positions, signs, track_sizes[i], 2, &codes[i]);
			if (result != 0)
				break;
		}
	}
	if (result != 0)
		return result;
	// Into the packet: with 16, 8 or 4 places on a track one pulse takes 5, 4 or 3 bits, two take 9, 7 or 5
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

// A code vector from the codes of its `pulses` (5 to 10) pulses on five tracks; the first pulses - 5 tracks have two of them.
// @retail 0x351dda
void pulses_decode(word pulses, word count, float *out, const short *codes)
{
	short positions[2];
	short signs[2];
	short i;
	short track_size = count / k_tracks;

	float_clear(out, count);
	for (i = 0; i < pulses - k_tracks; i++)
	{
		pulse_from_code(codes[i], track_size, 2, positions, signs);
		out[i + positions[0] * k_tracks] += signs[0];
		out[i + positions[1] * k_tracks] += signs[1];
	}
	for (i = pulses - k_tracks; i < k_tracks; i++)
	{
		pulse_from_code(codes[i], track_size, 1, positions, signs);
		out[i + positions[0] * k_tracks] += signs[0];
	}
}

// From the code of one or two pulses of a track, see pulse_to_code, to places and signs. `track_size` is the count of places, a power of
// two.
// @retail 0x3522c4
void pulse_from_code(short code, short track_size, short pulses, short *positions, short *signs)
{
	short place_bits = 0;
	short power = 1;
	short first, second, sign;

	while (power < track_size)
	{
		power *= 2;
		place_bits++;
	}
	if (pulses == 2)
	{
		second = code & (track_size - 1);
		positions[1] = second;
		first = (code >> place_bits) & (track_size - 1);
		positions[0] = first;
		sign = code >> (place_bits * 2) == 1 ? 1 : -1;
		if (first < second)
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
		positions[0] = code & (track_size - 1);
		signs[0] = code >> place_bits == 1 ? 1 : -1;
	}
}
