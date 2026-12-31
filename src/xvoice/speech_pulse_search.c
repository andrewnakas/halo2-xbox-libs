// The search for the pulses of a part: begin with tracks_search, at the end. A track is a row of places the same distance apart, such as the
// samples 0, 5, 10 and so on. The search goes from track to track, adds one or two pulses at a time and keeps the best combinations; the best
// one has the largest correlation * correlation / energy. Its places are samples of the part; pulse_to_code, which makes the number for the
// packet from the pulses of a track, counts the places along the track.
// The names in the two searches of a track: `target` is there the correlation of the samples to be met with the filter's
// response, a value for each place of a pulse (tracks_search calls it `filtered`). `matrix` holds the products of the
// responses at each pair of places, k_most_part values a row. p and q are the places of the pulses that a step adds.
// The first pulse of a step is always tried as a positive one. Instead of a negative one the combination so far is tried once
// more with all signs turned (MIRROR), so in the end the gain may come out negative.
// @flags /O1 /Oi
#include "wmav_functions.h"
#include "layout_checks.h"

#define k_most_part 80                 // most samples of a part: half of the longest frame

// `step_kind` of a search: which track it is
#define k_first_track 0
#define k_middle_track 1
#define k_last_track 2             // only the best combination is kept

// Every candidate once more with all signs turned.
#define MIRROR(candidates, count) \
	for (i = count; i < count * 2; i++) \
	{ \
		for (k = 0; k < candidates[i - count].count; k++) \
		{ \
			candidates[i].positions[k] = candidates[i - count].positions[k]; \
			candidates[i].signs[k] = -candidates[i - count].signs[k]; \
		} \
		candidates[i].correlation = -candidates[i - count].correlation; \
		candidates[i].energy = candidates[i - count].energy; \
		candidates[i].ratio = candidates[i - count].ratio; \
		candidates[i].count = candidates[i - count].count; \
	} \
	count *= 2;

// What both searches of a track do first. `to_beat` is the ratio that a new combination must beat, that of the worst one that is kept; the
// empty places of the list have the lowest one there is.
#define START_TRACK \
	if (mirror) \
	{ \
		MIRROR(candidates, count) \
	} \
	ratio = k_lowest_float; \
	for (i = 0; i < keep; i++) \
	{ \
		sorted[i] = &work[i]; \
		work[i].ratio = ratio; \
	} \
	to_beat = ratio;

// What the pulses chosen before give.
#define START(candidate) \
	old_count = candidate.count; \
	old_correlation = candidate.correlation; \
	old_energy = candidate.energy; \
	positions = candidate.positions; \
	signs = candidate.signs;

// One more pulse at p: correlation and energy with it. To the energy come its own and twice its product with each pulse before, which may be
// negative.
#define ADD_PULSE \
	correlation = old_correlation + target[p]; \
	energy = old_energy + matrix[p * k_most_part + p]; \
	for (j = 0; j < old_count; j++) \
		energy += TWICE(matrix[positions[j] * k_most_part + p]) * signs[j];

// Two more at p: twice the height, four times the energy.
#define ADD_SAME \
	correlation = TWICE(target[p]) + old_correlation; \
	energy = FOUR_TIMES(matrix[p * k_most_part + p]) + old_energy; \
	for (j = 0; j < old_count; j++) \
		energy += FOUR_TIMES(matrix[positions[j] * k_most_part + p]) * signs[j];

// One more at p and one at q: with equal signs, and with the second one negative (_opposite).
#define ADD_PAIR \
	correlation_opposite = (old_correlation + target[p]) - target[q]; \
	correlation = (old_correlation + target[p]) + target[q]; \
	own_energies = (old_energy + matrix[p * k_most_part + p]) + matrix[q * k_most_part + q]; \
	cross_energy = TWICE(matrix[p * k_most_part + q]); \
	energy_opposite = own_energies - cross_energy; \
	energy = own_energies + cross_energy; \
	for (j = 0; j < old_count; j++) \
	{ \
		change = TWICE(matrix[positions[j] * k_most_part + p]) * signs[j]; \
		energy += change; \
		energy_opposite += change; \
		change = TWICE(matrix[positions[j] * k_most_part + q]) * signs[j]; \
		energy += change; \
		energy_opposite -= change; \
	}

// The same for the first track, where no pulses are chosen before.
#define FIRST_PAIR \
	first = target[p]; \
	correlation_opposite = first - target[q]; \
	correlation = first + target[q]; \
	own_energies = matrix[p * k_most_part + p] + matrix[q * k_most_part + q]; \
	cross_energy = TWICE(matrix[p * k_most_part + q]); \
	energy_opposite = own_energies - cross_energy; \
	energy = own_energies + cross_energy;

// The worst of the kept combinations makes room (`pulses`), and the list stays sorted by ratio.
#define INSERT \
	for (k = keep - 1; k >= 1; k--) \
		if (ratio < sorted[k - 1]->ratio) \
			break; \
	pulses = sorted[keep - 1]; \
	for (m = keep - 1; m > k; m--) \
		sorted[m] = sorted[m - 1]; \
	sorted[k] = pulses;

// The pulses chosen before.
#define COPY(to, candidate) \
	for (j = 0; j < old_count; j++) \
	{ \
		to->positions[j] = candidate.positions[j]; \
		to->signs[j] = candidate.signs[j]; \
	}
// The new pulses after them: one at p; two at p (SAME); at p and q with equal signs (EQUAL); at p and q, the second one negative (OPPOSITE).
#define STORE_ONE(to, at) \
	to->positions[at] = p; \
	to->signs[at] = 1; \
	to->count = at + 1;
#define STORE_ENERGY(to, new_correlation, new_energy) \
	to->correlation = new_correlation; \
	to->energy = new_energy;
#define STORE_RATIO(to, new_correlation, new_energy) \
	STORE_ENERGY(to, new_correlation, new_energy) \
	to->ratio = ratio;
#define STORE_SAME(to, at) \
	to->positions[at] = to->positions[at + 1] = p; \
	to->signs[at] = to->signs[at + 1] = 1; \
	to->count = at + 2;
#define STORE_EQUAL(to, at) \
	to->positions[at] = p; \
	to->positions[at + 1] = q; \
	to->signs[at] = to->signs[at + 1] = 1; \
	to->count = at + 2;
#define STORE_OPPOSITE(to, at) \
	to->positions[at] = p; \
	to->positions[at + 1] = q; \
	to->signs[at] = 1; \
	to->signs[at + 1] = -1; \
	to->count = at + 2;

// The kept combinations go back to the caller's list; the ratio is left out, it is not needed anymore.
#define GIVE_BACK \
	for (i = 0; i < keep; i++) \
	{ \
		candidates[i].energy = sorted[i]->energy; \
		candidates[i].correlation = sorted[i]->correlation; \
		candidates[i].count = sorted[i]->count; \
		for (m = 0; m < sorted[i]->count; m++) \
		{ \
			candidates[i].positions[m] = sorted[i]->positions[m]; \
			candidates[i].signs[m] = sorted[i]->signs[m]; \
		} \
	}

// Correlates the target with the impulse response for every place of a pulse: how much of the target a pulse there gives.
// @retail 0x367d1a
void correlate_with_response(float *out, const float *target, const float *impulse, short count)
{
	short i, j;
	float sum;
	const float *response, *target_from;
	float *to = out;

	for (i = 0; i < count; i++, to++)
	{
		*to = 0.0f;
		sum = 0.0f;
		response = impulse;
		target_from = target + i;
		for (j = count - i; j != 0; j--)
			sum += *target_from++ * *response++;
		*to = sum;
	}
}

// In place of INSERT when only the best combination is kept: there is nothing to move.
#define KEEP_ONE

// The four macros below try all places for one or two pulses. A better combination goes to `pulses` or `to`; MAKE_ROOM is INSERT if several are
// kept in a sorted list, else KEEP_ONE. `limit` is the ratio that the next one must beat: that of the worst one kept.
// Two pulses on the first track, first both at p, then one at p and one at q, with equal signs and with opposite ones.
#define TRY_FIRST_PAIR(MAKE_ROOM, limit) \
	for (p = track[0]; p < end; p += step) \
	{ \
		correlation = TWICE(target[p]); \
		energy = FOUR_TIMES(matrix[p * k_most_part + p]); \
		square = correlation * correlation; \
		if (square > to_beat * energy) \
		{ \
			ratio = square / energy; \
			MAKE_ROOM \
			STORE_RATIO(pulses, correlation, energy) \
			STORE_SAME(pulses, 0) \
			to_beat = limit; \
		} \
		for (q = p + step; q < end; q += step) \
		{ \
			FIRST_PAIR \
			square = correlation * correlation; \
			if (square > to_beat * energy) \
			{ \
				ratio = square / energy; \
				MAKE_ROOM \
				STORE_RATIO(pulses, correlation, energy) \
				STORE_EQUAL(pulses, 0) \
				to_beat = limit; \
			} \
			square = correlation_opposite * correlation_opposite; \
			if (square > to_beat * energy_opposite) \
			{ \
				ratio = square / energy_opposite; \
				MAKE_ROOM \
				STORE_RATIO(pulses, correlation_opposite, energy_opposite) \
				STORE_OPPOSITE(pulses, 0) \
				to_beat = limit; \
			} \
		} \
	}

// Two more pulses with each of the combinations so far. STORE_RESULT is STORE_RATIO or STORE_ENERGY.
#define TRY_TWO_PULSES(to, STORE_RESULT, MAKE_ROOM, limit) \
	for (i = 0; i < count; i++) \
	{ \
		START(candidates[i]) \
		for (p = track[0]; p < end; p += step) \
		{ \
			ADD_SAME \
			square = correlation * correlation; \
			if (square > to_beat * energy) \
			{ \
				ratio = square / energy; \
				MAKE_ROOM \
				COPY(to, candidates[i]) \
				STORE_RESULT(to, correlation, energy) \
				STORE_SAME(to, old_count) \
				to_beat = limit; \
			} \
			for (q = p + step; q < end; q += step) \
			{ \
				ADD_PAIR \
				square = correlation * correlation; \
				if (square > to_beat * energy) \
				{ \
					ratio = square / energy; \
					MAKE_ROOM \
					COPY(to, candidates[i]) \
					STORE_RESULT(to, correlation, energy) \
					STORE_EQUAL(to, old_count) \
					to_beat = limit; \
				} \
				square = correlation_opposite * correlation_opposite; \
				if (square > to_beat * energy_opposite) \
				{ \
					ratio = square / energy_opposite; \
					MAKE_ROOM \
					COPY(to, candidates[i]) \
					STORE_RESULT(to, correlation_opposite, energy_opposite) \
					STORE_OPPOSITE(to, old_count) \
					to_beat = limit; \
				} \
			} \
		} \
	}

// Adds two pulses of one track to each of the `count` combinations kept so far (`candidates`), and keeps the best `keep`
// ones, the best first. Both pulses may be at the same place, then they have the same sign; at different places the second
// one is tried with both signs.
// The places of `track` must be the same distance apart. `mirror` tries the combinations with all signs turned too.
// `step_kind` tells which track it is; on the first one there are no combinations yet. On the last track tracks_search always
// keeps one, so the branch for more is never used there. track_search_one_pulse is built alike.
// @retail 0x367d6e
void track_search_two_pulses(const float *target, const float *matrix, const short *track, short place_count,
	short count, short keep, s_pulses *candidates, short mirror, short step_kind)
{
	s_pulses work[k_most_pulses];
	s_pulses *sorted[k_most_pulses];
	s_pulses *pulses;
	short step = track[1] - track[0];
	short end = track[place_count - 1] + 1;
	float to_beat, ratio, correlation, energy, square, old_correlation, old_energy;
	int i, j, k, m;
	short p, q, old_count;
	float correlation_opposite, energy_opposite, own_energies, cross_energy, change, first;
	const short *positions;
	const int *signs;

	START_TRACK
	// A single combination to keep, without a sorted list
	if (keep == 1)
	{
		pulses = sorted[0];
		if (step_kind == k_first_track)
		{
			TRY_FIRST_PAIR(KEEP_ONE, ratio)
		}
		if (step_kind == k_middle_track)
		{
			TRY_TWO_PULSES(pulses, STORE_RATIO, KEEP_ONE, ratio)
		}
		if (step_kind == k_last_track)
		{
			TRY_TWO_PULSES(pulses, STORE_RATIO, KEEP_ONE, ratio)
			pulses->ratio = to_beat;
		}
	}
	else
	{
		// Several combinations to keep: a better one goes into the sorted list (INSERT)
		if (step_kind == k_first_track)
		{
			TRY_FIRST_PAIR(INSERT, sorted[keep - 1]->ratio)
		}
		if (step_kind == k_middle_track)
		{
			TRY_TWO_PULSES(pulses, STORE_RATIO, INSERT, sorted[keep - 1]->ratio)
		}
		// On the last track only the best one is wanted
		if (step_kind == k_last_track)
		{
			TRY_TWO_PULSES(sorted[0], STORE_ENERGY, KEEP_ONE, ratio)
			sorted[0]->ratio = to_beat;
		}
	}
	GIVE_BACK
}

// The same for one pulse: on the first track, and with each of the combinations so far.
#define TRY_FIRST_PULSE(MAKE_ROOM, limit) \
	for (p = track[0]; p < end; p += step) \
	{ \
		correlation = target[p]; \
		energy = matrix[p * k_most_part + p]; \
		square = correlation * correlation; \
		if (square > to_beat * energy) \
		{ \
			ratio = square / energy; \
			MAKE_ROOM \
			STORE_RATIO(pulses, correlation, energy) \
			STORE_ONE(pulses, 0) \
			to_beat = limit; \
		} \
	}
#define TRY_ONE_PULSE(to, STORE_RESULT, MAKE_ROOM, limit) \
	for (i = 0; i < count; i++) \
	{ \
		START(candidates[i]) \
		for (p = track[0]; p < end; p += step) \
		{ \
			ADD_PULSE \
			square = correlation * correlation; \
			if (square > to_beat * energy) \
			{ \
				ratio = square / energy; \
				MAKE_ROOM \
				COPY(to, candidates[i]) \
				STORE_RESULT(to, correlation, energy) \
				STORE_ONE(to, old_count) \
				to_beat = limit; \
			} \
		} \
	}

// Adds one pulse of a track to each combination kept so far and keeps the best ones; see track_search_two_pulses.
// @retail 0x3693dc
void track_search_one_pulse(const float *target, const float *matrix, const short *track, short place_count,
	short count, short keep, s_pulses *candidates, short mirror, short step_kind)
{
	s_pulses work[k_most_pulses];
	s_pulses *sorted[k_most_pulses];
	s_pulses *pulses;
	short step = track[1] - track[0];
	short end = track[place_count - 1] + 1;
	float to_beat, ratio, correlation, energy, square, old_correlation, old_energy;
	int i, j, k, m;
	short p, old_count;
	const short *positions;
	const int *signs;

	START_TRACK
	// A single combination to keep
	if (keep == 1)
	{
		pulses = sorted[0];
		if (step_kind == k_first_track)
		{
			TRY_FIRST_PULSE(KEEP_ONE, ratio)
		}
		if (step_kind == k_middle_track)
		{
			TRY_ONE_PULSE(pulses, STORE_RATIO, KEEP_ONE, ratio)
		}
		if (step_kind == k_last_track)
		{
			TRY_ONE_PULSE(pulses, STORE_RATIO, KEEP_ONE, ratio)
			pulses->ratio = to_beat;
		}
	}
	else
	{
		// Several of them, in a sorted list
		if (step_kind == k_first_track)
		{
			TRY_FIRST_PULSE(INSERT, sorted[keep - 1]->ratio)
		}
		if (step_kind == k_middle_track)
		{
			TRY_ONE_PULSE(pulses, STORE_RATIO, INSERT, sorted[keep - 1]->ratio)
		}
		if (step_kind == k_last_track)
		{
			TRY_ONE_PULSE(sorted[0], STORE_ENERGY, KEEP_ONE, ratio)
			sorted[0]->ratio = to_beat;
		}
	}
	GIVE_BACK
}

// Makes the code of one or two pulses of a track with `track_size` places; `positions` count along the track. For one pulse
// it is a bit for the sign (1 is positive) above the place. For two it is one such bit above both places, and the order of
// the places tells whether the signs are equal: with the smaller place first they are opposite, and the bit is that of the
// pulse at the smaller place. Returns k_wmav_unexpected for another count. pulse_from_code is the reverse, if track_size is a
// power of two and two pulses at the same place have the same sign.
// @retail 0x369c90
HRESULT pulse_to_code(const short *positions, const short *signs, short track_size, short count, short *index)
{
	short sign;

	if (count == 2)
	{
		if (signs[0] != signs[1])
		{
			if (positions[0] < positions[1])
			{
				sign = 1;
				if (signs[0] < 0)
					sign = 0;
				*index = (short)(sign * track_size + positions[0]) * track_size + positions[1];
			}
			else
			{
				sign = 1;
				if (signs[1] < 0)
					sign = 0;
				*index = (short)(sign * track_size + positions[1]) * track_size + positions[0];
			}
		}
		else
		{
			sign = 1;
			if (signs[0] < 0)
				sign = 0;
			if (positions[0] >= positions[1])
				*index = (short)(sign * track_size + positions[0]) * track_size + positions[1];
			else
				*index = (short)(sign * track_size + positions[1]) * track_size + positions[0];
		}
	}
	else if (count == 1)
	{
		sign = 1;
		if (signs[0] < 0)
			sign = 0;
		*index = sign * track_size + positions[0];
	}
	else
		return k_wmav_unexpected;
	return k_wmav_ok;
}

// For tracks_search: one product of the response and the target, on the stack of floats. The numbers count values from esi and from edx on.
#define PRODUCT(of_impulse, of_target) \
	__asm fld dword ptr [esi + (of_impulse) * 4] \
	__asm fmul dword ptr [edx + (of_target) * 4]

// Searches the places of a track for its one or two pulses. `old_count` combinations of the tracks before are there, with `mirror` once more with
// all signs turned, and `keep` go on from here. The function ends if the track shall get another number of pulses.
#define SEARCH_TRACK(track, old_count, keep, mirror, step_kind) \
	if (pulse_counts[track] == 2) \
		track_search_two_pulses(filtered, matrix, tracks[track], place_counts[track], old_count, keep, candidates, mirror, step_kind); \
	else if (pulse_counts[track] == 1) \
		track_search_one_pulse(filtered, matrix, tracks[track], place_counts[track], old_count, keep, candidates, mirror, step_kind); \
	else \
		return k_wmav_fail;

// Finds the pulses that meet the target best, among the combinations that it tries. `code` receives the code vector of `count` values, at
// most k_most_part, and `gain` its best gain, which may be negative; the first entry of `candidates` receives the pulses.
//
// For each of the tracks, at least two, the caller gives its places (`tracks`), at least two in rising order and the same distance apart, how
// many there are (`place_counts`), how many pulses it gets (1 or 2), and how many combinations go on from it (`keep_counts`), at least one
// and not more than there are to find, since the whole list is copied; that is not used for the last track. All tracks together may have
// k_most_pulses pulses. `candidates` needs room for twice the most combinations that go on, since each comes with all signs turned too: with
// k_most_pulses entries that is ten.
//
// Returns k_wmav_fail for another number of pulses on a track, or with SSE if `count` is not a multiple of 4. As in the original nothing
// checks that SSE needs 8 samples or more: with 4 it would read and write in front of its arrays; all callers have 20 or more.
// @retail 0x369d4b
HRESULT tracks_search(const float *target, const float *impulse, short count, float *code, float *gain, const short *const *tracks,
	const short *place_counts, short track_count, const short *pulse_counts, const short *keep_counts, s_pulses *candidates)
{
	float filtered[k_most_part];
	float matrix[k_most_part * k_most_part];
	int quarter, upper_row, lower_offset, upper_column;
	int i;
	float energy, value;

	// 1. The target's correlation with the response at each place, as in correlate_with_response. With SSE from the end to the start, four places
	// at a time: first the products that not all four have, with the processor's stack of floats, then four products at once. In C:
	//
	//	for (place = count - 4; place >= 0; place -= 4)
	//	{
	//		for (k = 0; k < 4; k++)                           // PRODUCT, the last place first
	//			filtered[place + k] = impulse[0] * target[place + k] + .. + impulse[3 - k] * target[place + 3];
	//		for (n = 4; place + n < count; n++)               // add_four
	//			for (k = 0; k < 4; k++)
	//				filtered[place + k] += impulse[n - k] * target[place + n];
	//	}
	if (cpu_has_sse())
	{
		if (count % 4)
			return k_wmav_fail;
		quarter = count / 4;
		__asm
		{
			// The last four places, which have no other products. edx points to the target at the first of the four places, edi to the results
			mov esi, impulse
			mov ebx, target
			movsx eax, count
			sub eax, 4
			lea edx, [ebx + eax * 4]
			PRODUCT(0, 3)
			PRODUCT(0, 2)
			PRODUCT(1, 3)
			lea ebx, filtered
			movsx eax, count
			faddp st(1), st
			PRODUCT(0, 1)
			PRODUCT(1, 2)
			PRODUCT(2, 3)
			sub eax, 4
			lea edi, [ebx + eax * 4]
			faddp st(1), st
			faddp st(1), st
			PRODUCT(0, 0)
			PRODUCT(1, 1)
			PRODUCT(2, 2)
			PRODUCT(3, 3)
			mov ecx, 1
			sub edx, 0x10
			faddp st(1), st
			faddp st(1), st
			faddp st(1), st
			fstp dword ptr [edi]
			fstp dword ptr [edi + 4]
			fstp dword ptr [edi + 8]
			fstp dword ptr [edi + 0xc]
		next_four:              // the four places in front of them, ecx times four values from the end
			PRODUCT(0, 3)
			sub edi, 0x10
			PRODUCT(0, 2)
			PRODUCT(1, 3)
			faddp st(1), st
			PRODUCT(0, 1)
			PRODUCT(1, 2)
			PRODUCT(2, 3)
			faddp st(1), st
			faddp st(1), st
			PRODUCT(0, 0)
			PRODUCT(1, 1)
			PRODUCT(2, 2)
			PRODUCT(3, 3)
			add esi, 4
			mov ebx, edx
			add ebx, 0x10
			faddp st(1), st
			sub edx, 0x10
			faddp st(1), st
			mov eax, ecx
			faddp st(1), st
			shl eax, 2
			fstp dword ptr [edi]
			fstp dword ptr [edi + 4]
			fstp dword ptr [edi + 8]
			fstp dword ptr [edi + 0xc]
			movups xmm7, [edi]
		add_four:               // one value of the target times four of the response, in turned order
			movups xmm0, [esi]
			shufps xmm0, xmm0, 0x1b
			movss xmm1, dword ptr [ebx]
			shufps xmm1, xmm1, 0
			mulps xmm0, xmm1
			add esi, 4
			add ebx, 4
			dec eax
			addps xmm7, xmm0
			jne add_four
			mov esi, impulse
			inc ecx
			cmp ecx, quarter
			movups [edi], xmm7
			jl next_four
		}
	}
	else
		correlate_with_response(filtered, target, impulse, count);
	energy = 0.0f;
	// 2. The products of the responses at each pair of places. The diagonal: the energy of a response that is cut off at the end of the
	// part
	for (i = 0; i < count; i++)
	{
		value = impulse[i];
		energy += value * value;
		matrix[(count - 1 - i) * k_most_part + (count - 1 - i)] = energy;
	}
	// The other diagonals, each from its end to its start: a product is the one behind it on the diagonal plus one term. It is written to both
	// halves of the matrix: ebx is its place in the lower one, lower_offset + i at first, and edx in the upper one, upper_row + upper_column at
	// first. In C, with ecx for `apart`:
	//
	//	for (apart = 1; apart < count; apart++)
	//	{
	//		sum = 0;
	//		for (n = 0, p = count - 1; n < count - apart; n++, p--)
	//		{
	//			sum += impulse[n] * impulse[n + apart];
	//			matrix[p - apart][p] = matrix[p][p - apart] = sum;
	//		}
	//	}
	i = count - 1;
	upper_column = i + k_most_part + 1;
	upper_row = i * k_most_frame_samples / 2;      // a row of the matrix has half a frame
	lower_offset = upper_row + k_most_part + 1;
	__asm
	{
		mov esi, impulse
		lea edi, matrix
		mov ecx, 1
	next_diagonal:
		fldz
		mov ebx, i
		dec ebx
		mov i, ebx
		add ebx, lower_offset
		mov edx, upper_row
		sub edx, k_most_part
		mov upper_row, edx
		add edx, upper_column
		movsx eax, count
		sub eax, ecx
	next_column:
		fld dword ptr [esi]
		fmul dword ptr [esi + ecx * 4]
		add esi, 4
		sub edx, k_most_part + 1
		sub ebx, k_most_part + 1
		faddp st(1), st
		fst dword ptr [edi + edx * 4]
		dec eax
		fst dword ptr [edi + ebx * 4]
		jne next_column
		mov esi, impulse
		inc ecx
		cmp cx, count
		fstp st(0)
		jl next_diagonal
	}
	// 3. Track by track. The first one has no combinations to go on from, and of the last one only the best combination is kept
	SEARCH_TRACK(0, 0, keep_counts[0], 0, k_first_track)
	for (i = 1; i < track_count - 1; i++)
	{
		SEARCH_TRACK(i, keep_counts[i - 1], keep_counts[i], 1, k_middle_track)
	}
	SEARCH_TRACK(track_count - 1, keep_counts[track_count - 2], 1, 1, k_last_track)
	// 4. The gain, and the code vector from the pulses
	if (candidates->energy > 0.0f)
		*gain = candidates->correlation / candidates->energy;
	else
		*gain = 0.0f;
	for (i = 0; i < count; i++)
		code[i] = 0.0f;
	for (i = 0; i < candidates->count; i++)
	{
		if (candidates->positions[i] >= 0)
			code[candidates->positions[i]] += candidates->signs[i];
	}
	return k_wmav_ok;
}
