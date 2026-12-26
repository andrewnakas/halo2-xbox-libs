// Speech codec "wmav": smoothed energy, zero crossings, search for the pitch by autocorrelation, and the decision
// whether a part of a frame is silent, unvoiced, voiced or a transition.
// @flags /O1 /Oi
#include "wmav_lib.h"

double log10(double);
double pow(double, double);
double fabs(double);
double sqrt(double);
double absv(double value);
int g_SupportSSE1(void);

typedef struct s_low_pass { float a[4]; float gain; } s_low_pass;
extern const s_low_pass data_462fd0, data_462fe4, data_462ff8, data_46300c;

void dspSmoothEnergy(s_wmav_pcp *pcp, float energy)
{
	int limit, i, count;
	float ratio, old, difference, a, b, weight, value;

	ratio = (float)pcp->field_4 / pcp->field_6;
	pcp->field_40++;
	limit = (int)(ratio * (pcp->samples_per_second * 1.5f) + 0.2f);
	if (pcp->field_40 > limit)
		pcp->field_40 = limit;
	old = pcp->minimum;
	difference = energy - pcp->minimum;
	difference = difference * difference;
	a = old * old;
	b = difference + a;
	if (b > 0.0f)
		weight = a * 0.8f / b;
	else
		weight = 0.0f;
	if (weight < 0.05f)
		weight = 0.05f;
	pcp->smoothed = (1.0f - weight) * energy + weight * pcp->smoothed;
	pcp->energies[pcp->energy_index] = pcp->smoothed;
	pcp->energy_index++;
	count = pcp->energy_count;
	if (pcp->energy_index >= count)
		pcp->energy_index = 0;
	if (pcp->field_40 == limit - 1)
		count = limit - 1;
	value = pcp->energies[0];
	for (i = 1; i < count; i++)
		if (value > pcp->energies[i])
			value = pcp->energies[i];
	pcp->minimum = value;
	pcp->noise_level = 10.0f * (float)log10(value * pcp->field_6 / pcp->field_4);
	if (pcp->field_40 == limit - 1)
	{
		for (i = limit; i < pcp->energy_count; i++)
			pcp->energies[i] = value;
		value = pcp->energies[0];
		for (i = 1; i < count; i++)
			if (value < pcp->energies[i])
				value = pcp->energies[i];
		pcp->speech_level = 10.0f * (float)log10(value * pcp->field_6 / pcp->field_4);
		if (pcp->speech_level < pcp->noise_level + 15.0f)
			pcp->noise_level = pcp->speech_level - 15.0f;
	}
}

float dspZeroCrosCount(const float *samples, int count)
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

void dspPitchLPF(const float *samples, float *out, int size, int count, dword samples_per_second)
{
	const float *a;
	float gain, value;
	int i, j, old;

	switch (samples_per_second)
	{
	case 22050:
		gain = data_46300c.gain;
		a = data_46300c.a;
		break;
	case 16000:
		gain = data_462ff8.gain;
		a = data_462ff8.a;
		break;
	case 11025:
		gain = data_462fe4.gain;
		a = data_462fe4.a;
		break;
	case 8000:
		gain = data_462fd0.gain;
		a = data_462fd0.a;
		break;
	default:
		gain = data_462fd0.gain;
		a = data_462fd0.a;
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

void dspPitchCandidates(const float *samples, float *work, int size, s_wmav_sub_pcp *sub)
{
	float *values = sub->values;
	float *peaks = sub->peaks;
	int step = sub->step;
	int lag_low, lag_high, count, i, j, k, m, n, overlap, first, last, lag, start, end, flag, phase;
	float sum, value, energy_a, energy_b, best, t, u;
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
	work[k] = 0.0f;
	to = &work[k + 1];
	*to++ = 0.0f;
	*to = 0.0f;
	count = size / step;
	lag_high = sub->max_lag / step;
	if (lag_high * step > sub->max_lag)
		lag_high--;
	lag_low = sub->min_lag / step;
	if (lag_low * step < sub->min_lag)
		lag_low++;
	if (g_SupportSSE1())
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
	flag = 1;
	to = first_peak = peaks + lag_low;
	for (i = lag_low; i < lag_high; i++)
	{
		if (from[0] > from[1])
		{
			*to = flag * from[0];
			flag = 0;
		}
		else
		{
			*to = 0.0f;
			flag = 1;
		}
		from++;
		to++;
	}
	*to = flag * *from;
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
		}
		else
		{
			first = (int)(sub->candidates[i] - 4.0f);
			if (first < sub->min_lag)
				first = sub->min_lag;
			last = (int)(sub->candidates[i] + 4.0f);
		}
		if (last > sub->max_lag)
			last = sub->max_lag;
		m = size - last;
		energy_a = 0.0f;
		energy_b = 0.0f;
		overlap = m * 2 - size;
		p = samples;
		if (overlap > 1)
		{
			n = m - overlap;
			for (j = 0; j < n; j++)
			{
				t = *p++;
				energy_a += t * t;
			}
			for (j = n; j < m; j++)
			{
				t = *p++;
				value = t * t;
				energy_a += value;
				energy_b += value;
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
				energy_b += t * t;
				p++;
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
				fstp value
			}
			if (energy_a < 1e-6f)
				energy_a = 1e-6f;
			if (energy_b < 1e-6f)
				energy_b = 1e-6f;
			t = (float)sqrt(energy_b * energy_a);
			if (value > 0.9999f * t)
				value = 0.9999f * t;
			value /= t;
			if (value > best)
			{
				best = value;
				sub->candidates[i] = (float)lag;
				sub->candidate_values[i] = value;
			}
		}
		if (i == 0)
		{
			sub->correlation = best;
			sub->pitch = sub->candidates[0];
		}
		else if (best > sub->correlation)
		{
			sub->correlation = best;
			sub->pitch = sub->candidates[i];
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

float dspMultiCheck(float a, float b)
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

void dspMinCostIndex(const float *cost, int count, int *best, int *second)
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

int dspTrackPitch(float pitch, s_wmav_sub_pcp *sub)
{
	int best = -1;
	int nearest = -1;
	float best_value = 0.0f;
	float larger, difference;
	int i;

	for (i = 0; i < 5; i++)
	{
		larger = sub->candidates[i] > pitch ? sub->candidates[i] : pitch;
		difference = sub->candidates[i] - pitch;
		if (fabs(difference) / larger < 0.2)
		{
			if (best < 0 || sub->candidate_values[i] > best_value)
			{
				best_value = sub->candidate_values[i];
				best = i;
			}
		}
		if (nearest < 0 || absv(difference) < absv(sub->candidates[nearest] - pitch))
			nearest = i;
	}
	if (best < 0)
		best = nearest;
	return best;
}
