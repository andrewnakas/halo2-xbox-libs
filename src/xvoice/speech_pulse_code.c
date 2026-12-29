// Pulses on five tracks: places 0, 5, 10 and so on are the first track, 1, 6, 11 and so on the second. pulse_code_search
// finds the pulses and writes them (speech_pulse_search.c does the search), pulses_decode makes the code vector from what was
// read.
// @flags /O1 /Oi
#include "wmav_lib.h"
#include "layout_checks.h"

#define k_tracks 5
#define k_most_places 20                                  // on a track

// The search for pulse_code_search, whose locals it uses. A negative gain turns all signs around.
#define SEARCH_TRACKS \
	result = tracks_search(target, impulse, count, out, gain, track_list, track_sizes, k_tracks, pulses, kept, found); \
	if (result != 0) \
		return result; \
	if (*gain < 0.0f) \
	{ \
		for (i = 0; i < found[0].count; i++) \
			found[0].signs[i] = -found[0].signs[i]; \
		for (i = 0; i < count; i++) \
			out[i] *= -1.0f; \
		*gain = -*gain; \
	}

void float_clear(float *values, short count);
void pulse_from_code(short code, short track_size, short pulses, short *positions, short *signs);
int tracks_search(const float *target, const float *impulse, short count, float *code, float *gain, short **tracks, short *track_counts,
	short number, short *pulse_counts, short *keep_counts, s_pulses *candidates);
int pulse_to_code(short *positions, short *signs, short track_size, int count, short *index);
void packet_put_numbers(byte *packet, const void *values, int low, int high, short count);

// Finds the 5, 7 or 10 pulses on five tracks that meet the target best and writes their codes; with 7 the first two tracks
// have two pulses each. `out` gets the code vector and `gain` its gain, never negative. `effort`, 1 to 4, tells how many
// combinations are kept from track to track.
// k_wmav_unexpected for a part that does not have 80, 40 or 20 samples; an error of the search comes first.
// @retail 0x359873
int pulse_code_search(const float *target, const float *impulse, short pulse_count, short count, float *out, float *gain, byte *packet, short effort)
{
	short tracks[k_tracks][k_most_places];
	s_pulses found[k_most_pulses];                  // the first one gets the result
	short *track_list[k_tracks];
	short track_sizes[k_tracks];
	short kept[k_tracks];
	short codes[k_tracks];
	short pulses[k_tracks];
	short signs[2];
	short positions[2];
	int result = 0;
	short i, j;

	// How many combinations to keep from each track; the value of the last one is not used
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
	// The search; then each track gets its code, the place counted along the track
	if (pulse_count == 5)
	{
		pulses[0] = pulses[1] = pulses[2] = pulses[3] = pulses[4] = 1;
		SEARCH_TRACKS
		for (i = 0; i < k_tracks; i++)
		{
			positions[0] = (found[0].positions[i] - i) / k_tracks;
			signs[0] = (short)found[0].signs[i];
			result = pulse_to_code(positions, signs, track_sizes[i], 1, &codes[i]);
			if (result != 0)
				break;
		}
	}
	else if (pulse_count == 7)
	{
		pulses[0] = pulses[1] = 2;
		pulses[2] = pulses[3] = pulses[4] = 1;
		SEARCH_TRACKS
		for (i = 0; i < 2; i++)
		{
			positions[0] = (found[0].positions[i * 2] - i) / k_tracks;
			positions[1] = (found[0].positions[i * 2 + 1] - i) / k_tracks;
			signs[0] = (short)found[0].signs[i * 2];
			signs[1] = (short)found[0].signs[i * 2 + 1];
			result = pulse_to_code(positions, signs, track_sizes[i], 2, &codes[i]);
			if (result != 0)
				break;
		}
		if (result != 0)
			return result;
		for (i = 2; i < k_tracks; i++)
		{
			positions[0] = (found[0].positions[i + 2] - i) / k_tracks;
			signs[0] = (short)found[0].signs[i + 2];
			result = pulse_to_code(positions, signs, track_sizes[i], 1, &codes[i]);
			if (result != 0)
				break;
		}
	}
	else if (pulse_count == 10)
	{
		pulses[0] = pulses[1] = pulses[2] = pulses[3] = pulses[4] = 2;
		SEARCH_TRACKS
		for (i = 0; i < k_tracks; i++)
		{
			positions[0] = (found[0].positions[i * 2] - i) / k_tracks;
			positions[1] = (found[0].positions[i * 2 + 1] - i) / k_tracks;
			signs[0] = (short)found[0].signs[i * 2];
			signs[1] = (short)found[0].signs[i * 2 + 1];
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

// Makes a code vector from the codes of its `pulses` (5 to 10) pulses on five tracks; the first pulses - 5 tracks have two of
// them.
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

// Turns the code of one or two pulses of a track into places and signs, the reverse of pulse_to_code. `track_size` is the
// count of places on the track, a power of two.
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
