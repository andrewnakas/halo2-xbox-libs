// The encoder's search for pulses in windows around the epochs: begin with search_write_windows and window_code_search, at the end.
// Words: an epoch is the place of the strongest sample of each pitch period. A window is a run of 24 or 16 places around it, in which three or
// four pulses go: each pulse has a track, every third (fourth) place of the window, and chooses one of 8 (4) places in it. A train is a
// pulse that repeats at the pitch until the end of the half frame.
// Searches rate a code vector by how much of the target's energy it takes away together with the pitch part, for the best gains of both. With
// `first` = target * code, `second` = pitch part * code, `total` = energy of the code (all behind the filter) the pitch gain is
// (cross * total - first * second) / (energy * total - second * second), where cross = target * pitch part and energy that of the pitch part.
// @flags /O1 /Oi
#include "wmav_lib.h"

double sqrt(double);
void *memset(void *, int, unsigned int);
int printf(const char *, ...);

#define k_half_frame 80                                   // samples; the windows are only used at 8000 Hz
#define k_best_codes 4                                    // code vectors that a search hands on
#define k_index_stride 4                                  // numbers for each of them in `index`
#define k_long_window 24                                  // places, for three pulses
#define k_short_window 16                                 // for four
#define k_pair_codes 512
#define k_signs_of_3_pulses 0x888                         // sign bits in the numbers of the packet
#define k_signs_of_4_pulses 0x924
#define k_sign_of_2_pulses 0x200
#define k_smallest_determinant 1e-32f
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

extern const short g_epochs[k_epoch_codes];      // where the first window may lie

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

// Tries one more pulse, a train outside of the windows, with each of the four best code vectors, and keeps the best pair: `codes` and
// `index` get it in their first place, `gain` its gain. index[1] is twice the pulse's number among the allowed places, plus 1 for a
// negative one. `mode` gets 1 if the frame has no window in its first half, which gives the number 5 bits, else 0. `last` is where the
// train goes on in the next half frame. window_add_pulse is the decoder's side.
// @retail 0x358fea
void window_search_extra_pulse(const float *target, const float *response, short count, float *code_vectors, short *index, float *gain, short pitch,
	const float *pitch_code, float energy, short part, const short *counts, short start, short window, const float *pitch_filtered,
	const float *target_filtered, float cross, short no_pitch, short *last, short *mode)
{
	float train_energy[k_half_frame];
	float train_target[k_half_frame];
	float train_pitch[k_half_frame];
	float filtered_code[k_half_frame];
	float train[k_half_frame];
	short allowed[k_half_frame];
	short positions[32];
	float twice = 0.0f;
	float best_sign = 1.0f;
	short candidate_start = 0;
	short best_place = 0;
	short best_number = 0;
	short best_code = 0;
	float best, code_target, code_pitch, code_energy, sign, product_target, product_pitch, total, pitch_gain, numerator, rest, determinant, value, inverse;
	short place_count, allowed_in_window, found_count, tries, i, j, n, place;
	float code_train;
	const float *p, *q;
	word left;

	if (start != k_none)
	{
		while (start + window - 1 < 0)
			start += pitch;
	}
	// 1. How many places are allowed, and where to begin: outside of the windows and near them; in the second half, if the first one had a
	// window, 8 places near the end of the last train
	if (counts[0] == 0)
		*mode = 1;
	else
		*mode = 0;
	if (*mode == 0 && part == 0)
	{
		place_count = 32;
		allowed_in_window = 0;
		if (start != k_none)
			candidate_start = start - 16;
		else
			candidate_start = 0;
	}
	else if (*mode == 0 && part == 1)
	{
		place_count = 8;
		allowed_in_window = 1;
		if (start != k_none)
			candidate_start = *last - 4;
		else
			candidate_start = 0;
	}
	else
	{
		place_count = 16;
		allowed_in_window = 0;
		if (start != k_none)
			candidate_start = start - 8;
		else
			candidate_start = 0;
	}
	// 2. The list of allowed places
	short_fill(allowed, 1, count);
	if (start != k_none)
	{
		for (j = 0; j < 10; j++)
		{
			for (i = 0; i < window; i++)
			{
				if (start + i >= 0 && start + i < count)
					allowed[start + i] = allowed_in_window;
			}
			start += pitch;
		}
	}
	memset(positions, 0, sizeof(positions));
	tries = found_count = 0;
	while (found_count < place_count && tries < 500)
	{
		tries++;
		place = candidate_start;
		while (place < 0)
			place += pitch;
		if (place >= count)
		{
			for (i = 0; i < count; i++)
			{
				if (allowed[i] != 0)
					break;
			}
			place = i;
		}
		if (place < count && allowed[place] != 0)
		{
			positions[found_count] = place;
			allowed[place] = 0;
			found_count++;
		}
		candidate_start++;
	}
	place_count = place_count < found_count ? place_count : found_count;
	// 3. A train at each of them behind the filter: its products with target and pitch part, and its energy
	best = k_lowest_float;
	float_clear(train, count);
	for (i = 0; i < count; i += pitch)
		float_add(&train[i], response, &train[i], count - i);
	for (j = 0; j < place_count; j++)
	{
		place = positions[j];
		train_target[place] = speech_dot_product(&target[place], train, count - place);
		train_pitch[place] = speech_dot_product(&pitch_code[place], train, count - place);
		train_energy[place] = speech_dot_product(train, train, count - place);
	}
	// 4. Each code vector with each train, positive and then negative
	for (j = 0; j < k_best_codes; j++)
	{
		float_clear(filtered_code, count);
		code_pitch = 0.0f;
		code_target = 0.0f;
		for (place = 0; place < count; place++)
		{
			if (code_vectors[j * k_half_frame + place] == 1.0f)
			{
				float_add(&filtered_code[place], response, &filtered_code[place], count - place);
				code_target += target_filtered[place];
				code_pitch += pitch_filtered[place];
			}
			else if (code_vectors[j * k_half_frame + place] == -1.0f)
			{
				float_sub(&filtered_code[place], response, &filtered_code[place], count - place);
				code_target -= target_filtered[place];
				code_pitch -= pitch_filtered[place];
			}
		}
		code_energy = speech_dot_product(filtered_code, filtered_code, count);
		sign = 1.0f;
		for (n = 0; n < place_count * 2; n++)
		{
			place = positions[n >> 1];
			if (sign > 0.0f)
			{
				code_train = 0.0f;
				product_target = code_target + train_target[place];
				product_pitch = code_pitch + train_pitch[place];
				q = train;
				p = &filtered_code[place];
				for (left = count - place; left; left--)
					code_train += *p++ * *q++;
				twice = code_train * 2.0f;
				total = code_energy + train_energy[place] + twice;
			}
			else
			{
				product_target = code_target - train_target[place];
				product_pitch = code_pitch - train_pitch[place];
				total = code_energy + train_energy[place] - twice;
			}
			if (total == 0.0f)
			{
				printf("div by zero!");          // as in the original
				total = 1.0f;
			}
			// The best gain of the pitch part beside this code vector, limited to 0..1.36, then how much of the target both together meet
			determinant = energy * total - product_pitch * product_pitch;
			numerator = cross * total - product_pitch * product_target;
			float_magnitude(determinant);
			if (float_magnitude(determinant) > k_smallest_determinant)
				pitch_gain = numerator / determinant;
			else
			{
				pitch_gain = 0.0f;
				numerator = 0.0f;
			}
			if (pitch_gain < 0.0f || no_pitch != 0)
			{
				inverse = 1.0f / total;
				value = (product_target * product_target) * inverse;
				pitch_gain = 0.0f;
			}
			else if (pitch_gain > k_most_pitch_gain)
			{
				rest = product_target - product_pitch * k_most_pitch_gain;
				inverse = 1.0f / total;
				value = (rest * rest) * inverse;
				pitch_gain = k_most_pitch_gain;
			}
			else
			{
				inverse = 1.0f / total;
				// as in the original: the square is not divided by `total`, unlike in the other two searches; very likely a forgotten pair
				// of parentheses. It does no harm: the only caller has no pitch part and passes no_pitch.
				value = (pitch_gain * numerator) * inverse + product_target * product_target;
			}
			if (value > best)
			{
				best = value;
				*gain = (product_target - pitch_gain * product_pitch) * inverse;
				best_place = place;
				best_number = n;
				best_sign = sign;
				best_code = j;
			}
			sign = -sign;
		}
	}
	// 5. The best pair to the first place
	index[0] = index[best_code * k_index_stride];
	index[1] = best_number;
	float_copy(&code_vectors[best_code * k_half_frame], code_vectors, count);
	for (place = best_place; place < count; place += pitch)
		code_vectors[place] += best_sign;
	*last = place - count;
}

// The code vector of three pulses in a window, each a train at the pitch, from the search's number `code` (3 bits a pulse). `coded` gets
// the bits for the packet: 4 for each pulse, the first one in the highest, sign (1 is negative) and place.
// @retail 0x35959d
void window_code_3_pulses(float *out, short *coded, const short *signs, short code, short count, const short *positions, short pitch)
{
	short i;
	short place_in_track, at, sign;

	*coded = 0;
	for (i = 0; i < 3; i++)
	{
		place_in_track = code & 7;
		sign = signs[(short)(place_in_track * 2 + i + place_in_track)];
		at = positions[(short)(place_in_track * 2 + i + place_in_track)];
		if (at >= 0)
		{
			for (; at < count; at += pitch)
				out[at] = sign;
		}
		code >>= 3;
		*coded = (short)((*coded << 4) | place_in_track);
		if (sign < 0)
			*coded |= 8;
	}
}

// The same for four pulses: 2 bits a pulse in `code`, 3 in `coded`.
// @retail 0x359629
void window_code_4_pulses(float *out, short *coded, const short *signs, short code, short count, const short *positions, short pitch)
{
	short i;
	short place_in_track, at, sign;

	*coded = 0;
	for (i = 0; i < 4; i++)
	{
		place_in_track = code & 3;
		at = place_in_track * 4 + i;
		sign = signs[at];
		at = positions[at];
		if (at >= 0)
		{
			for (; at < count; at += pitch)
				out[at] = sign;
		}
		code >>= 2;
		*coded = (short)((*coded << 3) | place_in_track);
		if (sign < 0)
			*coded |= 4;
	}
}

// The code vector of two pulses anywhere: `code` / 2 counts through all pairs, first those 1 apart, then 3, 5 ..; an odd code gives the
// second pulse the other sign.
// @retail 0x3596b3
void two_pulse_code(float *out, short code, short count)
{
	short pair_count, distance, pair;
	short place[2], sign[2];

	if (code < 0)
		code = 0;
	sign[0] = 1;
	sign[1] = code % 2 == 0 ? 1 : -1;
	pair = code / 2;
	distance = 1;
	for (pair_count = count - 1; pair >= pair_count; pair_count -= 2)
	{
		pair -= pair_count;
		distance += 2;
	}
	place[0] = pair;
	place[1] = distance + pair;
	float_clear(out, count);
	out[place[0]] = sign[0];
	out[place[1]] = sign[1];
}

// Guesses the sign that a pulse would have at each place, from the target before the filter (`signal`) and from the target's correlation
// with the filter. The first one is brought to the same level, at most 16 times, and counts half as much.
// @retail 0x359721
void pulse_guess_signs(short *signs, const float *signal, const float *correlation, short count)
{
	float signal_energy = float_dot_product(signal, signal, count);
	float level = float_dot_product(correlation, correlation, count);
	short i;

	if (level * 0.00390625f > signal_energy)
		level = 16.0f;
	else
		level = (float)sqrt(level / signal_energy);
	for (i = 0; i < count; i++)
		signs[i] = level * signal[i] + correlation[i] * 2.0f >= 0.0f ? 1 : -1;
}

// Replaces an epoch by the entry of the table of epochs that comes nearest, and gives its index. It must stand in front of
// search_write_windows, else the compiler makes other code of that.
// @retail 0x3597a8
void epoch_quantize(short *epoch, short *index)
{
	short difference;
	short i;
	int distance;
	int best;

	*index = 0;
	best = 100;
	for (i = 0; i < k_epoch_codes; i++)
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

// Finds the four best sets of three (24 places) or four pulses (16 places) in a window, each with the best gain of the pitch part. `codes`
// gets the vectors, 80 values each, `gains` theirs, `index` the bits for the packet, one in each four. `start` is where the window begins,
// which may be before the half frame. The signs are guessed first, so only the places are tried: 512 or 256 sets.
// @retail 0x359e04
void window_search(const float *target, const float *signal, const float *filtered, const float *filter, short count, float *codes, short *index,
	float *gains, short start, short window, const float *pitch_code, float energy, float cross, short pitch, short wrap_around, short no_pitch)
{
	float products[k_long_window * k_long_window];
	float correlation[k_half_frame];
	float response[k_half_frame];
	short picks[4];
	float best[k_best_codes];
	short best_codes[k_best_codes];
	short positions[k_long_window];
	short signs[k_long_window];
	float rest_target, product_target, product_pitch, total, pitch_gain, numerator, value, inverse, determinant;
	short place_mask, place_bits, pulses, code_count, rest_of_code, place, i, j, difference, overlap;
	const short *sign;
	float *to, *pitch_to;
	short code = 0;

	// 1. The response of the filter to a train
	copy(filter, response, count);
	for (j = 1; j * pitch < count; j++)
		accumulate(filter, &response[(short)(j * pitch)], count - j * pitch);
	// 2. The places of the window; -1 for one that is not in the half frame
	for (i = 0; i < window; i++)
	{
		place = start + i;
		if (wrap_around != 0)
		{
			while (place >= pitch)
				place -= pitch;
		}
		while (place < 0)
			place += pitch;
		if (place >= count)
			place = -1;
		positions[i] = place;
	}
	// 3. A sign for each place
	correlate_all(filtered, filter, correlation, count);
	{
		short all_signs[k_half_frame];

		pulse_guess_signs(all_signs, signal, correlation, count);
		for (i = 0; i < window; i++)
		{
			if (positions[i] >= 0)
				signs[i] = all_signs[positions[i]];
			else
				signs[i] = 1;
		}
	}
	{
		float with_target[k_long_window];
		float with_pitch[k_long_window];

		if (window == k_long_window)
		{
			place_mask = 7;
			pulses = 3;
			place_bits = 3;
			code_count = 512;
		}
		else
		{
			place_mask = 3;
			pulses = 4;
			place_bits = 2;
			code_count = 256;
		}
		// 4. The products of a train at each place with the target and the pitch part, times its sign. As in the original `sign` only moves
		// on for places inside the half frame, so behind a place outside the signs belong to other places.
		sign = signs;
		to = with_target;
		pitch_to = with_pitch;
		for (i = 0; i < window; i++)
		{
			place = positions[i];
			if (place >= 0)
			{
				const float *from = response;
				const float *with = &target[place];
				const float *pitch_with = &pitch_code[place];
				word n;

				product_target = product_pitch = 0.0f;
				for (n = count - place; n; n--)
				{
					product_target += *with++ * *from;
					product_pitch += *pitch_with++ * *from++;
				}
				if (*sign++ < 0)
				{
					*to++ = -product_target;
					*pitch_to++ = -product_pitch;
				}
				else
				{
					*to++ = product_target;
					*pitch_to++ = product_pitch;
				}
			}
			else
			{
				*to++ = 0.0f;
				*pitch_to++ = 0.0f;
			}
		}
		// 5. The products of all pairs of trains, times both signs; on the diagonal half of the energy, since everything is doubled below
		for (i = 0; i < k_long_window; i++)
		{
			for (j = 0; j < k_long_window; j++)
				products[j * k_long_window + i] = 0.0f;
		}
		for (i = 0; i < window; i++)
		{
			for (j = 0; j <= i; j++)
			{
				place = positions[i];
				if (place >= 0 && positions[j] >= 0)
				{
					difference = place - positions[j];
					difference = difference < 0 ? -difference : difference;
					overlap = count - place < count - positions[j] ? count - place : count - positions[j];
					products[j * window + i] = speech_dot_product(response, &response[difference], overlap);
					if (signs[i] != signs[j])
						products[j * window + i] = -products[j * window + i];
				}
				else
					products[j * window + i] = 0.0f;
			}
		}
		for (i = 0; i < window; i++)
		{
			products[i * window + i] *= 0.5f;
			if (products[i * window + i] < 1e-06f)
				products[i * window + i] = 1e-06f;
		}
		for (i = 0; i < window; i++)
		{
			for (j = i + 1; j < window; j++)
				products[j * window + i] = products[i * window + j];
		}
		// 6. All sets
		float_fill(best, k_lowest_float, k_best_codes);
		for (; code < code_count; code++)
		{
			product_target = 0.0f;
			product_pitch = 0.0f;
			total = 0.0f;
			rest_of_code = code;
			for (i = 0; i < pulses; i++)
			{
				picks[i] = (rest_of_code & place_mask) * pulses + i;
				product_target += with_target[picks[i]];
				product_pitch += with_pitch[picks[i]];
				total += products[picks[i] * (window + 1)];
				rest_of_code >>= place_bits;
			}
			for (i = 0; i < pulses; i++)
			{
				for (j = 0; j < i; j++)
					total += products[picks[i] * window + picks[j]];
			}
			total *= 2.0f;
			determinant = energy * total - product_pitch * product_pitch;
			numerator = cross * total - product_pitch * product_target;
			if (float_magnitude(determinant) > k_smallest_determinant)
				pitch_gain = numerator / determinant;
			else
			{
				pitch_gain = 0.0f;
				numerator = 0.0f;
			}
			if (pitch_gain < 0.0f || no_pitch != 0)
			{
				inverse = 1.0f / total;
				value = (product_target * product_target) * inverse;
				pitch_gain = 0.0f;
			}
			else if (pitch_gain > k_most_pitch_gain)
			{
				rest_target = product_target - product_pitch * k_most_pitch_gain;
				inverse = 1.0f / total;
				value = (rest_target * rest_target) * inverse;
				pitch_gain = k_most_pitch_gain;
			}
			else
			{
				inverse = 1.0f / total;
				value = (pitch_gain * numerator + product_target * product_target) * inverse;
			}
			// into the list of the best four
			if (value > best[k_best_codes - 1])
			{
				for (i = k_best_codes - 1; i >= 0; i--)
				{
					if (value <= best[i])
						break;
				}
				i++;
				for (j = k_best_codes - 1; j >= i + 1; j--)
				{
					best[j] = best[j - 1];
					best_codes[j] = best_codes[j - 1];
					gains[j] = gains[j - 1];
				}
				best[i] = value;
				best_codes[i] = code;
				gains[i] = (product_target - pitch_gain * product_pitch) * inverse;
			}
		}
		for (i = 0; i < k_best_codes; i++)
		{
			// 7. Their code vectors
			float_clear(&codes[i * k_half_frame], count);
			if (window == k_short_window)
				window_code_4_pulses(&codes[i * k_half_frame], &index[i * k_index_stride], signs, best_codes[i], count, positions, pitch);
			else
				window_code_3_pulses(&codes[i * k_half_frame], &index[i * k_index_stride], signs, best_codes[i], count, positions, pitch);
		}
	}
}

// Finds the four best pairs of pulses for a half frame without a window, each with the best gain of the pitch part. The order of the pairs
// is that of two_pulse_code, 512 with the signs; the pulses are single ones here, not trains. `with_target` and `with_pitch` are the
// products of the filter's response at each place.
// @retail 0x35a4a8
void two_pulse_search(const float *filter, short count, float *codes, short *index, float *gains, float energy, float cross,
	const float *with_pitch, const float *with_target, short no_pitch)
{
	float energies[k_half_frame];
	float neighbours[k_half_frame];
	short best_codes[k_best_codes];
	float best[k_best_codes];
	float rest_target, product_target, product_pitch, twice, total, pitch_gain, numerator, value, inverse, sum, term;
	float *neighbour_out, *energy_out;
	const float *response, *late_response, *early_response;
	short sign, place, distance, pair_count, left, second_place, i, j;
	int number;
	word n;
	short code = 0;

	// The energy of a response that begins at each place, and its product with one that begins `distance` later. Both are sums from the end
	// of the half frame.
	float_fill(best, k_lowest_float, k_best_codes);
	float_clear(neighbours, k_half_frame);
	response = filter;
	left = count - 1;
	energy_out = &energies[count - 1];
	sum = 0.0f;
	neighbour_out = &neighbours[count - 2];
	term = *response;
	response++;
	total = (float)(term * term);
	*energy_out-- = total;
	for (n = left; n; n--)
	{
		term = *response;
		total += term * term;
		sum += response[-1] * response[0];
		response++;
		*neighbour_out-- = sum;
		*energy_out-- = total;
	}
	sign = -1;
	place = -1;
	distance = 1;
	pair_count = left;
	number = 0;
	left = count - 1;
	for (; code < k_pair_codes; code++, number++)
	{
		sign = -sign;
		if (number % 2 == 0)
			place++;
		if (place == pair_count)
		{
			// all pairs of this distance are done: the next one, and its products
			distance += 2;
			place = 0;
			left -= 2;
			pair_count -= 2;
			sum = 0.0f;
			neighbour_out = &neighbours[count - distance - 1];
			late_response = &filter[distance];
			early_response = filter;
			for (n = left; n; n--)
			{
				sum += *early_response++ * *late_response++;
				*neighbour_out-- = sum;
			}
		}
		// how much of the target the pair takes away, see the head of the file
		second_place = distance + place;
		if (sign > 0)
		{
			product_target = with_target[place] + with_target[second_place];
			product_pitch = with_pitch[place] + with_pitch[second_place];
			twice = (neighbours[place] * 2.0f);      // the outer parentheses are for the compiler, here and below
		}
		else
		{
			product_target = with_target[place] - with_target[second_place];
			product_pitch = with_pitch[place] - with_pitch[second_place];
			twice = (-(neighbours[place] * 2.0f));
		}
		total = (float)(energies[place] + energies[second_place] + twice);
		term = energy * total - product_pitch * product_pitch;
		numerator = cross * total - product_pitch * product_target;
		if (float_magnitude(term) > k_smallest_determinant)
			pitch_gain = numerator / term;
		else
		{
			pitch_gain = 0.0f;
			numerator = 0.0f;
		}
		if (pitch_gain < 0.0f || no_pitch != 0)
		{
			inverse = 1.0f / total;
			value = (product_target * product_target) * inverse;
			pitch_gain = 0.0f;
		}
		else if (pitch_gain > k_most_pitch_gain)
		{
			rest_target = product_target - product_pitch * k_most_pitch_gain;
			inverse = 1.0f / total;
			value = (rest_target * rest_target) * inverse;
			pitch_gain = k_most_pitch_gain;
		}
		else
		{
			inverse = 1.0f / total;
			value = (pitch_gain * numerator + product_target * product_target) * inverse;
		}
		// into the list of the best four
		if (value > best[k_best_codes - 1])
		{
			for (i = k_best_codes - 1; i >= 0; i--)
			{
				if (value <= best[i])
					break;
			}
			i++;
			if (i < k_best_codes)
			{
				for (j = k_best_codes - 1; j >= i + 1; j--)
				{
					best[j] = best[j - 1];
					best_codes[j] = best_codes[j - 1];
					gains[j] = gains[j - 1];
				}
				best[i] = value;
				best_codes[i] = code;
				gains[i] = (product_target - pitch_gain * product_pitch) * inverse;
			}
		}
	}
	for (i = 0; i < k_best_codes; i++)
	{
		index[i * k_index_stride] = best_codes[i];
		two_pulse_code(&codes[i * k_half_frame], best_codes[i], count);
	}
}

// Works out the windows of a frame from its epoch, and writes the epoch's number: 6 bits, for an epoch in the second half (`mode` 1) 2
// more. For each half frame `counts` gets the number of epochs in it and `starts` where the first window begins, from the start of the
// half; k_none without a window. The epoch is replaced by the table's nearest. k_wmav_fail for more than 11 windows. decoder_read_epoch
// does the same on the other side.
// @retail 0x35a7d0
HRESULT search_write_windows(s_wmav_search *search, short *starts, short *counts, short *mode)
{
	short epochs[k_most_windows];
	short window_starts[k_most_windows];
	int first_repeats, second_repeats, found_first, found_second, after_voiced, half_index, high_bits, low_bits;
	short epoch, index, earlier, window_end, place, i;
	short width;
	word half;

	after_voiced = 0;
	half = search->frame_samples / 2;
	width = search->window_width;
	epoch = search->epoch;
	if (search->last_type == k_class_voiced || search->last_type == k_class_transition)
		after_voiced = 1;
	// back to the first epoch whose window reaches into the frame
	if (search->epoch_is_new == 0 && after_voiced != 0)
	{
		do
		{
			half_index = epoch / half;
			half_index = MIN(MAX(half_index, 0), 1);
			earlier = epoch - search->half_pitches[half_index];
			window_end = earlier + (search->window_width >> 1) - 1;
			if (window_end >= 0)
				epoch = earlier;
		}
		while (window_end >= 0);
	}
	epoch_quantize(&epoch, &index);
	if (epoch < half)
	{
		*mode = 0;
		packet_put_numbers(search->packet, &index, 0, 0x3f, 1);
	}
	else
	{
		*mode = 1;
		high_bits = (index - k_short_epoch_codes) / 4 + k_short_epoch_codes;
		low_bits = (index - k_short_epoch_codes) % 4;
		packet_put_numbers(search->packet, &high_bits, 0, 0x3f, 1);
		packet_put_numbers(search->packet, &low_bits, 0, 3, 1);
	}
	// an epoch each pitch from there on, with the pitch of the half in which it lies
	for (i = 0; i < k_most_windows; i++)
		window_starts[i] = k_none;
	for (i = 0; i < k_most_windows; i++)
		epochs[i] = k_none;
	for (place = epoch, i = 0; place < search->frame_samples + width / 2; i++)
	{
		if (i >= k_most_windows)
			return k_wmav_fail;
		window_starts[i] = place - width / 2;
		epochs[i] = place;
		half_index = (short)MIN(MAX(place / half, 0), 1);
		place += search->half_pitches[half_index];
	}
	// count them for each half
	counts[0] = counts[1] = 0;
	starts[0] = starts[1] = k_none;
	found_first = found_second = 0;
	first_repeats = second_repeats = 0;
	for (i = 0; i < k_most_windows; i++)
	{
		if (epochs[i] >= 0 && epochs[i] < half)
		{
			counts[0]++;
			if (found_first == 0)
			{
				starts[0] = window_starts[i];
				found_first = 1;
				if (i != 0)
					first_repeats = 1;
			}
		}
		else if (epochs[i] >= half && epochs[i] < search->frame_samples)
		{
			counts[1]++;
			if (found_second == 0)
			{
				starts[1] = window_starts[i] - half;
				found_second = 1;
				if (i != 0)
					second_repeats = 1;
			}
		}
	}
	// a window that repeats may have a part at the start of the half: go back as long as it does
	if (starts[0] != k_none && first_repeats == 1)
	{
		while (starts[0] - search->half_pitches[0] + width - 1 >= 0)
			starts[0] -= search->half_pitches[0];
	}
	if (starts[1] != k_none && second_repeats == 1)
	{
		while (starts[1] - search->half_pitches[1] + width - 1 >= 0)
			starts[1] -= search->half_pitches[1];
	}
	return k_wmav_ok;
}

// Finds and writes the code vector of a half frame in the mode with windows, and its gain, never negative. The epoch's windows get three or
// four pulses (12 bits), a half without a window two anywhere (12, with `few_bits` in the first half 10); with `one_pulse` one more outside
// (4, 5 or 6). `plain` is the target before the pitch part is taken away, `target` after it, `signal` before the filter; `energy` and
// `cross` belong to the pitch part.
// search_code_frame passes zeros for the pitch part and for `plain`, since modes with windows have no pitch part.
// @retail 0x35aad0
void window_code_search(const float *plain, const float *signal, const float *target, const float *filter, short count, float *out,
	const short *starts, short pitch, short window, const short *counts, short part, float *gain, const float *pitch_code, float energy,
	float cross, int one_pulse, short no_pitch, short *last, byte *packet, short few_bits)
{
	float codes[k_best_codes * k_half_frame];
	float with_pitch[k_half_frame];
	float with_target[k_half_frame];
	short index[k_best_codes * k_index_stride];
	float gains[k_best_codes];
	short values[20];
	short mode = 0;
	short window_count, i;
	const float *chosen_target;
	short left;
	word n;

	for (i = 0; i < k_best_codes * k_index_stride; i++)
		index[i] = -32768;
	chosen_target = no_pitch != 0 ? target : plain;
	float_clear(gains, k_best_codes);
	window_count = counts[part];
	{
		// products of both with a pulse at each place behind the filter
		float *target_out = with_target;
		float *pitch_out = with_pitch;

		left = count;
		while (left--)
		{
			const float *response = filter;
			const float *pitch_from = &pitch_code[count - left - 1];
			const float *target_from = &chosen_target[count - left - 1];

			*target_out = 0.0f;
			*pitch_out = 0.0f;
			for (n = left + 1; n; n--)
			{
				*target_out += *target_from++ * *response;
				*pitch_out += *pitch_from++ * *response++;
			}
			target_out++;
			pitch_out++;
		}
	}
	if (window_count > 0)
		window_search(chosen_target, signal, target, filter, count, codes, index, gains, starts[part], window, pitch_code, energy, cross, pitch, 0,
			no_pitch);
	else
		two_pulse_search(filter, count, codes, index, gains, energy, cross, with_pitch, with_target, no_pitch);
	if (one_pulse)
	{
		float_clear(gains, k_best_codes);
		window_search_extra_pulse(chosen_target, filter, count, codes, index, gain, pitch, pitch_code, energy, part, counts, starts[part], window, with_pitch,
			with_target, cross, no_pitch, last, &mode);
	}
	else
		*gain = gains[0];
	short_copy(index, values, 4);
	// a negative gain: turn the vector around, and the sign bits of all pulses
	if (*gain > 0.0f)
		float_copy(codes, out, count);
	else
	{
		float_mul(codes, -1.0f, out, count);
		*gain = -*gain;
		if (window_count > 0)
		{
			if (window == k_long_window)
				values[0] ^= k_signs_of_3_pulses;
			else
				values[0] ^= k_signs_of_4_pulses;
		}
		else
			values[0] ^= k_sign_of_2_pulses;
		values[1] ^= 1;
	}
	// into the packet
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
