// The filters of the speech codec: synthesis_filter turns excitation into speech, prediction_filter turns speech into what
// the prediction leaves of it, and high_pass_filter takes the lowest frequencies out of the encoder's input. The first two are
// mostly assembly for SSE; begin with the plain loops at the end of each, which do the same one sample at a time.
// @flags /O1 /Oi
#include "wmav_functions.h"

void *memcpy(void *, const void *, unsigned int);
#pragma intrinsic(memcpy)

#define k_work_samples 0x410                              // history and samples that prediction_filter has room for

extern const float g_high_pass_zeros_22k[][5], g_high_pass_poles_22k[5], g_high_pass_zeros_16k[][5], g_high_pass_poles_16k[5],
	g_high_pass_zeros_11k[][5], g_high_pass_poles_11k[5], g_high_pass_zeros_8k[][5], g_high_pass_poles_8k[5];

// Runs 16-bit samples through a lattice filter, a chain of `order` stages, and gives floats. Each stage mixes what comes in with the value
// that it has kept from the sample before, by its coefficient in `poles`; the output is the sum of what the stages keep now, each times its
// coefficient in `zeros`, which has one more. `state` (order + 1 values) goes on from call to call. 1e-6 is added to each sample, so that
// the values never get so small that the processor becomes slow.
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

// Takes the lowest frequencies out of the encoder's input. The sample rate chooses the coefficients; an unknown one gets
// those of 8000 Hz.
// @retail 0x34260a
void high_pass_filter(const short *in, float *out, float *state, int count, dword samples_per_second)
{
	const float *poles, *zeros;

	switch (samples_per_second)
	{
	case 22050:
		poles = g_high_pass_poles_22k;
		zeros = g_high_pass_zeros_22k[0];
		break;
	case 16000:
		poles = g_high_pass_poles_16k;
		zeros = g_high_pass_zeros_16k[0];
		break;
	case 11025:
		poles = g_high_pass_poles_11k;
		zeros = g_high_pass_zeros_11k[0];
		break;
	case 8000:
		poles = g_high_pass_poles_8k;
		zeros = g_high_pass_zeros_8k[0];
		break;
	default:                                // the same again; one body for both gives other bytes
		poles = g_high_pass_poles_8k;
		zeros = g_high_pass_zeros_8k[0];
		break;
	}
	lattice_filter(in, out, state, poles, zeros, count, k_high_pass_order);
}

// Widens the peaks of a prediction filter: coefficient n, counted from 1, is multiplied by `weight` to the power of n.
// @retail 0x3428fe
void lpc_weight(float *out, const float *in, float weight, word order)
{
	float factors[k_most_order];
	short i;

	factors[0] = weight;
	for (i = 0; i < order - 1; i++)
		factors[i + 1] = factors[i] * weight;
	for (i = order - 1; i >= 0; i--)
		out[i] = in[i] * factors[i];
}

// ---- pieces of synthesis_filter's code for SSE. ebx: the filter, esi: the excitation, edi: a place in front of the outputs, see there

// A coefficient, four times, in an SSE register; `n` is its number.
#define FOUR_TIMES_FILTER(register, n) \
	__asm movss register, [ebx + n * 4] \
	__asm shufps register, register, 0

// Two products at once. With SSE: takes `four`, a coefficient four times, times the four outputs at `outputs` out of xmm7. With the processor's stack
// of floats: puts the single output at `output` times the coefficient at `place` of the stack on top.
#define TWO_PRODUCTS(outputs, four, output, place) \
	__asm movups xmm0, [edi + outputs] \
	__asm mulps xmm0, four \
	__asm fld dword ptr [edi + output] \
	__asm fmul st, place \
	__asm subps xmm7, xmm0

// The product with SSE alone, for a coefficient that has no register and lies in an array.
#define ONE_PRODUCT(outputs, array) \
	__asm movups xmm0, [edi + outputs] \
	__asm movups xmm1, array \
	__asm mulps xmm0, xmm1 \
	__asm subps xmm7, xmm0

// The end of a round: the four outputs one by one, at `out`. xmm7 has for each what does not depend on this round. On the stack of floats lie the sums
// that must still go out of outputs 0, 1 and 2, then filter[2], filter[1] and filter[0]. Each output is stored and goes into the ones after it.
#define FOUR_OUTPUTS(out) \
	__asm movss temp, xmm7                    /* outputs 0, 1 and 2, each less its sum */ \
	__asm shufps xmm7, xmm7, 0xe5 \
	__asm fld dword ptr temp \
	__asm fsubrp st(1), st \
	__asm movss temp, xmm7 \
	__asm shufps xmm7, xmm7, 0xe6 \
	__asm fld dword ptr temp \
	__asm fsubrp st(2), st \
	__asm movss temp, xmm7 \
	__asm shufps xmm7, xmm7, 0xe7 \
	__asm fld dword ptr temp \
	__asm fsubrp st(3), st \
	__asm movss temp, xmm7 \
	__asm fst dword ptr [edi + out]           /* output 0 is done */ \
	__asm fmul st, st(5) \
	__asm fsubp st(1), st \
	__asm fst dword ptr [edi + out + 4]       /* output 1, less filter[0] * output 0 */ \
	__asm fld dword ptr [edi + out] \
	__asm fmul st, st(4) \
	__asm fsubp st(2), st \
	__asm fmul st, st(4) \
	__asm fsubp st(1), st \
	__asm fst dword ptr [edi + out + 8]       /* output 2, less filter[0] * output 1 and filter[1] * output 0 */ \
	__asm fmul st, st(3) \
	__asm fld dword ptr temp \
	__asm fsubrp st(1), st \
	__asm fld dword ptr [edi + out + 4] \
	__asm fmul st, st(3) \
	__asm fsubp st(1), st \
	__asm fld dword ptr [edi + out] \
	__asm fmul st, st(2) \
	__asm fsubp st(1), st \
	__asm fstp dword ptr [edi + out + 12]     /* output 3, less all three */

// The arrays for the coefficients that have no register, by the order of the filter and the number of the coefficient. The names of the arrays themselves
// decide where the compiler puts them, and nothing else gives the original's places: docs/STEERED.md.
#define ORDER_10_FILTER_3 m11
#define ORDER_10_FILTER_4 m10
#define ORDER_16_FILTER_3 m11
#define ORDER_16_FILTER_4 m2
#define ORDER_16_FILTER_5 m0
#define ORDER_16_FILTER_6 m15
#define ORDER_16_FILTER_7 m4
#define ORDER_16_FILTER_8 m6
#define ORDER_16_FILTER_9 m10
#define ORDER_16_FILTER_10 m14

// ----

// Turns excitation into speech: the filter with poles, to[n] = from[n] - filter[0] * to[n - 1] - filter[1] * to[n - 2] and so
// on. `count` must be a multiple of 4 and not 0.
// The filter reads the last `order` outputs in front of `to`. With `load` it first writes the history there, newest value
// first; without it they are there already. With `save` the last outputs go to the history. Orders 10 and 16 have code for
// SSE.
// @asm 0x342966
// @retail 0x342966
void synthesis_filter(float *to, const float *from, const float *filter, float *history, short count, short order, short load, short save)
{
	__asm
	{
			movsx eax, word ptr order
			cmp eax, 0
			je done
			// as in the original `count` is not compared with 0, and the jump looks at the order again: a count of 0 would not
			// end here, the loops below would run on through memory; no caller has it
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
	// Four samples at a time. filter[3] and the ones above it only need outputs of earlier rounds, so SSE takes them for all four at once. The
	// first three coefficients also need outputs of this round: the processor's stack of floats takes them, one sample after the other. Both kinds
	// of products are interleaved. Behind each line stands which coefficient SSE takes, and then the single product; n is the first output of
	// the round.
	if (cpu_has_sse() && (word)order == 10)
	{
		float m11[4], temp, m10[4];

		__asm
		{
			mov esi, from
			mov edi, to
			sub edi, 0x38                              // the first output is at edi + 0x28 once 0x10 is added
			mov ebx, filter
			fld dword ptr [ebx]
			fld dword ptr [ebx + 4]
			fld dword ptr [ebx + 8]
			FOUR_TIMES_FILTER(xmm0, 3)
			movups ORDER_10_FILTER_3, xmm0
			FOUR_TIMES_FILTER(xmm1, 4)
			movups ORDER_10_FILTER_4, xmm1
			FOUR_TIMES_FILTER(xmm2, 5)
			FOUR_TIMES_FILTER(xmm3, 6)
			FOUR_TIMES_FILTER(xmm4, 7)
			FOUR_TIMES_FILTER(xmm5, 8)
			FOUR_TIMES_FILTER(xmm6, 9)
			movsx ecx, word ptr count
			shr ecx, 2
		four_10:
			movups xmm7, [esi]
			add edi, 0x10
			movups xmm0, [edi]                         // filter[9]; filter[2] * to[n - 1], for output 2
			mulps xmm0, xmm6
			fld dword ptr [edi + 0x24]
			fmul st, st(1)
			add esi, 0x10
			subps xmm7, xmm0
			TWO_PRODUCTS(0x04, xmm5, 0x20, st(2))      // filter[8]; filter[2] * to[n - 2], for output 1
			TWO_PRODUCTS(0x08, xmm4, 0x24, st(4))      // filter[7]; filter[1] * to[n - 1], for output 1
			faddp st(1), st
			TWO_PRODUCTS(0x0c, xmm3, 0x1c, st(3))      // filter[6]; filter[2] * to[n - 3], for output 0
			TWO_PRODUCTS(0x10, xmm2, 0x20, st(5))      // filter[5]; filter[1] * to[n - 2], for output 0
			faddp st(1), st
			movups xmm0, [edi + 0x14]                  // filter[4]; filter[0] * to[n - 1], for output 0
			movups xmm1, ORDER_10_FILTER_4
			mulps xmm0, xmm1
			fld dword ptr [edi + 0x24]
			fmul st, st(6)
			subps xmm7, xmm0
			faddp st(1), st
			dec ecx                                    // its flags are for the jump at the end; nothing after it changes them
			ONE_PRODUCT(0x18, ORDER_10_FILTER_3)
			FOUR_OUTPUTS(0x28)
			jne four_10
			fstp st(0)
			fstp st(0)
			fstp st(0)
		}
	}
	else if (cpu_has_sse() && (word)order == 16)
	{
		float m14[4], m15[4], m0[4], m6[4], m11[4], temp, m2[4], m4[4], m10[4];

		__asm
		{
			mov esi, from
			mov edi, to
			sub edi, 0x50                              // the first output is at edi + 0x40 once 0x10 is added
			mov ebx, filter
			fld dword ptr [ebx]
			fld dword ptr [ebx + 4]
			fld dword ptr [ebx + 8]
			FOUR_TIMES_FILTER(xmm0, 3)
			movups ORDER_16_FILTER_3, xmm0
			FOUR_TIMES_FILTER(xmm1, 4)
			movups ORDER_16_FILTER_4, xmm1
			FOUR_TIMES_FILTER(xmm2, 5)
			movups ORDER_16_FILTER_5, xmm2
			FOUR_TIMES_FILTER(xmm3, 6)
			movups ORDER_16_FILTER_6, xmm3
			FOUR_TIMES_FILTER(xmm4, 7)
			movups ORDER_16_FILTER_7, xmm4
			FOUR_TIMES_FILTER(xmm5, 8)
			movups ORDER_16_FILTER_8, xmm5
			FOUR_TIMES_FILTER(xmm6, 9)
			movups ORDER_16_FILTER_9, xmm6
			FOUR_TIMES_FILTER(xmm7, 10)
			movups ORDER_16_FILTER_10, xmm7
			FOUR_TIMES_FILTER(xmm2, 11)
			FOUR_TIMES_FILTER(xmm3, 12)
			FOUR_TIMES_FILTER(xmm4, 13)
			FOUR_TIMES_FILTER(xmm5, 14)
			FOUR_TIMES_FILTER(xmm6, 15)
			movsx ecx, word ptr count
			shr ecx, 2
		four_16:
			movups xmm7, [esi]
			add edi, 0x10
			movups xmm0, [edi]                         // filter[15]; filter[2] * to[n - 1], for output 2
			mulps xmm0, xmm6
			fld dword ptr [edi + 0x3c]
			fmul st, st(1)
			add esi, 0x10
			subps xmm7, xmm0
			TWO_PRODUCTS(0x04, xmm5, 0x38, st(2))      // filter[14]; filter[2] * to[n - 2], for output 1
			TWO_PRODUCTS(0x08, xmm4, 0x3c, st(4))      // filter[13]; filter[1] * to[n - 1], for output 1
			faddp st(1), st
			TWO_PRODUCTS(0x0c, xmm3, 0x34, st(3))      // filter[12]; filter[2] * to[n - 3], for output 0
			TWO_PRODUCTS(0x10, xmm2, 0x38, st(5))      // filter[11]; filter[1] * to[n - 2], for output 0
			faddp st(1), st
			movups xmm0, [edi + 0x14]                  // filter[10]; filter[0] * to[n - 1], for output 0
			movups xmm1, ORDER_16_FILTER_10
			mulps xmm0, xmm1
			fld dword ptr [edi + 0x3c]
			fmul st, st(6)
			subps xmm7, xmm0
			faddp st(1), st
			dec ecx                                    // its flags are for the jump at the end; nothing after it changes them
			ONE_PRODUCT(0x18, ORDER_16_FILTER_9)
			ONE_PRODUCT(0x1c, ORDER_16_FILTER_8)
			ONE_PRODUCT(0x20, ORDER_16_FILTER_7)
			ONE_PRODUCT(0x24, ORDER_16_FILTER_6)
			ONE_PRODUCT(0x28, ORDER_16_FILTER_5)
			ONE_PRODUCT(0x2c, ORDER_16_FILTER_4)
			ONE_PRODUCT(0x30, ORDER_16_FILTER_3)
			FOUR_OUTPUTS(0x40)
			jne four_16
			fstp st(0)
			fstp st(0)
			fstp st(0)
		}
	}
	else
	{
		// any other order, or no SSE: one sample after the other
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
	// the last outputs into the history, newest value first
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
	done:
	}
}

// The last pass of prediction_filter's code for SSE, the same for both orders: adds the products with filter[4] down to filter[0], four samples a
// round. `offset` is the place of the first sample in `work`, in bytes.
#define ADD_LAST_FIVE(offset, next) \
	__asm mov esi, filter \
	__asm movss xmm0, [esi] \
	__asm shufps xmm0, xmm0, 0 \
	__asm movss xmm1, [esi + 4] \
	__asm shufps xmm1, xmm1, 0 \
	__asm movss xmm2, [esi + 8] \
	__asm shufps xmm2, xmm2, 0 \
	__asm movss xmm3, [esi + 0xc] \
	__asm shufps xmm3, xmm3, 0 \
	__asm movss xmm4, [esi + 0x10] \
	__asm shufps xmm4, xmm4, 0 \
	__asm lea edx, work \
	__asm add edx, offset \
	__asm mov edi, to \
	__asm mov ecx, fours \
	__asm next: \
	__asm movups xmm7, [edi] \
	__asm movups xmm6, [edx] \
	__asm mulps xmm6, xmm4 \
	__asm addps xmm7, xmm6 \
	__asm movups xmm5, [edx + 4] \
	__asm mulps xmm5, xmm3 \
	__asm addps xmm7, xmm5 \
	__asm movups xmm6, [edx + 8] \
	__asm mulps xmm6, xmm2 \
	__asm addps xmm7, xmm6 \
	__asm movups xmm5, [edx + 0xc] \
	__asm mulps xmm5, xmm1 \
	__asm addps xmm7, xmm5 \
	__asm movups xmm6, [edx + 0x10] \
	__asm mulps xmm6, xmm0 \
	__asm addps xmm7, xmm6 \
	__asm add edx, 0x10 \
	__asm movups [edi], xmm7 \
	__asm add edi, 0x10 \
	__asm dec ecx \
	__asm jne next

// Turns speech into what the prediction leaves of it: the filter with zeros, to[n] = from[n] + filter[0] * from[n - 1] +
// filter[1] * from[n - 2] and so on. `to` may be `from`. The history, newest value first, is read and written. count + order
// must not be above k_work_samples; with SSE the order must be 10 or 16, and `count` a multiple of 4 and not 0. Always returns
// 0.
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
		// The coefficients in groups of 5 or 6, since each needs a register: the first pass writes the sums for the last coefficients, the
		// next ones add to them. Four samples at a time.
		if (order == 10)
		{
			__asm
			{
			// the samples themselves and filter[9] down to filter[5]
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
			ADD_LAST_FIVE(0x14, back_10)
			}
		}
		else if (order == 16)
		{
			__asm
			{
			// the samples themselves and filter[15] down to filter[10]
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
			// filter[9] down to filter[5]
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
			ADD_LAST_FIVE(0x2c, back_16)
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
		// as in the original this is wrong: with an order other than 10 or 16 each group of four samples gets only one of the
		// coefficients; no caller has such an order
		one_coefficient_each:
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
			jne one_coefficient_each
			}
		}
	}
	else
	{
		// the same without SSE, one sample at a time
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
	// the last samples are the history of the next call
	for (i = 0; i < coefficients; i++)
		history[i] = work[samples + coefficients - 1 - i];
	return 0;
}
