// Pitch and class of one part of the input: begin with part_analyse, which finds the candidates for the pitch, and part_classify. The class
// comes from energy, correlation and zero crossings, with limits for each sample rate. encoder_analyse_parts calls both.
// @flags /O1 /Oi
// @symbol __CIpow 0x372d48
#include "wmav_lib.h"
#include "layout_checks.h"

// y[n] = gain * x[n] - a[0] * y[n - 1] - a[1] * y[n - 2] - a[2] * y[n - 3]; a[3] is not used
typedef struct s_low_pass { float a[4]; float gain; } s_low_pass;
CHECK_SIZE(s_low_pass, 0x14);

double log10(double);
double pow(double, double);
double fabs(double);
double sqrt(double);

double absolute(double value);
int cpu_has_sse(void);
float dot_product(const float *a, const float *b, int count);

#define k_low_pass_order 3
#define k_smallest_energy 1e-5f                           // stands for 0 in front of a logarithm
#define k_smallest_sum 1e-6f                              // and in front of a division
// limits of part_classify, in dB
#define k_least_level_range 15.0f                         // the levels of speech and of noise lie at least so far apart
#define k_silence_energy 30.0f                            // a part with less is silence in any case
#define k_energy_jump 25.0                                // more than this from one part to the next is a jump
#define k_hangover_parts 6                                // start value of the hangover, see part_classify
#define k_most_counted_parts 500

extern const s_low_pass g_low_pass_8k, g_low_pass_11k, g_low_pass_16k, g_low_pass_22k;

// Follows the level of speech and the level of noise, in dB, with one more part of the input, whose mean square is `power`. The noise level
// is the smallest smoothed power of about 1.5 seconds. The speech level is set here only once, from the largest one, when the first 1.5
// seconds are over; after that part_classify moves it.
// @retail 0x33e163
void pitch_track_energy_levels(s_wmav_pitch_analysis *analysis, float power)
{
	int wanted, i, count;
	float parts_per_sample, lowest_squared, above_lowest_squared, extreme;
	double share;
	float weight;

	parts_per_sample = (float)analysis->parts / analysis->frame_samples;
	// how many parts are 1.5 seconds; energies_seen stops there
	analysis->energies_seen++;
	wanted = (int)(parts_per_sample * (analysis->samples_per_second * 1.5f) + 0.2f);
	if (analysis->energies_seen > wanted)
		analysis->energies_seen = wanted;
	// The smoothed power follows a loud part at once (weight of the old value near 0.05), one near the noise slowly (up to 0.8).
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
	// into the ring, whose smallest value is the noise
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
	// 1.5 seconds are over, once: the first speech level. The rest of the ring gets the smallest value.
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

// How often the samples cross their mean, as a share of their count, 0 to 1. 0 for no samples.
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

// Low-pass filter in front of the search for the pitch. `out` holds `size` filtered samples: the old ones move down by `count`, and the
// filtered new ones follow them. A sample rate that is not known takes the filter of 8000 Hz.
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
	default:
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

// Finds the five best pitch lags of a part in the `size` low-pass filtered samples: correlation of every n-th sample first, then of all
// samples around each of the five. The best one becomes the pitch. Without any peak the pitch is the shortest lag and the correlation 0.
// Places that stay empty in the list get a correlation of -100, so that nobody takes them. `work` receives every n-th sample.
// @retail 0x33e42e
void pitch_find_candidates(const float *samples, float *work, int size, s_wmav_part *part)
{
	float *values = part->values;
	float *peaks = part->peaks;
	int step = part->step;
	int lag_low, lag_high, count, i, j, k, compared, overlap, shortest, longest, lag, early_start, late_start, rising, skipped;
	float longest_sum, product_sum, early_energy, late_energy, best, x, y;
	const float *sample;
	const float *value;
	float *peak_out, *peak, *first_peak;

	// 1. Every step-th sample, with three zeros behind them, because the SSE code takes four lags at a time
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
	// the range of lags, in steps
	count = size / step;
	lag_high = part->max_lag / step;
	if (lag_high * step > part->max_lag)
		lag_high--;
	lag_low = part->min_lag / step;
	if (lag_low * step < part->min_lag)
		lag_low++;
	// 2. values[lag] = sum of work[i] * work[i + lag], not divided by the energies
	if (cpu_has_sse())
	{
		__asm
		{
			mov eax, lag_high
			sub eax, lag_low
			inc eax
			mov ecx, eax
			shr ecx, 2
			test eax, 3
			je whole
			add ecx, 1
		whole:
			mov ebx, lag_low
			mov eax, values
			lea edi, [eax + ebx*4]
		four_lags:
			xorps xmm7, xmm7
			mov esi, work
			lea edx, [esi + ebx*4]
			mov eax, count
			sub eax, ebx
		next:
			movups xmm0, [edx]
			movss xmm1, [esi]
			shufps xmm1, xmm1, 0
			mulps xmm0, xmm1
			add edx, 4
			add esi, 4
			dec eax
			addps xmm7, xmm0
			jne next
			movups [edi], xmm7
			add edi, 16
			add ebx, 4
			dec ecx
			jne four_lags
		}
	}
	else
	{
		__asm
		{
			mov ecx, lag_low
			mov ebx, count
			sub ebx, ecx
			dec ebx
			mov edx, ecx
			shl edx, 2
			add edx, values
		one_lag:
			mov esi, work
			mov edi, ecx
			shl edi, 2
			add edi, esi
			fldz
			mov eax, ebx
		term:
			fld dword ptr [esi]
			fmul dword ptr [edi]
			add esi, 4
			add edi, 4
			dec eax
			faddp st(1), st
			jge term
			dec ebx
			inc ecx
			fstp dword ptr [edx]
			add edx, 4
			cmp ecx, lag_high
			mov edi, edx
			jle one_lag
		}
	}
	// 3. Only the peaks stay: a value counts where the curve turns down, everything else is 0
	value = values + lag_low;
	rising = 1;
	peak_out = first_peak = peaks + lag_low;
	for (i = lag_low; i < lag_high; i++)
	{
		if (value[0] > value[1])
		{
			*peak_out = rising * value[0];
			rising = 0;
		}
		else
		{
			*peak_out = 0.0f;
			rising = 1;
		}
		value++;
		peak_out++;
	}
	*peak_out = rising * *value;
	// 4. The five highest peaks, sorted into the list
	for (i = 0; i < k_pitch_candidates; i++)
	{
		part->candidates[i] = 0.0f;
		part->candidate_values[i] = 0.0f;
	}
	peak = first_peak;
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
	// 5. Around each of them all lags, now over all samples and divided by the energies. A lag of 0 is an empty place and ends the list.
	for (i = 0; i < k_pitch_candidates; i++)
	{
		if ((float)part->min_lag > part->candidates[i])
			break;
		if (step != 1)
		{
			shortest = (int)(part->candidates[i] - step - 2.0f);
			if (shortest < part->min_lag)
				shortest = part->min_lag;
			longest = (int)(step + part->candidates[i] + 2.0f);
			if (longest > part->max_lag)
				longest = part->max_lag;
		}
		else
		{
			shortest = (int)(part->candidates[i] - 4.0f);
			if (shortest < part->min_lag)
				shortest = part->min_lag;
			longest = (int)(part->candidates[i] + 4.0f);
			if (longest > part->max_lag)
				longest = part->max_lag;
		}
		// Two pieces of `compared` samples, a lag apart: the early one begins the samples, the late one ends them. Where they overlap a
		// square is added to both energies.
		compared = size - longest;
		early_energy = 0.0f;
		late_energy = 0.0f;
		overlap = compared * 2 - size;
		sample = samples;
		if (overlap > 1)
		{
			for (j = 0; j < compared - overlap; j++)
			{
				x = *sample++;
				early_energy += x * x;
			}
			for (j = compared - overlap; j < compared; j++)
			{
				x = *sample++;
				product_sum = x * x;
				early_energy += product_sum;
				late_energy += product_sum;
			}
			for (j = compared; j < size; j++)
			{
				x = *sample++;
				late_energy += x * x;
			}
		}
		else
		{
			for (j = 0; j < compared; j++)
			{
				x = sample[0];
				early_energy += x * x;
				x = sample[longest];
				sample++;
				late_energy += x * x;
			}
		}
		if (early_energy < k_smallest_sum)
			early_energy = k_smallest_sum;
		if (late_energy < k_smallest_sum)
			late_energy = k_smallest_sum;
		// the longest lag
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
				x = samples[early_start];
				y = samples[early_start + compared];
				early_start++;
				early_energy = early_energy - x * x + y * y;
			}
			else
			{
				late_start--;
				x = samples[late_start];
				y = samples[late_start + compared];
				late_energy = late_energy + x * x - y * y;
			}
			__asm
			{
				mov esi, early_start
				mov edi, lag
				shl esi, 2
				shl edi, 2
				add esi, samples
				add edi, esi
				fldz
				mov ecx, compared
			product:
				fld dword ptr [esi]
				fmul dword ptr [edi]
				add esi, 4
				add edi, 4
				faddp st(1), st
				dec ecx
				jne product
				fstp product_sum
			}
			if (early_energy < k_smallest_sum)
				early_energy = k_smallest_sum;
			if (late_energy < k_smallest_sum)
				late_energy = k_smallest_sum;
			x = (float)sqrt(late_energy * early_energy);
			if (product_sum > 0.9999f * x)
				product_sum = 0.9999f * x;
			product_sum /= x;
			if (product_sum > best)
			{
				best = product_sum;
				part->candidates[i] = (float)lag;
				part->candidate_values[i] = product_sum;
			}
		}
		// the best candidate so far is the pitch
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
	// no peak at all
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

// Sorts a part into silence, unvoiced, voiced or transition, by energy, zero crossings, correlation and peaks; the parts before have their
// say too. The same rules stand here four times, once for each sample rate, with the same numbers. `sub` and `part` are the same part.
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
	const float *energy;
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
		// 1. The class of the part alone: by its energy, then for a loud part by its zero crossings
		energy = &part->energy;
		if (*energy < k_silence_energy)
			type = k_class_silence;
		else if (*energy < 0.2f * range + noise_level)
		{
			if (part->peakiness > 2.5f || fabs(last_energy - *energy) > k_energy_jump)
				type = k_class_transition;
			else if (part->zero_crossings > 0.4 && noise_crossings * 2.0f < part->zero_crossings)
				type = k_class_unvoiced;
			else
				type = k_class_silence;
		}
		else if (*energy < 0.5f * range + noise_level)
		{
			if (fabs(last_energy - *energy) > k_energy_jump || part->peakiness > 1.7f)
				type = k_class_transition;
			else if (part->zero_crossings < 0.5f && part->correlation > 0.7f)
				type = k_class_voiced;
			else if (part->zero_crossings > 0.4f && part->correlation < 0.4f || part->zero_crossings > 0.5 || part->zero_crossings > 0.3 && noise_crossings * 2.0f < part->zero_crossings)
				type = k_class_unvoiced;
			else
				type = k_class_silence;
		}
		else if (part->zero_crossings < 0.2f)
		{
			if (*energy < 0.3f * range + noise_level && part->peakiness < 2.2f && fabs(*energy - last_energy) < 20.0)
			{
				if (part->correlation < 0.6f)
					type = k_class_unvoiced;
				else
					type = k_class_voiced;
			}
			else if (part->correlation < 0.4f && part->peakiness < 1.4f && *energy < 0.4f * range + noise_level)
				type = k_class_unvoiced;
			else if (part->correlation > 0.6f || part->peakiness < 1.5f && part->correlation > 0.4f)
				type = k_class_voiced;
			else
				type = k_class_transition;
		}
		else if (part->zero_crossings < 0.5f)
		{
			// as in the original: a peakiness is at least 1, so this is never true; the like tests above and below have 2.2
			if (*energy < 0.3f * range + noise_level && part->peakiness < 0.2f && fabs(*energy - last_energy) < 20.0)
				type = k_class_unvoiced;
			else if (part->peakiness > 1.7f)
				type = k_class_transition;
			else if (part->correlation > 0.6f)
				type = k_class_voiced;
			else if (part->peakiness > 1.5f)
				type = k_class_transition;
			else if (part->correlation < 0.4f && part->peakiness < 1.3f && *energy < 0.6f * range + noise_level)
				type = k_class_unvoiced;
			else if (part->zero_crossings > 0.4f && part->correlation < 0.5f)
				type = k_class_unvoiced;
			else if (part->zero_crossings > 0.3f && part->correlation < 0.3f && part->peakiness < 1.3f)
				type = k_class_unvoiced;
			else
				type = k_class_transition;
		}
		else if (part->zero_crossings < 0.7f)
		{
			if (*energy < 0.3f * range + noise_level && part->peakiness < 2.2f && fabs(*energy - last_energy) < 20.0)
				type = k_class_unvoiced;
			else if (part->correlation > 0.7f)
				type = k_class_voiced;
			else if (part->correlation < 0.3f)
			{
				if (part->peakiness > 1.6f)
					type = k_class_transition;
				else
					type = k_class_unvoiced;
			}
			else if (part->correlation > 0.6f)
			{
				if (part->peakiness > 1.6f)
					type = k_class_transition;
				else if (0.7f * range + noise_level < *energy)
					type = k_class_voiced;
				else
					type = k_class_unvoiced;
			}
			else
			{
				if (part->peakiness > 1.6f)
					type = k_class_transition;
				else
					type = k_class_unvoiced;
			}
		}
		else
		{
			if (part->peakiness > 1.7f)
				type = k_class_transition;
			else if (part->correlation > 0.85f)
				type = k_class_voiced;
			else
				type = k_class_unvoiced;
		}
		// 2. A silent part behind at least three parts with sound gets another class all the same. The hangover would do so for five parts,
		// but active_count is 0 behind the first one, and that ends it. Also as in the original: last_energy has the new energy already, so
		// the test for a jump below is never true.
		last_energy = *energy;
		own_type = type;
		if (type != k_class_silence)
			hangover = k_hangover_parts;
		else
		{
			if (active_count < 3)
				hangover = 0;
			hangover--;
			if (hangover <= 0)
				hangover = 0;
			else
			{
				if (*energy < 0.2f * range + noise_level)
					type = k_class_unvoiced;
				else if (part->zero_crossings > 0.4f && part->correlation < 0.4f)
					type = k_class_unvoiced;
				else if (part->zero_crossings < 0.5f && part->correlation > 0.7f)
					type = k_class_voiced;
				else if (fabs(last_energy - *energy) > k_energy_jump || part->peakiness > 2.0f)
					type = k_class_transition;
				else
					type = k_class_unvoiced;
			}
		}
		// 3. How many parts in a row had a class other than silence, without step 2
		part->type = type;
		if (own_type != k_class_silence)
			active_count++;
		else
			active_count = 0;
	}
	else if (analysis->samples_per_second == 11025)
	{
		// 11025 Hz: as above
		energy = &part->energy;
		if (*energy < k_silence_energy)
			type = k_class_silence;
		else if (*energy < 0.2f * range + noise_level)
		{
			if (part->peakiness > 2.5f || fabs(last_energy - *energy) > k_energy_jump)
				type = k_class_transition;
			else if (part->zero_crossings > 0.4 && noise_crossings * 2.0f < part->zero_crossings)
				type = k_class_unvoiced;
			else
				type = k_class_silence;
		}
		else if (*energy < 0.5f * range + noise_level)
		{
			if (fabs(last_energy - *energy) > k_energy_jump || part->peakiness > 1.7f)
				type = k_class_transition;
			else if (part->zero_crossings < 0.5f && part->correlation > 0.7f)
				type = k_class_voiced;
			else if (part->zero_crossings > 0.4f && part->correlation < 0.4f || part->zero_crossings > 0.5f || part->zero_crossings > 0.3 && noise_crossings * 2.0f < part->zero_crossings)
				type = k_class_unvoiced;
			else
				type = k_class_silence;
		}
		else if (part->zero_crossings < 0.2f)
		{
			if (*energy < 0.3f * range + noise_level && part->peakiness < 2.2f && fabs(*energy - last_energy) < 20.0)
			{
				if (part->correlation < 0.6f)
					type = k_class_unvoiced;
				else
					type = k_class_voiced;
			}
			else if (part->correlation < 0.4f && part->peakiness < 1.4f && *energy < 0.4f * range + noise_level)
				type = k_class_unvoiced;
			else if (part->correlation > 0.6f || part->peakiness < 1.5f && part->correlation > 0.4f)
				type = k_class_voiced;
			else
				type = k_class_transition;
		}
		else if (part->zero_crossings < 0.5f)
		{
			if (*energy < 0.3f * range + noise_level && part->peakiness < 0.2f && fabs(*energy - last_energy) < 20.0)
				type = k_class_unvoiced;
			else if (part->peakiness > 1.7f)
				type = k_class_transition;
			else if (part->correlation > 0.6f)
				type = k_class_voiced;
			else if (part->peakiness > 1.5f)
				type = k_class_transition;
			else if (part->correlation < 0.4f && part->peakiness < 1.3f && *energy < 0.6f * range + noise_level)
				type = k_class_unvoiced;
			else if (part->zero_crossings > 0.4f && part->correlation < 0.5f)
				type = k_class_unvoiced;
			else if (part->zero_crossings > 0.3f && part->correlation < 0.3f && part->peakiness < 1.3f)
				type = k_class_unvoiced;
			else
				type = k_class_transition;
		}
		else if (part->zero_crossings < 0.7f)
		{
			if (*energy < 0.3f * range + noise_level && part->peakiness < 2.2f && fabs(*energy - last_energy) < 20.0)
				type = k_class_unvoiced;
			else if (part->correlation > 0.7f)
				type = k_class_voiced;
			else if (part->correlation < 0.3f)
			{
				if (part->peakiness > 1.6f)
					type = k_class_transition;
				else
					type = k_class_unvoiced;
			}
			else if (part->correlation > 0.6f)
			{
				if (part->peakiness > 1.6f)
					type = k_class_transition;
				else if (0.7f * range + noise_level < *energy)
					type = k_class_voiced;
				else
					type = k_class_unvoiced;
			}
			else
			{
				if (part->peakiness > 1.6f)
					type = k_class_transition;
				else
					type = k_class_unvoiced;
			}
		}
		else
		{
			if (part->peakiness > 1.7f)
				type = k_class_transition;
			else if (part->correlation > 0.85f)
				type = k_class_voiced;
			else
				type = k_class_unvoiced;
		}
		last_energy = *energy;
		own_type = type;
		if (type != k_class_silence)
			hangover = k_hangover_parts;
		else
		{
			if (active_count < 3)
				hangover = 0;
			hangover--;
			if (hangover <= 0)
				hangover = 0;
			else
			{
				if (*energy < 0.2f * range + noise_level)
					type = k_class_unvoiced;
				else if (part->zero_crossings > 0.4f && part->correlation < 0.4f)
					type = k_class_unvoiced;
				else if (part->zero_crossings < 0.5f && part->correlation > 0.7f)
					type = k_class_voiced;
				else if (fabs(last_energy - *energy) > k_energy_jump || part->peakiness > 2.0f)
					type = k_class_transition;
				else
					type = k_class_unvoiced;
			}
		}
		part->type = type;
		if (own_type != k_class_silence)
			active_count++;
		else
			active_count = 0;
	}
	else if (analysis->samples_per_second == 16000)
	{
		// 16000 Hz: as above
		energy = &part->energy;
		if (*energy < k_silence_energy)
			type = k_class_silence;
		else if (*energy < 0.2f * range + noise_level)
		{
			if (part->peakiness > 2.5f || fabs(last_energy - *energy) > k_energy_jump)
				type = k_class_transition;
			else if (part->zero_crossings > 0.4 && noise_crossings * 2.0f < part->zero_crossings)
				type = k_class_unvoiced;
			else
				type = k_class_silence;
		}
		else if (*energy < 0.5f * range + noise_level)
		{
			if (fabs(last_energy - *energy) > k_energy_jump || part->peakiness > 1.7f)
				type = k_class_transition;
			else if (part->zero_crossings < 0.5f && part->correlation > 0.7f)
				type = k_class_voiced;
			else if (part->zero_crossings > 0.4f && part->correlation < 0.4f || part->zero_crossings > 0.5f || part->zero_crossings > 0.3 && noise_crossings * 2.0f < part->zero_crossings)
				type = k_class_unvoiced;
			else
				type = k_class_silence;
		}
		else if (part->zero_crossings < 0.2f)
		{
			if (*energy < 0.3f * range + noise_level && part->peakiness < 2.2f && fabs(*energy - last_energy) < 20.0)
			{
				if (part->correlation < 0.6f)
					type = k_class_unvoiced;
				else
					type = k_class_voiced;
			}
			else if (part->correlation < 0.4f && part->peakiness < 1.4f && *energy < 0.4f * range + noise_level)
				type = k_class_unvoiced;
			else if (part->correlation > 0.6f || part->peakiness < 1.5f && part->correlation > 0.4f)
				type = k_class_voiced;
			else
				type = k_class_transition;
		}
		else if (part->zero_crossings < 0.5f)
		{
			if (*energy < 0.3f * range + noise_level && part->peakiness < 0.2f && fabs(*energy - last_energy) < 20.0)
				type = k_class_unvoiced;
			else if (part->peakiness > 1.7f)
				type = k_class_transition;
			else if (part->correlation > 0.6f)
				type = k_class_voiced;
			else if (part->peakiness > 1.5f)
				type = k_class_transition;
			else if (part->correlation < 0.4f && part->peakiness < 1.3f && *energy < 0.6f * range + noise_level)
				type = k_class_unvoiced;
			else if (part->zero_crossings > 0.4f && part->correlation < 0.5f)
				type = k_class_unvoiced;
			else if (part->zero_crossings > 0.3f && part->correlation < 0.3f && part->peakiness < 1.3f)
				type = k_class_unvoiced;
			else
				type = k_class_transition;
		}
		else if (part->zero_crossings < 0.7f)
		{
			if (*energy < 0.3f * range + noise_level && part->peakiness < 2.2f && fabs(*energy - last_energy) < 20.0)
				type = k_class_unvoiced;
			else if (part->correlation > 0.7f)
				type = k_class_voiced;
			else if (part->correlation < 0.3f)
			{
				if (part->peakiness > 1.6f)
					type = k_class_transition;
				else
					type = k_class_unvoiced;
			}
			else if (part->correlation > 0.6f)
			{
				if (part->peakiness > 1.6f)
					type = k_class_transition;
				else if (0.7f * range + noise_level < *energy)
					type = k_class_voiced;
				else
					type = k_class_unvoiced;
			}
			else
			{
				if (part->peakiness > 1.6f)
					type = k_class_transition;
				else
					type = k_class_unvoiced;
			}
		}
		else
		{
			if (part->peakiness > 1.7f)
				type = k_class_transition;
			else if (part->correlation > 0.85f)
				type = k_class_voiced;
			else
				type = k_class_unvoiced;
		}
		last_energy = *energy;
		own_type = type;
		if (type != k_class_silence)
			hangover = k_hangover_parts;
		else
		{
			if (active_count < 3)
				hangover = 0;
			hangover--;
			if (hangover <= 0)
				hangover = 0;
			else
			{
				if (*energy < 0.2f * range + noise_level)
					type = k_class_unvoiced;
				else if (part->zero_crossings > 0.4f && part->correlation < 0.4f)
					type = k_class_unvoiced;
				else if (part->zero_crossings < 0.5f && part->correlation > 0.7f)
					type = k_class_voiced;
				else if (fabs(last_energy - *energy) > k_energy_jump || part->peakiness > 2.0f)
					type = k_class_transition;
				else
					type = k_class_unvoiced;
			}
		}
		part->type = type;
		if (own_type != k_class_silence)
			active_count++;
		else
			active_count = 0;
	}
	else
	{
		// all other sample rates (22050 Hz): as above
		energy = &part->energy;
		if (*energy < k_silence_energy)
			type = k_class_silence;
		else if (*energy < 0.2f * range + noise_level)
		{
			if (part->peakiness > 2.5 || fabs(last_energy - *energy) > k_energy_jump)
				type = k_class_transition;
			else if (part->zero_crossings > 0.4 && noise_crossings * 2.0f < part->zero_crossings)
				type = k_class_unvoiced;
			else
				type = k_class_silence;
		}
		else if (*energy < 0.5f * range + noise_level)
		{
			if (fabs(last_energy - *energy) > k_energy_jump || part->peakiness > 1.7f)
				type = k_class_transition;
			else if (part->zero_crossings < 0.5f && part->correlation > 0.7f)
				type = k_class_voiced;
			else if (part->zero_crossings > 0.4f && part->correlation < 0.4f || part->zero_crossings > 0.5 || part->zero_crossings > 0.3 && noise_crossings * 2.0f < part->zero_crossings)
				type = k_class_unvoiced;
			else
				type = k_class_silence;
		}
		else if (part->zero_crossings < 0.2f)
		{
			if (*energy < 0.3f * range + noise_level && part->peakiness < 2.2f && fabs(*energy - last_energy) < 20.0)
			{
				if (part->correlation < 0.6)
					type = k_class_unvoiced;
				else
					type = k_class_voiced;
			}
			else if (part->correlation < 0.4f && part->peakiness < 1.4f && *energy < 0.4f * range + noise_level)
				type = k_class_unvoiced;
			else if (part->correlation > 0.6f || part->peakiness < 1.5f && part->correlation > 0.4f)
				type = k_class_voiced;
			else
				type = k_class_transition;
		}
		else if (part->zero_crossings < 0.5f)
		{
			if (*energy < 0.3f * range + noise_level && part->peakiness < 0.2f && fabs(*energy - last_energy) < 20.0)
				type = k_class_unvoiced;
			else if (part->peakiness > 1.7f)
				type = k_class_transition;
			else if (part->correlation > 0.6f)
				type = k_class_voiced;
			else if (part->peakiness > 1.5f)
				type = k_class_transition;
			else if (part->correlation < 0.4f && part->peakiness < 1.3f && *energy < 0.6f * range + noise_level)
				type = k_class_unvoiced;
			else if (part->zero_crossings > 0.4f && part->correlation < 0.5f)
				type = k_class_unvoiced;
			else if (part->zero_crossings > 0.3f && part->correlation < 0.3f && part->peakiness < 1.3f)
				type = k_class_unvoiced;
			else
				type = k_class_transition;
		}
		else if (part->zero_crossings < 0.7f)
		{
			if (*energy < 0.3f * range + noise_level && part->peakiness < 2.2f && fabs(*energy - last_energy) < 20.0)
				type = k_class_unvoiced;
			else if (part->correlation > 0.7f)
				type = k_class_voiced;
			else if (part->correlation < 0.3f)
			{
				if (part->peakiness > 1.6f)
					type = k_class_transition;
				else
					type = k_class_unvoiced;
			}
			else if (part->correlation > 0.6f)
			{
				if (part->peakiness > 1.6f)
					type = k_class_transition;
				else if (0.7f * range + noise_level < *energy)
					type = k_class_voiced;
				else
					type = k_class_unvoiced;
			}
			else
			{
				if (part->peakiness > 1.6f)
					type = k_class_transition;
				else
					type = k_class_unvoiced;
			}
		}
		else
		{
			if (part->peakiness > 1.7f)
				type = k_class_transition;
			else if (part->correlation > 0.85f)
				type = k_class_voiced;
			else
				type = k_class_unvoiced;
		}
		last_energy = *energy;
		own_type = type;
		if (type != k_class_silence)
			hangover = k_hangover_parts;
		else
		{
			if (active_count < 3)
				hangover = 0;
			hangover--;
			if (hangover <= 0)
				hangover = 0;
			else
			{
				if (*energy < 0.2f * range + noise_level)
					type = k_class_unvoiced;
				else if (part->zero_crossings > 0.4f && part->correlation < 0.4f)
					type = k_class_unvoiced;
				else if (part->zero_crossings < 0.5f && part->correlation > 0.7f)
					type = k_class_voiced;
				else if (fabs(last_energy - *energy) > k_energy_jump || part->peakiness > 2.0f)
					type = k_class_transition;
				else
					type = k_class_unvoiced;
			}
		}
		part->type = type;
		if (own_type != k_class_silence)
			active_count++;
		else
			active_count = 0;
	}
	if (active_count > k_most_counted_parts)
		active_count = k_most_counted_parts;
	if (voiced_count > k_most_counted_parts)
		voiced_count = k_most_counted_parts;
	// Voiced parts move the level of speech: up at once, down slowly and only behind the third in a row
	if (type == k_class_voiced)
	{
		voiced_count++;
		if (voiced_count > 3)
		{
			old_level = (float)pow(10.0, speech_level * 0.1f);
			new_level = (float)pow(10.0, *energy * 0.1f);
			analysis->speech_level = 10.0f * (float)log10((old_level * 0.9f) + new_level * 0.1f);
		}
		if (analysis->speech_level < *energy)
			analysis->speech_level = *energy;
	}
	else
		voiced_count = 0;
	analysis->active_count = active_count;
	analysis->voiced_count = voiced_count;
	analysis->hangover = hangover;
	analysis->last_energy = last_energy;
}

// How far the larger of two pitches is from the nearest multiple of the smaller one, as a share: 0 is an exact multiple.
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

// The places of the lowest and of the second lowest value; the first one of equals. There must be at least two.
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

// The number of the candidate with the best correlation within 20 percent of a given pitch; if there is none, of the one nearest to it.
// @retail 0x33f2e8
int pitch_nearest_candidate(float pitch, s_wmav_part *part)
{
	int best_close = -1;
	int nearest = -1;
	volatile int *nearest_slot = &nearest;       // `nearest`, volatile for the compiler only: the original reads it from memory each time
	float best_value = 0.0f;
	float larger, difference;
	int i;

	for (i = 0; i < k_pitch_candidates; i++)
	{
		larger = part->candidates[i] > pitch ? part->candidates[i] : pitch;
		difference = part->candidates[i] - pitch;
		if (fabs(difference) / larger < 0.2)
		{
			if (best_close < 0 || part->candidate_values[i] > best_value)
			{
				best_value = part->candidate_values[i];
				best_close = i;
			}
		}
		if (*nearest_slot < 0 || absolute(difference) < absolute(part->candidates[*nearest_slot] - pitch))
			*nearest_slot = i;
	}
	if (best_close < 0)
		best_close = nearest;
	return best_close;
}

// Frees the buffers of the pitch analysis, as many as there are.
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

// Sets up a part: the range of its lags in samples, where `step` thins out the samples of the first search, and the buffers, which all
// parts share. The longest lag is 15 ms.
// @retail 0x33f405
void part_analysis_init(s_wmav_part *part, s_wmav_pitch_analysis *analysis, dword samples_per_second, short min_lag, int step)
{
	part->max_lag = (int)(samples_per_second * 0.015 + 0.2);
	part->min_lag = min_lag;
	part->step = step;
	part->values = analysis->correlation;
	part->peaks = analysis->peaks;
	part->unused = analysis->unused;
}

// Allocates the buffers of the pitch analysis and sets its start values. A frame has `samples` samples and `parts` parts; the low-pass
// filtered input keeps `filtered_count` samples. k_wmav_no_memory leaves what was allocated for pitch_analysis_free.
// @retail 0x33f453
HRESULT pitch_analysis_init(s_wmav_pitch_analysis *analysis, dword samples_per_second, word samples, word parts, int mode, int filtered_count, dword step, short max_lag)
{
	int i, size;
	float parts_per_sample;

	analysis->frame_samples = samples;
	analysis->parts = parts;
	parts_per_sample = (float)analysis->parts / analysis->frame_samples;
	analysis->mode = mode;
	analysis->energies = 0;
	analysis->decimated = 0;
	analysis->filtered = 0;
	analysis->samples_per_second = samples_per_second;
	analysis->voiced_count = 0;
	analysis->hangover = 0;
	analysis->active_count = 0;
	analysis->last_energy = 30.0f;
	analysis->noise_crossings = 0.1f;
	// the ring for the noise level: a little more than the 1.5 seconds that pitch_track_energy_levels looks at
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
	// three more for the zeros behind the samples, see pitch_find_candidates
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

// Works out energy, zero crossings, peaks and pitch candidates of a part, which begins at `samples`.
// @retail 0x33f5bb
void part_analyse(s_wmav_pitch_analysis *analysis, const float *samples, s_wmav_part *part)
{
	int count = analysis->frame_samples / analysis->parts;
	int i;
	float energy, inverse, mean, magnitudes;

	energy = dot_product(samples, samples, count);
	if (energy < k_smallest_energy)
		energy = k_smallest_energy;
	part->energy = 10.0f * (float)log10(energy);
	inverse = 1.0f / count;
	mean = 1.0f / count * energy;
	part->power = mean;
	part->zero_crossings = zero_crossing_rate(samples, count);
	// root of the mean square over the mean magnitude: 1 for a flat signal, more with single peaks
	magnitudes = 0.0f;
	for (i = 0; i < count; i++)
		magnitudes += (float)fabs(samples[i]);
	if (magnitudes < k_smallest_sum)
		magnitudes = k_smallest_sum;
	part->peakiness = (float)sqrt(mean) / (1.0f / count * magnitudes);
	pitch_low_pass(samples, analysis->filtered, analysis->filtered_count, count, analysis->samples_per_second);
	pitch_find_candidates(analysis->filtered, analysis->decimated, analysis->filtered_count, part);
}

// Shows the first `parts` parts of the input to pitch_track_energy_levels before their analysis begins, so that the noise level is known.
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
