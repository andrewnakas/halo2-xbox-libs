// Finds the pitch and the class of one part of the input: begin with part_analyze, which measures the part and finds the
// candidates for its pitch, and part_classify. encoder_analyze_parts calls both; speech_input_analysis.c then compares each
// part with its neighbors.
// @flags /O1 /Oi
// @symbol __CIpow 0x372d48
#include "wmav_functions.h"
#include "layout_checks.h"

// y[n] = gain * x[n] - a[0] * y[n - 1] - a[1] * y[n - 2] - a[2] * y[n - 3]; a[3] is not used
typedef struct s_low_pass { float a[4]; float gain; } s_low_pass;
CHECK_SIZE(s_low_pass, 0x14);

double log10(double);
double pow(double, double);
double fabs(double);
double sqrt(double);

#define k_low_pass_order 3
#define k_longest_searched_lag 0.015                      // seconds; the codec itself has lags up to k_longest_lag_seconds
#define k_smallest_energy 1e-5f                           // stands for 0 in front of a logarithm
#define k_smallest_sum 1e-6f                              // and in front of a division
#define k_most_correlation 0.9999f                        // of two pieces that are not the same samples
// limits of part_classify, in dB unless they say parts
#define k_least_level_range 15.0f                         // the levels of speech and of noise are at least this far apart
#define k_silence_energy 30.0f                            // a part with less is silence by itself
#define k_energy_jump 25.0                                // more than this from one part to the next is a jump
#define k_hangover_parts 6                                // start value of the hangover, see part_classify

extern const s_low_pass g_low_pass_8k, g_low_pass_11k, g_low_pass_16k, g_low_pass_22k;

// Follows the level of speech and the level of noise, in dB, with one more part of the input, whose mean square is `power`.
// The noise level is the smallest smoothed power of about 1.5 seconds. The speech level is set only once here, from the
// largest smoothed power, when the first 1.5 seconds are nearly over; after that part_classify moves it.
// @retail 0x33e163
void pitch_track_energy_levels(s_wmav_pitch_analysis *analysis, float power)
{
	int wanted, i, count;
	float parts_per_sample, lowest_squared, above_lowest_squared, extreme;
	double share;
	float weight;

	parts_per_sample = (float)analysis->parts / analysis->frame_samples;
	// 1. How many parts make 1.5 seconds; energies_seen stops there
	analysis->energies_seen++;
	wanted = (int)(parts_per_sample * (analysis->samples_per_second * 1.5f) + 0.2f);
	if (analysis->energies_seen > wanted)
		analysis->energies_seen = wanted;
	// 2. The smoothed power follows a loud part at once (weight of the old value near 0.05), one near the noise slowly (up to 0.8)
	lowest_squared = analysis->minimum;
	above_lowest_squared = power - analysis->minimum;
	above_lowest_squared = (float)(above_lowest_squared * above_lowest_squared);
	lowest_squared = (float)(lowest_squared * lowest_squared);
	if ((above_lowest_squared + lowest_squared) > 0.0f)
		share = (float)((float)(lowest_squared * 0.8f) / (above_lowest_squared + lowest_squared));
	else
		share = 0.0;
	weight = (float)share;
	if (weight < 0.05f)
		weight = 0.05f;
	analysis->smoothed = (float)((1.0f - weight) * power + weight * analysis->smoothed);
	// 3. It goes into the ring, whose smallest value is the noise
	analysis->energies[analysis->energy_index] = analysis->smoothed;
	analysis->energy_index++;
	if (analysis->energy_index >= analysis->energy_count)
		analysis->energy_index = 0;
	count = analysis->energy_count;
	if (analysis->energies_seen == wanted - 1)
		count = wanted - 1;
	// `extreme` is the smallest value here, and further down the largest
	extreme = analysis->energies[0];
	for (i = 1; i < count; i++)
		if (extreme > analysis->energies[i])
			extreme = analysis->energies[i];
	analysis->minimum = extreme;
	analysis->noise_level = 10.0f * (float)log10(extreme * analysis->frame_samples / analysis->parts);
	// 4. Once, one part before the 1.5 seconds are full: the first speech level. The places of the ring that no part has filled get the
	// smallest value; the next part fills the one that is left out here (wanted - 1)
	if (analysis->energies_seen == wanted - 1)
	{
		for (i = wanted; i < analysis->energy_count; i++)
			analysis->energies[i] = extreme;
		extreme = analysis->energies[0];
		for (i = 1; i < count; i++)
			if (extreme < analysis->energies[i])
				extreme = analysis->energies[i];
		analysis->speech_level = 10.0f * (float)log10(extreme * analysis->frame_samples / analysis->parts);
		if (analysis->speech_level < analysis->noise_level + k_least_level_range)
			analysis->noise_level = analysis->speech_level - k_least_level_range;
	}
}

// Returns how often the samples cross their mean, as a share of their count. A pair of neighbors also counts if one of them, or both,
// equal the mean, so constant samples give nearly 1. Returns 0 for no samples.
// @retail 0x33e311
float zero_crossing_rate(const float *samples, int count)
{
	int i, crossings;
	float mean;

	if (count < 1)
		return 0.0f;
	mean = 0.0f;
	for (i = 0; i < count; i++)
		mean += samples[i];
	mean /= count;
	crossings = 0;
	for (i = 0; i < count - 1; i++)
		if ((samples[i + 1] - mean) * (samples[i] - mean) <= 0.0f)
			crossings++;
	return (float)crossings / count;
}

// Runs the low-pass filter in front of the search for the pitch. `out` holds `size` filtered samples: the old ones move down
// by `count`, and the new ones follow them. At least k_low_pass_order old ones must stay, because the filter goes on from them. An unknown
// sample rate takes the filter of 8000 Hz.
// @retail 0x33e37f
void pitch_low_pass(const float *samples, float *out, int size, int count, dword samples_per_second)
{
	const float *a;
	float gain, value;
	int i, j, old;

	switch (samples_per_second)
	{
	case 22050:
		gain = g_low_pass_22k.gain;
		a = g_low_pass_22k.a;
		break;
	case 16000:
		gain = g_low_pass_16k.gain;
		a = g_low_pass_16k.a;
		break;
	case 11025:
		gain = g_low_pass_11k.gain;
		a = g_low_pass_11k.a;
		break;
	case 8000:
		gain = g_low_pass_8k.gain;
		a = g_low_pass_8k.a;
		break;
	default:                                // the same again; one body for both gives other bytes
		gain = g_low_pass_8k.gain;
		a = g_low_pass_8k.a;
		break;
	}
	old = size - count;
	for (i = 0; i < old; i++)
		out[i] = out[i + count];
	for (i = 0; i < count; i++)
	{
		value = gain * samples[i];
		for (j = 0; j < k_low_pass_order; j++)
			value -= a[j] * out[old + i - 1 - j];
		out[old + i] = value;
	}
}

// Takes every `step`-th sample for the first search, and puts three zeros after them, because the SSE code takes four lags at a time.
static __forceinline void take_every_nth(const float *samples, float *work, int size, int step)
{
	int skipped, i, k;

	skipped = 0;
	for (i = 0, k = 0; i < size; i++)
	{
		if (skipped == 0)
			work[k++] = samples[i];
		skipped++;
		if (skipped == step)
			skipped = 0;
	}
	work[k++] = 0.0f;
	work[k] = 0.0f;
	work[k + 1] = 0.0f;
}

// Finds the shortest and the longest lag of a part in steps, both within the lags that are allowed.
static __forceinline void find_lag_range(const s_wmav_part *part, int step, int *lag_low, int *lag_high)
{
	*lag_high = part->max_lag / step;
	if (*lag_high * step > part->max_lag)
		(*lag_high)--;
	*lag_low = part->min_lag / step;
	if (*lag_low * step < part->min_lag)
		(*lag_low)++;
}

// The first search in pitch_find_candidates: values[lag] = the sum of work[i] * work[i + lag] for i from 0 to count - lag - 1, for each lag from
// lag_low to lag_high. With SSE four lags at a time: xmm7 gets their sums, each sample is multiplied by the four that are `lag` to `lag` + 3 places
// after it. The last group may reach beyond lag_high.
#define CORRELATE_FOUR_LAGS_AT_ONCE \
	__asm mov eax, lag_high \
	__asm sub eax, lag_low \
	__asm inc eax \
	__asm mov ecx, eax \
	__asm shr ecx, 2 \
	__asm test eax, 3 \
	__asm je whole \
	__asm add ecx, 1 \
	__asm whole: \
	__asm mov ebx, lag_low \
	__asm mov eax, values \
	__asm lea edi, [eax + ebx*4] \
	__asm four_lags: \
	__asm xorps xmm7, xmm7 \
	__asm mov esi, work \
	__asm lea edx, [esi + ebx*4] \
	__asm mov eax, count \
	__asm sub eax, ebx \
	__asm next: \
	__asm movups xmm0, [edx] \
	__asm movss xmm1, [esi] \
	__asm shufps xmm1, xmm1, 0 \
	__asm mulps xmm0, xmm1 \
	__asm add edx, 4 \
	__asm add esi, 4 \
	__asm dec eax \
	__asm addps xmm7, xmm0 \
	__asm jne next \
	__asm movups [edi], xmm7 \
	__asm add edi, 16 \
	__asm add ebx, 4 \
	__asm dec ecx \
	__asm jne four_lags

// The same without SSE, one lag after the other.
#define CORRELATE_LAG_BY_LAG \
	__asm mov ecx, lag_low \
	__asm mov ebx, count \
	__asm sub ebx, ecx \
	__asm dec ebx \
	__asm mov edx, ecx \
	__asm shl edx, 2 \
	__asm add edx, values \
	__asm one_lag: \
	__asm mov esi, work \
	__asm mov edi, ecx \
	__asm shl edi, 2 \
	__asm add edi, esi \
	__asm fldz \
	__asm mov eax, ebx \
	__asm term: \
	__asm fld dword ptr [esi] \
	__asm fmul dword ptr [edi] \
	__asm add esi, 4 \
	__asm add edi, 4 \
	__asm dec eax \
	__asm faddp st(1), st \
	__asm jge term \
	__asm dec ebx \
	__asm inc ecx \
	__asm fstp dword ptr [edx] \
	__asm add edx, 4 \
	__asm cmp ecx, lag_high \
	__asm mov edi, edx \
	__asm jle one_lag

// Lists the highest peaks among the values of the first search, the highest first, with their lags in samples. A peak is a value from which the curve
// turns down: `peaks` receives these as they are and 0 for all others. The first lag counts too if the curve goes down from it, the last one if the
// curve does not go down to it.
static __forceinline void list_highest_peaks(s_wmav_part *part, const float *values, float *peaks, int lag_low, int lag_high, int step)
{
	const float *value;
	float *peak;
	int i, j, k, rising;

	value = values + lag_low;
	rising = 1;
	peak = peaks + lag_low;
	for (i = lag_low; i < lag_high; i++)
	{
		if (value[0] > value[1])
		{
			*peak = rising * value[0];
			rising = 0;
		}
		else
		{
			*peak = 0.0f;
			rising = 1;
		}
		value++;
		peak++;
	}
	*peak = rising * *value;
	for (i = 0; i < k_pitch_candidates; i++)
	{
		part->candidates[i] = 0.0f;
		part->candidate_values[i] = 0.0f;
	}
	peak = peaks + lag_low;
	for (i = lag_low; i <= lag_high; i++, peak++)
	{
		if (*peak > part->candidate_values[k_pitch_candidates - 1])
		{
			for (j = 0; j < k_pitch_candidates - 1; j++)
				if (*peak > part->candidate_values[j])
					break;
			for (k = k_pitch_candidates - 1; k > j; k--)
			{
				part->candidate_values[k] = part->candidate_values[k - 1];
				part->candidates[k] = part->candidates[k - 1];
			}
			part->candidate_values[j] = *peak;
			part->candidates[j] = (float)(i * step);
		}
	}
}

// Finds the lags for the second search around candidate `i`: two samples more than a step to either side, or four if the first search has taken all
// samples.
static __forceinline void find_neighborhood(const s_wmav_part *part, int i, int step, int *shortest, int *longest)
{
	if (step != 1)
	{
		*shortest = (int)(part->candidates[i] - step - 2.0f);
		if (*shortest < part->min_lag)
			*shortest = part->min_lag;
		*longest = (int)(step + part->candidates[i] + 2.0f);
		if (*longest > part->max_lag)
			*longest = part->max_lag;
	}
	else
	{
		*shortest = (int)(part->candidates[i] - 4.0f);
		if (*shortest < part->min_lag)
			*shortest = part->min_lag;
		*longest = (int)(part->candidates[i] + 4.0f);
		if (*longest > part->max_lag)
			*longest = part->max_lag;
	}
}

// Adds the squares of two pieces of `compared` samples, a lag apart, to their energies: the early piece begins the samples, the late one ends them.
// The `overlap` samples that lie in both are squared only once. `square` is a variable of the caller, because of the compiler: docs/STEERED.md.
static __forceinline void add_energies(const float *sample, int size, int compared, int overlap, int lag, float *early_energy, float *late_energy,
	float *square)
{
	float one;
	int j;

	if (overlap > 1)
	{
		for (j = 0; j < compared - overlap; j++)
		{
			one = *sample++;
			*early_energy += one * one;
		}
		for (j = compared - overlap; j < compared; j++)
		{
			one = *sample++;
			*square = one * one;
			*early_energy += *square;
			*late_energy += *square;
		}
		for (j = compared; j < size; j++)
		{
			one = *sample++;
			*late_energy += one * one;
		}
	}
	else
	{
		for (j = 0; j < compared; j++)
		{
			one = sample[0];
			*early_energy += one * one;
			one = sample[lag];
			sample++;
			*late_energy += one * one;
		}
	}
}

// product_sum = the sum of samples[early_start + j] * samples[early_start + lag + j] for j from 0 to compared - 1.
#define MULTIPLY_PIECES \
	__asm mov esi, early_start \
	__asm mov edi, lag \
	__asm shl esi, 2 \
	__asm shl edi, 2 \
	__asm add esi, samples \
	__asm add edi, esi \
	__asm fldz \
	__asm mov ecx, compared \
	__asm product: \
	__asm fld dword ptr [esi] \
	__asm fmul dword ptr [edi] \
	__asm add esi, 4 \
	__asm add edi, 4 \
	__asm faddp st(1), st \
	__asm dec ecx \
	__asm jne product \
	__asm fstp product_sum

// Finds up to five candidates for the pitch lag of a part in the `size` low-pass filtered samples. A first search takes only
// every n-th sample (n is part->step) and lists the five highest peaks of the correlation, the highest first; a second one
// takes all samples and looks around each of them for the best lag. The list keeps its order then, though the correlations
// have changed; the candidate with the best one becomes the pitch. Without any peak above 0 the pitch is the shortest lag
// and the correlation 0.
//
// An empty place in the list gets lag 100 and correlation -100, which makes it very expensive for part_smooth_pitch. `work`
// receives every n-th sample and three zeros. part->values needs room for three lags more than are looked for, because SSE takes four at a
// time.
// @retail 0x33e42e
void pitch_find_candidates(const float *samples, float *work, int size, s_wmav_part *part)
{
	float *values = part->values;
	float *peaks = part->peaks;
	int step = part->step;
	int lag_low, lag_high, count, i, j, compared, overlap, shortest, longest, lag, early_start, late_start;
	float longest_sum, product_sum, early_energy, late_energy, best, entering, leaving, root;

	// 1. The first search: every step-th sample, and the range of lags in steps
	take_every_nth(samples, work, size, step);
	count = size / step;
	find_lag_range(part, step, &lag_low, &lag_high);
	if (cpu_has_sse())
	{
		CORRELATE_FOUR_LAGS_AT_ONCE
	}
	else
	{
		CORRELATE_LAG_BY_LAG
	}
	list_highest_peaks(part, values, peaks, lag_low, lag_high, step);
	// 2. Around each of the peaks all lags, now over all samples: the sum of the products, divided by the root of the product of both energies. A lag of
	// 0 is an empty place and ends the list.
	for (i = 0; i < k_pitch_candidates; i++)
	{
		if ((float)part->min_lag > part->candidates[i])
			break;
		find_neighborhood(part, i, step, &shortest, &longest);
		compared = size - longest;
		early_energy = 0.0f;
		late_energy = 0.0f;
		overlap = compared * 2 - size;
		add_energies(samples, size, compared, overlap, longest, &early_energy, &late_energy, &product_sum);
		if (early_energy < k_smallest_sum)
			early_energy = k_smallest_sum;
		if (late_energy < k_smallest_sum)
			late_energy = k_smallest_sum;
		// the longest lag; k_most_correlation does not limit it as it does the others
		longest_sum = 0.0f;
		for (j = 0; j < compared; j++)
			longest_sum += samples[j] * samples[j + longest];
		best = longest_sum / (float)sqrt(late_energy * early_energy);
		part->candidates[i] = (float)longest;
		part->candidate_values[i] = best;
		// The shorter lags: in turn the early piece moves up or the late one down by a sample. The energies lose the sample that leaves and
		// gain the one that enters.
		early_start = 0;
		late_start = longest;
		for (lag = longest - 1; lag >= shortest; lag--)
		{
			if (lag % 2 == 0)
			{
				leaving = samples[early_start];
				entering = samples[early_start + compared];
				early_start++;
				early_energy = early_energy - leaving * leaving + entering * entering;
			}
			else
			{
				late_start--;
				entering = samples[late_start];
				leaving = samples[late_start + compared];
				late_energy = late_energy + entering * entering - leaving * leaving;
			}
			MULTIPLY_PIECES
			if (early_energy < k_smallest_sum)
				early_energy = k_smallest_sum;
			if (late_energy < k_smallest_sum)
				late_energy = k_smallest_sum;
			root = (float)sqrt(late_energy * early_energy);
			if (product_sum > k_most_correlation * root)
				product_sum = k_most_correlation * root;
			product_sum /= root;                // the correlation
			if (product_sum > best)
			{
				best = product_sum;
				part->candidates[i] = (float)lag;
				part->candidate_values[i] = product_sum;
			}
		}
		// The best candidate so far is the pitch
		if (i == 0)
		{
			part->correlation = best;
			part->pitch = part->candidates[i];
		}
		else
		{
			if (best > part->correlation)
			{
				part->correlation = best;
				part->pitch = part->candidates[i];
			}
		}
	}
	// No peak at all
	if (i == 0)
	{
		part->correlation = 0.0f;
		part->pitch = (float)part->min_lag;
	}
	for (; i < k_pitch_candidates; i++)
	{
		part->candidates[i] = 100.0f;
		part->candidate_values[i] = -100.0f;
	}
}

// The first half of part_classify: chooses the class of the part by its energy, and for a loud part by its zero crossings. Of the part
// before only the energy counts here: a jump from it speaks for a transition. The tests are in this order: silent by itself; in the lowest fifth
// of the range between the levels; below its middle; and louder parts, with zero crossings below 0.2, below 0.5, below 0.7 and above. In each of
// them a high peakiness, which comes from single peaks, speaks for a transition, a high correlation for voiced, a low one and many crossings for
// unvoiced. The three limits are parameters because the sample rates have them as floats or as doubles. Some of the tests are never true, see
// part_classify; one more asks for a peakiness below 0.2, which is at least 1 (the tests like that one have 2.2). The two tests with
// noise_crossings, which is always 0.1, are true whenever the one in front of them is.
#define CLASSIFY_ALONE(quiet_peakiness, many_crossings, low_correlation) \
	if (part->energy < k_silence_energy) \
		type = k_class_silence; \
	else if (part->energy < 0.2f * range + noise_level) \
	{ \
		if (part->peakiness > quiet_peakiness || fabs(last_energy - part->energy) > k_energy_jump) \
			type = k_class_transition; \
		else if (part->zero_crossings > 0.4 && noise_crossings * 2.0f < part->zero_crossings) \
			type = k_class_unvoiced; \
		else \
			type = k_class_silence; \
	} \
	else if (part->energy < 0.5f * range + noise_level) \
	{ \
		if (fabs(last_energy - part->energy) > k_energy_jump || part->peakiness > 1.7f) \
			type = k_class_transition; \
		else if (part->zero_crossings < 0.5f && part->correlation > 0.7f) \
			type = k_class_voiced; \
		else if (part->zero_crossings > 0.4f && part->correlation < 0.4f || part->zero_crossings > many_crossings \
			|| part->zero_crossings > 0.3 && noise_crossings * 2.0f < part->zero_crossings) \
			type = k_class_unvoiced; \
		else \
			type = k_class_silence; \
	} \
	else if (part->zero_crossings < 0.2f) \
	{ \
		if (part->energy < 0.3f * range + noise_level && part->peakiness < 2.2f && fabs(part->energy - last_energy) < 20.0) \
		{ \
			if (part->correlation < low_correlation) \
				type = k_class_unvoiced; \
			else \
				type = k_class_voiced; \
		} \
		else if (part->correlation < 0.4f && part->peakiness < 1.4f && part->energy < 0.4f * range + noise_level) \
			type = k_class_unvoiced; \
		else if (part->correlation > 0.6f || part->peakiness < 1.5f && part->correlation > 0.4f) \
			type = k_class_voiced; \
		else \
			type = k_class_transition; \
	} \
	else if (part->zero_crossings < 0.5f) \
	{ \
		if (part->energy < 0.3f * range + noise_level && part->peakiness < 0.2f && fabs(part->energy - last_energy) < 20.0) \
			type = k_class_unvoiced; \
		else if (part->peakiness > 1.7f) \
			type = k_class_transition; \
		else if (part->correlation > 0.6f) \
			type = k_class_voiced; \
		else if (part->peakiness > 1.5f) \
			type = k_class_transition; \
		else if (part->correlation < 0.4f && part->peakiness < 1.3f && part->energy < 0.6f * range + noise_level) \
			type = k_class_unvoiced; \
		else if (part->zero_crossings > 0.4f && part->correlation < 0.5f) \
			type = k_class_unvoiced; \
		else if (part->zero_crossings > 0.3f && part->correlation < 0.3f && part->peakiness < 1.3f) \
			type = k_class_unvoiced; \
		else \
			type = k_class_transition; \
	} \
	else if (part->zero_crossings < 0.7f) \
	{ \
		if (part->energy < 0.3f * range + noise_level && part->peakiness < 2.2f && fabs(part->energy - last_energy) < 20.0) \
			type = k_class_unvoiced; \
		else if (part->correlation > 0.7f) \
			type = k_class_voiced; \
		else if (part->correlation < 0.3f) \
		{ \
			if (part->peakiness > 1.6f) \
				type = k_class_transition; \
			else \
				type = k_class_unvoiced; \
		} \
		else if (part->correlation > 0.6f) \
		{ \
			if (part->peakiness > 1.6f) \
				type = k_class_transition; \
			else if (0.7f * range + noise_level < part->energy) \
				type = k_class_voiced; \
			else \
				type = k_class_unvoiced; \
		} \
		else \
		{ \
			if (part->peakiness > 1.6f) \
				type = k_class_transition; \
			else \
				type = k_class_unvoiced; \
		} \
	} \
	else \
	{ \
		if (part->peakiness > 1.7f) \
			type = k_class_transition; \
		else if (part->correlation > 0.85f) \
			type = k_class_voiced; \
		else \
			type = k_class_unvoiced; \
	}

// Then the parts before. A silent part after at least three parts with sound gets another class anyway (the hangover); active_count tells
// how many parts in a row had sound of their own. What is wrong here is told at part_classify.
#define CLASSIFY_AFTER_SOUND \
	last_energy = part->energy; \
	own_type = type; \
	if (type != k_class_silence) \
		hangover = k_hangover_parts; \
	else \
	{ \
		if (active_count < 3) \
			hangover = 0; \
		hangover--; \
		if (hangover <= 0) \
			hangover = 0; \
		else \
		{ \
			if (part->energy < 0.2f * range + noise_level) \
				type = k_class_unvoiced; \
			else if (part->zero_crossings > 0.4f && part->correlation < 0.4f) \
				type = k_class_unvoiced; \
			else if (part->zero_crossings < 0.5f && part->correlation > 0.7f) \
				type = k_class_voiced; \
			else if (fabs(last_energy - part->energy) > k_energy_jump || part->peakiness > 2.0f) \
				type = k_class_transition; \
			else \
				type = k_class_unvoiced; \
		} \
	} \
	part->type = type; \
	if (own_type != k_class_silence) \
		active_count++; \
	else \
		active_count = 0;

// Sorts a part into silence, unvoiced, voiced or transition, by its energy, zero crossings, correlation and peaks; the parts
// before have their say too. All sample rates have the same rules, but the code is there once for each. `sub` and `part` are the
// same part. As in the original some rules for loud parts never apply, because such a part has at least half of the range between
// the two levels and is then tested for less than 0.3 or 0.4 of it: a loud part with few zero crossings is therefore never sorted
// as unvoiced, however low its correlation is. The hangover, which would give up to five silent parts after speech another class,
// ends as in the original after the first of them, because active_count is 0 from then on; and its test for a jump of the energy
// compares the new energy with itself.
// @retail 0x33e9a1
void part_classify(s_wmav_pitch_analysis *analysis, s_wmav_part *sub)
{
	s_wmav_part *part = sub;
	int voiced_count = analysis->voiced_count;
	int hangover = analysis->hangover;
	int active_count = analysis->active_count;
	float last_energy = analysis->last_energy;
	float noise_crossings = analysis->noise_crossings;
	float speech_level = analysis->speech_level;
	float noise_level = analysis->noise_level;
	float old_level, new_level, range;
	int type, own_type;

	// Energies are compared with places between the two levels: noise_level + share * range
	range = speech_level - noise_level;
	if (range < k_least_level_range)
	{
		noise_level = speech_level - k_least_level_range;
		range = k_least_level_range;
	}
	if (analysis->samples_per_second == 8000)
	{
		CLASSIFY_ALONE(2.5f, 0.5, 0.6f)
		CLASSIFY_AFTER_SOUND
	}
	else if (analysis->samples_per_second == 11025)
	{
		CLASSIFY_ALONE(2.5f, 0.5f, 0.6f)
		CLASSIFY_AFTER_SOUND
	}
	else if (analysis->samples_per_second == 16000)
	{
		CLASSIFY_ALONE(2.5f, 0.5f, 0.6f)
		CLASSIFY_AFTER_SOUND
	}
	else
	{
		CLASSIFY_ALONE(2.5, 0.5, 0.6)
		CLASSIFY_AFTER_SOUND
	}
	if (active_count > k_most_counted_parts)
		active_count = k_most_counted_parts;
	if (voiced_count > k_most_counted_parts)
		voiced_count = k_most_counted_parts;
	// Voiced parts move the level of speech: up at once, down slowly and only from the fourth in a row on
	if (type == k_class_voiced)
	{
		voiced_count++;
		if (voiced_count > 3)
		{
			old_level = (float)pow(10.0, speech_level * 0.1f);
			new_level = (float)pow(10.0, part->energy * 0.1f);
			analysis->speech_level = 10.0f * (float)log10((old_level * 0.9f) + new_level * 0.1f);
		}
		if (analysis->speech_level < part->energy)
			analysis->speech_level = part->energy;
	}
	else
		voiced_count = 0;
	analysis->active_count = active_count;
	analysis->voiced_count = voiced_count;
	analysis->hangover = hangover;
	analysis->last_energy = last_energy;
}

// Returns how far the longer of two pitch lags is from the nearest multiple of the shorter one, as a share of the larger of those two
// values; 0 is an exact multiple.
// @retail 0x33f1f3
float pitch_multiple_error(float a, float b)
{
	int factor;
	float product, larger;

	if (a > b)
	{
		factor = (int)(a / b + 0.5f);
		product = factor * b;
		larger = a > product ? a : product;
		return (float)(fabs(a - product) / larger);
	}
	else
	{
		factor = (int)(b / a + 0.5f);
		product = factor * a;
		larger = b > product ? b : product;
		return (float)(fabs(b - product) / larger);
	}
}

// Finds the places of the lowest and of the second lowest value, the first one of equals. There must be at least two values.
// @retail 0x33f274
void find_two_lowest(const float *values, int count, int *best, int *second)
{
	int i;
	float lowest;

	*best = 0;
	lowest = values[0];
	for (i = 1; i < count; i++)
	{
		if (lowest > values[i])
		{
			lowest = values[i];
			*best = i;
		}
	}
	if (*best == 0)
		*second = 1;
	else
		*second = 0;
	lowest = values[*second];
	for (i = *second + 1; i < count; i++)
	{
		if (*best != i && lowest > values[i])
		{
			lowest = values[i];
			*second = i;
		}
	}
}

// Returns the number of the candidate that has the best correlation among those near a given pitch: they differ by less than
// 20 percent of the longer lag. If there is none, it returns the one with the nearest lag. The places that pitch_find_candidates left without a
// candidate count as well: they have a lag of 100 and a correlation of -100.
// @retail 0x33f2e8
int pitch_nearest_candidate(float pitch, s_wmav_part *part)
{
	int best_close = -1;
	int nearest = -1;
	float best_value = 0.0f;
	float larger;
	int i;

	for (i = 0; i < k_pitch_candidates; i++)
	{
		larger = MAX(part->candidates[i], pitch);
		if (fabs(part->candidates[i] - pitch) / larger < 0.2)
		{
			// the first one that is near, then each with a better correlation
			if (best_close < 0)
			{
				best_value = part->candidate_values[i];
				best_close = i;
			}
			else if (part->candidate_values[i] > best_value)
			{
				best_value = part->candidate_values[i];
				best_close = i;
			}
		}
		if (nearest < 0)
			nearest = i;
		else if (absolute(part->candidates[i] - pitch) < absolute(part->candidates[nearest] - pitch))
			nearest = i;
	}
	if (best_close < 0)
		best_close = nearest;
	return best_close;
}

// Frees the buffers of the pitch analysis; missing ones are left out.
// @retail 0x33f3aa
void pitch_analysis_free(s_wmav_pitch_analysis *analysis)
{
	if (analysis->energies)
		speech_free(analysis->energies);
	if (analysis->decimated)
		speech_free(analysis->decimated);
	if (analysis->filtered)
		speech_free(analysis->filtered);
	if (analysis->correlation)
		speech_free(analysis->correlation);
	if (analysis->peaks)
		speech_free(analysis->peaks);
	if (analysis->unused)
		speech_free(analysis->unused);
}

// Sets up a part: the range of its lags in samples, the step of the first search (every step-th sample), and the buffers,
// which all parts share.
// @retail 0x33f405
void part_analysis_init(s_wmav_part *part, s_wmav_pitch_analysis *analysis, dword samples_per_second, short min_lag, int step)
{
	part->max_lag = (int)(samples_per_second * k_longest_searched_lag + 0.2);
	part->min_lag = min_lag;
	part->step = step;
	part->values = analysis->correlation;
	part->peaks = analysis->peaks;
	part->unused = analysis->unused;
}

// Allocates the buffers of the pitch analysis and sets its start values. A frame has `samples` samples and `parts` parts; the
// low-pass filtered input keeps `filtered_count` samples. After k_wmav_no_memory pitch_analysis_free frees what was
// allocated; for that the caller has to clear the record first, since an early failure leaves the last three pointers as
// they were.
// @retail 0x33f453
HRESULT pitch_analysis_init(s_wmav_pitch_analysis *analysis, dword samples_per_second, word samples, word parts, int mode, int filtered_count,
	dword step, short max_lag)
{
	int i, size;
	float parts_per_sample;

	analysis->frame_samples = samples;
	analysis->parts = parts;
	parts_per_sample = (float)analysis->parts / analysis->frame_samples;
	analysis->mode = mode;                      // nothing reads it
	analysis->energies = 0;
	analysis->decimated = 0;
	analysis->filtered = 0;
	analysis->samples_per_second = samples_per_second;
	analysis->voiced_count = 0;
	analysis->hangover = 0;
	analysis->active_count = 0;
	analysis->last_energy = 30.0f;
	analysis->noise_crossings = 0.1f;
	// The ring for the noise level: a little more than the 1.5 seconds that pitch_track_energy_levels looks at
	analysis->energy_count = (int)(parts_per_sample * (samples_per_second * 1.52f) + 0.2f);
	analysis->energies = speech_allocate(analysis->energy_count * sizeof(float));
	if (analysis->energies == 0)
		return k_wmav_no_memory;
	for (i = 0; i < analysis->energy_count; i++)
		analysis->energies[i] = 100.0f;
	analysis->smoothed = 100.0f;
	analysis->filtered_count = filtered_count;
	analysis->minimum = 100.0f;
	analysis->energies_seen = 0;
	analysis->energy_index = 0;
	analysis->speech_level = 60.0f;
	analysis->noise_level = 30.0f;
	// Three more for the zeros after the samples, see pitch_find_candidates
	analysis->decimated = speech_allocate(filtered_count * sizeof(float) / step + 3 * sizeof(float));
	if (analysis->decimated == 0)
		return k_wmav_no_memory;
	analysis->filtered = speech_allocate(analysis->filtered_count * sizeof(float));
	if (analysis->filtered == 0)
		return k_wmav_no_memory;
	for (i = 0; i < analysis->filtered_count; i++)
		analysis->filtered[i] = 0.0f;
	analysis->correlation = 0;
	analysis->peaks = 0;
	analysis->unused = 0;
	size = (max_lag + 1) * sizeof(float);
	analysis->correlation = speech_allocate(size);
	if (analysis->correlation == 0)
		return k_wmav_no_memory;
	analysis->peaks = speech_allocate(size);
	if (analysis->peaks == 0)
		return k_wmav_no_memory;
	analysis->unused = speech_allocate(size);
	if (analysis->unused == 0)
		return k_wmav_no_memory;
	return k_wmav_ok;
}

// Measures a part, which begins at `samples`: energy, zero crossings, peaks and the candidates for its pitch.
// @retail 0x33f5bb
void part_analyze(s_wmav_pitch_analysis *analysis, const float *samples, s_wmav_part *part)
{
	int count = analysis->frame_samples / analysis->parts;
	int i;
	float energy, mean, magnitudes;

	energy = dot_product(samples, samples, count);
	if (energy < k_smallest_energy)
		energy = k_smallest_energy;
	part->energy = 10.0f * (float)log10(energy);
	mean = 1.0f / count * energy;
	part->power = mean;
	part->zero_crossings = zero_crossing_rate(samples, count);
	// The root of the mean square over the mean magnitude: 1 if all samples are equally large, more with single peaks. Without any sound the
	// lower limits of both decide
	magnitudes = 0.0f;
	for (i = 0; i < count; i++)
		magnitudes += (float)fabs(samples[i]);
	if (magnitudes < k_smallest_sum)
		magnitudes = k_smallest_sum;
	part->peakiness = (float)sqrt(mean) / (1.0f / count * magnitudes);
	// the pitch
	pitch_low_pass(samples, analysis->filtered, analysis->filtered_count, count, analysis->samples_per_second);
	pitch_find_candidates(analysis->filtered, analysis->decimated, analysis->filtered_count, part);
}

// Shows the first `parts` parts of the input to pitch_track_energy_levels before their analysis begins, so that the noise
// level is known.
// @retail 0x33f696
void pitch_prime_energy_levels(s_wmav_pitch_analysis *analysis, const float *samples, int parts)
{
	int count = analysis->frame_samples / analysis->parts;
	int offset = 0;
	int i;
	float energy, inverse;

	for (i = 0; i < parts; i++)
	{
		energy = dot_product(&samples[offset], &samples[offset], count);
		offset += count;
		if (energy < k_smallest_energy)
			energy = k_smallest_energy;
		inverse = 1.0f / count;
		pitch_track_energy_levels(analysis, inverse * energy);
	}
}
