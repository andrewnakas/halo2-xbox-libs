// The search for the pulses of a part: begin with tracks_search, at the end. It goes from track to track, adds one or two pulses at a time and
// keeps the best combinations; the best has the largest correlation * correlation / energy.
// Words: `target` is the target's correlation with the filter's response, a value for each place of a pulse; `matrix` holds the products of the
// responses at each pair of places, k_most_part values a row. p and q are the places of the pulses that a step adds. The first pulse of a step
// is always tried as a positive one: instead of a negative one the combination so far is tried with all signs turned (MIRROR), and in the
// end the gain may come out negative.
// @flags /O1 /Oi
#include "wmav_lib.h"
#include "layout_checks.h"

#define k_most_pulses 20            // of a part, and combinations that can be kept

typedef struct                  // 0x94 bytes: pulses chosen so far
{
	short positions[k_most_pulses];         // 0x0
	short count;                 // 0x28
	int signs[k_most_pulses];               // 0x2c
	float correlation;           // 0x7c  of the pulses with the target
	int unknown_80[2];           // never used
	float energy;                // 0x88  of the filtered pulses
	float ratio;                 // 0x8c  correlation * correlation / energy
	int unknown_90;              // never used
} s_pulses;
CHECK_SIZE(s_pulses, 0x94);

#define k_most_part 80                 // most samples of a part

// `step_kind` of a search: which track it is
#define k_first_track 0
#define k_middle_track 1
#define k_last_track 2             // only the best combination is kept

// Every candidate again with all signs turned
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

// What the pulses chosen before give
#define START(candidate) \
	old_count = candidate.count; \
	old_correlation = candidate.correlation; \
	old_energy = candidate.energy; \
	positions = candidate.positions; \
	signs = candidate.signs;

// One more pulse at p: correlation and energy with it. The energy grows by its own and by twice its product with each pulse before.
#define ADD_PULSE \
	correlation = old_correlation + target[p]; \
	energy = old_energy + matrix[p * k_most_part + p]; \
	for (j = 0; j < old_count; j++) \
		energy += (matrix[positions[j] * k_most_part + p] * 2.0f) * signs[j];

// The worst of the kept combinations makes room, the list stays sorted by ratio
#define INSERT \
	for (k = keep - 1; k >= 1; k--) \
		if (ratio < sorted[k - 1]->ratio) \
			break; \
	pulses = sorted[keep - 1]; \
	for (m = keep - 1; m > k; m--) \
		sorted[m] = sorted[m - 1]; \
	sorted[k] = pulses;

// The pulses chosen before
#define COPY(to, candidate) \
	for (j = 0; j < old_count; j++) \
	{ \
		to->positions[j] = candidate.positions[j]; \
		to->signs[j] = candidate.signs[j]; \
	}
// The new pulses behind them: one at p; two at p (SAME); at p and q with equal signs; at p and q, the second one negative
#define STORE_ONE(to, at) \
	to->positions[at] = p; \
	to->signs[at] = 1; \
	to->count = at + 1;
#define STORE_RATIO(to, new_correlation, new_energy) \
	to->correlation = new_correlation; \
	to->energy = new_energy; \
	to->ratio = ratio;
#define STORE_ENERGY(to, new_correlation, new_energy) \
	to->correlation = new_correlation; \
	to->energy = new_energy;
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

int cpu_has_sse(void);

// Correlation of the target with the impulse response, for every place of a pulse: how much of the target a pulse there gives.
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

// Adds two pulses of one track, which may stand at the same place, to each of the `count` combinations kept so far (`candidates`), and
// keeps the best `keep` ones, the best first. `mirror` tries the combinations with all signs turned too; `step_kind` is k_first_track
// (nothing is kept yet) and so on. The second pulse is tried with both signs. track_search_one_pulse is built alike.
// @retail 0x367d6e
void track_search_two_pulses(const float *target, const float *matrix, const short *track, short track_count,
	short count, short keep, s_pulses *candidates, short mirror, short step_kind)
{
	s_pulses work[k_most_pulses];
	s_pulses *sorted[k_most_pulses];
	s_pulses *pulses;
	short step = track[1] - track[0];
	short end = track[track_count - 1] + 1;
	float best, ratio, correlation, energy, square, old_correlation, old_energy;
	int i, j, k, m;
	short p, q, old_count;
	float correlation_opposite, energy_opposite, own_energies, cross_energy, change, first;
	const short *positions;
	const int *signs;

	if (mirror)
	{
		MIRROR(candidates, count)
	}
	// `best` is what a new combination must beat: the ratio of the worst one that is kept
	ratio = k_lowest_float;
	for (i = 0; i < keep; i++)
	{
		sorted[i] = &work[i];
		work[i].ratio = ratio;
	}
	best = ratio;
	// The same three loops twice: here for a single combination to keep, without a sorted list, below for several
	if (keep == 1)
	{
		pulses = sorted[0];
		if (step_kind == k_first_track)
		{
			for (p = track[0]; p < end; p += step)
			{
				// both pulses at p: twice the height, four times the energy
				correlation = (float)(target[p] * 2.0f);
				energy = (float)(matrix[p * k_most_part + p] * 4.0f);
				square = correlation * correlation;
				if (square > best * energy)
				{
					ratio = square / energy;
					STORE_RATIO(pulses, correlation, energy)
					STORE_SAME(pulses, 0)
					best = ratio;
				}
				// one at p and one at q, with equal signs and with opposite ones
				for (q = p + step; q < end; q += step)
				{
					first = target[p];
					correlation_opposite = first - target[q];
					correlation = first + target[q];
					own_energies = matrix[p * k_most_part + p] + matrix[q * k_most_part + q];
					cross_energy = matrix[p * k_most_part + q] * 2.0f;
					energy_opposite = own_energies - cross_energy;
					energy = own_energies + cross_energy;
					square = correlation * correlation;
					if (square > best * energy)
					{
						ratio = square / energy;
						STORE_RATIO(pulses, correlation, energy)
						STORE_EQUAL(pulses, 0)
						best = ratio;
					}
					square = correlation_opposite * correlation_opposite;
					if (square > best * energy_opposite)
					{
						ratio = square / energy_opposite;
						STORE_RATIO(pulses, correlation_opposite, energy_opposite)
						STORE_OPPOSITE(pulses, 0)
						best = ratio;
					}
				}
			}
		}
		if (step_kind == k_middle_track)
		{
			for (i = 0; i < count; i++)
			{
				START(candidates[i])
				for (p = track[0]; p < end; p += step)
				{
					correlation = (float)(target[p] * 2.0f) + old_correlation;
					energy = (float)(matrix[p * k_most_part + p] * 4.0f) + old_energy;
					for (j = 0; j < old_count; j++)
						energy += (matrix[positions[j] * k_most_part + p] * 4.0f) * signs[j];
					square = correlation * correlation;
					if (square > best * energy)
					{
						ratio = square / energy;
						COPY(pulses, candidates[i])
						STORE_RATIO(pulses, correlation, energy)
						STORE_SAME(pulses, old_count)
						best = ratio;
					}
					for (q = p + step; q < end; q += step)
					{
						correlation_opposite = (old_correlation + target[p]) - target[q];
						correlation = (old_correlation + target[p]) + target[q];
						own_energies = (old_energy + matrix[p * k_most_part + p]) + matrix[q * k_most_part + q];
						cross_energy = matrix[p * k_most_part + q] * 2.0f;
						energy_opposite = own_energies - cross_energy;
						energy = own_energies + cross_energy;
						for (j = 0; j < old_count; j++)
						{
							change = (matrix[positions[j] * k_most_part + p] * 2.0f) * signs[j];
							energy += change;
							energy_opposite += change;
							change = (matrix[positions[j] * k_most_part + q] * 2.0f) * signs[j];
							energy += change;
							energy_opposite -= change;
						}
						square = correlation * correlation;
						if (square > best * energy)
						{
							ratio = square / energy;
							COPY(pulses, candidates[i])
							STORE_RATIO(pulses, correlation, energy)
							STORE_EQUAL(pulses, old_count)
							best = ratio;
						}
						square = correlation_opposite * correlation_opposite;
						if (square > best * energy_opposite)
						{
							ratio = square / energy_opposite;
							COPY(pulses, candidates[i])
							STORE_RATIO(pulses, correlation_opposite, energy_opposite)
							STORE_OPPOSITE(pulses, old_count)
							best = ratio;
						}
					}
				}
			}
		}
		if (step_kind == k_last_track)
		{
			for (i = 0; i < count; i++)
			{
				START(candidates[i])
				for (p = track[0]; p < end; p += step)
				{
					correlation = (float)(target[p] * 2.0f) + old_correlation;
					energy = (float)(matrix[p * k_most_part + p] * 4.0f) + old_energy;
					for (j = 0; j < old_count; j++)
						energy += (matrix[positions[j] * k_most_part + p] * 4.0f) * signs[j];
					square = correlation * correlation;
					if (square > best * energy)
					{
						ratio = square / energy;
						COPY(pulses, candidates[i])
						STORE_RATIO(pulses, correlation, energy)
						STORE_SAME(pulses, old_count)
						best = ratio;
					}
					for (q = p + step; q < end; q += step)
					{
						correlation_opposite = (old_correlation + target[p]) - target[q];
						correlation = (old_correlation + target[p]) + target[q];
						own_energies = (old_energy + matrix[p * k_most_part + p]) + matrix[q * k_most_part + q];
						cross_energy = matrix[p * k_most_part + q] * 2.0f;
						energy_opposite = own_energies - cross_energy;
						energy = own_energies + cross_energy;
						for (j = 0; j < old_count; j++)
						{
							change = (matrix[positions[j] * k_most_part + p] * 2.0f) * signs[j];
							energy += change;
							energy_opposite += change;
							change = (matrix[positions[j] * k_most_part + q] * 2.0f) * signs[j];
							energy += change;
							energy_opposite -= change;
						}
						square = correlation * correlation;
						if (square > best * energy)
						{
							ratio = square / energy;
							COPY(pulses, candidates[i])
							STORE_RATIO(pulses, correlation, energy)
							STORE_EQUAL(pulses, old_count)
							best = ratio;
						}
						square = correlation_opposite * correlation_opposite;
						if (square > best * energy_opposite)
						{
							ratio = square / energy_opposite;
							COPY(pulses, candidates[i])
							STORE_RATIO(pulses, correlation_opposite, energy_opposite)
							STORE_OPPOSITE(pulses, old_count)
							best = ratio;
						}
					}
				}
			}
			pulses->ratio = best;
		}
	}
	else
	{
		// several combinations to keep: a better one goes into the sorted list (INSERT)
		if (step_kind == k_first_track)
		{
			for (p = track[0]; p < end; p += step)
			{
				correlation = (float)(target[p] * 2.0f);
				energy = (float)(matrix[p * k_most_part + p] * 4.0f);
				square = correlation * correlation;
				if (square > best * energy)
				{
					ratio = square / energy;
					INSERT
					STORE_RATIO(pulses, correlation, energy)
					STORE_SAME(pulses, 0)
					best = sorted[keep - 1]->ratio;
				}
				for (q = p + step; q < end; q += step)
				{
					first = target[p];
					correlation_opposite = first - target[q];
					correlation = first + target[q];
					own_energies = matrix[p * k_most_part + p] + matrix[q * k_most_part + q];
					cross_energy = matrix[p * k_most_part + q] * 2.0f;
					energy_opposite = own_energies - cross_energy;
					energy = own_energies + cross_energy;
					square = correlation * correlation;
					if (square > best * energy)
					{
						ratio = square / energy;
						INSERT
						STORE_RATIO(pulses, correlation, energy)
						STORE_EQUAL(pulses, 0)
						best = sorted[keep - 1]->ratio;
					}
					square = correlation_opposite * correlation_opposite;
					if (square > best * energy_opposite)
					{
						ratio = square / energy_opposite;
						INSERT
						STORE_RATIO(pulses, correlation_opposite, energy_opposite)
						STORE_OPPOSITE(pulses, 0)
						best = sorted[keep - 1]->ratio;
					}
				}
			}
		}
		if (step_kind == k_middle_track)
		{
			for (i = 0; i < count; i++)
			{
				START(candidates[i])
				for (p = track[0]; p < end; p += step)
				{
					correlation = (float)(target[p] * 2.0f) + old_correlation;
					energy = (float)(matrix[p * k_most_part + p] * 4.0f) + old_energy;
					for (j = 0; j < old_count; j++)
						energy += (matrix[positions[j] * k_most_part + p] * 4.0f) * signs[j];
					square = correlation * correlation;
					if (square > best * energy)
					{
						ratio = square / energy;
						INSERT
						COPY(pulses, candidates[i])
						STORE_RATIO(pulses, correlation, energy)
						STORE_SAME(pulses, old_count)
						best = sorted[keep - 1]->ratio;
					}
					for (q = p + step; q < end; q += step)
					{
						correlation_opposite = (old_correlation + target[p]) - target[q];
						correlation = (old_correlation + target[p]) + target[q];
						own_energies = (old_energy + matrix[p * k_most_part + p]) + matrix[q * k_most_part + q];
						cross_energy = matrix[p * k_most_part + q] * 2.0f;
						energy_opposite = own_energies - cross_energy;
						energy = own_energies + cross_energy;
						for (j = 0; j < old_count; j++)
						{
							change = (matrix[positions[j] * k_most_part + p] * 2.0f) * signs[j];
							energy += change;
							energy_opposite += change;
							change = (matrix[positions[j] * k_most_part + q] * 2.0f) * signs[j];
							energy += change;
							energy_opposite -= change;
						}
						square = correlation * correlation;
						if (square > best * energy)
						{
							ratio = square / energy;
							INSERT
							COPY(pulses, candidates[i])
							STORE_RATIO(pulses, correlation, energy)
							STORE_EQUAL(pulses, old_count)
							best = sorted[keep - 1]->ratio;
						}
						square = correlation_opposite * correlation_opposite;
						if (square > best * energy_opposite)
						{
							ratio = square / energy_opposite;
							INSERT
							COPY(pulses, candidates[i])
							STORE_RATIO(pulses, correlation_opposite, energy_opposite)
							STORE_OPPOSITE(pulses, old_count)
							best = sorted[keep - 1]->ratio;
						}
					}
				}
			}
		}
		// on the last track only the best one is wanted
		if (step_kind == k_last_track)
		{
			for (i = 0; i < count; i++)
			{
				START(candidates[i])
				for (p = track[0]; p < end; p += step)
				{
					correlation = (float)(target[p] * 2.0f) + old_correlation;
					energy = (float)(matrix[p * k_most_part + p] * 4.0f) + old_energy;
					for (j = 0; j < old_count; j++)
						energy += (matrix[positions[j] * k_most_part + p] * 4.0f) * signs[j];
					square = correlation * correlation;
					if (square > best * energy)
					{
						ratio = square / energy;
						COPY(sorted[0], candidates[i])
						STORE_ENERGY(sorted[0], correlation, energy)
						STORE_SAME(sorted[0], old_count)
						best = ratio;
					}
					for (q = p + step; q < end; q += step)
					{
						correlation_opposite = (old_correlation + target[p]) - target[q];
						correlation = (old_correlation + target[p]) + target[q];
						own_energies = (old_energy + matrix[p * k_most_part + p]) + matrix[q * k_most_part + q];
						cross_energy = matrix[p * k_most_part + q] * 2.0f;
						energy_opposite = own_energies - cross_energy;
						energy = own_energies + cross_energy;
						for (j = 0; j < old_count; j++)
						{
							change = (matrix[positions[j] * k_most_part + p] * 2.0f) * signs[j];
							energy += change;
							energy_opposite += change;
							change = (matrix[positions[j] * k_most_part + q] * 2.0f) * signs[j];
							energy += change;
							energy_opposite -= change;
						}
						square = correlation * correlation;
						if (square > best * energy)
						{
							ratio = square / energy;
							COPY(sorted[0], candidates[i])
							STORE_ENERGY(sorted[0], correlation, energy)
							STORE_EQUAL(sorted[0], old_count)
							best = ratio;
						}
						square = correlation_opposite * correlation_opposite;
						if (square > best * energy_opposite)
						{
							ratio = square / energy_opposite;
							COPY(sorted[0], candidates[i])
							STORE_ENERGY(sorted[0], correlation_opposite, energy_opposite)
							STORE_OPPOSITE(sorted[0], old_count)
							best = ratio;
						}
					}
				}
			}
			sorted[0]->ratio = best;
		}
	}
	for (i = 0; i < keep; i++)
	{
		// back to the caller's list; the ratio is left out, nobody needs it any more
		candidates[i].energy = sorted[i]->energy;
		candidates[i].correlation = sorted[i]->correlation;
		candidates[i].count = sorted[i]->count;
		for (m = 0; m < sorted[i]->count; m++)
		{
			candidates[i].positions[m] = sorted[i]->positions[m];
			candidates[i].signs[m] = sorted[i]->signs[m];
		}
	}
}

// Adds one pulse of a track to each combination kept so far and keeps the best ones; see track_search_two_pulses.
// @retail 0x3693dc
void track_search_one_pulse(const float *target, const float *matrix, const short *track, short track_count,
	short count, short keep, s_pulses *candidates, short mirror, short step_kind)
{
	s_pulses work[k_most_pulses];
	s_pulses *sorted[k_most_pulses];
	s_pulses *pulses;
	short step = track[1] - track[0];
	short end = track[track_count - 1] + 1;
	float best, ratio, correlation, energy, square, old_correlation, old_energy;
	int i, j, k, m;
	short p, old_count;
	const short *positions;
	const int *signs;

	if (mirror)
	{
		MIRROR(candidates, count)
	}
	// what a new combination must beat
	ratio = k_lowest_float;
	for (i = 0; i < keep; i++)
	{
		sorted[i] = &work[i];
		work[i].ratio = ratio;
	}
	best = ratio;
	// a single combination to keep
	if (keep == 1)
	{
		pulses = sorted[0];
		if (step_kind == k_first_track)
		{
			for (p = track[0]; p < end; p += step)
			{
				correlation = target[p];
				energy = matrix[p * k_most_part + p];
				square = correlation * correlation;
				if (square > best * energy)
				{
					ratio = square / energy;
					STORE_RATIO(pulses, correlation, energy)
					STORE_ONE(pulses, 0)
					best = ratio;
				}
			}
		}
		if (step_kind == k_middle_track)
		{
			for (i = 0; i < count; i++)
			{
				START(candidates[i])
				for (p = track[0]; p < end; p += step)
				{
					ADD_PULSE
					square = correlation * correlation;
					if (square > best * energy)
					{
						ratio = square / energy;
						COPY(pulses, candidates[i])
						STORE_RATIO(pulses, correlation, energy)
						STORE_ONE(pulses, old_count)
						best = ratio;
					}
				}
			}
		}
		if (step_kind == k_last_track)
		{
			for (i = 0; i < count; i++)
			{
				START(candidates[i])
				for (p = track[0]; p < end; p += step)
				{
					ADD_PULSE
					square = correlation * correlation;
					if (square > best * energy)
					{
						ratio = square / energy;
						COPY(pulses, candidates[i])
						STORE_RATIO(pulses, correlation, energy)
						STORE_ONE(pulses, old_count)
						best = ratio;
					}
				}
			}
			pulses->ratio = best;
		}
	}
	else
	{
		// several of them, in a sorted list
		if (step_kind == k_first_track)
		{
			for (p = track[0]; p < end; p += step)
			{
				correlation = target[p];
				energy = matrix[p * k_most_part + p];
				square = correlation * correlation;
				if (square > best * energy)
				{
					ratio = square / energy;
					INSERT
					STORE_RATIO(pulses, correlation, energy)
					STORE_ONE(pulses, 0)
					best = sorted[keep - 1]->ratio;
				}
			}
		}
		if (step_kind == k_middle_track)
		{
			for (i = 0; i < count; i++)
			{
				START(candidates[i])
				for (p = track[0]; p < end; p += step)
				{
					ADD_PULSE
					square = correlation * correlation;
					if (square > best * energy)
					{
						ratio = square / energy;
						INSERT
						COPY(pulses, candidates[i])
						STORE_RATIO(pulses, correlation, energy)
						STORE_ONE(pulses, old_count)
						best = sorted[keep - 1]->ratio;
					}
				}
			}
		}
		if (step_kind == k_last_track)
		{
			for (i = 0; i < count; i++)
			{
				START(candidates[i])
				for (p = track[0]; p < end; p += step)
				{
					ADD_PULSE
					square = correlation * correlation;
					if (square > best * energy)
					{
						ratio = square / energy;
						COPY(sorted[0], candidates[i])
						STORE_ENERGY(sorted[0], correlation, energy)
						STORE_ONE(sorted[0], old_count)
						best = ratio;
					}
				}
			}
			sorted[0]->ratio = best;
		}
	}
	for (i = 0; i < keep; i++)
	{
		// back to the caller's list
		candidates[i].energy = sorted[i]->energy;
		candidates[i].correlation = sorted[i]->correlation;
		candidates[i].count = sorted[i]->count;
		for (m = 0; m < sorted[i]->count; m++)
		{
			candidates[i].positions[m] = sorted[i]->positions[m];
			candidates[i].signs[m] = sorted[i]->signs[m];
		}
	}
}

// The code of one or two pulses of a track with `step` places: a bit for the sign (1 is positive), then the places, in the order that tells
// whether the signs are equal: the smaller place first means opposite signs, and the bit is that of the pulse at the smaller place.
// k_wmav_unexpected for other counts. pulse_from_code is the reverse.
// @retail 0x369c90
HRESULT pulse_to_code(const short *positions, const short *signs, short step, short count, short *index)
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
				*index = (short)(sign * step + positions[0]) * step + positions[1];
			}
			else
			{
				sign = 1;
				if (signs[1] < 0)
					sign = 0;
				*index = (short)(sign * step + positions[1]) * step + positions[0];
			}
		}
		else
		{
			sign = 1;
			if (signs[0] < 0)
				sign = 0;
			if (positions[0] >= positions[1])
				*index = (short)(sign * step + positions[0]) * step + positions[1];
			else
				*index = (short)(sign * step + positions[1]) * step + positions[0];
		}
	}
	else if (count == 1)
	{
		sign = 1;
		if (signs[0] < 0)
			sign = 0;
		*index = sign * step + positions[0];
	}
	else
		return k_wmav_unexpected;
	return k_wmav_ok;
}

// Finds the pulses of a part: `code` receives the code vector of `count` values, `gain` its best gain, which may be negative, `candidates`
// (room for at least 20) in its first entry the pulses. For each of the `number` tracks the caller gives its places, their count, the count
// of its pulses (1 or 2) and how many combinations to keep behind it. k_wmav_fail for a track with other counts of pulses, or with SSE a
// count of samples that is no multiple of 4.
// @retail 0x369d4b
HRESULT tracks_search(const float *target, const float *impulse, short count, float *code, float *gain, const short *const *tracks,
	const short *track_counts, short number, const short *pulse_counts, const short *keep_counts, s_pulses *candidates)
{
	float filtered[k_most_part];
	float matrix[k_most_part * k_most_part];
	int quarter, row, before, column;
	int i;
	float energy, value;

	// 1. The target's correlation with the response at each place. With SSE from the end to the start, four places at a time: first the
	// last few products with the processor's stack of floats, then four products at once.
	if (cpu_has_sse())
	{
		if (count % 4)
			return k_wmav_fail;
		quarter = count / 4;
		__asm
		{
			mov esi, impulse
			mov ebx, target
			movsx eax, count
			sub eax, 4
			lea edx, [ebx + eax * 4]
			fld dword ptr [esi]
			fmul dword ptr [edx + 0xc]
			fld dword ptr [esi]
			fmul dword ptr [edx + 8]
			fld dword ptr [esi + 4]
			fmul dword ptr [edx + 0xc]
			lea ebx, filtered
			movsx eax, count
			faddp st(1), st
			fld dword ptr [esi]
			fmul dword ptr [edx + 4]
			fld dword ptr [esi + 4]
			fmul dword ptr [edx + 8]
			fld dword ptr [esi + 8]
			fmul dword ptr [edx + 0xc]
			sub eax, 4
			lea edi, [ebx + eax * 4]
			faddp st(1), st
			faddp st(1), st
			fld dword ptr [esi]
			fmul dword ptr [edx]
			fld dword ptr [esi + 4]
			fmul dword ptr [edx + 4]
			fld dword ptr [esi + 8]
			fmul dword ptr [edx + 8]
			fld dword ptr [esi + 0xc]
			fmul dword ptr [edx + 0xc]
			mov ecx, 1
			sub edx, 0x10
			faddp st(1), st
			faddp st(1), st
			faddp st(1), st
			fstp dword ptr [edi]
			fstp dword ptr [edi + 4]
			fstp dword ptr [edi + 8]
			fstp dword ptr [edi + 0xc]
		next_four:
			fld dword ptr [esi]
			fmul dword ptr [edx + 0xc]
			sub edi, 0x10
			fld dword ptr [esi]
			fmul dword ptr [edx + 8]
			fld dword ptr [esi + 4]
			fmul dword ptr [edx + 0xc]
			faddp st(1), st
			fld dword ptr [esi]
			fmul dword ptr [edx + 4]
			fld dword ptr [esi + 4]
			fmul dword ptr [edx + 8]
			fld dword ptr [esi + 8]
			fmul dword ptr [edx + 0xc]
			faddp st(1), st
			faddp st(1), st
			fld dword ptr [esi]
			fmul dword ptr [edx]
			fld dword ptr [esi + 4]
			fmul dword ptr [edx + 4]
			fld dword ptr [esi + 8]
			fmul dword ptr [edx + 8]
			fld dword ptr [esi + 0xc]
			fmul dword ptr [edx + 0xc]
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
		add_four:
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
	// The other diagonals, one after the other, each from its end to its start: a product is the one below it plus one term. Both halves of
	// the matrix are written.
	i = count - 1;
	column = i + k_most_part + 1;
	row = i * (k_most_part * 2) / 2;
	before = row + k_most_part + 1;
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
		add ebx, before
		mov edx, row
		sub edx, k_most_part
		mov row, edx
		add edx, column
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
	// 3. Track by track
	if (pulse_counts[0] == 2)
		track_search_two_pulses(filtered, matrix, tracks[0], track_counts[0], 0, keep_counts[0], candidates, 0, k_first_track);
	else if (pulse_counts[0] == 1)
		track_search_one_pulse(filtered, matrix, tracks[0], track_counts[0], 0, keep_counts[0], candidates, 0, k_first_track);
	else
		return k_wmav_fail;
	for (i = 1; i < number - 1; i++)
	{
		if (pulse_counts[i] == 2)
			track_search_two_pulses(filtered, matrix, tracks[i], track_counts[i], keep_counts[i - 1], keep_counts[i],
				candidates, 1, k_middle_track);
		else if (pulse_counts[i] == 1)
			track_search_one_pulse(filtered, matrix, tracks[i], track_counts[i], keep_counts[i - 1], keep_counts[i],
				candidates, 1, k_middle_track);
		else
			return k_wmav_fail;
	}
	if (pulse_counts[number - 1] == 2)
		track_search_two_pulses(filtered, matrix, tracks[number - 1], track_counts[number - 1], keep_counts[number - 2], 1,
			candidates, 1, k_last_track);
	else if (pulse_counts[number - 1] == 1)
		track_search_one_pulse(filtered, matrix, tracks[number - 1], track_counts[number - 1], keep_counts[number - 2],
			1, candidates, 1, k_last_track);
	else
		return k_wmav_fail;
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
