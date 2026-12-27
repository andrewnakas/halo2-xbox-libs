// Linear prediction: the autocorrelation of windowed samples, and from it the filter. encoder_analyse_parts calls both.
// @flags /O1 /Oi
#include "wmav_lib.h"

void *memset(void *, int, unsigned int);
double fabs(double);
#pragma intrinsic(memset, fabs)

int cpu_has_sse(void);

// Autocorrelation of windowed samples, times the lag window: correlation[lag] for `count` lags, over `total` samples. The SSE code takes
// four lags at a time, so it writes up to three values more.
// @retail 0x351178
void autocorrelate_windowed(const float *samples, float *correlation, int count, int total, const float *lag_window, const float *window)
{
	float work[0x404];

	if (cpu_has_sse())
	{
		__asm
		{
			mov ecx, total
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
			mov ecx, total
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
		work[total] = 0.0f;
		work[total + 1] = 0.0f;
		work[total + 2] = 0.0f;
	}
	if (cpu_has_sse())
	{
		__asm
		{
			mov eax, count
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
			mov eax, total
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
			mov ebx, total
			dec ebx
			mov edx, correlation
			lea esi, work
			lea edi, work
		one_lag:
			cmp ecx, count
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
	__asm
	{
		mov ecx, count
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

// From the autocorrelation to the prediction filter and the reflection coefficients, by the Levinson-Durbin recursion. Returns the energy
// that the prediction leaves. Without energy or for an unstable filter the filter before (`previous`) stands in, the reflection
// coefficients are 0, and so is the result.
// @retail 0x3512db
float levinson_durbin(const float *correlation, float *filter, float *reflection, float *previous, int order)
{
	float correlation_copy[17];
	float changes[16];
	float error[17];
	float residual_energy;
	int i, j;

	memset(correlation_copy, 0, sizeof(correlation_copy));
	for (i = 0; i < order + 1; i++)
		correlation_copy[i] = correlation[i];
	error[0] = correlation[0];
	if (error[0] <= 1.0f)
	{
		for (i = 0; i < order; i++)
		{
			filter[i] = previous[i];
			reflection[i] = 0.0f;
		}
		return 0.0f;
	}
	// order 1
	reflection[0] = -(correlation[1] / error[0]);
	if (fabs(reflection[0]) >= 1.0)
	{
		for (i = 0; i < order; i++)
		{
			filter[i] = previous[i];
			reflection[i] = 0.0f;
		}
		return 0.0f;
	}
	filter[0] = reflection[0];
	error[1] = (float)((1.0f - reflection[0] * reflection[0]) * error[0]);
	// each step adds a coefficient and corrects the ones before
	for (i = 1; i < order; i++)
	{
		reflection[i] = correlation[i + 1];
		for (j = 0; j < i; j++)
			reflection[i] += filter[i - 1 - j] * correlation[j + 1];
		reflection[i] = -(reflection[i] / error[i]);
		if (fabs(reflection[i]) >= 1.0)
		{
			for (i = 0; i < order; i++)
			{
				filter[i] = previous[i];
				reflection[i] = 0.0f;
			}
			return 0.0f;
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
