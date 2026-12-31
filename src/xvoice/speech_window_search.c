// The encoder's search for pulses in windows around the epochs: begin with search_write_windows, which places the windows of a frame, and
// window_code_search, which finds the pulses of a half frame, at the end. A half frame with windows gets three or four pulses around the epochs
// (window_search), one without a window two pulses an odd distance apart (two_pulse_search); either can get an extra pulse
// (window_search_extra_pulse).
// An epoch is the place of a pitch pulse; the first one of a frame was found by speech_epochs.c, the others follow a pitch apart. A
// window is a run of 24 or 16 places around an epoch, in which three or four pulses go: each pulse has a track, every third (fourth)
// place of the window, and chooses one of the 8 (4) places in it. A train is a pulse that repeats at the pitch until the end of the half frame.
// The searches rate a code vector by how much of the target's energy it takes away, product_target * product_target / total.
// product_target is its product with the target and `total` its energy, both after the filter. They could also fit the gain
// of the pitch part at the same time: with product_pitch, its product with the pitch part, that gain is (cross * total -
// product_target * product_pitch) / (energy * total - product_pitch * product_pitch), where `cross` is the product of the
// target with the pitch part and `energy` that of the pitch part. search_code_frame has taken the pitch part out of the
// target before, and turns this off (no_pitch).
// @flags /O1 /Oi
#include "wmav_functions.h"

double sqrt(double);
void *memset(void *, int, unsigned int);
int printf(const char *, ...);    // src/libcmt/print.cpp

#define k_best_codes 4                                    // code vectors that a search hands on
#define k_index_stride 4                                  // numbers for each of them in `index`
#define k_signs_of_3_pulses 0x888                         // sign bits in the numbers of the packet
#define k_signs_of_4_pulses 0x924
#define k_most_sign_level 16.0f                           // in pulse_guess_signs
#define k_smallest_determinant 1e-32f
#define k_least_half_energy 1e-06f                        // half the energy of a train is at least this, so nothing is divided by 0
#define k_no_index (-32768)                               // a place of `index` without a number yet
#define k_none ((short)k_no_epoch)

extern const short g_epochs[k_epoch_codes];      // where the first window may lie; as in the original 18 comes before 17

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

// Correlates with a filter: out[i] = sum of in[i + k] * filter[k], up to the end of `in`. It is correlate_with_response of
// speech_pulse_search.c once more, but the sum is made in `out`, not in a variable.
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

// Tries an extra pulse with each of the four best code vectors, a train at one of the places of LIST_EXTRA_PLACES, and moves
// the best pair to the first place of `code_vectors` and `index`; `gain` gets its gain. index[1] is twice the number of the
// place in the list, plus 1 for a negative pulse. window_add_pulse is the decoder's side.
// `no_first_window` becomes 1 if the first half of the frame has no window. `next` gets the place where the train goes on in the
// next half frame. The second half reads it first, for its list, if both halves have windows.
// @retail 0x358fea
void window_search_extra_pulse(const float *target, const float *response, short count, float *code_vectors, short *index, float *gain, short pitch,
	const float *pitch_code, float energy, short part, const short *counts, short start, short window, const float *pitch_filtered,
	const float *target_filtered, float cross, short no_pitch, short *next, short *no_first_window)
{
	float train_energy[k_half_frame];
	float train_target[k_half_frame];
	float train_pitch[k_half_frame];
	float filtered_code[k_half_frame];
	float train[k_half_frame];
	short allowed[k_half_frame];
	short positions[k_most_extra_places];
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
	// 1. The places that are allowed
	if (counts[0] == 0)
		*no_first_window = 1;
	else
		*no_first_window = 0;
	LIST_EXTRA_PLACES(*no_first_window, window, count)
	place_count = place_count < found_count ? place_count : found_count;
	// 2. A train at each of them after the filter: its products with target and pitch part, and its energy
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
	// 3. Each code vector with each train, positive and then negative
	for (j = 0; j < k_best_codes; j++)
	{
		// the code vector after the filter: the response, added or taken away at each of its pulses; and its products with target and pitch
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
		// the energy of both together is code_energy + train_energy + 2 * their product, or less twice their product for the negative train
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
				printf("div by zero!");          // as in the original: meant for the developers, but it stayed in; stdout has no file, so nobody sees it
				total = 1.0f;
			}
			// The gain of the pitch part beside this code vector, 0 to 1.36, then how much of the target both take away; see RATE_VECTOR
			determinant = energy * total - product_pitch * product_pitch;
			numerator = cross * total - product_pitch * product_target;
			float_magnitude(determinant);          // nothing uses the result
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
				// As in the original only the first term is divided by `total` here, not product_target * product_target too,
				// unlike in RATE_VECTOR, so these vectors would get a wrong rating; it does no harm, since the only caller sets
				// no_pitch and never gets here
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
	// 4. The best pair to the first place
	index[0] = index[best_code * k_index_stride];
	index[1] = best_number;
	float_copy(&code_vectors[best_code * k_half_frame], code_vectors, count);
	for (place = best_place; place < count; place += pitch)
		code_vectors[place] += best_sign;
	*next = place - count;
}

// Makes the code vector of three pulses in a window, each a train at the pitch, from the number `code` of the search (the
// place in its track, 3 bits for each pulse). `coded` gets the number for the packet: 4 bits for each pulse, the first one in
// the highest, a sign (1 is negative) above the place.
// @retail 0x35959d
void window_code_3_pulses(float *out, short *coded, const short *signs, short code, short count, const short *positions, short pitch)
{
	short i;
	short place_in_track, at, sign;

	*coded = 0;
	for (i = 0; i < k_wide_pulses; i++)
	{
		place_in_track = code & ((1 << k_wide_place_bits) - 1);
		sign = signs[(short)(place_in_track * k_wide_pulses + i)];
		at = positions[(short)(place_in_track * k_wide_pulses + i)];
		if (at >= 0)
		{
			for (; at < count; at += pitch)
				out[at] = sign;
		}
		code >>= k_wide_place_bits;
		*coded = (short)((*coded << (k_wide_place_bits + 1)) | place_in_track);
		if (sign < 0)
			*coded |= 1 << k_wide_place_bits;
	}
}

// Makes the code vector of four pulses in a window, as window_code_3_pulses does for three: 2 bits for each pulse in `code`, the
// first one in the lowest, and 3 in `coded`, the first one in the highest, with the sign above the place.
// @retail 0x359629
void window_code_4_pulses(float *out, short *coded, const short *signs, short code, short count, const short *positions, short pitch)
{
	short i;
	short place_in_track, at, sign;

	*coded = 0;
	for (i = 0; i < k_narrow_pulses; i++)
	{
		place_in_track = code & ((1 << k_narrow_place_bits) - 1);
		at = place_in_track * k_narrow_pulses + i;
		sign = signs[at];
		at = positions[at];
		if (at >= 0)
		{
			for (; at < count; at += pitch)
				out[at] = sign;
		}
		code >>= k_narrow_place_bits;
		*coded = (short)((*coded << (k_narrow_place_bits + 1)) | place_in_track);
		if (sign < 0)
			*coded |= 1 << k_narrow_place_bits;
	}
}

// Makes the code vector of two pulses. code / 2 counts through the pairs, first those that are 1 apart, then 3, 5 and so on; with 80 samples the
// 256 pairs end within those that are 7 apart. An odd code gives the second pulse the other sign. window_two_pulses is the decoder's side.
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

// Guesses the sign that a pulse would have at each place, from the target before the filter (`unweighted`) and from the
// correlation of the target with the filter. The first one is brought to the level of the second, by a factor of at most 16,
// and then counts half as much.
// @retail 0x359721
void pulse_guess_signs(short *signs, const float *unweighted, const float *correlation, short count)
{
	float signal_energy = float_dot_product(unweighted, unweighted, count);
	float level = float_dot_product(correlation, correlation, count);
	short i;

	if (level * (1.0f / (k_most_sign_level * k_most_sign_level)) > signal_energy)
		level = k_most_sign_level;
	else
		level = (float)sqrt(level / signal_energy);
	for (i = 0; i < count; i++)
		signs[i] = level * unweighted[i] + correlation[i] * 2.0f >= 0.0f ? 1 : -1;
}

// Replaces an epoch by the nearest entry of the table of epochs, and gives its index. If none is nearer than ten samples it
// takes the first one. It must be in front of search_write_windows, else the compiler makes other code of that.
// @retail 0x3597a8
void epoch_quantize(short *epoch, short *index)
{
	short difference;
	short i;
	int distance;
	int best;

	*index = 0;
	best = 10 * 10;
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

// The two searches below rate a code vector with this, see the head of the file: `value` is how much of the target's energy the vector takes
// away together with the pitch part, `pitch_gain` the gain of that part (0 with `no_pitch`), `inverse` 1 / total.
#define RATE_VECTOR(determinant) \
	determinant = energy * total - product_pitch * product_pitch; \
	numerator = cross * total - product_pitch * product_target; \
	if (float_magnitude(determinant) > k_smallest_determinant) \
		pitch_gain = numerator / determinant; \
	else \
	{ \
		pitch_gain = 0.0f; \
		numerator = 0.0f; \
	} \
	if (pitch_gain < 0.0f || no_pitch != 0) \
	{ \
		inverse = 1.0f / total; \
		value = (product_target * product_target) * inverse; \
		pitch_gain = 0.0f; \
	} \
	else if (pitch_gain > k_most_pitch_gain) \
	{ \
		rest_target = product_target - product_pitch * k_most_pitch_gain; \
		inverse = 1.0f / total; \
		value = (rest_target * rest_target) * inverse; \
		pitch_gain = k_most_pitch_gain; \
	} \
	else \
	{ \
		inverse = 1.0f / total; \
		value = (pitch_gain * numerator + product_target * product_target) * inverse; \
	}
// `i` becomes the place that `value` takes among the best four.
#define FIND_RANK \
	for (i = k_best_codes - 1; i >= 0; i--) \
	{ \
		if (value <= best[i]) \
			break; \
	} \
	i++;
// And with this they put the vector there; the ones after move down.
#define KEEP_VECTOR \
	for (j = k_best_codes - 1; j >= i + 1; j--) \
	{ \
		best[j] = best[j - 1]; \
		best_codes[j] = best_codes[j - 1]; \
		gains[j] = gains[j - 1]; \
	} \
	best[i] = value; \
	best_codes[i] = code; \
	gains[i] = (product_target - pitch_gain * product_pitch) * inverse;

// Finds the four best sets of pulses in a window, three in 24 places or four in 16. `codes` gets their vectors, 80 values
// each, `gains` their gains, and `index` their numbers for the packet, one in each four. `start` is the first place of the
// window, which may lie before the half frame. A pulse before it begins a whole number of pitches later; one whose first place would be behind
// the half frame is left out. The signs are guessed first, so only the places are tried: 512 or 256 sets.
// `target_for_signs` and `unweighted` only serve that guess. `wrap_around`, which no caller asks for, moves places that are later than the
// first pitch period into it.
// @retail 0x359e04
void window_search(const float *target, const float *unweighted, const float *target_for_signs, const float *filter, short count, float *codes, short *index,
	float *gains, short start, short window, const float *pitch_code, float energy, float cross, short pitch, short wrap_around, short no_pitch)
{
	float products[k_wide_window * k_wide_window];
	float correlation[k_half_frame];
	float response[k_half_frame];
	short picks[4];
	float best[k_best_codes];
	short best_codes[k_best_codes];
	short positions[k_wide_window];
	short signs[k_wide_window];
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
	correlate_all(target_for_signs, filter, correlation, count);
	{
		short all_signs[k_half_frame];

		pulse_guess_signs(all_signs, unweighted, correlation, count);
		for (i = 0; i < window; i++)
		{
			if (positions[i] >= 0)
				signs[i] = all_signs[positions[i]];
			else
				signs[i] = 1;
		}
	}
	{
		float with_target[k_wide_window];
		float with_pitch[k_wide_window];

		if (window == k_wide_window)
		{
			place_mask = (1 << k_wide_place_bits) - 1;
			pulses = k_wide_pulses;
			place_bits = k_wide_place_bits;
			code_count = 1 << (k_wide_pulses * k_wide_place_bits);
		}
		else
		{
			place_mask = (1 << k_narrow_place_bits) - 1;
			pulses = k_narrow_pulses;
			place_bits = k_narrow_place_bits;
			code_count = 1 << (k_narrow_pulses * k_narrow_place_bits);
		}
		// 4. The products of a train at each place with the target and the pitch part, times its sign. As in the original `sign`
		// only moves on for places inside the half frame: if the window begins before it and the pitch is longer than its 80
		// samples, as with voices below 100 Hz, some of the first places are outside, those after them get the signs of places
		// before them, and the search may keep pulses that fit worse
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
		for (i = 0; i < k_wide_window; i++)
		{
			for (j = 0; j < k_wide_window; j++)
				products[j * k_wide_window + i] = 0.0f;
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
			if (products[i * window + i] < k_least_half_energy)
				products[i * window + i] = k_least_half_energy;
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
			RATE_VECTOR(determinant)
			// Into the list of the best four
			if (value > best[k_best_codes - 1])
			{
				FIND_RANK
				KEEP_VECTOR
			}
		}
		// 7. Their code vectors
		for (i = 0; i < k_best_codes; i++)
		{
			float_clear(&codes[i * k_half_frame], count);
			if (window == k_narrow_window)
				window_code_4_pulses(&codes[i * k_half_frame], &index[i * k_index_stride], signs, best_codes[i], count, positions, pitch);
			else
				window_code_3_pulses(&codes[i * k_half_frame], &index[i * k_index_stride], signs, best_codes[i], count, positions, pitch);
		}
	}
}

// Finds the four best pairs of pulses for a half frame without a window: single pulses, no trains. It tries the 512 codes of
// two_pulse_code in their order. `with_target` and `with_pitch` are the products of the filter's response at each place with
// the target and the pitch part.
// @retail 0x35a4a8
void two_pulse_search(const float *filter, short count, float *codes, short *index, float *gains, float energy, float cross,
	const float *with_pitch, const float *with_target, short no_pitch)
{
	float energies[k_half_frame];
	float neighbors[k_half_frame];
	short best_codes[k_best_codes];
	float best[k_best_codes];
	float rest_target, product_target, product_pitch, twice, total, pitch_gain, numerator, value, inverse, sum, term;
	float *neighbor_out, *energy_out;
	const float *response, *late_response, *early_response;
	short sign, place, distance, pair_count, left, second_place, i, j;
	int number;
	word n;
	short code = 0;

	// 1. The energy of a response that begins at each place, and its product with one that begins `distance` later. Both are sums from the end
	// of the half frame.
	float_fill(best, k_lowest_float, k_best_codes);
	float_clear(neighbors, k_half_frame);
	response = filter;
	left = count - 1;
	energy_out = &energies[count - 1];
	sum = 0.0f;
	neighbor_out = &neighbors[count - 2];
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
		*neighbor_out-- = sum;
		*energy_out-- = total;
	}
	// 2. All pairs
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
			// All pairs of this distance are done: the next one, and its products
			distance += 2;
			place = 0;
			left -= 2;
			pair_count -= 2;
			sum = 0.0f;
			neighbor_out = &neighbors[count - distance - 1];
			late_response = &filter[distance];
			early_response = filter;
			for (n = left; n; n--)
			{
				sum += *early_response++ * *late_response++;
				*neighbor_out-- = sum;
			}
		}
		// How much of the target the pair takes away
		second_place = distance + place;
		if (sign > 0)
		{
			product_target = with_target[place] + with_target[second_place];
			product_pitch = with_pitch[place] + with_pitch[second_place];
			twice = TWICE(neighbors[place]);
		}
		else
		{
			product_target = with_target[place] - with_target[second_place];
			product_pitch = with_pitch[place] - with_pitch[second_place];
			twice = (-TWICE(neighbors[place]));
		}
		total = (float)(energies[place] + energies[second_place] + twice);
		RATE_VECTOR(term)
		// Into the list of the best four
		if (value > best[k_best_codes - 1])
		{
			FIND_RANK
			if (i < k_best_codes)
			{
				KEEP_VECTOR
			}
		}
	}
	for (i = 0; i < k_best_codes; i++)
	{
		index[i * k_index_stride] = best_codes[i];
		two_pulse_code(&codes[i * k_half_frame], best_codes[i], count);
	}
}

// Works out the windows of a frame from its epoch, in place of which it takes the nearest one of the table, and writes the number
// of that to the packet: 6 bits, or 8 if it lies in the second half (`in_second_half` 1). For each half frame `counts` gets the
// number of epochs in it, and `starts` the first place of its first window, from the start of the half, or k_none without an epoch.
// That window may belong to an epoch before the half, which does not count, and then its first place may be negative.
// search->epoch stays as it is. Returns k_wmav_fail for more than 11 windows. decoder_read_windows does the same on the other
// side.
// @retail 0x35a7d0
HRESULT search_write_windows(s_wmav_search *search, short *starts, short *counts, short *in_second_half)
{
	short epochs[k_most_windows];
	short window_starts[k_most_windows];
	int first_repeats, second_repeats, found_first, found_second, after_voiced, half_index;
	short epoch, index, earlier, window_end, place, i, high_bits, low_bits;
	short width;
	word half;

	after_voiced = 0;
	half = search->frame_samples / 2;
	width = search->window_width;
	epoch = search->epoch;
	if (search->last_type == k_class_voiced || search->last_type == k_class_transition)
		after_voiced = 1;
	// 1. Back to the first epoch whose window reaches into the frame, and its number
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
		*in_second_half = 0;
		packet_put_numbers(&search->packet, &index, 0, 0x3f, 1);
	}
	else
	{
		*in_second_half = 1;
		high_bits = (index - k_short_epoch_codes) / 4 + k_short_epoch_codes;
		low_bits = (index - k_short_epoch_codes) % 4;
		packet_put_numbers(&search->packet, &high_bits, 0, 0x3f, 1);
		packet_put_numbers(&search->packet, &low_bits, 0, 3, 1);
	}
	// 2. An epoch each pitch from there on; each step takes the pitch of the half in which it begins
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
	// 3. Count them for each half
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
	// 4. Windows before the first one may still reach into the half: go back a pitch at a time as long as they do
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

// Finds the code vector of a half frame in the mode with windows and writes its numbers to the packet. `out` gets the vector and `gain` its
// gain, never negative, which the caller replaces: gain_quantize_pair chooses the one that is coded. A half with windows gets three or four
// pulses, one without gets two, see two_pulse_code. The number of either has 12 bits; only in the first half of a frame whose first epoch lies
// in the second one (`epoch_in_second_half` 1) it has 10. With `add_extra_pulse` an extra pulse follows, with 4, 5 or 6 bits.
//
// `target` is what the code vector must meet, `unweighted` the same before the synthesis and weighting filters, and `plain`
// the target with the pitch part still in it. `pitch_code`, `energy` and `cross` belong to the pitch part. search_code_frame
// sets `no_pitch` and passes zeros for `plain` and for the pitch part.
// @retail 0x35aad0
void window_code_search(const float *plain, const float *unweighted, const float *target, const float *filter, short count, float *out,
	const short *starts, short pitch, short window, const short *counts, short part, float *gain, const float *pitch_code, float energy,
	float cross, int add_extra_pulse, short no_pitch, short *next, s_wmav_packet *packet, short epoch_in_second_half)
{
	float codes[k_best_codes * k_half_frame];
	float with_pitch[k_half_frame];
	float with_target[k_half_frame];
	short index[k_best_codes * k_index_stride];
	float gains[k_best_codes];
	short values[20];
	short no_first_window = 0;
	short window_count, i;
	const float *chosen_target;
	short left;
	word n;

	for (i = 0; i < k_best_codes * k_index_stride; i++)
		index[i] = k_no_index;
	chosen_target = no_pitch != 0 ? target : plain;
	float_clear(gains, k_best_codes);
	window_count = counts[part];
	{
		// 1. The products of target and pitch part with a pulse at each place after the filter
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
	// 2. The search
	if (window_count > 0)
		window_search(chosen_target, unweighted, target, filter, count, codes, index, gains, starts[part], window, pitch_code, energy, cross, pitch, 0,
			no_pitch);
	else
		two_pulse_search(filter, count, codes, index, gains, energy, cross, with_pitch, with_target, no_pitch);
	if (add_extra_pulse)
	{
		float_clear(gains, k_best_codes);       // nothing reads them after this
		window_search_extra_pulse(chosen_target, filter, count, codes, index, gain, pitch, pitch_code, energy, part, counts, starts[part], window, with_pitch,
			with_target, cross, no_pitch, next, &no_first_window);
	}
	else
		*gain = gains[0];
	short_copy(index, values, k_index_stride);
	// 3. A negative gain, or 0: turn the vector around, and the sign bits of all pulses
	if (*gain > 0.0f)
		float_copy(codes, out, count);
	else
	{
		float_mul(codes, -1.0f, out, count);
		*gain = -*gain;
		if (window_count > 0)
		{
			if (window == k_wide_window)
				values[0] ^= k_signs_of_3_pulses;
			else
				values[0] ^= k_signs_of_4_pulses;
		}
		else
			values[0] ^= k_sign_of_2_pulses;
		values[1] ^= 1;
	}
	// 4. The packet
	if (epoch_in_second_half == 1 && part == 0)
		packet_put_numbers(packet, &values[0], 0, 0x3ff, 1);
	else
		packet_put_numbers(packet, &values[0], 0, 0xfff, 1);
	if (add_extra_pulse)
	{
		if (no_first_window == 0 && part == 0)
			packet_put_numbers(packet, &values[1], 0, 2 * k_most_extra_places - 1, 1);
		else if (no_first_window == 0 && part == 1)
			packet_put_numbers(packet, &values[1], 0, 2 * k_extra_places_after - 1, 1);
		else
			packet_put_numbers(packet, &values[1], 0, 2 * k_extra_places_alone - 1, 1);
	}
}
