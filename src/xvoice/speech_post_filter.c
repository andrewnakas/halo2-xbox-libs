// The post filter: begin with post_filter_block, at the end. Harmonics and formants of the decoded speech are raised, the loudness is kept.
// @flags /O1 /Oi
#include "wmav_lib.h"

typedef int (*t_fft)(float *values, int bits);

// 0xc1c bytes last from frame to frame: input and output of the prediction filter, the old residual, the new one (160 values),
// and behind that: loudness, high-pass filter, what the formant filter adds to the next frames
enum { k_old_residual = 432, k_gain = 160, k_in_1 = 161, k_in_2 = 162, k_out_1 = 164, k_out_2 = 165, k_overlap = 167 };

double fabs(double);
double sqrt(double);
double log(double);
void *memset(void *, int, unsigned int);
#pragma intrinsic(fabs, sqrt, log, memset)

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

void float_clear(float *values, word count);
void float_copy(const float *from, float *to, word count);
float dot_product(const float *a, const float *b, short count);
int prediction_filter(float *to, const float *from, const float *filter, float *history, word count, word order);
void synthesis_filter(float *to, const float *from, const float *filter, float *history, short count, short order, short load, short save);

static const float g_tenth = 0.1f;
static const float g_ten = 10.0f;
static const float g_log10_of_2 = 0.30103f;
static const float g_decibels_of_amplitude = -20.0f;
static const float g_decibels_of_power = -10.0f;
extern const float g_post_filter_zeros[12][4];
extern const float g_post_filter_poles[12][4];

// Turns a spectrum by a quarter: from the logarithm of the amplitudes to the phases of minimum phase.
static HRESULT turn_phase(float *phase, t_fft forward, t_fft inverse)
{
	float value;
	HRESULT result;
	short i;

	for (i = 0; i < 64; i++)
		phase[128 - i] = phase[i];
	result = forward(phase, 7);
	if (result != k_wmav_ok)
		return result;
	for (i = 1; i < 64; i++)
	{
		value = phase[2 * i];
		phase[2 * i] = -phase[2 * i + 1];
		phase[2 * i + 1] = value;
	}
	phase[0] = 0.0f;
	phase[1] = 0.0f;
	inverse(phase, 7);
	return k_wmav_ok;
}

// Gives the values the loudness of the input, by a gain that follows slowly.
__forceinline void function_loudness(const float *input, float *values, float *loudness, int count)
{
	float in_sum, out_sum, ratio, gain;
	double step;
	int i;
	int left = count;

	__asm
	{
		fldz
		fldz
		mov ecx, left
		mov esi, input
		mov edi, values
	next_sum:
		fld dword ptr [esi]
		fabs
		faddp st(1), st
		add esi, 4
		fld dword ptr [edi]
		fabs
		add edi, 4
		dec ecx
		faddp st(2), st
		jne next_sum
		fstp in_sum
		fstp out_sum
	}
	ratio = out_sum == 0.0f ? 0.0f : in_sum / out_sum;
	i = 0;
	if (count > 0)
	{
		step = ratio * 0.01;
		gain = *loudness;
		do
		{
			gain = (float)(0.99 * gain + step);
			values[i] *= gain;
			i++;
		} while (i < count);
		*loudness = gain;
	}
}

// Product of two spectra: the first and the last value are real, 63 complex ones between them.
// @asm 0x34c802
// @retail 0x34c802
void spectrum_multiply(float *spectrum, const float *response)
{
	__asm
	{
		mov esi, spectrum
		mov edi, response
		fld dword ptr [esi]
		fmul dword ptr [edi]
		mov ecx, 64
		dec ecx
		add edi, 8
		fstp dword ptr [esi]
		add esi, 8
	next:
		fld dword ptr [esi]
		fmul dword ptr [edi]
		fld dword ptr [esi + 4]
		fmul dword ptr [edi + 4]
		fsubp st(1), st
		fld dword ptr [esi]
		fmul dword ptr [edi + 4]
		fld dword ptr [esi + 4]
		fmul dword ptr [edi]
		add esi, 8
		add edi, 8
		dec ecx
		faddp st(1), st
		fstp dword ptr [esi - 4]
		fstp dword ptr [esi - 8]
		jne next
		fld dword ptr [esi]
		fmul dword ptr [edi]
		fstp dword ptr [esi]
	}
}

// How much a filter leans to low frequencies: the correlation of neighbours, divided by the energy. k_wmav_fail and 0 without
// energy.
// @retail 0x34c850
static HRESULT filter_tilt(const float *filter, word order, float *tilt)
{
	float value = filter[0];
	float energy = (float)(value * value) + 1.0f;
	float product = filter[0] * filter[1];
	int i;

	for (i = 1; i < order - 1; i++)
	{
		value = filter[i];
		energy += value * value;
		product += filter[i] * filter[i + 1];
	}
	value = filter[order - 1];
	energy += value * value;
	product += filter[0];
	if (energy == 0.0f)
	{
		*tilt = 0.0f;
		return k_wmav_fail;
	}
	*tilt = product / energy;
	return k_wmav_ok;
}

// From a spectrum to its impulse response, cut off behind some samples, without its tilt if wanted, with the energy one; then
// back to a spectrum. Hands the result of a transform on.
// @retail 0x34c8cf
static HRESULT response_finish(float *response, short count, int take_tilt_out, t_fft forward, t_fft inverse)
{
	float work[128];
	float tilt, energy, gain;
	HRESULT result;
	short i;

	inverse(response, 7);
	float_clear(&response[count], (word)(130 - count));
	if (take_tilt_out)
	{
		response[count - 1] = 0.0f;
		result = filter_tilt(response, count, &tilt);
		if (result != k_wmav_ok)
			return result;
		tilt = (float)(tilt * -0.2);
		work[0] = response[0];
		for (i = 1; i < count - 1; i++)
			work[i] = tilt * response[i - 1] + response[i];
		work[count - 1] = tilt * response[count - 2];
		for (i = 0; i < count; i++)
			response[i] = work[i];
	}
	energy = 0.0f;
	for (i = 0; i < count; i++)
		energy += response[i] * response[i];
	if (energy == 0.0f)
		gain = 1.0f;
	else
		gain = (float)sqrt(1.0f / energy);
	for (i = 0; i < count; i++)
		response[i] *= gain;
	return forward(response, 7);
}

// The formant filter: spectrum of the prediction filter, its logarithm flattened, back with minimum phase. k_wmav_fail if the
// spectrum is flat.
// @retail 0x34c9dc
static HRESULT formant_filter_response(const float *filter, float *response, short count, word shape, int take_tilt_out, t_fft forward, t_fft inverse,
	word order, short mode)
{
	float spectrum[130];
	float phase[130];
	float most, least, range, power = 1.47f, beta = 0.25f, scale, factor, value;
	float *phases, *amplitudes;
	short i;
	HRESULT result;

	if (shape < 12)
	{
		power = g_post_filter_poles[shape][mode];
		beta = g_post_filter_zeros[shape][mode];
	}
	spectrum[0] = 1.0f;
	for (i = 0; i < order; i++)
		spectrum[i + 1] = filter[i];
	for (i = order + 1; i < 130; i++)
		spectrum[i] = 0.0f;
	result = forward(spectrum, 7);
	if (result != k_wmav_ok)
		return result;
	__asm
	{
		lea esi, spectrum
		mov edi, esi
		fld g_log10_of_2
		fld dword ptr [esi]
		fabs
		fyl2x
		fmul g_decibels_of_amplitude
		add esi, 8
		mov ecx, 63
		fstp dword ptr [edi]
	next_log:
		fld g_log10_of_2
		fld dword ptr [esi]
		fmul dword ptr [esi]
		fld dword ptr [esi + 4]
		fmul dword ptr [esi + 4]
		faddp st(1), st
		fyl2x
		add esi, 8
		add edi, 4
		dec ecx
		fmul g_decibels_of_power
		fstp dword ptr [edi]
		jne next_log
		fld g_log10_of_2
		fld dword ptr [esi]
		fabs
		fyl2x
		fmul g_decibels_of_amplitude
		fstp dword ptr [edi + 4]
	}
	most = -15.0f;
	least = 15.0f;
	for (i = 0; i < 65; i++)
	{
		if (most < spectrum[i])
			most = spectrum[i];
		if (least > spectrum[i])
			least = spectrum[i];
	}
	range = most - least;
	power = range / power;
	if (most == least)
		return k_wmav_fail;
	range = (float)(1.0 / range);
	factor = power * 0.05f;
	power = (float)((log(10.0) * 0.05) * power);
	__asm
	{
		lea esi, spectrum
		mov ecx, 65
	next_power:
		fld beta
		fld dword ptr [esi]
		fsub least
		fmul range
		fadd g_tenth
		fyl2x
		fld st(0)
		frndint
		fsub st(1), st
		fxch st(1)
		f2xm1
		add esi, 4
		dec ecx
		fld1
		faddp st(1), st
		fscale
		fstp st(1)
		fstp dword ptr [esi - 4]
		jne next_power
	}
	for (i = 0; i < 65; i++)
		phase[i] = power * spectrum[i];
	__asm
	{
		lea esi, spectrum
		mov ecx, 65
	next_exp:
		fld dword ptr [esi]
		fmul factor
		fld g_ten
		fyl2x
		fld st(0)
		frndint
		fsub st(1), st
		fxch st(1)
		f2xm1
		add esi, 4
		dec ecx
		fld1
		faddp st(1), st
		fscale
		fstp st(1)
		fstp dword ptr [esi - 4]
		jne next_exp
	}
	result = turn_phase(phase, forward, inverse);
	if (result != k_wmav_ok)
		return result;
	phases = phase;
	amplitudes = spectrum;
	__asm
	{
		mov ecx, 65
		mov esi, amplitudes
		mov edi, response
		mov ebx, phases
	next_value:
		fld dword ptr [ebx]
		fcos
		fmul dword ptr [esi]
		fld dword ptr [ebx]
		fsin
		add ebx, 4
		fmul dword ptr [esi]
		add esi, 4
		add edi, 8
		dec ecx
		fstp dword ptr [edi - 4]
		fstp dword ptr [edi - 8]
		jne next_value
	}
	return response_finish(response, count, take_tilt_out, forward, inverse);
}

// The post filter over 16 to 80 samples (160 in mode 0): raises the pitch (mode 2) and the formants (all but mode 0), keeps the
// loudness and takes the lowest frequencies out. If it is not enabled it copies. k_wmav_bad_argument for a count, mode or order
// out of range; if a step fails, nothing is written, but the result is k_wmav_ok.
// @retail 0x34ccbf
HRESULT post_filter_block(const float *input, float *out, const float *filter, float *state, short lag, short count, short mode, word order,
	short history, short min_lag, short max_lag, word shape, int take_tilt_out, byte high_pass, t_fft forward, t_fft inverse, short *overlap_left, int enabled)
{
	float work[176];
	float response[130];
	float spectrum[256];
	float mixed[160];
	float shaped[17];
	short extra;
	float tilt, gain, scale, best, value, energy;
	int i, j, k, m, n;
	int best_lag;
	short rest;
	float a = 0.939805806f, b = -1.879583359f, c = -1.933073521f, d = 0.935891986f;
	float *synthesis, *out_history, *residual, *overlap;
	int size;

	if (!enabled)
	{
		float_copy(input, out, count);
		return k_wmav_ok;
	}
	if (count < 16 || count > 160 || (count > 80 && mode != 0) || mode < 0 || mode > 3 || order <= 1 || order > 16)
		return k_wmav_bad_argument;
	if (count <= 80)
		extra = MIN(count - 1, 127 - count);
	else
		extra = 0;
	memset(work, 0, sizeof(work));
	if (state == 0 || input == 0 || out == 0 || filter == 0)
		return k_wmav_bad_argument;
	out_history = state + 16;
	residual = out_history + k_old_residual;
	if (prediction_filter(residual, input, filter, state, count, order))
		goto done;
	if (mode != 2)
	{
		best_lag = 0;
		gain = 0.0f;
	}
	else
	{
		best = 0.0f;
		best_lag = lag;
		for (m = (short)MAX(min_lag, lag - 3); m <= (short)MIN(max_lag, lag + 3); m++)
		{
			value = dot_product(residual, residual - m, count);
			if (best < value)
			{
				best = value;
				best_lag = m;
			}
		}
		energy = dot_product(residual - best_lag, residual - best_lag, count);
		if (best * energy == 0.0f)
			gain = 0.0f;
		else if (best < 0.0f)
			gain = 0.0f;
		else if (best > energy)
			gain = 1.0f;
		else
			gain = best / energy;
	}
	scale = (float)(1.0 / (0.6f * gain + 1.0));
	for (j = 0; j < count; j++)
		mixed[j] = (gain * residual[j - best_lag] * 0.6f + residual[j]) * scale;
	size = order;
	synthesis_filter(&work[size], mixed, filter, out_history, count, order, 1, 1);
	for (i = 0; i < order; i++)
		shaped[i] = filter[i];
	if (filter_tilt(shaped, order, &tilt) != k_wmav_ok)
		goto done;
	tilt = (float)(tilt * -0.7);
	overlap = residual + k_overlap;
	synthesis = &work[order];
	shaped[0] = tilt + filter[0];
	for (i = 1; i < order; i++)
		shaped[i] = tilt * filter[i - 1] + filter[i];
	shaped[order] = tilt * filter[order - 1];
	if (mode == 0)
	{
		rest = *overlap_left;
		if (rest != 0)
		{
			if (rest <= count)
			{
				for (i = 0; i < *overlap_left; i++)
					mixed[i] = synthesis[i] + overlap[i];
				for (n = rest; n < count; n++)
					mixed[n] = synthesis[n];
				*overlap_left = 0;
				for (i = 0; i < 160; i++)
					overlap[i] = 0.0f;
			}
			else
			{
				for (k = 0; k < count; k++)
					mixed[k] = synthesis[k] + overlap[k];
				*overlap_left -= count;
				for (k = 0; k < *overlap_left; k++)
					overlap[k] = overlap[count + k];
				for (j = *overlap_left; j < 160; j++)
					overlap[j] = 0.0f;
			}
		}
		else
		{
			for (j = 0; j < count; j++)
				mixed[j] = synthesis[j];
		}
	}
	else
	{
		if (formant_filter_response(shaped, response, extra, shape, take_tilt_out, forward, inverse, order + 1, mode) != k_wmav_ok)
			goto done;
		float_copy(synthesis, spectrum, count);
		for (i = count; i < 256; i++)
			spectrum[i] = 0.0f;
		if (forward(spectrum, 7) != 0)
			goto done;
		spectrum_multiply(spectrum, response);
		spectrum[1] = 0.0f;
		spectrum[129] = 0.0f;
		if (inverse(spectrum, 7) != 0)
			goto done;
		for (i = 128; i < 256; i++)
			spectrum[i] = 0.0f;
		rest = *overlap_left;
		if (rest <= count)
		{
			for (k = 0; k < *overlap_left; k++)
				mixed[k] = overlap[k] + spectrum[k];
			for (j = rest; j < count; j++)
				mixed[j] = spectrum[j];
			for (m = 0; m < extra; m++)
				overlap[m] = spectrum[count + m];
			for (k = extra; k < 160; k++)
				overlap[k] = 0.0f;
			*overlap_left = extra;
		}
		else
		{
			for (n = 0; n < count; n++)
				mixed[n] = overlap[n] + spectrum[n];
			rest = MIN(rest - count, extra);
			for (j = 0; j < rest; j++)
				overlap[j] = overlap[count + j] + spectrum[count + j];
			if (rest == *overlap_left - count)
			{
				for (k = rest; k < extra; k++)
					overlap[k] = spectrum[count + k];
			}
			else
			{
				for (n = rest; n < *overlap_left - count; n++)
					overlap[n] = overlap[count + n];
			}
			rest = MAX(*overlap_left - count, extra);
			for (i = rest; i < 160; i++)
				overlap[i] = 0.0f;
			*overlap_left = rest;
		}
	}
	function_loudness(input, mixed, &residual[k_gain], count);
	if (high_pass <= 8)
	{
		for (k = 0; k < count; k++)
			out[k] = mixed[k];
	}
	else
	{
		out[0] = (a * mixed[0]) + (b * residual[k_in_1]) + (a * residual[k_in_2]) - (c * residual[k_out_1])
			- (d * residual[k_out_2]);
		out[1] = (a * mixed[1]) + (b * mixed[0]) + (a * residual[k_in_1]) - (c * out[0])
			- (d * residual[k_out_1]);
		for (i = 2; i < count; i++)
			out[i] = (a * mixed[i]) + (b * mixed[i - 1]) + (a * mixed[i - 2]) - (c * out[i - 1])
				- (d * out[i - 2]);
		residual[k_in_1] = mixed[count - 1];
		residual[k_in_2] = mixed[count - 2];
		residual[k_out_1] = out[count - 1];
		residual[k_out_2] = out[count - 2];
	}
	float_copy(&residual[count - history], residual - history, history);
done:
	return k_wmav_ok;
}
