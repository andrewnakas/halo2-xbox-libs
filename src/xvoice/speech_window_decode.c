// Makes the code vector of a half frame in the mode with windows from its two numbers in the packet: begin with
// window_decode, at the end. The first number stands for the pulses in the windows, or for two single pulses in a half without
// a window, the second for one extra pulse. The encoder chooses them in speech_window_search.c, whose head explains epoch, window and train.
// @flags /O1 /Oi
#include "wmav_functions.h"

void *memset(void *, int, unsigned int);
#pragma intrinsic(memset)

// Adds the extra pulse to the code vector of a half frame and repeats it at the pitch. index / 2 is the number of its place in the list of
// LIST_EXTRA_PLACES, an odd index means a negative pulse. `next` gets the place where the train goes on, counted from the start of the next
// half frame. If both halves have a window, the second one also reads it, to find its list.
// @retail 0x351b77
void window_add_pulse(short part, short width, float *out, short index, short start, short pitch, short samples, short *next, short no_first_window)
{
	short allowed[k_half_frame];
	short positions[k_most_extra_places];
	short place_count, allowed_in_window, candidate_start, i, j, found_count, tries, place;
	float sign;

	if (start != k_no_epoch)
		while (start + width - 1 < 0)
			start += pitch;
	// The place with that number
	LIST_EXTRA_PLACES(no_first_window, width, samples)
	place = positions[index / 2];
	sign = index % 2 == 0 ? 1.0f : -1.0f;
	for (; place < samples; place += pitch)
		out[place] += sign;
	*next = place - samples;
}

// Makes the code vector of a half frame without a window: two pulses an odd distance apart, as two_pulse_code numbers them in the encoder. Bit
// 9 of the code turns both around, the lower ones count through the pairs: distance 1 first, every place, then distance 3, 5 and
// so on, each pair with equal and then with opposite signs. As in the original the count through the pairs would go on at
// distance 2 when the odd distances run out, but no code gets that far: in a half frame of 80 samples the 512 codes end at
// distance 7.
// @retail 0x351d1b
void window_two_pulses(short code, short size, float *out)
{
	short first, second, distance, sign, number, n;

	float_clear(out, size);                 // window_decode has done that already
	sign = code & k_sign_of_2_pulses ? -1 : 1;
	number = code & (k_pair_codes - 1);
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

// Puts the `pulses` pulses of a window and their repetitions into the vector, the last pulse first. The code has for each of them the sign
// above its place, a number of `place_width` bits; the places of a pulse are `pulses` samples apart.
#define PUT_PULSES(pulses, place_width) \
	for (i = 0; i < pulses; i++) \
	{ \
		place = (code & ((1 << place_width) - 1)) * pulses - i + start + (pulses - 1); \
		code >>= place_width; \
		sign_bit = code & 1; \
		code >>= 1; \
		sign = sign_bit == 1 ? -1.0f : 1.0f; \
		for (; place < size; place += pitch) \
			if (place >= 0) \
				out[place] = sign; \
	}

// Makes the code vector of a half frame from the two numbers of the packet, `codes`. A window gets three pulses if it is wide
// (24 places) and four if it is narrow (16), all repeated at the pitch; a half without a window gets two single pulses. With
// `has_extra`, which the decoder always sets, one more train is added. `start` is the first place of the first window and may lie before the half
// frame.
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
		if (width == k_wide_window)
		{
			PUT_PULSES(k_wide_pulses, k_wide_place_bits)
		}
		else
		{
			PUT_PULSES(k_narrow_pulses, k_narrow_place_bits)
		}
	}
	else
		window_two_pulses(codes[0], size, out);
	if (has_extra)
		window_add_pulse(part, width, out, codes[1], start, pitch, size, next, no_first_window);
}
