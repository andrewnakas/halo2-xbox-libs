// The decoder's side of speech_window_search.c: begin with window_decode, at the end.
// @flags /O1 /Oi
#include "wmav_lib.h"

void *memset(void *, int, unsigned int);
#pragma intrinsic(memset)

void short_fill(short *to, short value, short count);
void float_clear(float *values, short count);

// Adds the pulse outside of the windows to the code vector of a half frame and repeats it at the pitch.
// @retail 0x351b77
void window_add_pulse(short part, short width, float *out, short index, short start, short pitch, short samples, short *next, short no_first_window)
{
	short used[80];
	short positions[32];
	short count, value, first, i, j, k, tries, at;
	float sign;

	if (start != k_no_epoch)
		while (start + width - 1 < 0)
			start += pitch;
	if (no_first_window == 0 && part == 0)
	{
		count = 32;
		value = 0;
		if (start != k_no_epoch)
			first = start - 16;
		else
			first = 0;
	}
	else if (no_first_window == 0 && part == 1)
	{
		count = 8;
		value = 1;
		if (start != k_no_epoch)
			first = *next - 4;
		else
			first = 0;
	}
	else
	{
		count = 16;
		value = 0;
		if (start != k_no_epoch)
			first = start - 8;
		else
			first = 0;
	}
	short_fill(used, 1, samples);
	if (start != k_no_epoch)
	{
		for (i = 0; i < 10; i++)
		{
			for (j = 0; j < width; j++)
				if (start + j >= 0 && start + j < samples)
					used[start + j] = value;
			start += pitch;
		}
	}
	memset(positions, 0, sizeof(positions));
	k = 0;
	tries = 0;
	while (k < count && tries < 500)
	{
		tries++;
		at = first;
		while (at < 0)
			at += pitch;
		if (at >= samples)
		{
			for (i = 0; i < samples && used[i] == 0; i++)
				;
			at = i;
		}
		if (at < samples && used[at] != 0)
		{
			positions[k] = at;
			used[at] = 0;
			k++;
		}
		first++;
	}
	at = positions[index / 2];
	sign = index % 2 == 0 ? 1.0f : -1.0f;
	for (; at < samples; at += pitch)
		out[at] += sign;
	*next = at - samples;
}

// Two pulses anywhere, for a half frame without a window: the code counts through all pairs.
// @retail 0x351d1b
void window_two_pulses(short code, short size, float *out)
{
	short a, b, step, sign, count, n;

	float_clear(out, size);
	sign = code & 0x200 ? -1 : 1;
	count = code & 0x1ff;
	a = 0;
	b = 1;
	step = 1;
	for (n = 0; n < count;)
	{
		n++;
		if (n % 2 == 0)
		{
			a++;
			b++;
			if (b >= size)
			{
				a = 0;
				step += 2;
				b = step;
				if (b >= size)
				{
					a = 0;
					step = 2;
					b = 2;
				}
			}
		}
	}
	out[a] = sign;
	out[b] = (short)((count % 2 ? -1 : 1) * sign);
}

// The code vector of a half frame: three or four pulses in the windows, or two anywhere if there is no window, and one more
// outside; all of them repeated at the pitch.
// @retail 0x351f1b
void window_decode(short part, short has_window, short width, float *out, const short *codes, int has_extra, short start, short size, short pitch,
	short *next, short no_first_window)
{
	short i, at, code, sign_bit;
	float sign;

	float_clear(out, size);
	if (has_window != 0)
	{
		code = codes[0];
		if (width == 24)
		{
			for (i = 0; i < 3; i++)
			{
				at = (code & 7) * 3 - i + start + 2;
				code >>= 3;
				sign_bit = code & 1;
				code >>= 1;
				sign = sign_bit == 1 ? -1.0f : 1.0f;
				for (; at < size; at += pitch)
					if (at >= 0)
						out[at] = sign;
			}
		}
		else
		{
			for (i = 0; i < 4; i++)
			{
				at = (code & 3) * 4 - i + start + 3;
				code >>= 2;
				sign_bit = code & 1;
				code >>= 1;
				sign = sign_bit == 1 ? -1.0f : 1.0f;
				for (; at < size; at += pitch)
					if (at >= 0)
						out[at] = sign;
			}
		}
	}
	else
		window_two_pulses(codes[0], size, out);
	if (has_extra)
		window_add_pulse(part, width, out, codes[1], start, pitch, size, next, no_first_window);
}
