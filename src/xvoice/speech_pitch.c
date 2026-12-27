// Pitch and class of one part of the input: begin with part_analyse, which finds the candidates for the pitch, and part_classify. The class
// comes from energy, correlation and zero crossings, with limits for each sample rate. encoder_analyse_parts calls both.
// @flags /O1 /Oi
// @symbol __CIpow 0x372d48
#include "wmav_lib.h"
#include "layout_checks.h"

typedef struct s_low_pass { float a[4]; float gain; } s_low_pass;
CHECK_SIZE(s_low_pass, 0x14);

double log10(double);
double pow(double, double);
double fabs(double);
double sqrt(double);

double absolute(double value);
int cpu_has_sse(void);
float dot_product(const float *a, const float *b, int count);

extern const s_low_pass g_low_pass_8k, g_low_pass_11k, g_low_pass_16k, g_low_pass_22k;

// Follows the level of speech and the level of noise, in dB, with the energy of one more part. The noise level is the smallest
// smoothed energy of about 1.5 seconds; the speech level is set here only once, from the largest one, when the first 1.5
// seconds are over.
// @retail 0x33e163
void pitch_track_energy_levels(s_wmav_pitch_analysis *pitch, float energy)
{
	int limit, i, count;
	float ratio, lowest, difference, extreme;
	double share;
	float weight;

	ratio = (float)pitch->parts / pitch->frame_samples;
	pitch->energies_seen++;
	limit = (int)(ratio * (pitch->samples_per_second * 1.5f) + 0.2f);
	if (pitch->energies_seen > limit)
		pitch->energies_seen = limit;
	lowest = pitch->minimum;
	difference = energy - pitch->minimum;
	difference = (float)(difference * difference);
	lowest = (float)(lowest * lowest);
	if ((difference + lowest) > 0.0f)
		share = (float)((float)(lowest * 0.8f) / (difference + lowest));
	else
		share = 0.0;
	weight = (float)share;
	if (weight < 0.05f)
		weight = 0.05f;
	pitch->smoothed = (float)((1.0f - weight) * energy + weight * pitch->smoothed);
	pitch->energies[pitch->energy_index] = pitch->smoothed;
	pitch->energy_index++;
	if (pitch->energy_index >= pitch->energy_count)
		pitch->energy_index = 0;
	count = pitch->energy_count;
	if (pitch->energies_seen == limit - 1)
		count = limit - 1;
	extreme = pitch->energies[0];
	for (i = 1; i < count; i++)
		if (extreme > pitch->energies[i])
			extreme = pitch->energies[i];
	pitch->minimum = extreme;
	pitch->noise_level = 10.0f * (float)log10(extreme * pitch->frame_samples / pitch->parts);
	if (pitch->energies_seen == limit - 1)
	{
		for (i = limit; i < pitch->energy_count; i++)
			pitch->energies[i] = extreme;
		extreme = pitch->energies[0];
		for (i = 1; i < count; i++)
			if (extreme < pitch->energies[i])
				extreme = pitch->energies[i];
		pitch->speech_level = 10.0f * (float)log10(extreme * pitch->frame_samples / pitch->parts);
		if (pitch->speech_level < pitch->noise_level + 15.0f)
			pitch->noise_level = pitch->speech_level - 15.0f;
	}
}

// How often the samples change their sign, as a share of their count.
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

// Low-pass filter in front of the search for the pitch: appends the filtered samples to the ones of the parts before.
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
		for (j = 0; j < 3; j++)
			value -= a[j] * out[old + i - 1 - j];
		out[old + i] = value;
	}
}

// Finds the five best pitch lags of a part: correlation of every n-th sample first, then of all samples around each of the
// five. The best one becomes the pitch.
// @retail 0x33e42e
void pitch_find_candidates(const float *samples, float *work, int size, s_wmav_part *sub)
{
	float *values = sub->values;
	float *peaks = sub->peaks;
	int step = sub->step;
	int lag_low, lag_high, count, i, j, k, m, overlap, first, last, lag, start, end, rising, phase;
	float sum, sum_at_lag, energy_a, energy_b, best, t, u;
	const float *p;
	const float *from;
	float *to, *peak, *first_peak;

	phase = 0;
	for (i = 0, k = 0; i < size; i++)
	{
		if (phase == 0)
			work[k++] = samples[i];
		phase++;
		if (phase == step)
			phase = 0;
	}
	work[k++] = 0.0f;
	work[k] = 0.0f;
	work[k + 1] = 0.0f;
	count = size / step;
	lag_high = sub->max_lag / step;
	if (lag_high * step > sub->max_lag)
		lag_high--;
	lag_low = sub->min_lag / step;
	if (lag_low * step < sub->min_lag)
		lag_low++;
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
	from = values + lag_low;
	rising = 1;
	to = first_peak = peaks + lag_low;
	for (i = lag_low; i < lag_high; i++)
	{
		if (from[0] > from[1])
		{
			*to = rising * from[0];
			rising = 0;
		}
		else
		{
			*to = 0.0f;
			rising = 1;
		}
		from++;
		to++;
	}
	*to = rising * *from;
	for (i = 0; i < 5; i++)
	{
		sub->candidates[i] = 0.0f;
		sub->candidate_values[i] = 0.0f;
	}
	peak = first_peak;
	for (i = lag_low; i <= lag_high; i++, peak++)
	{
		if (*peak > sub->candidate_values[4])
		{
			for (j = 0; j < 4; j++)
				if (*peak > sub->candidate_values[j])
					break;
			for (k = 4; k > j; k--)
			{
				sub->candidate_values[k] = sub->candidate_values[k - 1];
				sub->candidates[k] = sub->candidates[k - 1];
			}
			sub->candidate_values[j] = *peak;
			sub->candidates[j] = (float)(i * step);
		}
	}
	for (i = 0; i < 5; i++)
	{
		if ((float)sub->min_lag > sub->candidates[i])
			break;
		if (step != 1)
		{
			first = (int)(sub->candidates[i] - step - 2.0f);
			if (first < sub->min_lag)
				first = sub->min_lag;
			last = (int)(step + sub->candidates[i] + 2.0f);
			if (last > sub->max_lag)
				last = sub->max_lag;
		}
		else
		{
			first = (int)(sub->candidates[i] - 4.0f);
			if (first < sub->min_lag)
				first = sub->min_lag;
			last = (int)(sub->candidates[i] + 4.0f);
			if (last > sub->max_lag)
				last = sub->max_lag;
		}
		m = size - last;
		energy_a = 0.0f;
		energy_b = 0.0f;
		overlap = m * 2 - size;
		p = samples;
		if (overlap > 1)
		{
			for (j = 0; j < m - overlap; j++)
			{
				t = *p++;
				energy_a += t * t;
			}
			for (j = m - overlap; j < m; j++)
			{
				t = *p++;
				sum_at_lag = t * t;
				energy_a += sum_at_lag;
				energy_b += sum_at_lag;
			}
			for (j = m; j < size; j++)
			{
				t = *p++;
				energy_b += t * t;
			}
		}
		else
		{
			for (j = 0; j < m; j++)
			{
				t = p[0];
				energy_a += t * t;
				t = p[last];
				p++;
				energy_b += t * t;
			}
		}
		if (energy_a < 1e-6f)
			energy_a = 1e-6f;
		if (energy_b < 1e-6f)
			energy_b = 1e-6f;
		sum = 0.0f;
		for (j = 0; j < m; j++)
			sum += samples[j] * samples[j + last];
		best = sum / (float)sqrt(energy_b * energy_a);
		sub->candidates[i] = (float)last;
		sub->candidate_values[i] = best;
		start = 0;
		end = last;
		for (lag = last - 1; lag >= first; lag--)
		{
			if (lag % 2 == 0)
			{
				t = samples[start];
				u = samples[start + m];
				start++;
				energy_a = energy_a - t * t + u * u;
			}
			else
			{
				end--;
				t = samples[end];
				u = samples[end + m];
				energy_b = energy_b + t * t - u * u;
			}
			__asm
			{
				mov esi, start
				mov edi, lag
				shl esi, 2
				shl edi, 2
				add esi, samples
				add edi, esi
				fldz
				mov ecx, m
			product:
				fld dword ptr [esi]
				fmul dword ptr [edi]
				add esi, 4
				add edi, 4
				faddp st(1), st
				dec ecx
				jne product
				fstp sum_at_lag
			}
			if (energy_a < 1e-6f)
				energy_a = 1e-6f;
			if (energy_b < 1e-6f)
				energy_b = 1e-6f;
			t = (float)sqrt(energy_b * energy_a);
			if (sum_at_lag > 0.9999f * t)
				sum_at_lag = 0.9999f * t;
			sum_at_lag /= t;
			if (sum_at_lag > best)
			{
				best = sum_at_lag;
				sub->candidates[i] = (float)lag;
				sub->candidate_values[i] = sum_at_lag;
			}
		}
		if (i == 0)
		{
			sub->correlation = best;
			sub->pitch = sub->candidates[i];
		}
		else
		{
			if (best > sub->correlation)
			{
				sub->correlation = best;
				sub->pitch = sub->candidates[i];
			}
		}
	}
	if (i == 0)
	{
		sub->correlation = 0.0f;
		sub->pitch = (float)sub->min_lag;
	}
	for (; i < 5; i++)
	{
		sub->candidates[i] = 100.0f;
		sub->candidate_values[i] = -100.0f;
	}
}

// Sorts a part into silence, unvoiced, voiced or transition, by energy, zero crossings, correlation and peaks. The same rules
// stand here four times, once for each sample rate.
// @retail 0x33e9a1
void part_classify(s_wmav_pitch_analysis *pitch, s_wmav_part *sub)
{
	s_wmav_part *part = sub;
	int voiced_count = pitch->voiced_count;
	int hangover = pitch->hangover;
	int active_count = pitch->active_count;
	float last_energy = pitch->last_energy;
	float noise_crossings = pitch->noise_crossings;
	float speech = pitch->speech_level;
	float noise = pitch->noise_level;
	float old_power, new_power, range;
	const float *energy;
	int type, found;

	range = speech - noise;
	if (range < 15.0f)
	{
		noise = speech - 15.0f;
		range = 15.0f;
	}
	if (pitch->samples_per_second == 8000)
	{
		energy = &part->energy;
		if (*energy < 30.0f)
			type = k_class_silence;
		else if (*energy < 0.2f * range + noise)
		{
			if (part->peakiness > 2.5f || fabs(last_energy - *energy) > 25.0)
				type = k_class_transition;
			else if (part->zero_crossings > 0.4 && noise_crossings * 2.0f < part->zero_crossings)
				type = k_class_unvoiced;
			else
				type = k_class_silence;
		}
		else if (*energy < 0.5f * range + noise)
		{
			if (fabs(last_energy - *energy) > 25.0 || part->peakiness > 1.7f)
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
			if (*energy < 0.3f * range + noise && part->peakiness < 2.2f && fabs(*energy - last_energy) < 20.0)
			{
				if (part->correlation < 0.6f)
					type = k_class_unvoiced;
				else
					type = k_class_voiced;
			}
			else if (part->correlation < 0.4f && part->peakiness < 1.4f && *energy < 0.4f * range + noise)
				type = k_class_unvoiced;
			else if (part->correlation > 0.6f || part->peakiness < 1.5f && part->correlation > 0.4f)
				type = k_class_voiced;
			else
				type = k_class_transition;
		}
		else if (part->zero_crossings < 0.5f)
		{
			if (*energy < 0.3f * range + noise && part->peakiness < 0.2f && fabs(*energy - last_energy) < 20.0)
				type = k_class_unvoiced;
			else if (part->peakiness > 1.7f)
				type = k_class_transition;
			else if (part->correlation > 0.6f)
				type = k_class_voiced;
			else if (part->peakiness > 1.5f)
				type = k_class_transition;
			else if (part->correlation < 0.4f && part->peakiness < 1.3f && *energy < 0.6f * range + noise)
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
			if (*energy < 0.3f * range + noise && part->peakiness < 2.2f && fabs(*energy - last_energy) < 20.0)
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
				else if (0.7f * range + noise < *energy)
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
		found = type;
		if (type != k_class_silence)
			hangover = 6;
		else
		{
			if (active_count < 3)
				hangover = 0;
			hangover--;
			if (hangover <= 0)
				hangover = 0;
			else
			{
				if (*energy < 0.2f * range + noise)
					type = k_class_unvoiced;
				else if (part->zero_crossings > 0.4f && part->correlation < 0.4f)
					type = k_class_unvoiced;
				else if (part->zero_crossings < 0.5f && part->correlation > 0.7f)
					type = k_class_voiced;
				else if (fabs(last_energy - *energy) > 25.0 || part->peakiness > 2.0f)
					type = k_class_transition;
				else
					type = k_class_unvoiced;
			}
		}
		part->type = type;
		if (found != 0)
			active_count++;
		else
			active_count = 0;
	}
	else if (pitch->samples_per_second == 11025)
	{
		energy = &part->energy;
		if (*energy < 30.0f)
			type = k_class_silence;
		else if (*energy < 0.2f * range + noise)
		{
			if (part->peakiness > 2.5f || fabs(last_energy - *energy) > 25.0)
				type = k_class_transition;
			else if (part->zero_crossings > 0.4 && noise_crossings * 2.0f < part->zero_crossings)
				type = k_class_unvoiced;
			else
				type = k_class_silence;
		}
		else if (*energy < 0.5f * range + noise)
		{
			if (fabs(last_energy - *energy) > 25.0 || part->peakiness > 1.7f)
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
			if (*energy < 0.3f * range + noise && part->peakiness < 2.2f && fabs(*energy - last_energy) < 20.0)
			{
				if (part->correlation < 0.6f)
					type = k_class_unvoiced;
				else
					type = k_class_voiced;
			}
			else if (part->correlation < 0.4f && part->peakiness < 1.4f && *energy < 0.4f * range + noise)
				type = k_class_unvoiced;
			else if (part->correlation > 0.6f || part->peakiness < 1.5f && part->correlation > 0.4f)
				type = k_class_voiced;
			else
				type = k_class_transition;
		}
		else if (part->zero_crossings < 0.5f)
		{
			if (*energy < 0.3f * range + noise && part->peakiness < 0.2f && fabs(*energy - last_energy) < 20.0)
				type = k_class_unvoiced;
			else if (part->peakiness > 1.7f)
				type = k_class_transition;
			else if (part->correlation > 0.6f)
				type = k_class_voiced;
			else if (part->peakiness > 1.5f)
				type = k_class_transition;
			else if (part->correlation < 0.4f && part->peakiness < 1.3f && *energy < 0.6f * range + noise)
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
			if (*energy < 0.3f * range + noise && part->peakiness < 2.2f && fabs(*energy - last_energy) < 20.0)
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
				else if (0.7f * range + noise < *energy)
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
		found = type;
		if (type != k_class_silence)
			hangover = 6;
		else
		{
			if (active_count < 3)
				hangover = 0;
			hangover--;
			if (hangover <= 0)
				hangover = 0;
			else
			{
				if (*energy < 0.2f * range + noise)
					type = k_class_unvoiced;
				else if (part->zero_crossings > 0.4f && part->correlation < 0.4f)
					type = k_class_unvoiced;
				else if (part->zero_crossings < 0.5f && part->correlation > 0.7f)
					type = k_class_voiced;
				else if (fabs(last_energy - *energy) > 25.0 || part->peakiness > 2.0f)
					type = k_class_transition;
				else
					type = k_class_unvoiced;
			}
		}
		part->type = type;
		if (found != 0)
			active_count++;
		else
			active_count = 0;
	}
	else if (pitch->samples_per_second == 16000)
	{
		energy = &part->energy;
		if (*energy < 30.0f)
			type = k_class_silence;
		else if (*energy < 0.2f * range + noise)
		{
			if (part->peakiness > 2.5f || fabs(last_energy - *energy) > 25.0)
				type = k_class_transition;
			else if (part->zero_crossings > 0.4 && noise_crossings * 2.0f < part->zero_crossings)
				type = k_class_unvoiced;
			else
				type = k_class_silence;
		}
		else if (*energy < 0.5f * range + noise)
		{
			if (fabs(last_energy - *energy) > 25.0 || part->peakiness > 1.7f)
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
			if (*energy < 0.3f * range + noise && part->peakiness < 2.2f && fabs(*energy - last_energy) < 20.0)
			{
				if (part->correlation < 0.6f)
					type = k_class_unvoiced;
				else
					type = k_class_voiced;
			}
			else if (part->correlation < 0.4f && part->peakiness < 1.4f && *energy < 0.4f * range + noise)
				type = k_class_unvoiced;
			else if (part->correlation > 0.6f || part->peakiness < 1.5f && part->correlation > 0.4f)
				type = k_class_voiced;
			else
				type = k_class_transition;
		}
		else if (part->zero_crossings < 0.5f)
		{
			if (*energy < 0.3f * range + noise && part->peakiness < 0.2f && fabs(*energy - last_energy) < 20.0)
				type = k_class_unvoiced;
			else if (part->peakiness > 1.7f)
				type = k_class_transition;
			else if (part->correlation > 0.6f)
				type = k_class_voiced;
			else if (part->peakiness > 1.5f)
				type = k_class_transition;
			else if (part->correlation < 0.4f && part->peakiness < 1.3f && *energy < 0.6f * range + noise)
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
			if (*energy < 0.3f * range + noise && part->peakiness < 2.2f && fabs(*energy - last_energy) < 20.0)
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
				else if (0.7f * range + noise < *energy)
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
		found = type;
		if (type != k_class_silence)
			hangover = 6;
		else
		{
			if (active_count < 3)
				hangover = 0;
			hangover--;
			if (hangover <= 0)
				hangover = 0;
			else
			{
				if (*energy < 0.2f * range + noise)
					type = k_class_unvoiced;
				else if (part->zero_crossings > 0.4f && part->correlation < 0.4f)
					type = k_class_unvoiced;
				else if (part->zero_crossings < 0.5f && part->correlation > 0.7f)
					type = k_class_voiced;
				else if (fabs(last_energy - *energy) > 25.0 || part->peakiness > 2.0f)
					type = k_class_transition;
				else
					type = k_class_unvoiced;
			}
		}
		part->type = type;
		if (found != 0)
			active_count++;
		else
			active_count = 0;
	}
	else
	{
		energy = &part->energy;
		if (*energy < 30.0f)
			type = k_class_silence;
		else if (*energy < 0.2f * range + noise)
		{
			if (part->peakiness > 2.5 || fabs(last_energy - *energy) > 25.0)
				type = k_class_transition;
			else if (part->zero_crossings > 0.4 && noise_crossings * 2.0f < part->zero_crossings)
				type = k_class_unvoiced;
			else
				type = k_class_silence;
		}
		else if (*energy < 0.5f * range + noise)
		{
			if (fabs(last_energy - *energy) > 25.0 || part->peakiness > 1.7f)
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
			if (*energy < 0.3f * range + noise && part->peakiness < 2.2f && fabs(*energy - last_energy) < 20.0)
			{
				if (part->correlation < 0.6)
					type = k_class_unvoiced;
				else
					type = k_class_voiced;
			}
			else if (part->correlation < 0.4f && part->peakiness < 1.4f && *energy < 0.4f * range + noise)
				type = k_class_unvoiced;
			else if (part->correlation > 0.6f || part->peakiness < 1.5f && part->correlation > 0.4f)
				type = k_class_voiced;
			else
				type = k_class_transition;
		}
		else if (part->zero_crossings < 0.5f)
		{
			if (*energy < 0.3f * range + noise && part->peakiness < 0.2f && fabs(*energy - last_energy) < 20.0)
				type = k_class_unvoiced;
			else if (part->peakiness > 1.7f)
				type = k_class_transition;
			else if (part->correlation > 0.6f)
				type = k_class_voiced;
			else if (part->peakiness > 1.5f)
				type = k_class_transition;
			else if (part->correlation < 0.4f && part->peakiness < 1.3f && *energy < 0.6f * range + noise)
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
			if (*energy < 0.3f * range + noise && part->peakiness < 2.2f && fabs(*energy - last_energy) < 20.0)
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
				else if (0.7f * range + noise < *energy)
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
		found = type;
		if (type != k_class_silence)
			hangover = 6;
		else
		{
			if (active_count < 3)
				hangover = 0;
			hangover--;
			if (hangover <= 0)
				hangover = 0;
			else
			{
				if (*energy < 0.2f * range + noise)
					type = k_class_unvoiced;
				else if (part->zero_crossings > 0.4f && part->correlation < 0.4f)
					type = k_class_unvoiced;
				else if (part->zero_crossings < 0.5f && part->correlation > 0.7f)
					type = k_class_voiced;
				else if (fabs(last_energy - *energy) > 25.0 || part->peakiness > 2.0f)
					type = k_class_transition;
				else
					type = k_class_unvoiced;
			}
		}
		part->type = type;
		if (found != 0)
			active_count++;
		else
			active_count = 0;
	}
	if (active_count > 500)
		active_count = 500;
	if (voiced_count > 500)
		voiced_count = 500;
	if (type == k_class_voiced)
	{
		voiced_count++;
		if (voiced_count > 3)
		{
			old_power = (float)pow(10.0, speech * 0.1f);
			new_power = (float)pow(10.0, *energy * 0.1f);
			pitch->speech_level = 10.0f * (float)log10((old_power * 0.9f) + new_power * 0.1f);
		}
		if (pitch->speech_level < *energy)
			pitch->speech_level = *energy;
	}
	else
		voiced_count = 0;
	pitch->active_count = active_count;
	pitch->voiced_count = voiced_count;
	pitch->hangover = hangover;
	pitch->last_energy = last_energy;
}

// How far the larger of two pitches is from a multiple of the smaller one, 0 to 1.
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

// Finds the lowest and the second lowest of some values.
// @retail 0x33f274
void find_two_lowest(const float *cost, int count, int *best, int *second)
{
	int i;
	float value;

	*best = 0;
	value = cost[0];
	for (i = 1; i < count; i++)
	{
		if (value > cost[i])
		{
			value = cost[i];
			*best = i;
		}
	}
	if (*best == 0)
		*second = 1;
	else
		*second = 0;
	value = cost[*second];
	for (i = *second + 1; i < count; i++)
	{
		if (*best != i && value > cost[i])
		{
			value = cost[i];
			*second = i;
		}
	}
}

// The candidate with the best correlation within 20 percent of a given pitch; if there is none, the one nearest to it.
// @retail 0x33f2e8
int pitch_nearest_candidate(float pitch, s_wmav_part *part)
{
	int best = -1;
	int nearest = -1;
	volatile int *closest = &nearest;       // volatile for the compiler only: the original reads it from memory each time
	float best_value = 0.0f;
	float larger, difference;
	int i;

	for (i = 0; i < 5; i++)
	{
		larger = part->candidates[i] > pitch ? part->candidates[i] : pitch;
		difference = part->candidates[i] - pitch;
		if (fabs(difference) / larger < 0.2)
		{
			if (best < 0 || part->candidate_values[i] > best_value)
			{
				best_value = part->candidate_values[i];
				best = i;
			}
		}
		if (*closest < 0 || absolute(difference) < absolute(part->candidates[*closest] - pitch))
			*closest = i;
	}
	if (best < 0)
		best = nearest;
	return best;
}

// Frees the buffers of the pitch analysis.
// @retail 0x33f3aa
void pitch_analysis_free(s_wmav_pitch_analysis *pitch)
{
	if (pitch->energies)
		speech_free(pitch->energies);
	if (pitch->decimated)
		speech_free(pitch->decimated);
	if (pitch->filtered)
		speech_free(pitch->filtered);
	if (pitch->correlation)
		speech_free(pitch->correlation);
	if (pitch->peaks)
		speech_free(pitch->peaks);
	if (pitch->unused)
		speech_free(pitch->unused);
}

// Sets up what is known of one part.
// @retail 0x33f405
void part_analysis_init(s_wmav_part *part, s_wmav_pitch_analysis *pitch, dword samples_per_second, short min_lag, int step)
{
	part->max_lag = (int)(samples_per_second * 0.015 + 0.2);
	part->min_lag = min_lag;
	part->step = step;
	part->values = pitch->correlation;
	part->peaks = pitch->peaks;
	part->unused = pitch->unused;
}

// Allocates the buffers of the pitch analysis and sets its start values. k_wmav_no_memory leaves what was allocated for
// pitch_analysis_free.
// @retail 0x33f453
HRESULT pitch_analysis_init(s_wmav_pitch_analysis *pitch, dword samples_per_second, word samples, word parts, int mode, int filtered_count, dword step, short max_lag)
{
	int i, size;
	float ratio;

	pitch->frame_samples = samples;
	pitch->parts = parts;
	ratio = (float)pitch->parts / pitch->frame_samples;
	pitch->mode = mode;
	pitch->energies = 0;
	pitch->decimated = 0;
	pitch->filtered = 0;
	pitch->samples_per_second = samples_per_second;
	pitch->voiced_count = 0;
	pitch->hangover = 0;
	pitch->active_count = 0;
	pitch->last_energy = 30.0f;
	pitch->noise_crossings = 0.1f;
	pitch->energy_count = (int)(ratio * (samples_per_second * 1.52f) + 0.2f);
	pitch->energies = speech_allocate(pitch->energy_count * sizeof(float));
	if (pitch->energies == 0)
		return k_wmav_no_memory;
	for (i = 0; i < pitch->energy_count; i++)
		pitch->energies[i] = 100.0f;
	pitch->smoothed = 100.0f;
	pitch->filtered_count = filtered_count;
	pitch->minimum = 100.0f;
	pitch->energies_seen = 0;
	pitch->energy_index = 0;
	pitch->speech_level = 60.0f;
	pitch->noise_level = 30.0f;
	pitch->decimated = speech_allocate(filtered_count * sizeof(float) / step + 3 * sizeof(float));
	if (pitch->decimated == 0)
		return k_wmav_no_memory;
	pitch->filtered = speech_allocate(pitch->filtered_count * sizeof(float));
	if (pitch->filtered == 0)
		return k_wmav_no_memory;
	for (i = 0; i < pitch->filtered_count; i++)
		pitch->filtered[i] = 0.0f;
	pitch->correlation = 0;
	pitch->peaks = 0;
	pitch->unused = 0;
	size = (max_lag + 1) * sizeof(float);
	pitch->correlation = speech_allocate(size);
	if (pitch->correlation == 0)
		return k_wmav_no_memory;
	pitch->peaks = speech_allocate(size);
	if (pitch->peaks == 0)
		return k_wmav_no_memory;
	pitch->unused = speech_allocate(size);
	if (pitch->unused == 0)
		return k_wmav_no_memory;
	return k_wmav_ok;
}

// Works out energy, zero crossings, peaks and pitch candidates of a part.
// @retail 0x33f5bb
void part_analyse(s_wmav_pitch_analysis *pitch, const float *samples, s_wmav_part *part)
{
	int count = pitch->frame_samples / pitch->parts;
	int i;
	float energy, inverse, mean, sum;

	energy = dot_product(samples, samples, count);
	if (energy < 1e-5f)
		energy = 1e-5f;
	part->energy = 10.0f * (float)log10(energy);
	inverse = 1.0f / count;
	mean = 1.0f / count * energy;
	part->power = mean;
	part->zero_crossings = zero_crossing_rate(samples, count);
	sum = 0.0f;
	for (i = 0; i < count; i++)
		sum += (float)fabs(samples[i]);
	if (sum < 1e-6f)
		sum = 1e-6f;
	part->peakiness = (float)sqrt(mean) / (1.0f / count * sum);
	pitch_low_pass(samples, pitch->filtered, pitch->filtered_count, count, pitch->samples_per_second);
	pitch_find_candidates(pitch->filtered, pitch->decimated, pitch->filtered_count, part);
}

// Shows some parts of the input to pitch_track_energy_levels before their analysis begins.
// @retail 0x33f696
void pitch_prime_energy_levels(s_wmav_pitch_analysis *pitch, const float *samples, int parts)
{
	int count = pitch->frame_samples / pitch->parts;
	int offset = 0;
	int i;
	float energy, inverse;

	for (i = 0; i < parts; i++)
	{
		energy = dot_product(&samples[offset], &samples[offset], count);
		offset += count;
		if (energy < 1e-5f)
			energy = 1e-5f;
		inverse = 1.0f / count;
		pitch_track_energy_levels(pitch, inverse * energy);
	}
}
