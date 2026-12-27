// The filters of the codec: synthesis_filter and prediction_filter turn excitation into speech and back, high_pass_filter takes the lowest
// frequencies out of the input.
// @flags /O1 /Oi
#include "wmav_lib.h"

void *memcpy(void *, const void *, unsigned int);
#pragma intrinsic(memcpy)

#define k_high_pass_order 4
#define k_work_samples 0x410                              // history and samples that prediction_filter has room for

int cpu_has_sse(void);

extern const float g_high_pass_zeros_22k[5], g_high_pass_poles_22k[5], g_high_pass_zeros_16k[5], g_high_pass_poles_16k[5],
	g_high_pass_zeros_11k[5], g_high_pass_poles_11k[5], g_high_pass_zeros_8k[5], g_high_pass_poles_8k[5];

// Lattice filter with `order` zeros and poles, from 16-bit samples to floats; the state goes on from call to call. 1e-6 is added to each
// sample, so that the values never become too small for the processor's fast way.
// @retail 0x341eae
void lattice_filter(const short *in, float *out, float *state, const float *poles, const float *zeros, int count, int order)
{
	int i, j;
	float forward, backward;
	double sum;

	for (i = 0; i < count; i++)
	{
		forward = in[i];
		forward += 1e-6f;
		sum = 0.0f;
		for (j = order - 1; j >= 0; j--)
		{
			forward -= poles[j] * state[j];
			backward = forward * poles[j] + state[j];
			state[j + 1] = backward;
			sum += backward * zeros[j + 1];
		}
		state[0] = forward;
		out[i] = forward * zeros[0] + sum;
	}
}

// The high-pass filter in front of the encoder and behind the decoder, as a lattice.
// @retail 0x34260a
void high_pass_filter(const short *in, float *out, float *state, int count, dword samples_per_second)
{
	const float *poles, *zeros;

	switch (samples_per_second)
	{
	case 22050:
		poles = g_high_pass_poles_22k;
		zeros = g_high_pass_zeros_22k;
		break;
	case 16000:
		poles = g_high_pass_poles_16k;
		zeros = g_high_pass_zeros_16k;
		break;
	case 11025:
		poles = g_high_pass_poles_11k;
		zeros = g_high_pass_zeros_11k;
		break;
	case 8000:
		poles = g_high_pass_poles_8k;
		zeros = g_high_pass_zeros_8k;
		break;
	default:
		poles = g_high_pass_poles_8k;
		zeros = g_high_pass_zeros_8k;
		break;
	}
	lattice_filter(in, out, state, poles, zeros, count, k_high_pass_order);
}

// Widens the peaks of a prediction filter: coefficient n is multiplied by a factor to the power of n.
// @retail 0x3428fe
void lpc_weight(float *out, const float *in, float weight, word order)
{
	float factors[16];
	short i;

	factors[0] = weight;
	for (i = 0; i < order - 1; i++)
		factors[i + 1] = factors[i] * weight;
	for (i = order - 1; i >= 0; i--)
		out[i] = in[i] * factors[i];
}

// From the excitation to speech: the filter with poles, to[n] = from[n] - filter[0] * to[n - 1] - filter[1] * to[n - 2] ..; count is a
// multiple of 4. SSE code for orders 10 and 16. `load`: the history, newest value first, is written in front of `to`, where there must be
// room for `order` values; without it they stand there already. `save`: the end goes to the history.
// @asm 0x342966
// @retail 0x342966
void synthesis_filter(float *to, const float *from, const float *filter, float *history, short count, short order, short load, short save)
{
	__asm
	{
			movsx eax, word ptr order
			cmp eax, 0
			je done
			// as in the original: no test of the count follows, the jump looks at the order again
			movsx eax, word ptr count
			je done
			movsx eax, word ptr load
			cmp eax, 0
			je loaded
			movsx ecx, word ptr order
			mov esi, history
			mov edi, to
		load_one:
			mov eax, [esi]
			sub edi, 4
			add esi, 4
			mov [edi], eax
			dec ecx
			jne load_one
		loaded:
	}
	// four samples at a time: SSE for the coefficients that need only older samples, the processor's stack of floats for the first three
	if (cpu_has_sse() && (word)order == 10)
	{
		// four times each the coefficients filter[3] (m11) and filter[4] (m10); the others stay in registers. The names have no meaning:
		// they decide where the compiler puts the variables.
		float m11[4], temp, m10[4];

		__asm
		{
			mov esi, from
			mov edi, to
			sub edi, 0x38
			mov ebx, filter
			fld dword ptr [ebx]
			fld dword ptr [ebx + 4]
			fld dword ptr [ebx + 8]
			movss xmm0, [ebx + 0xc]
			shufps xmm0, xmm0, 0
			movups m11, xmm0
			movss xmm1, [ebx + 0x10]
			shufps xmm1, xmm1, 0
			movups m10, xmm1
			movss xmm2, [ebx + 0x14]
			shufps xmm2, xmm2, 0
			movss xmm3, [ebx + 0x18]
			shufps xmm3, xmm3, 0
			movss xmm4, [ebx + 0x1c]
			shufps xmm4, xmm4, 0
			movss xmm5, [ebx + 0x20]
			shufps xmm5, xmm5, 0
			movss xmm6, [ebx + 0x24]
			shufps xmm6, xmm6, 0
			movsx ecx, word ptr count
			shr ecx, 2
		four_10:
			movups xmm7, [esi]
			add edi, 0x10
			movups xmm0, [edi]
			mulps xmm0, xmm6
			fld dword ptr [edi + 0x24]
			fmul st, st(1)
			add esi, 0x10
			subps xmm7, xmm0
			movups xmm0, [edi + 4]
			mulps xmm0, xmm5
			fld dword ptr [edi + 0x20]
			fmul st, st(2)
			subps xmm7, xmm0
			movups xmm0, [edi + 8]
			mulps xmm0, xmm4
			fld dword ptr [edi + 0x24]
			fmul st, st(4)
			subps xmm7, xmm0
			faddp st(1), st
			movups xmm0, [edi + 0xc]
			mulps xmm0, xmm3
			fld dword ptr [edi + 0x1c]
			fmul st, st(3)
			subps xmm7, xmm0
			movups xmm0, [edi + 0x10]
			mulps xmm0, xmm2
			fld dword ptr [edi + 0x20]
			fmul st, st(5)
			subps xmm7, xmm0
			faddp st(1), st
			movups xmm0, [edi + 0x14]
			movups xmm1, m10
			mulps xmm0, xmm1
			fld dword ptr [edi + 0x24]
			fmul st, st(6)
			subps xmm7, xmm0
			faddp st(1), st
			dec ecx
			movups xmm0, [edi + 0x18]
			movups xmm1, m11
			mulps xmm0, xmm1
			subps xmm7, xmm0
			movss temp, xmm7
			shufps xmm7, xmm7, 0xe5
			fld dword ptr temp
			fsubrp st(1), st
			movss temp, xmm7
			shufps xmm7, xmm7, 0xe6
			fld dword ptr temp
			fsubrp st(2), st
			movss temp, xmm7
			shufps xmm7, xmm7, 0xe7
			fld dword ptr temp
			fsubrp st(3), st
			movss temp, xmm7
			fst dword ptr [edi + 0x28]
			fmul st, st(5)
			fsubp st(1), st
			fst dword ptr [edi + 0x2c]
			fld dword ptr [edi + 0x28]
			fmul st, st(4)
			fsubp st(2), st
			fmul st, st(4)
			fsubp st(1), st
			fst dword ptr [edi + 0x30]
			fmul st, st(3)
			fld dword ptr temp
			fsubrp st(1), st
			fld dword ptr [edi + 0x2c]
			fmul st, st(3)
			fsubp st(1), st
			fld dword ptr [edi + 0x28]
			fmul st, st(2)
			fsubp st(1), st
			fstp dword ptr [edi + 0x34]
			jne four_10
			fstp st(0)
			fstp st(0)
			fstp st(0)
		}
	}
	else if (cpu_has_sse() && (word)order == 16)
	{
		// four times each the coefficients filter[10] (m14), 6 (m15), 5 (m0), 8 (m6), 3 (m11), 4 (m2), 7 (m4) and 9 (m10); the others stay
		// in registers. The names have no meaning: they decide where the compiler puts the variables.
		float m14[4], m15[4], m0[4], m6[4], m11[4], temp, m2[4], m4[4], m10[4];

		__asm
		{
			mov esi, from
			mov edi, to
			sub edi, 0x50
			mov ebx, filter
			fld dword ptr [ebx]
			fld dword ptr [ebx + 4]
			fld dword ptr [ebx + 8]
			movss xmm0, [ebx + 0xc]
			shufps xmm0, xmm0, 0
			movups m11, xmm0
			movss xmm1, [ebx + 0x10]
			shufps xmm1, xmm1, 0
			movups m2, xmm1
			movss xmm2, [ebx + 0x14]
			shufps xmm2, xmm2, 0
			movups m0, xmm2
			movss xmm3, [ebx + 0x18]
			shufps xmm3, xmm3, 0
			movups m15, xmm3
			movss xmm4, [ebx + 0x1c]
			shufps xmm4, xmm4, 0
			movups m4, xmm4
			movss xmm5, [ebx + 0x20]
			shufps xmm5, xmm5, 0
			movups m6, xmm5
			movss xmm6, [ebx + 0x24]
			shufps xmm6, xmm6, 0
			movups m10, xmm6
			movss xmm7, [ebx + 0x28]
			shufps xmm7, xmm7, 0
			movups m14, xmm7
			movss xmm2, [ebx + 0x2c]
			shufps xmm2, xmm2, 0
			movss xmm3, [ebx + 0x30]
			shufps xmm3, xmm3, 0
			movss xmm4, [ebx + 0x34]
			shufps xmm4, xmm4, 0
			movss xmm5, [ebx + 0x38]
			shufps xmm5, xmm5, 0
			movss xmm6, [ebx + 0x3c]
			shufps xmm6, xmm6, 0
			movsx ecx, word ptr count
			shr ecx, 2
		four_16:
			movups xmm7, [esi]
			add edi, 0x10
			movups xmm0, [edi]
			mulps xmm0, xmm6
			fld dword ptr [edi + 0x3c]
			fmul st, st(1)
			add esi, 0x10
			subps xmm7, xmm0
			movups xmm0, [edi + 4]
			mulps xmm0, xmm5
			fld dword ptr [edi + 0x38]
			fmul st, st(2)
			subps xmm7, xmm0
			movups xmm0, [edi + 8]
			mulps xmm0, xmm4
			fld dword ptr [edi + 0x3c]
			fmul st, st(4)
			subps xmm7, xmm0
			faddp st(1), st
			movups xmm0, [edi + 0xc]
			mulps xmm0, xmm3
			fld dword ptr [edi + 0x34]
			fmul st, st(3)
			subps xmm7, xmm0
			movups xmm0, [edi + 0x10]
			mulps xmm0, xmm2
			fld dword ptr [edi + 0x38]
			fmul st, st(5)
			subps xmm7, xmm0
			faddp st(1), st
			movups xmm0, [edi + 0x14]
			movups xmm1, m14
			mulps xmm0, xmm1
			fld dword ptr [edi + 0x3c]
			fmul st, st(6)
			subps xmm7, xmm0
			faddp st(1), st
			dec ecx
			movups xmm0, [edi + 0x18]
			movups xmm1, m10
			mulps xmm0, xmm1
			subps xmm7, xmm0
			movups xmm0, [edi + 0x1c]
			movups xmm1, m6
			mulps xmm0, xmm1
			subps xmm7, xmm0
			movups xmm0, [edi + 0x20]
			movups xmm1, m4
			mulps xmm0, xmm1
			subps xmm7, xmm0
			movups xmm0, [edi + 0x24]
			movups xmm1, m15
			mulps xmm0, xmm1
			subps xmm7, xmm0
			movups xmm0, [edi + 0x28]
			movups xmm1, m0
			mulps xmm0, xmm1
			subps xmm7, xmm0
			movups xmm0, [edi + 0x2c]
			movups xmm1, m2
			mulps xmm0, xmm1
			subps xmm7, xmm0
			movups xmm0, [edi + 0x30]
			movups xmm1, m11
			mulps xmm0, xmm1
			subps xmm7, xmm0
			movss temp, xmm7
			shufps xmm7, xmm7, 0xe5
			fld dword ptr temp
			fsubrp st(1), st
			movss temp, xmm7
			shufps xmm7, xmm7, 0xe6
			fld dword ptr temp
			fsubrp st(2), st
			movss temp, xmm7
			shufps xmm7, xmm7, 0xe7
			fld dword ptr temp
			fsubrp st(3), st
			movss temp, xmm7
			fst dword ptr [edi + 0x40]
			fmul st, st(5)
			fsubp st(1), st
			fst dword ptr [edi + 0x44]
			fld dword ptr [edi + 0x40]
			fmul st, st(4)
			fsubp st(2), st
			fmul st, st(4)
			fsubp st(1), st
			fst dword ptr [edi + 0x48]
			fmul st, st(3)
			fld dword ptr temp
			fsubrp st(1), st
			fld dword ptr [edi + 0x44]
			fmul st, st(3)
			fsubp st(1), st
			fld dword ptr [edi + 0x40]
			fmul st, st(2)
			fsubp st(1), st
			fstp dword ptr [edi + 0x4c]
			jne four_16
			fstp st(0)
			fstp st(0)
			fstp st(0)
		}
	}
	else
	{
		__asm
		{
			mov edi, to
			mov ebx, from
			movsx ecx, word ptr count
		one_sample:
			fld dword ptr [ebx]
			mov edx, filter
			mov esi, edi
			sub esi, 4
			movsx eax, word ptr order
		term:
			fld dword ptr [edx]
			fmul dword ptr [esi]
			add edx, 4
			sub esi, 4
			dec eax
			fsubp st(1), st
			jne term
			add ebx, 4
			fstp dword ptr [edi]
			add edi, 4
			dec ecx
			jne one_sample
		}
	}
	__asm
	{
		movsx eax, word ptr save
		cmp eax, 0
		je done
		movsx ecx, word ptr order
		mov edx, to
		movsx eax, word ptr count
		lea esi, [edx + eax*4]
		mov edi, history
	save_one:
		sub esi, 4
		mov eax, [esi]
		mov [edi], eax
		add edi, 4
		dec ecx
		jne save_one
	}
done:
	;
}

// From speech to what the prediction leaves: the filter with zeros, to[n] = from[n] + filter[0] * from[n - 1] + filter[1] * from[n - 2] ..;
// `to` may be `from`. The history, newest value first, is read and written. SSE code for orders 10 and 16, count must then be a multiple of
// 4. Returns 0.
// @asm 0x342d86
// @retail 0x342d86
int prediction_filter(float *to, const float *from, const float *filter, float *history, word count, word order)
{
	float work[k_work_samples];
	int samples, fours, coefficients;
	int i, j;

	if (cpu_has_sse())
	{
		samples = count;
		fours = count / 4;
		coefficients = order;
		for (i = 0; i < coefficients; i++)
			work[i] = history[coefficients - 1 - i];
		memcpy(work + coefficients, from, samples * sizeof(float));
		if (order == 10)
		{
			__asm
			{
			mov esi, filter
			movss xmm0, [esi + 0x14]
			shufps xmm0, xmm0, 0
			movss xmm1, [esi + 0x18]
			shufps xmm1, xmm1, 0
			movss xmm2, [esi + 0x1c]
			shufps xmm2, xmm2, 0
			movss xmm3, [esi + 0x20]
			shufps xmm3, xmm3, 0
			movss xmm4, [esi + 0x24]
			shufps xmm4, xmm4, 0
			lea edx, work
			movsx eax, word ptr order
			lea esi, [edx + eax*4]
			mov edi, to
			sub edi, 0x10
			mov ecx, fours
		front_10:
			movups xmm7, [esi]
			movups xmm6, [edx]
			mulps xmm6, xmm4
			addps xmm7, xmm6
			add edi, 0x10
			add esi, 0x10
			movups xmm5, [edx + 4]
			mulps xmm5, xmm3
			addps xmm7, xmm5
			movups xmm6, [edx + 8]
			mulps xmm6, xmm2
			addps xmm7, xmm6
			movups xmm5, [edx + 0xc]
			mulps xmm5, xmm1
			addps xmm7, xmm5
			movups xmm6, [edx + 0x10]
			mulps xmm6, xmm0
			addps xmm7, xmm6
			add edx, 0x10
			dec ecx
			movups [edi], xmm7
			jne front_10
			mov esi, filter
			movss xmm0, [esi]
			shufps xmm0, xmm0, 0
			movss xmm1, [esi + 4]
			shufps xmm1, xmm1, 0
			movss xmm2, [esi + 8]
			shufps xmm2, xmm2, 0
			movss xmm3, [esi + 0xc]
			shufps xmm3, xmm3, 0
			movss xmm4, [esi + 0x10]
			shufps xmm4, xmm4, 0
			lea edx, work
			add edx, 0x14
			mov edi, to
			mov ecx, fours
		back_10:
			movups xmm7, [edi]
			movups xmm6, [edx]
			mulps xmm6, xmm4
			addps xmm7, xmm6
			movups xmm5, [edx + 4]
			mulps xmm5, xmm3
			addps xmm7, xmm5
			movups xmm6, [edx + 8]
			mulps xmm6, xmm2
			addps xmm7, xmm6
			movups xmm5, [edx + 0xc]
			mulps xmm5, xmm1
			addps xmm7, xmm5
			movups xmm6, [edx + 0x10]
			mulps xmm6, xmm0
			addps xmm7, xmm6
			add edx, 0x10
			movups [edi], xmm7
			add edi, 0x10
			dec ecx
			jne back_10
			}
		}
		else if (order == 16)
		{
			__asm
			{
			mov esi, filter
			movss xmm0, [esi + 0x28]
			shufps xmm0, xmm0, 0
			movss xmm1, [esi + 0x2c]
			shufps xmm1, xmm1, 0
			movss xmm2, [esi + 0x30]
			shufps xmm2, xmm2, 0
			movss xmm3, [esi + 0x34]
			shufps xmm3, xmm3, 0
			movss xmm4, [esi + 0x38]
			shufps xmm4, xmm4, 0
			movss xmm5, [esi + 0x3c]
			shufps xmm5, xmm5, 0
			lea edx, work
			movsx eax, word ptr order
			lea esi, [edx + eax*4]
			mov edi, to
			sub edi, 0x10
			mov ecx, fours
		front_16:
			movups xmm7, [esi]
			movups xmm6, [edx]
			mulps xmm6, xmm5
			addps xmm7, xmm6
			add edi, 0x10
			add esi, 0x10
			movups xmm6, [edx + 4]
			mulps xmm6, xmm4
			addps xmm7, xmm6
			movups xmm6, [edx + 8]
			mulps xmm6, xmm3
			addps xmm7, xmm6
			movups xmm6, [edx + 0xc]
			mulps xmm6, xmm2
			addps xmm7, xmm6
			movups xmm6, [edx + 0x10]
			mulps xmm6, xmm1
			addps xmm7, xmm6
			movups xmm6, [edx + 0x14]
			mulps xmm6, xmm0
			addps xmm7, xmm6
			add edx, 0x10
			dec ecx
			movups [edi], xmm7
			jne front_16
			mov esi, filter
			movss xmm0, [esi + 0x14]
			shufps xmm0, xmm0, 0
			movss xmm1, [esi + 0x18]
			shufps xmm1, xmm1, 0
			movss xmm2, [esi + 0x1c]
			shufps xmm2, xmm2, 0
			movss xmm3, [esi + 0x20]
			shufps xmm3, xmm3, 0
			movss xmm4, [esi + 0x24]
			shufps xmm4, xmm4, 0
			lea edx, work
			add edx, 0x18
			mov edi, to
			mov ecx, fours
		middle_16:
			movups xmm7, [edi]
			movups xmm6, [edx]
			mulps xmm6, xmm4
			addps xmm7, xmm6
			movups xmm5, [edx + 4]
			mulps xmm5, xmm3
			addps xmm7, xmm5
			movups xmm6, [edx + 8]
			mulps xmm6, xmm2
			addps xmm7, xmm6
			movups xmm5, [edx + 0xc]
			mulps xmm5, xmm1
			addps xmm7, xmm5
			movups xmm6, [edx + 0x10]
			mulps xmm6, xmm0
			addps xmm7, xmm6
			add edx, 0x10
			movups [edi], xmm7
			add edi, 0x10
			dec ecx
			jne middle_16
			mov esi, filter
			movss xmm0, [esi]
			shufps xmm0, xmm0, 0
			movss xmm1, [esi + 4]
			shufps xmm1, xmm1, 0
			movss xmm2, [esi + 8]
			shufps xmm2, xmm2, 0
			movss xmm3, [esi + 0xc]
			shufps xmm3, xmm3, 0
			movss xmm4, [esi + 0x10]
			shufps xmm4, xmm4, 0
			lea edx, work
			add edx, 0x2c
			mov edi, to
			mov ecx, fours
		back_16:
			movups xmm7, [edi]
			movups xmm6, [edx]
			mulps xmm6, xmm4
			addps xmm7, xmm6
			movups xmm5, [edx + 4]
			mulps xmm5, xmm3
			addps xmm7, xmm5
			movups xmm6, [edx + 8]
			mulps xmm6, xmm2
			addps xmm7, xmm6
			movups xmm5, [edx + 0xc]
			mulps xmm5, xmm1
			addps xmm7, xmm5
			movups xmm6, [edx + 0x10]
			mulps xmm6, xmm0
			addps xmm7, xmm6
			add edx, 0x10
			movups [edi], xmm7
			add edi, 0x10
			dec ecx
			jne back_16
			}
		}
		else
		{
			__asm
			{
			movsx eax, word ptr order
			mov edx, filter
			lea ebx, [edx + eax*4 - 4]
			lea edx, work
			lea esi, [edx + eax*4]
			mov edi, to
			sub edi, 0x10
			mov ecx, fours
		// as in the original: wrong for other orders, each four samples get only one coefficient; no caller has such an order
		two_blocks:
			movups xmm7, [esi]
			movups xmm6, [edx]
			movss xmm0, [ebx]
			shufps xmm0, xmm0, 0
			mulps xmm6, xmm0
			add edi, 0x10
			add esi, 0x10
			addps xmm7, xmm6
			sub ebx, 4
			add edx, 0x10
			dec ecx
			movups [edi], xmm7
			jne two_blocks
			}
		}
	}
	else
	{
		float sum;

		coefficients = order;
		for (i = 0; i < coefficients; i++)
			work[i] = history[coefficients - 1 - i];
		samples = count;
		if (coefficients + samples <= k_work_samples)
			memcpy(work + coefficients, from, samples * sizeof(float));
		for (i = 0; i < samples; i++)
		{
			sum = work[coefficients + i];
			for (j = 0; j < coefficients; j++)
				sum += filter[j] * work[coefficients + i - 1 - j];
			to[i] = sum;
		}
	}
	for (i = 0; i < coefficients; i++)
		history[i] = work[samples + coefficients - 1 - i];
	return 0;
}
