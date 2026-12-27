// The decoder's side of speech_window_search.c: begin with window_decode, at the end.
// @flags /O1 /Oi
#include "wmav_lib.h"

void *memset(void *, int, unsigned int);
#pragma intrinsic(memset)

void short_fill(short *to, short value, short count);
void float_clear(float *values, short count);

// Adds the pulse outside of the windows to the code vector of a half frame and repeats it at the pitch. The places are listed as in
// window_search_extra_pulse; index / 2 is the number in the list, an odd one gives a negative pulse. `next` is where the train goes on in
// the next half frame.
// @retail 0x351b77
void window_add_pulse(short part, short width, float *out, short index, short start, short pitch, short samples, short *next, short no_first_window)
{
	short allowed[80];
	short positions[32];
	short place_count, allowed_in_window, candidate_start, i, j, found_count, tries, place;
	float sign;

	if (start != k_no_epoch)
		while (start + width - 1 < 0)
			start += pitch;
	// how many places, and where to begin
	if (no_first_window == 0 && part == 0)
	{
		place_count = 32;
		allowed_in_window = 0;
		if (start != k_no_epoch)
			candidate_start = start - 16;
		else
			candidate_start = 0;
	}
	else if (no_first_window == 0 && part == 1)
	{
		place_count = 8;
		allowed_in_window = 1;
		if (start != k_no_epoch)
			candidate_start = *next - 4;
		else
			candidate_start = 0;
	}
	else
	{
		place_count = 16;
		allowed_in_window = 0;
		if (start != k_no_epoch)
			candidate_start = start - 8;
		else
			candidate_start = 0;
	}
	// places in the windows are not allowed, but for the case above
	short_fill(allowed, 1, samples);
	if (start != k_no_epoch)
	{
		for (i = 0; i < 10; i++)
		{
			for (j = 0; j < width; j++)
				if (start + j >= 0 && start + j < samples)
					allowed[start + j] = allowed_in_window;
			start += pitch;
		}
	}
	// the list, up to the last place
	memset(positions, 0, sizeof(positions));
	found_count = 0;
	tries = 0;
	while (found_count < place_count && tries < 500)
	{
		tries++;
		place = candidate_start;
		while (place < 0)
			place += pitch;
		if (place >= samples)
		{
			for (i = 0; i < samples && allowed[i] == 0; i++)
				;
			place = i;
		}
		if (place < samples && allowed[place] != 0)
		{
			positions[found_count] = place;
			allowed[place] = 0;
			found_count++;
		}
		candidate_start++;
	}
	place = positions[index / 2];
	sign = index % 2 == 0 ? 1.0f : -1.0f;
	for (; place < samples; place += pitch)
		out[place] += sign;
	*next = place - samples;
}

// Two pulses anywhere, for a half frame without a window, the reverse of two_pulse_code: bit 9 turns both around, the other bits count
// through the pairs. As in the original it starts again at distance 2 if the pairs run out.
// @retail 0x351d1b
void window_two_pulses(short code, short size, float *out)
{
	short first, second, distance, sign, number, n;

	float_clear(out, size);
	sign = code & 0x200 ? -1 : 1;
	number = code & 0x1ff;
	first = 0;
	second = 1;
	distance = 1;
	for (n = 0; n < number;)
	{
		n++;
		if (n % 2 == 0)
		{
			first++;
			second++;
			if (second >= size)
			{
				first = 0;
				distance += 2;
				second = distance;
				if (second >= size)
				{
					first = 0;
					distance = 2;
					second = 2;
				}
			}
		}
	}
	out[first] = sign;
	out[second] = (short)((number % 2 ? -1 : 1) * sign);
}

// The code vector of a half frame: three pulses in a window of 24 places or four in one of 16, or two anywhere if there is no window, and
// one more outside; all but the two are repeated at the pitch. `codes` holds the two numbers of the packet. The lowest bits belong to the
// last pulse.
// @retail 0x351f1b
void window_decode(short part, short has_window, short width, float *out, const short *codes, int has_extra, short start, short size, short pitch,
	short *next, short no_first_window)
{
	short i, place, code, sign_bit;
	float sign;

	float_clear(out, size);
	if (has_window != 0)
	{
		code = codes[0];
		if (width == 24)
		{
			for (i = 0; i < 3; i++)
			{
				place = (code & 7) * 3 - i + start + 2;
				code >>= 3;
				sign_bit = code & 1;
				code >>= 1;
				sign = sign_bit == 1 ? -1.0f : 1.0f;
				for (; place < size; place += pitch)
					if (place >= 0)
						out[place] = sign;
			}
		}
		else
		{
			for (i = 0; i < 4; i++)
			{
				place = (code & 3) * 4 - i + start + 3;
				code >>= 2;
				sign_bit = code & 1;
				code >>= 1;
				sign = sign_bit == 1 ? -1.0f : 1.0f;
				for (; place < size; place += pitch)
					if (place >= 0)
						out[place] = sign;
			}
		}
	}
	else
		window_two_pulses(codes[0], size, out);
	if (has_extra)
		window_add_pulse(part, width, out, codes[1], start, pitch, size, next, no_first_window);
}
