// The encoder's search for pulses in windows around the epochs: begin with search_write_windows and window_code_search, at the end.
// @flags /O1 /Oi
#include "wmav_lib.h"

double sqrt(double);
void *memset(void *, int, unsigned int);
int printf(const char *, ...);

#define k_none ((short)k_no_epoch)
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

float speech_dot_product(const float *a, const float *b, short count);
float float_dot_product(const float *a, const float *b, short count);
void float_clear(float *values, short count);
void float_copy(const float *from, float *to, short count);
void float_add(const float *a, const float *b, float *out, short count);
void float_sub(const float *a, const float *b, float *out, short count);
void float_fill(float *to, float value, short count);
void short_fill(short *to, short value, short count);
float float_magnitude(float value);
void packet_put_numbers(byte *packet, const void *values, int low, int high, short count);
void float_mul(const float *a, float factor, float *out, short count);
void short_copy(const short *from, short *to, short count);

extern const short g_epochs[0x5e];      // where the first window may lie

// Copies values.
static __forceinline void copy(const float *from, float *to, short count)
{
	short i;

	for (i = count; i; i--)
		*to++ = *from++;
}

// Adds a vector to another one.
static __forceinline void accumulate(const float *from, float *to, short count)
{
	short i;

	for (i = count; i; i--)
	{
		*to = *from + *to;
		to++;
		from++;
	}
}

// Correlates with a filter: out[i] = sum of in[i + k] * filter[k]
static __forceinline void correlate_all(const float *in, const float *filter, float *out, short count)
{
	short left = count;
	const float *a, *b;
	word n;

	while (left--)
	{
		*out = 0.0f;
		a = &in[count - left - 1];
		b = filter;
		for (n = left + 1; n; n--)
			*out += *a++ * *b++;
		out++;
	}
}

// Tries one more pulse outside of the windows with each of the best four code vectors and keeps the best pair.
// @retail 0x358fea
void window_search_extra_pulse(const float *target, const float *response, short count, float *codes, short *index, float *gain, short pitch,
	const float *pitch_code, float energy, short part, const short *counts, short start, short window, const float *pitch_filtered,
	const float *target_filtered, float cross, short no_pitch, short *last, short *mode)
{
	float with_noise[80];
	float with_target[80];
	float with_pitch[80];
	float sum[80];
	float train[80];
	short allowed[80];
	short positions[32];
	float twice = 0.0f;
	float best_sign = 1.0f;
	short at = 0;
	short best_at = 0;
	short best_number = 0;
	short best_code = 0;
	float best, sum_target, sum_pitch, sum_energy, sign, first, second, total, pitch_gain, b, rest, determinant, value, inverse;
	short size, mark, found, tries, i, k, n, from;
	float cross_sum;
	const float *p, *q;
	word left;

	if (start != k_none)
	{
		while (start + window - 1 < 0)
			start += pitch;
	}
	if (counts[0] == 0)
		*mode = 1;
	else
		*mode = 0;
	if (*mode == 0 && part == 0)
	{
		size = 32;
		mark = 0;
		if (start != k_none)
			at = start - 16;
		else
			at = 0;
	}
	else if (*mode == 0 && part == 1)
	{
		size = 8;
		mark = 1;
		if (start != k_none)
			at = *last - 4;
		else
			at = 0;
	}
	else
	{
		size = 16;
		mark = 0;
		if (start != k_none)
			at = start - 8;
		else
			at = 0;
	}
	short_fill(allowed, 1, count);
	if (start != k_none)
	{
		for (k = 0; k < 10; k++)
		{
			for (i = 0; i < window; i++)
			{
				if (start + i >= 0 && start + i < count)
					allowed[start + i] = mark;
			}
			start += pitch;
		}
	}
	memset(positions, 0, sizeof(positions));
	tries = found = 0;
	while (found < size && tries < 500)
	{
		tries++;
		from = at;
		while (from < 0)
			from += pitch;
		if (from >= count)
		{
			for (i = 0; i < count; i++)
			{
				if (allowed[i] != 0)
					break;
			}
			from = i;
		}
		if (from < count && allowed[from] != 0)
		{
			positions[found] = from;
			allowed[from] = 0;
			found++;
		}
		at++;
	}
	size = size < found ? size : found;
	best = -3.402823466e+38f;
	float_clear(train, count);
	for (i = 0; i < count; i += pitch)
		float_add(&train[i], response, &train[i], count - i);
	for (k = 0; k < size; k++)
	{
		from = positions[k];
		with_target[from] = speech_dot_product(&target[from], train, count - from);
		with_pitch[from] = speech_dot_product(&pitch_code[from], train, count - from);
		with_noise[from] = speech_dot_product(train, train, count - from);
	}
	for (k = 0; k < 4; k++)
	{
		float_clear(sum, count);
		sum_pitch = 0.0f;
		sum_target = 0.0f;
		for (from = 0; from < count; from++)
		{
			if (codes[k * 80 + from] == 1.0f)
			{
				float_add(&sum[from], response, &sum[from], count - from);
				sum_target += target_filtered[from];
				sum_pitch += pitch_filtered[from];
			}
			else if (codes[k * 80 + from] == -1.0f)
			{
				float_sub(&sum[from], response, &sum[from], count - from);
				sum_target -= target_filtered[from];
				sum_pitch -= pitch_filtered[from];
			}
		}
		sum_energy = speech_dot_product(sum, sum, count);
		sign = 1.0f;
		for (n = 0; n < size * 2; n++)
		{
			from = positions[n >> 1];
			if (sign > 0.0f)
			{
				cross_sum = 0.0f;
				first = sum_target + with_target[from];
				second = sum_pitch + with_pitch[from];
				q = train;
				p = &sum[from];
				for (left = count - from; left; left--)
					cross_sum += *p++ * *q++;
				twice = cross_sum * 2.0f;
				total = sum_energy + with_noise[from] + twice;
			}
			else
			{
				first = sum_target - with_target[from];
				second = sum_pitch - with_pitch[from];
				total = sum_energy + with_noise[from] - twice;
			}
			if (total == 0.0f)
			{
				printf("div by zero!");          // as in the original
				total = 1.0f;
			}
			// The best gain of the pitch part beside this code vector, limited to 0..1.36, then how much of the target both together meet
			determinant = energy * total - second * second;
			b = cross * total - second * first;
			float_magnitude(determinant);
			if (float_magnitude(determinant) > 1e-32f)
				pitch_gain = b / determinant;
			else
			{
				pitch_gain = 0.0f;
				b = 0.0f;
			}
			if (pitch_gain < 0.0f || no_pitch != 0)
			{
				inverse = 1.0f / total;
				value = (first * first) * inverse;
				pitch_gain = 0.0f;
			}
			else if (pitch_gain > 1.36f)
			{
				rest = first - second * 1.36f;
				inverse = 1.0f / total;
				value = (rest * rest) * inverse;
				pitch_gain = 1.36f;
			}
			else
			{
				inverse = 1.0f / total;
				value = (pitch_gain * b) * inverse + first * first;
			}
			if (value > best)
			{
				best = value;
				*gain = (first - pitch_gain * second) * inverse;
				best_at = from;
				best_number = n;
				best_sign = sign;
				best_code = k;
			}
			sign = -sign;
		}
	}
	index[0] = index[best_code * 4];
	index[1] = best_number;
	float_copy(&codes[best_code * 80], codes, count);
	for (from = best_at; from < count; from += pitch)
		codes[from] += best_sign;
	*last = from - count;
}

// The code vector of three pulses in windows, repeated at the pitch.
// @retail 0x35959d
void window_code_3_pulses(float *out, short *coded, const short *signs, short code, short count, const short *positions, short pitch)
{
	short i;
	short bits, at, sign;

	*coded = 0;
	for (i = 0; i < 3; i++)
	{
		bits = code & 7;
		sign = signs[(short)(bits * 2 + i + bits)];
		at = positions[(short)(bits * 2 + i + bits)];
		if (at >= 0)
		{
			for (; at < count; at += pitch)
				out[at] = sign;
		}
		code >>= 3;
		*coded = (short)((*coded << 4) | bits);
		if (sign < 0)
			*coded |= 8;
	}
}

// The code vector of four pulses in windows, repeated at the pitch.
// @retail 0x359629
void window_code_4_pulses(float *out, short *coded, const short *signs, short code, short count, const short *positions, short pitch)
{
	short i;
	short bits, at, sign;

	*coded = 0;
	for (i = 0; i < 4; i++)
	{
		bits = code & 3;
		at = bits * 4 + i;
		sign = signs[at];
		at = positions[at];
		if (at >= 0)
		{
			for (; at < count; at += pitch)
				out[at] = sign;
		}
		code >>= 2;
		*coded = (short)((*coded << 3) | bits);
		if (sign < 0)
			*coded |= 4;
	}
}

// The code vector of two pulses at fixed places.
// @retail 0x3596b3
void two_pulse_code(float *out, short code, short count)
{
	short limit, distance, first;
	short at[2], sign[2];

	if (code < 0)
		code = 0;
	sign[0] = 1;
	sign[1] = code % 2 == 0 ? 1 : -1;
	first = code / 2;
	distance = 1;
	for (limit = count - 1; first >= limit; limit -= 2)
	{
		first -= limit;
		distance += 2;
	}
	at[0] = first;
	at[1] = distance + first;
	float_clear(out, count);
	out[at[0]] = sign[0];
	out[at[1]] = sign[1];
}

// The sign of a pulse at each place, from the signal and from its correlation with the filter.
// @retail 0x359721
void pulse_guess_signs(short *signs, const float *signal, const float *correlation, short count)
{
	float energy = float_dot_product(signal, signal, count);
	float level = float_dot_product(correlation, correlation, count);
	short i;

	if (level * 0.00390625f > energy)
		level = 16.0f;
	else
		level = (float)sqrt(level / energy);
	for (i = 0; i < count; i++)
		signs[i] = level * signal[i] + correlation[i] * 2.0f >= 0.0f ? 1 : -1;
}

// The entry of the table of epochs that comes nearest.
// It must stand in front of search_write_windows, else the compiler makes other code of that.
// @retail 0x3597a8
void epoch_quantize(short *epoch, short *index)
{
	short difference;
	short i;
	int distance;
	int best;

	*index = 0;
	best = 100;
	for (i = 0; i < 0x5e; i++)
	{
		difference = *epoch - g_epochs[i];
		distance = (short)(difference * difference);
		if (distance < best)
		{
			best = distance;
			*index = i;
		}
	}
	*epoch = g_epochs[*index];
}

// Finds the four best sets of three or four pulses in the windows, each with the best gain of the pitch part.
// @retail 0x359e04
void window_search(const float *target, const float *signal, const float *filtered, const float *filter, short count, float *codes, short *index,
	float *gains, short start, short places, const float *pitch_code, float energy, float cross, short pitch, short wrap_around, short no_pitch)
{
	float products[24 * 24];
	float correlation[80];
	float response[80];
	short picks[4];
	float best[4];
	short best_codes[4];
	short positions[24];
	short signs[24];
	float rest, first, second, total, pitch_gain, b, value, inverse, determinant;
	short mask, shift, tracks, code_count, bits, at, i, k, difference, left;
	const short *sign;
	float *to, *pitch_to;
	short code = 0;

	copy(filter, response, count);
	for (k = 1; k * pitch < count; k++)
		accumulate(filter, &response[(short)(k * pitch)], count - k * pitch);
	for (i = 0; i < places; i++)
	{
		at = start + i;
		if (wrap_around != 0)
		{
			while (at >= pitch)
				at -= pitch;
		}
		while (at < 0)
			at += pitch;
		if (at >= count)
			at = -1;
		positions[i] = at;
	}
	correlate_all(filtered, filter, correlation, count);
	{
		short all_signs[80];

		pulse_guess_signs(all_signs, signal, correlation, count);
		for (i = 0; i < places; i++)
		{
			if (positions[i] >= 0)
				signs[i] = all_signs[positions[i]];
			else
				signs[i] = 1;
		}
	}
	{
		float with_target[24];
		float with_pitch[24];

		if (places == 24)
		{
			mask = 7;
			tracks = 3;
			shift = 3;
			code_count = 512;
		}
		else
		{
			mask = 3;
			tracks = 4;
			shift = 2;
			code_count = 256;
		}
		sign = signs;
		to = with_target;
		pitch_to = with_pitch;
		for (i = 0; i < places; i++)
		{
			at = positions[i];
			if (at >= 0)
			{
				const float *from = response;
				const float *with = &target[at];
				const float *pitch_with = &pitch_code[at];
				word n;

				first = second = 0.0f;
				for (n = count - at; n; n--)
				{
					first += *with++ * *from;
					second += *pitch_with++ * *from++;
				}
				if (*sign++ < 0)
				{
					*to++ = -first;
					*pitch_to++ = -second;
				}
				else
				{
					*to++ = first;
					*pitch_to++ = second;
				}
			}
			else
			{
				*to++ = 0.0f;
				*pitch_to++ = 0.0f;
			}
		}
		for (i = 0; i < 24; i++)
		{
			for (k = 0; k < 24; k++)
				products[k * 24 + i] = 0.0f;
		}
		for (i = 0; i < places; i++)
		{
			for (k = 0; k <= i; k++)
			{
				at = positions[i];
				if (at >= 0 && positions[k] >= 0)
				{
					difference = at - positions[k];
					difference = difference < 0 ? -difference : difference;
					left = count - at < count - positions[k] ? count - at : count - positions[k];
					products[k * places + i] = speech_dot_product(response, &response[difference], left);
					if (signs[i] != signs[k])
						products[k * places + i] = -products[k * places + i];
				}
				else
					products[k * places + i] = 0.0f;
			}
		}
		for (i = 0; i < places; i++)
		{
			products[i * places + i] *= 0.5f;
			if (products[i * places + i] < 1e-06f)
				products[i * places + i] = 1e-06f;
		}
		for (i = 0; i < places; i++)
		{
			for (k = i + 1; k < places; k++)
				products[k * places + i] = products[i * places + k];
		}
		float_fill(best, -3.402823466e+38f, 4);
		for (; code < code_count; code++)
		{
			first = 0.0f;
			second = 0.0f;
			total = 0.0f;
			bits = code;
			for (i = 0; i < tracks; i++)
			{
				picks[i] = (bits & mask) * tracks + i;
				first += with_target[picks[i]];
				second += with_pitch[picks[i]];
				total += products[picks[i] * (places + 1)];
				bits >>= shift;
			}
			for (i = 0; i < tracks; i++)
			{
				for (k = 0; k < i; k++)
					total += products[picks[i] * places + picks[k]];
			}
			total *= 2.0f;
			determinant = energy * total - second * second;
			b = cross * total - second * first;
			if (float_magnitude(determinant) > 1e-32f)
				pitch_gain = b / determinant;
			else
			{
				pitch_gain = 0.0f;
				b = 0.0f;
			}
			if (pitch_gain < 0.0f || no_pitch != 0)
			{
				inverse = 1.0f / total;
				value = (first * first) * inverse;
				pitch_gain = 0.0f;
			}
			else if (pitch_gain > 1.36f)
			{
				rest = first - second * 1.36f;
				inverse = 1.0f / total;
				value = (rest * rest) * inverse;
				pitch_gain = 1.36f;
			}
			else
			{
				inverse = 1.0f / total;
				value = (pitch_gain * b + first * first) * inverse;
			}
			if (value > best[3])
			{
				for (i = 3; i >= 0; i--)
				{
					if (value <= best[i])
						break;
				}
				i++;
				for (k = 3; k >= i + 1; k--)
				{
					best[k] = best[k - 1];
					best_codes[k] = best_codes[k - 1];
					gains[k] = gains[k - 1];
				}
				best[i] = value;
				best_codes[i] = code;
				gains[i] = (first - pitch_gain * second) * inverse;
			}
		}
		for (i = 0; i < 4; i++)
		{
			float_clear(&codes[i * 80], count);
			if (places == 16)
				window_code_4_pulses(&codes[i * 80], &index[i * 4], signs, best_codes[i], count, positions, pitch);
			else
				window_code_3_pulses(&codes[i * 80], &index[i * 4], signs, best_codes[i], count, positions, pitch);
		}
	}
}

// Finds the four best pairs of pulses for a half frame without a window.
// @retail 0x35a4a8
void two_pulse_search(const float *filter, short count, float *codes, short *index, float *gains, float energy, float cross,
	const float *with_pitch, const float *with_target, short no_pitch)
{
	float energies[80];
	float neighbours[80];
	short best_codes[4];
	float best[4];
	float rest, first, second, twice, total, pitch_gain, b, value, inverse, sum, x;
	float *to, *energy_to;
	const float *from, *later, *start;
	short sign, at, distance, last, left, other, i, k;
	int number;
	word n;
	short code = 0;

	float_fill(best, -3.402823466e+38f, 4);
	float_clear(neighbours, 80);
	from = filter;
	left = count - 1;
	energy_to = &energies[count - 1];
	sum = 0.0f;
	to = &neighbours[count - 2];
	x = *from;
	from++;
	total = (float)(x * x);
	*energy_to-- = total;
	for (n = left; n; n--)
	{
		x = *from;
		total += x * x;
		sum += from[-1] * from[0];
		from++;
		*to-- = sum;
		*energy_to-- = total;
	}
	sign = -1;
	at = -1;
	distance = 1;
	last = left;
	number = 0;
	left = count - 1;
	for (; code < 512; code++, number++)
	{
		sign = -sign;
		if (number % 2 == 0)
			at++;
		if (at == last)
		{
			distance += 2;
			at = 0;
			left -= 2;
			last -= 2;
			sum = 0.0f;
			to = &neighbours[count - distance - 1];
			later = &filter[distance];
			start = filter;
			for (n = left; n; n--)
			{
				sum += *start++ * *later++;
				*to-- = sum;
			}
		}
		other = distance + at;
		if (sign > 0)
		{
			first = with_target[at] + with_target[other];
			second = with_pitch[at] + with_pitch[other];
			twice = (neighbours[at] * 2.0f);      // the outer parentheses are for the compiler, here and below
		}
		else
		{
			first = with_target[at] - with_target[other];
			second = with_pitch[at] - with_pitch[other];
			twice = (-(neighbours[at] * 2.0f));
		}
		total = (float)(energies[at] + energies[other] + twice);
		x = energy * total - second * second;
		b = cross * total - second * first;
		if (float_magnitude(x) > 1e-32f)
			pitch_gain = b / x;
		else
		{
			pitch_gain = 0.0f;
			b = 0.0f;
		}
		if (pitch_gain < 0.0f || no_pitch != 0)
		{
			inverse = 1.0f / total;
			value = (first * first) * inverse;
			pitch_gain = 0.0f;
		}
		else if (pitch_gain > 1.36f)
		{
			rest = first - second * 1.36f;
			inverse = 1.0f / total;
			value = (rest * rest) * inverse;
			pitch_gain = 1.36f;
		}
		else
		{
			inverse = 1.0f / total;
			value = (pitch_gain * b + first * first) * inverse;
		}
		if (value > best[3])
		{
			for (i = 3; i >= 0; i--)
			{
				if (value <= best[i])
					break;
			}
			i++;
			if (i < 4)
			{
				for (k = 3; k >= i + 1; k--)
				{
					best[k] = best[k - 1];
					best_codes[k] = best_codes[k - 1];
					gains[k] = gains[k - 1];
				}
				best[i] = value;
				best_codes[i] = code;
				gains[i] = (first - pitch_gain * second) * inverse;
			}
		}
	}
	for (i = 0; i < 4; i++)
	{
		index[i * 4] = best_codes[i];
		two_pulse_code(&codes[i * 80], best_codes[i], count);
	}
}

// Works out the windows of a frame from its epoch and writes the epoch's number. k_wmav_fail for more than 11 windows.
// @retail 0x35a7d0
HRESULT search_write_windows(s_wmav_search *search, short *starts, short *counts, short *mode)
{
	short epochs[11];
	short begins[11];
	int late_first, late_second, found_first, found_second, voiced, part, high, low;
	short peak, index, next, end, at, i;
	short width;
	word half;

	voiced = 0;
	half = search->frame_samples / 2;
	width = search->window_width;
	peak = search->epoch;
	if (search->last_type == k_class_voiced || search->last_type == k_class_transition)
		voiced = 1;
	if (search->epoch_is_new == 0 && voiced != 0)
	{
		do
		{
			part = peak / half;
			part = MIN(MAX(part, 0), 1);
			next = peak - search->half_pitches[part];
			end = next + (search->window_width >> 1) - 1;
			if (end >= 0)
				peak = next;
		}
		while (end >= 0);
	}
	epoch_quantize(&peak, &index);
	if (peak < half)
	{
		*mode = 0;
		packet_put_numbers(search->packet, &index, 0, 0x3f, 1);
	}
	else
	{
		*mode = 1;
		high = (index - 54) / 4 + 54;
		low = (index - 54) % 4;
		packet_put_numbers(search->packet, &high, 0, 0x3f, 1);
		packet_put_numbers(search->packet, &low, 0, 3, 1);
	}
	for (i = 0; i < 11; i++)
		begins[i] = k_none;
	for (i = 0; i < 11; i++)
		epochs[i] = k_none;
	for (at = peak, i = 0; at < search->frame_samples + width / 2; i++)
	{
		if (i >= 11)
			return k_wmav_fail;
		begins[i] = at - width / 2;
		epochs[i] = at;
		part = (short)MIN(MAX(at / half, 0), 1);
		at += search->half_pitches[part];
	}
	counts[0] = counts[1] = 0;
	starts[0] = starts[1] = k_none;
	found_first = found_second = 0;
	late_first = late_second = 0;
	for (i = 0; i < 11; i++)
	{
		if (epochs[i] >= 0 && epochs[i] < half)
		{
			counts[0]++;
			if (found_first == 0)
			{
				starts[0] = begins[i];
				found_first = 1;
				if (i != 0)
					late_first = 1;
			}
		}
		else if (epochs[i] >= half && epochs[i] < search->frame_samples)
		{
			counts[1]++;
			if (found_second == 0)
			{
				starts[1] = begins[i] - half;
				found_second = 1;
				if (i != 0)
					late_second = 1;
			}
		}
	}
	if (starts[0] != k_none && late_first == 1)
	{
		while (starts[0] - search->half_pitches[0] + width - 1 >= 0)
			starts[0] -= search->half_pitches[0];
	}
	if (starts[1] != k_none && late_second == 1)
	{
		while (starts[1] - search->half_pitches[1] + width - 1 >= 0)
			starts[1] -= search->half_pitches[1];
	}
	return k_wmav_ok;
}

// Finds and writes the code vector of a half frame in the mode with windows.
// @retail 0x35aad0
void window_code_search(const float *plain, const float *signal, const float *target, const float *filter, short count, float *out,
	const short *starts, short pitch, short window, const short *counts, short part, float *gain, const float *pitch_code, float energy,
	float cross, int one_pulse, short no_pitch, short *last, byte *packet, short few_bits)
{
	float codes[4 * 80];
	float with_pitch[80];
	float with_target[80];
	short index[16];
	float gains[4];
	short values[20];
	short mode = 0;
	short number, i;
	const float *from;
	short left;
	word n;

	for (i = 0; i < 16; i++)
		index[i] = -32768;
	from = no_pitch != 0 ? target : plain;
	float_clear(gains, 4);
	number = counts[part];
	{
		float *a = with_target;
		float *b = with_pitch;

		left = count;
		while (left--)
		{
			const float *h = filter;
			const float *p = &pitch_code[count - left - 1];
			const float *q = &from[count - left - 1];

			*a = 0.0f;
			*b = 0.0f;
			for (n = left + 1; n; n--)
			{
				*a += *q++ * *h;
				*b += *p++ * *h++;
			}
			a++;
			b++;
		}
	}
	if (number > 0)
		window_search(from, signal, target, filter, count, codes, index, gains, starts[part], window, pitch_code, energy, cross, pitch, 0,
			no_pitch);
	else
		two_pulse_search(filter, count, codes, index, gains, energy, cross, with_pitch, with_target, no_pitch);
	if (one_pulse)
	{
		float_clear(gains, 4);
		window_search_extra_pulse(from, filter, count, codes, index, gain, pitch, pitch_code, energy, part, counts, starts[part], window, with_pitch,
			with_target, cross, no_pitch, last, &mode);
	}
	else
		*gain = gains[0];
	short_copy(index, values, 4);
	if (*gain > 0.0f)
		float_copy(codes, out, count);
	else
	{
		float_mul(codes, -1.0f, out, count);
		*gain = -*gain;
		if (number > 0)
		{
			if (window == 24)
				values[0] ^= 0x888;
			else
				values[0] ^= 0x924;
		}
		else
			values[0] ^= 0x200;
		values[1] ^= 1;
	}
	if (few_bits == 1 && part == 0)
		packet_put_numbers(packet, &values[0], 0, 0x3ff, 1);
	else
		packet_put_numbers(packet, &values[0], 0, 0xfff, 1);
	if (one_pulse)
	{
		if (mode == 0 && part == 0)
			packet_put_numbers(packet, &values[1], 0, 0x3f, 1);
		else if (mode == 0 && part == 1)
			packet_put_numbers(packet, &values[1], 0, 0xf, 1);
		else
			packet_put_numbers(packet, &values[1], 0, 0x1f, 1);
	}
}
