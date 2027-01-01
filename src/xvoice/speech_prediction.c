// Linear prediction, which guesses each sample from the ones before it. encoder_analyze_parts calls autocorrelate_windowed,
// then levinson_durbin. The latter keeps the previous filter for weak signals or an unstable result.
// The filter is made step by step, with one coefficient more each time; the new one is called the reflection coefficient of
// that step, and the filter is stable only if all of these lie between -1 and 1.
// @flags /O1 /Oi
#include "wmav_functions.h"

void *memset(void *, int, unsigned int);
double fabs(double);
#pragma intrinsic(memset, fabs)

// Computes the autocorrelation of windowed samples for `lag_count` lags, from 0 on, and multiplies each value by its lag window. There are
// `sample_count` samples, at most k_most_window; `lag_count` is at least 1 and not above that. The code for SSE takes four samples and four
// lags at a time, so `sample_count` must be a multiple of 4, and `correlation` needs room for `lag_count` rounded up to a multiple of 4.
// @retail 0x351178
void autocorrelate_windowed(const float *samples, float *correlation, int lag_count, int sample_count, const float *lag_window,
	const float *window)
{
	float work[k_most_window + 4];

	// 1. work[i] = samples[i] * window[i], and three zeros after them, since four lags at a time read three samples too far
	if (cpu_has_sse())
	{
		__asm
		{
			mov ecx, sample_count
			cmp ecx, 0
			jle done
			shr ecx, 2
			mov esi, samples
			lea edi, work
			mov edx, window
			sub edi, 0x10
		window_four:
			movups xmm0, xmmword ptr [esi]
			movups xmm1, xmmword ptr [edx]
			add edi, 0x10
			mulps xmm0, xmm1
			add esi, 0x10
			add edx, 0x10
			dec ecx
			movups xmmword ptr [edi], xmm0
			jne window_four
			fldz
			fst dword ptr [edi + 0x10]
			fst dword ptr [edi + 0x14]
			fstp dword ptr [edi + 0x18]
		}
	}
	else
	{
		__asm
		{
			mov ecx, sample_count
			cmp ecx, 0
			jle done
			dec ecx
			mov esi, samples
			mov edi, window
			lea edx, work
			jmp next_product
		store_product:
			fstp dword ptr [edx + ecx*4 + 4]
		next_product:
			fld dword ptr [esi + ecx*4]
			fmul dword ptr [edi + ecx*4]
			dec ecx
			jge store_product
			fstp dword ptr [edx + ecx*4 + 4]
		}
		work[sample_count] = 0.0f;
		work[sample_count + 1] = 0.0f;
		work[sample_count + 2] = 0.0f;
	}
	// 2. correlation[lag] = the sum of work[i] * work[i + lag] for all i from 0 to sample_count - lag - 1
	if (cpu_has_sse())
	{
		// Four lags at once, `lag` to lag + 3: ebx is the first of them, and xmm7 collects work[i] * work[i + lag] for each. The last three sums
		// also get products with the zeros
		__asm
		{
			mov eax, lag_count
			mov ecx, eax
			shr ecx, 2
			test eax, 3
			je whole
			add ecx, 1
		whole:
			xor ebx, ebx
			mov edi, correlation
		four_lags:
			xorps xmm7, xmm7
			lea esi, work
			lea edx, [esi + ebx*4]
			mov eax, sample_count
			sub eax, ebx
		next_sample:
			movups xmm0, xmmword ptr [edx]
			movss xmm1, [esi]
			shufps xmm1, xmm1, 0
			mulps xmm0, xmm1
			add edx, 4
			add esi, 4
			dec eax
			addps xmm7, xmm0
			jne next_sample
			movups xmmword ptr [edi], xmm7
			add edi, 0x10
			add ebx, 4
			dec ecx
			jne four_lags
		}
	}
	else
	{
		__asm
		{
			xor ecx, ecx
			mov ebx, sample_count
			dec ebx
			mov edx, correlation
			lea esi, work
			lea edi, work
		one_lag:    // Without SSE, sum the overlapping samples backward for one lag at a time.
			cmp ecx, lag_count
			jge ready
			mov eax, ebx
			fldz
			jmp next_product_x87
		add_product:
			faddp st(1), st
		next_product_x87:
			fld dword ptr [esi + eax*4]
			fmul dword ptr [edi + eax*4]
			dec eax
			jge add_product
			faddp st(1), st
			dec ebx
			add edi, 4
			fstp dword ptr [edx + ecx*4]
			inc ecx
			jmp one_lag
		ready:
		}
	}
	// 3. correlation[lag] *= lag_window[lag]
	__asm
	{
		mov ecx, lag_count
		cmp ecx, 0
		jle done
		dec ecx
		mov esi, correlation
		mov edi, lag_window
		jmp next_lag
	store_lag:
		fstp dword ptr [esi + ecx*4 + 4]
	next_lag:
		fld dword ptr [esi + ecx*4]
		fmul dword ptr [edi + ecx*4]
		dec ecx
		jge store_lag
		fstp dword ptr [esi + ecx*4 + 4]
	done:
	}
}

// Leaves levinson_durbin with the filter of the call before.
#define TAKE_PREVIOUS \
	for (i = 0; i < order; i++) \
	{ \
		filter[i] = previous[i]; \
		reflection[i] = 0.0f; \
	} \
	return 0.0f;

// Computes the prediction filter and its reflection coefficients from the autocorrelation, by the Levinson-Durbin recursion.
// Returns the energy that the prediction leaves, and keeps the filter in `previous`. If there is hardly any energy (at most
// 1) or the filter would not be stable, `previous` is taken instead, the reflection coefficients are 0, and so is the result. So the caller
// must have set `previous` before the first call.
// @retail 0x3512db
float levinson_durbin(const float *correlation, float *filter, float *reflection, float *previous, int order)
{
	float correlation_copy[k_most_order + 1];
	float changes[k_most_order];
	float error[k_most_order + 1];
	float residual_energy;
	int i, j;

	memset(correlation_copy, 0, sizeof(correlation_copy));
	for (i = 0; i < order + 1; i++)
		correlation_copy[i] = correlation[i];
	error[0] = correlation[0];
	if (error[0] <= 1.0f)
	{
		TAKE_PREVIOUS
	}
	// Order 1
	reflection[0] = -(correlation[1] / error[0]);
	if (fabs(reflection[0]) >= 1.0)
	{
		TAKE_PREVIOUS
	}
	filter[0] = reflection[0];
	error[1] = (float)((1.0f - reflection[0] * reflection[0]) * error[0]);
	// Each step adds a coefficient and corrects the ones before
	for (i = 1; i < order; i++)
	{
		reflection[i] = correlation[i + 1];
		for (j = 0; j < i; j++)
			reflection[i] += filter[i - 1 - j] * correlation[j + 1];
		reflection[i] = -(reflection[i] / error[i]);
		if (fabs(reflection[i]) >= 1.0)
		{
			TAKE_PREVIOUS
		}
		filter[i] = reflection[i];
		for (j = 0; j < i; j++)
			changes[j] = filter[i - 1 - j] * reflection[i];
		for (j = 0; j < i; j++)
			filter[j] = changes[j] + filter[j];
		error[i + 1] = (1.0f - (float)(reflection[i] * reflection[i])) * error[i];
	}
	for (i = 0; i < order; i++)
		previous[i] = filter[i];
	residual_energy = correlation_copy[0];
	for (i = 1; i <= order; i++)
		residual_energy += filter[i - 1] * correlation_copy[i];
	return residual_energy;
}
