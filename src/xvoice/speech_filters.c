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

// ---- pieces of synthesis_filter's code for SSE. ebx: the filter, esi: the excitation, edi: `order` outputs in front of the first one of the round

// Where the output lies that is `n` places in front of the first one of the round, in bytes from edi.
#define BACK_10(n) (10 - (n)) * 4
#define BACK_16(n) (16 - (n)) * 4

// A coefficient, four times, in an SSE register; `n` is its number.
#define FOUR_TIMES_FILTER(register, n) \
	__asm movss register, [ebx + n * 4] \
	__asm shufps register, register, 0

// Two products at once. With SSE: takes `four`, a coefficient four times, times the four outputs that begin at `outputs` out of xmm7. With the
// processor's stack of floats: puts the single output at `output` times the coefficient at `place` of the stack on top.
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
	// first three coefficients also need outputs of this round: the processor's stack of floats takes them, one sample after the other. In C:
	//     for (i = 0; i < 4; i++)
	//     {
	//         sum[i] = from[n + i];
	//         for (k = 3; k < order; k++)
	//             sum[i] -= filter[k] * to[n + i - 1 - k];
	//     }
	//     for (i = 0; i < 4; i++)
	//         to[n + i] = sum[i] - filter[0] * to[n + i - 1] - filter[1] * to[n + i - 2] - filter[2] * to[n + i - 3];
	// The assembly interleaves the products of both parts, but for those with outputs of this round, which come last. Behind each line stands
	// which coefficient SSE takes, and then the single product and the output that it is for.
	if (cpu_has_sse() && (word)order == 10)
	{
		float m11[4], temp, m10[4];

		__asm
		{
			mov esi, from
			mov edi, to
			sub edi, (10 + 4) * 4                      // each round begins by going on by four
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
			movups xmm0, [edi + BACK_10(10)]                     // filter[9]; filter[2] * to[n - 1], for output 2
			mulps xmm0, xmm6
			fld dword ptr [edi + BACK_10(1)]
			fmul st, st(1)
			add esi, 0x10
			subps xmm7, xmm0
			TWO_PRODUCTS(BACK_10(9), xmm5, BACK_10(2), st(2))    // filter[8]; filter[2] * to[n - 2], for output 1
			TWO_PRODUCTS(BACK_10(8), xmm4, BACK_10(1), st(4))    // filter[7]; filter[1] * to[n - 1], for output 1
			faddp st(1), st
			TWO_PRODUCTS(BACK_10(7), xmm3, BACK_10(3), st(3))    // filter[6]; filter[2] * to[n - 3], for output 0
			TWO_PRODUCTS(BACK_10(6), xmm2, BACK_10(2), st(5))    // filter[5]; filter[1] * to[n - 2], for output 0
			faddp st(1), st
			movups xmm0, [edi + BACK_10(5)]                      // filter[4]; filter[0] * to[n - 1], for output 0
			movups xmm1, ORDER_10_FILTER_4
			mulps xmm0, xmm1
			fld dword ptr [edi + BACK_10(1)]
			fmul st, st(6)
			subps xmm7, xmm0
			faddp st(1), st
			dec ecx                                              // its flags are for the jump at the end; nothing after it changes them
			ONE_PRODUCT(BACK_10(4), ORDER_10_FILTER_3)
			FOUR_OUTPUTS(BACK_10(0))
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
			sub edi, (16 + 4) * 4                                // each round begins by going on by four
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
			movups xmm0, [edi + BACK_16(16)]                     // filter[15]; filter[2] * to[n - 1], for output 2
			mulps xmm0, xmm6
			fld dword ptr [edi + BACK_16(1)]
			fmul st, st(1)
			add esi, 0x10
			subps xmm7, xmm0
			TWO_PRODUCTS(BACK_16(15), xmm5, BACK_16(2), st(2))   // filter[14]; filter[2] * to[n - 2], for output 1
			TWO_PRODUCTS(BACK_16(14), xmm4, BACK_16(1), st(4))   // filter[13]; filter[1] * to[n - 1], for output 1
			faddp st(1), st
			TWO_PRODUCTS(BACK_16(13), xmm3, BACK_16(3), st(3))   // filter[12]; filter[2] * to[n - 3], for output 0
			TWO_PRODUCTS(BACK_16(12), xmm2, BACK_16(2), st(5))   // filter[11]; filter[1] * to[n - 2], for output 0
			faddp st(1), st
			movups xmm0, [edi + BACK_16(11)]                     // filter[10]; filter[0] * to[n - 1], for output 0
			movups xmm1, ORDER_16_FILTER_10
			mulps xmm0, xmm1
			fld dword ptr [edi + BACK_16(1)]
			fmul st, st(6)
			subps xmm7, xmm0
			faddp st(1), st
			dec ecx                                              // its flags are for the jump at the end; nothing after it changes them
			ONE_PRODUCT(BACK_16(10), ORDER_16_FILTER_9)
			ONE_PRODUCT(BACK_16(9), ORDER_16_FILTER_8)
			ONE_PRODUCT(BACK_16(8), ORDER_16_FILTER_7)
			ONE_PRODUCT(BACK_16(7), ORDER_16_FILTER_6)
			ONE_PRODUCT(BACK_16(6), ORDER_16_FILTER_5)
			ONE_PRODUCT(BACK_16(5), ORDER_16_FILTER_4)
			ONE_PRODUCT(BACK_16(4), ORDER_16_FILTER_3)
			FOUR_OUTPUTS(BACK_16(0))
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

// ---- pieces of prediction_filter's code for SSE. Output n is from[n] plus filter[k] * from[n - 1 - k] for each coefficient k. A round does four outputs,
// n to n + 3, whose sums are in xmm7. `work` has the history and then the samples, so edx, which goes up with n, points at the sample that belongs to
// the highest coefficient of the pass, and each coefficient below it needs the sample one place later.

// Five coefficients, `first` and the ones after it, each four times in a register: xmm0 to xmm4. esi: the filter
#define FOUR_TIMES_COEFFICIENT(register, n) \
	__asm movss register, [esi + (n) * 4] \
	__asm shufps register, register, 0
#define FIVE_COEFFICIENTS(first) \
	FOUR_TIMES_COEFFICIENT(xmm0, first) \
	FOUR_TIMES_COEFFICIENT(xmm1, first + 1) \
	FOUR_TIMES_COEFFICIENT(xmm2, first + 2) \
	FOUR_TIMES_COEFFICIENT(xmm3, first + 3) \
	FOUR_TIMES_COEFFICIENT(xmm4, first + 4)

// Adds one coefficient times its four samples, which begin `later` places after edx. `temp` is a register that is free.
#define ADD_PRODUCT(temp, later, coefficient) \
	__asm movups temp, [edx + (later) * 4] \
	__asm mulps temp, coefficient \
	__asm addps xmm7, temp

// A pass that adds the products with five coefficients, from `first` on, to the outputs that a pass before it has written. The sample for the highest
// one is `order` - 5 - first places after the beginning of `work`. `next` must be another name for each use.
#define ADD_FIVE_COEFFICIENTS(first, order, next) \
	__asm mov esi, filter \
	FIVE_COEFFICIENTS(first) \
	__asm lea edx, work \
	__asm add edx, (order - 5 - first) * 4 \
	__asm mov edi, to \
	__asm mov ecx, fours \
	__asm next: \
	__asm movups xmm7, [edi] \
	ADD_PRODUCT(xmm6, 0, xmm4) \
	ADD_PRODUCT(xmm5, 1, xmm3) \
	ADD_PRODUCT(xmm6, 2, xmm2) \
	ADD_PRODUCT(xmm5, 3, xmm1) \
	ADD_PRODUCT(xmm6, 4, xmm0) \
	__asm add edx, 0x10 \
	__asm movups [edi], xmm7 \
	__asm add edi, 0x10 \
	__asm dec ecx \
	__asm jne next

// ----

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
		// The coefficients in groups of 5 or 6, since each needs a register, and the highest first: the first pass takes the samples themselves and writes
		// the outputs, the next ones add to them.
		if (order == 10)
		{
			__asm
			{
			mov esi, filter
			FIVE_COEFFICIENTS(5)
			lea edx, work
			movsx eax, word ptr order
			lea esi, [edx + eax*4]             // the samples, behind the history
			mov edi, to
			sub edi, 0x10
			mov ecx, fours
		first_pass_10:
			movups xmm7, [esi]
			ADD_PRODUCT(xmm6, 0, xmm4)         // filter[9] * from[n - 10]
			add edi, 0x10
			add esi, 0x10
			ADD_PRODUCT(xmm5, 1, xmm3)
			ADD_PRODUCT(xmm6, 2, xmm2)
			ADD_PRODUCT(xmm5, 3, xmm1)
			ADD_PRODUCT(xmm6, 4, xmm0)         // filter[5] * from[n - 6]
			add edx, 0x10
			dec ecx
			movups [edi], xmm7
			jne first_pass_10
			ADD_FIVE_COEFFICIENTS(0, 10, second_pass_10)
			}
		}
		else if (order == 16)
		{
			__asm
			{
			mov esi, filter
			FIVE_COEFFICIENTS(10)
			FOUR_TIMES_COEFFICIENT(xmm5, 15)
			lea edx, work
			movsx eax, word ptr order
			lea esi, [edx + eax*4]
			mov edi, to
			sub edi, 0x10
			mov ecx, fours
		first_pass_16:
			movups xmm7, [esi]
			ADD_PRODUCT(xmm6, 0, xmm5)         // filter[15] * from[n - 16]
			add edi, 0x10
			add esi, 0x10
			ADD_PRODUCT(xmm6, 1, xmm4)
			ADD_PRODUCT(xmm6, 2, xmm3)
			ADD_PRODUCT(xmm6, 3, xmm2)
			ADD_PRODUCT(xmm6, 4, xmm1)
			ADD_PRODUCT(xmm6, 5, xmm0)         // filter[10] * from[n - 11]
			add edx, 0x10
			dec ecx
			movups [edi], xmm7
			jne first_pass_16
			ADD_FIVE_COEFFICIENTS(5, 16, second_pass_16)
			ADD_FIVE_COEFFICIENTS(0, 16, third_pass_16)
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
