// Speech codec "wmav": the post filter. Harmonics and formants of the decoded speech are raised, the loudness is kept.
// @flags /O1 /Oi
#include "wmav_lib.h"

double fabs(double);
double sqrt(double);
double log(double);
void *memcpy(void *, const void *, unsigned int);
void *memset(void *, int, unsigned int);
#pragma intrinsic(fabs, sqrt, log, memcpy, memset)

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

typedef int (*t_fft)(float *values, int bits);

// 0xc1c bytes last from frame to frame: input and output of the prediction filter, the old residual, the new one (160 values),
// and behind that: loudness, high-pass filter, what the formant filter adds to the next frames
enum { OLD_RESIDUAL = 432, GAIN = 160, IN_1 = 161, IN_2 = 162, OUT_1 = 164, OUT_2 = 165, OVERLAP = 167 };

void float_clear_WMSP(float *values, word count);
void float_copy_WMSP(const float *from, float *to, word count);
float _Stof(const float *a, const float *b, short count);
int prvLibFirFilter(float *out, const float *in, const float *filter, float *history, word count, word order);
void prvLibIirFilter(float *out, const float *in, const float *filter, float *history, short count, short order, short load, short save);

static const float data_430d78 = 0.1f;
static const float data_430d7c = 10.0f;
static const float data_430d80 = 0.30103f;
static const float data_430d84 = -20.0f;
static const float data_430d88 = -10.0f;
extern const float data_430d90[12][4];
extern const float data_430e50[12][4];

// product of two spectra: the first and the last value are real, 63 complex ones between them
// @asm 0x34c802
void function_34c802(float *spectrum, const float *response)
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

// how much a filter leans to low frequencies
static HRESULT function_34c850(const float *filter, word order, float *tilt)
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
		return WMAV_FAIL;
	}
	*tilt = product / energy;
	return WMAV_OK;
}

// cuts the impulse response off behind some samples, takes its tilt out and gives it the energy one
static HRESULT function_34c8cf(float *response, short count, int level, t_fft forward, t_fft inverse)
{
	float work[128];
	float tilt, energy, gain;
	HRESULT result;
	short i;

	inverse(response, 7);
	float_clear_WMSP(&response[count], (word)(130 - count));
	if (level)
	{
		response[count - 1] = 0.0f;
		result = function_34c850(response, count, &tilt);
		if (result != WMAV_OK)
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

// a spectrum turned by a quarter: from the logarithm of the amplitudes to the phases of minimum phase
static HRESULT turn_phase(float *phase, t_fft forward, t_fft inverse)
{
	float value;
	HRESULT result;
	short i;

	for (i = 0; i < 64; i++)
		phase[128 - i] = phase[i];
	result = forward(phase, 7);
	if (result != WMAV_OK)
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
	return WMAV_OK;
}

// the formant filter: spectrum of the prediction filter, its logarithm flattened, back with minimum phase
static HRESULT function_34c9dc(const float *filter, float *response, short count, word class_index, int level, t_fft forward, t_fft inverse,
	word order, short mode)
{
	float spectrum[130];
	float phase[130];
	float most, least, range, power = 1.47f, beta = 0.25f, scale, factor, value;
	float *phases, *amplitudes;
	short i;
	HRESULT result;

	if (class_index < 12)
	{
		power = data_430e50[class_index][mode];
		beta = data_430d90[class_index][mode];
	}
	spectrum[0] = 1.0f;
	for (i = 0; i < order; i++)
		spectrum[i + 1] = filter[i];
	for (i = order + 1; i < 130; i++)
		spectrum[i] = 0.0f;
	result = forward(spectrum, 7);
	if (result != WMAV_OK)
		return result;
	__asm
	{
		lea esi, spectrum
		mov edi, esi
		fld data_430d80
		fld dword ptr [esi]
		fabs
		fyl2x
		fmul data_430d84
		add esi, 8
		mov ecx, 63
		fstp dword ptr [edi]
	next_log:
		fld data_430d80
		fld dword ptr [esi]
		fmul dword ptr [esi]
		fld dword ptr [esi + 4]
		fmul dword ptr [esi + 4]
		faddp st(1), st
		fyl2x
		add esi, 8
		add edi, 4
		dec ecx
		fmul data_430d88
		fstp dword ptr [edi]
		jne next_log
		fld data_430d80
		fld dword ptr [esi]
		fabs
		fyl2x
		fmul data_430d84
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
		return WMAV_FAIL;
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
		fadd data_430d78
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
		fld data_430d7c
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
	if (result != WMAV_OK)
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
	return function_34c8cf(response, count, level, forward, inverse);
}

// keeps the loudness of the input
__forceinline void function_loudness(const float *input, float *values, float *loudness, int count)
{
	float in_sum, out_sum, ratio, gain;
	double step;
	int i;

	__asm
	{
		fldz
		fldz
		mov ecx, count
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
	if (count > 0)
	{
		step = ratio * 0.01;
		gain = *loudness;
		i = 0;
		do
		{
			gain = (float)(0.99 * gain + step);
			values[i] *= gain;
			i++;
		} while (i < count);
		*loudness = gain;
	}
}

HRESULT apf(const float *input, float *out, const float *filter, float *state, short lag, short count, short mode, word order,
	short history, short min_lag, short max_lag, word class_index, int level, byte bits, t_fft forward, t_fft inverse, short *left, int enabled)
{
	float work[176];
	float response[130];
	float spectrum[256];
	float mixed[160];
	float shaped[17];
	short extra;
	float tilt, gain, scale, best, value, energy;
	int j, k;
	int best_lag;
	short rest;
	int i;
	const float *coefficients = filter;
	float a = 0.939805806f, b = -1.879583359f, c = -1.933073521f, d = 0.935891986f;
	float *synthesis, *out_history, *residual, *overlap;
	int size;

	if (!enabled)
	{
		float_copy_WMSP(input, out, count);
		return WMAV_OK;
	}
	if (count < 16 || count > 160 || (count > 80 && mode != 0) || mode < 0 || mode > 3 || order <= 1 || order > 16)
		return WMAV_BAD_ARGUMENT;
	if (count <= 80)
		extra = MIN(count - 1, 127 - count);
	else
		extra = 0;
	memset(work, 0, sizeof(work));
	if (state == 0 || input == 0 || out == 0 || filter == 0)
		return WMAV_BAD_ARGUMENT;
	out_history = state + 16;
	residual = out_history + OLD_RESIDUAL;
	if (prvLibFirFilter(residual, input, filter, state, count, order))
		goto done;
	gain = 0.0f;
	if (mode == 2)
	{
		best_lag = lag;
		best = 0.0f;
		for (k = (short)MAX(min_lag, lag - 3); k <= (short)MIN(max_lag, lag + 3); k++)
		{
			value = _Stof(residual, residual - k, count);
			if (best < value)
			{
				best = value;
				best_lag = k;
			}
		}
		energy = _Stof(residual - best_lag, residual - best_lag, count);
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
	for (i = 0; i < count; i++)
		mixed[i] = (gain * residual[i - best_lag] * 0.6f + residual[i]) * scale;
	size = order;
	synthesis = &work[size];
	prvLibIirFilter(synthesis, mixed, coefficients, out_history, count, order, 1, 1);
	for (k = 0; k < order; k++)
		shaped[k] = coefficients[k];
	overlap = residual + OVERLAP;
	if (function_34c850(shaped, order, &tilt) != WMAV_OK)
		goto done;
	tilt = (float)(tilt * -0.7);
	shaped[0] = tilt + coefficients[0];
	for (i = 1; i < order; i++)
		shaped[i] = tilt * coefficients[i - 1] + coefficients[i];
	shaped[order] = tilt * coefficients[order - 1];
	if (mode == 0)
	{
		rest = *left;
		if (rest != 0)
		{
			if (rest <= count)
			{
				for (i = 0; i < *left; i++)
					mixed[i] = overlap[i] + synthesis[i];
				for (i = rest; i < count; i++)
					mixed[i] = synthesis[i];
				*left = 0;
				for (i = 0; i < 160; i++)
					overlap[i] = 0.0f;
			}
			else
			{
				for (k = 0; k < count; k++)
					mixed[k] = synthesis[k] + overlap[k];
				*left -= count;
				for (j = 0; j < *left; j++)
					overlap[j] = overlap[count + j];
				for (i = *left; i < 160; i++)
					overlap[i] = 0.0f;
			}
		}
		else
		{
			for (i = 0; i < count; i++)
				mixed[i] = synthesis[i];
		}
	}
	else
	{
		if (function_34c9dc(shaped, response, extra, class_index, level, forward, inverse, order + 1, mode) != WMAV_OK)
			goto done;
		float_copy_WMSP(synthesis, spectrum, count);
		for (i = count; i < 256; i++)
			spectrum[i] = 0.0f;
		if (forward(spectrum, 7) != 0)
			goto done;
		function_34c802(spectrum, response);
		spectrum[1] = 0.0f;
		spectrum[129] = 0.0f;
		if (inverse(spectrum, 7) != 0)
			goto done;
		for (i = 128; i < 256; i++)
			spectrum[i] = 0.0f;
		rest = *left;
		if (rest <= count)
		{
			for (i = 0; i < rest; i++)
				mixed[i] = overlap[i] + spectrum[i];
			for (k = rest; k < count; k++)
				mixed[k] = spectrum[k];
			for (i = 0; i < extra; i++)
				overlap[i] = spectrum[count + i];
			for (i = extra; i < 160; i++)
				overlap[i] = 0.0f;
			*left = extra;
		}
		else
		{
			for (j = 0; j < count; j++)
				mixed[j] = spectrum[j] + overlap[j];
			rest = MIN(rest - count, extra);
			for (i = 0; i < rest; i++)
				overlap[i] = overlap[count + i] + spectrum[count + i];
			if (rest == *left - count)
			{
				for (i = rest; i < extra; i++)
					overlap[i] = spectrum[count + i];
			}
			else
			{
				for (i = rest; i < *left - count; i++)
					overlap[i] = overlap[count + i];
			}
			rest = MAX(*left - count, extra);
			for (i = rest; i < 160; i++)
				overlap[i] = 0.0f;
			*left = rest;
		}
	}
	function_loudness(input, mixed, &residual[GAIN], count);
	if (bits <= 8)
	{
		for (k = 0; k < count; k++)
			out[k] = mixed[k];
	}
	else
	{
		out[0] = (a * mixed[0]) + (b * residual[IN_1]) + (a * residual[IN_2]) - (c * residual[OUT_1])
			- (d * residual[OUT_2]);
		out[1] = (a * mixed[1]) + (b * mixed[0]) + (a * residual[IN_1]) - (c * out[0])
			- (d * residual[OUT_1]);
		for (i = 2; i < count; i++)
			out[i] = (a * mixed[i]) + (b * mixed[i - 1]) + (a * mixed[i - 2]) - (c * out[i - 1])
				- (d * out[i - 2]);
		residual[IN_1] = mixed[count - 1];
		residual[IN_2] = mixed[count - 2];
		residual[OUT_1] = out[count - 1];
		residual[OUT_2] = out[count - 2];
	}
	float_copy_WMSP(&residual[count - history], residual - history, history);
done:
	return WMAV_OK;
}
