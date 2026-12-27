// Quantises the line spectral frequencies of a superframe: begin with lsf_quantize, at the end. A multi-stage vector quantiser keeps the best
// eight paths; errors weigh more where they would be heard.
// @flags /O1 /Oi
// @symbol __CIpow 0x372d48
// @symbol _g_lsf_16_high_sizes 0x42d4b8
// @symbol _g_lsf_16_high_stages 0x42d4bc
// @symbol _g_lsf_16_high_widths 0x42d4b4
// @symbol _g_lsf_16_low_stages 0x42d4d8
// @symbol _g_lsf_16_middle_stages 0x42d4d8
// @symbol _g_pair_16_high_sizes 0x42d4b8
// @symbol _g_pair_16_high_stages 0x42d4bc
// @symbol _g_pair_16_high_widths 0x42d4b4
// @symbol _g_pair_16_low_sizes 0x42d4b8
// @symbol _g_pair_16_low_stages 0x42d4bc
// @symbol _g_pair_16_low_widths 0x42d4b4
// @symbol _g_pair_16_middle_sizes 0x42d4b8
// @symbol _g_pair_16_middle_stages 0x42d4bc
// @symbol _g_pair_16_middle_widths 0x42d4b4
#include "wmav_lib.h"

double pow(double, double);
void *memset(void *, int, unsigned int);
#pragma intrinsic(memset)

int cpu_has_sse(void);
void lsf_stabilize(float *lsf, int samples_per_second, short count);
void lsf_to_lpc(const float *lsf, float *filter, int order);

extern const float g_sine[0x401];      // sine, a period in 1024 steps
extern const float g_lsf_means[4][16];      // mean line spectral frequencies

// Mixtures of the last superframe and this one: shares of the former in the first and in the second frame, with scale and offset
extern const float g_mixture_scale_22k, g_mixture_offset_22k, g_mixture_scale_16k, g_mixture_offset_16k, g_mixture_scale_11k,
	g_mixture_offset_11k, g_mixture_scale_8k, g_mixture_offset_8k;
extern const word g_mixtures_22k[], g_mixtures_16k[], g_mixtures_11k[], g_mixtures_8k[];
extern const word g_lsf_mixture_width;              // bits of an index into these
extern const int g_lsf_mixture_count;               // entries
extern const int g_pair_16_middle_start, g_pair_16_high_start;  // where the parts of the vectors start
extern const int g_pair_16_low_length, g_pair_16_middle_length, g_pair_16_high_length;
extern const int g_lsf_16_middle_start, g_lsf_16_high_start;
extern const int g_lsf_16_low_length, g_lsf_16_middle_length, g_lsf_16_high_length;     // how long they are

// Multi-stage code books: bits of the indices, stages, entries of each stage
// (low, middle, high: the parts of 16 coefficients; pair: what the mixture misses in the first two frames. The linker folded constants with
// equal contents, so some names stand for one address, and the compiler must not know it)
extern const word g_lsf_16_high_widths[], g_pair_16_low_widths[], g_pair_16_middle_widths[], g_pair_16_high_widths[], g_lsf_16_middle_widths[],
	g_lsf_16_low_widths[], g_pair_10_widths[], g_lsf_10_widths[];
extern const int g_lsf_16_high_stages, g_pair_16_low_stages, g_pair_16_middle_stages, g_pair_16_high_stages, g_lsf_16_low_stages,
	g_lsf_16_middle_stages, g_pair_10_stages, g_lsf_10_stages;
extern const int g_lsf_16_high_sizes[], g_pair_16_low_sizes[], g_pair_16_middle_sizes[], g_pair_16_high_sizes[], g_lsf_16_middle_sizes[],
	g_lsf_16_low_sizes[], g_pair_10_sizes[], g_lsf_10_sizes[];

// Gains and offsets of the stages
extern const float *g_encoder_pair_high_offsets_at_22k, *g_encoder_pair_high_gains_at_22k, *g_encoder_pair_middle_offsets_at_22k,
	*g_encoder_pair_middle_gains_at_22k, *g_encoder_pair_low_offsets_at_22k, *g_encoder_pair_low_gains_at_22k,
	*g_encoder_pair_high_offsets_at_16k, *g_encoder_pair_high_gains_at_16k,
	*g_encoder_pair_middle_offsets_at_16k, *g_encoder_pair_middle_gains_at_16k, *g_encoder_pair_low_offsets_at_16k,
			*g_encoder_pair_low_gains_at_16k, *g_encoder_pair_offsets_at_11k, *g_encoder_pair_gains_at_11k, *g_encoder_pair_offsets_at_8k,
			*g_encoder_pair_gains_at_8k;
extern const float *g_encoder_lsf_high_offsets_at_22k, *g_encoder_lsf_high_gains_at_22k, *g_encoder_lsf_middle_offsets_at_22k,
	*g_encoder_lsf_middle_gains_at_22k, *g_encoder_lsf_low_offsets_at_22k, *g_encoder_lsf_low_gains_at_22k, *g_encoder_lsf_high_offsets_at_16k,
	*g_encoder_lsf_high_gains_at_16k,
	*g_encoder_lsf_middle_offsets_at_16k, *g_encoder_lsf_middle_gains_at_16k, *g_encoder_lsf_low_offsets_at_16k, *g_encoder_lsf_low_gains_at_16k,
			*g_encoder_lsf_offsets_at_11k, *g_encoder_lsf_gains_at_11k, *g_encoder_lsf_offsets_at_8k, *g_encoder_lsf_gains_at_8k;

// Their vectors
extern const float *g_encoder_pair_high_vectors_at_22k, *g_encoder_pair_middle_vectors_at_22k, *g_encoder_pair_low_vectors_at_22k,
	*g_encoder_pair_high_vectors_at_16k, *g_encoder_pair_middle_vectors_at_16k, *g_encoder_pair_low_vectors_at_16k,
	*g_encoder_pair_vectors_at_11k, *g_encoder_pair_vectors_at_8k;
extern const float *g_encoder_lsf_high_vectors_at_22k, *g_encoder_lsf_middle_vectors_at_22k, *g_encoder_lsf_low_vectors_at_22k,
	*g_encoder_lsf_high_vectors_at_16k, *g_encoder_lsf_middle_vectors_at_16k, *g_encoder_lsf_low_vectors_at_16k, *g_encoder_lsf_vectors_at_11k,
	*g_encoder_lsf_vectors_at_8k;

// How much an error in each line spectral frequency would be heard: from the filter's gain there.
// @retail 0x34fc71
void lsf_weights(const float *lsf, const float *lpc, float *weights, word order)
{
	int i, n;
	float scale = 512.0f;

	// |A(e^jw)|^2 of the prediction filter at each frequency; sine and cosine interpolated from the table
	__asm
	{
			movsx ebx, order
			mov i, ebx
			mov edi, weights
			mov edx, lsf
		next_weight:
			fld dword ptr [edx]
			fadd st, st(0)
			add edx, 4
			fld1
			fldz
			movsx ecx, order
			mov esi, lpc
			lea ebx, [g_sine]
			fld st(2)
		next_term:
			fld st(0)
			fmul scale
			fist n
			fisub n
			fld1
			fsub st, st(1)
			mov eax, n
			test eax, 0x200
			jne second_half
			and eax, 0x1ff
			fld dword ptr [ebx + eax*4 + 0x400]
			fmul st, st(1)
			fld dword ptr [ebx + eax*4 + 0x404]
			fmul st, st(3)
			faddp st(1), st
			fmul dword ptr [esi]
			faddp st(5), st
			fld dword ptr [ebx + eax*4]
			fmul st, st(1)
			fld dword ptr [ebx + eax*4 + 4]
			fmul st, st(3)
			faddp st(1), st
			fmul dword ptr [esi]
			add esi, 4
			fsubp st(4), st
			jmp term_done
		second_half:
			and eax, 0x1ff
			fld dword ptr [ebx + eax*4 + 0x400]
			fmul st, st(1)
			fld dword ptr [ebx + eax*4 + 0x404]
			fmul st, st(3)
			faddp st(1), st
			fmul dword ptr [esi]
			fsubp st(5), st
			fld dword ptr [ebx + eax*4]
			fmul st, st(1)
			fld dword ptr [ebx + eax*4 + 4]
			fmul st, st(3)
			faddp st(1), st
			fmul dword ptr [esi]
			add esi, 4
			faddp st(4), st
		term_done:
			fstp st(0)
			fstp st(0)
			fadd st, st(3)
			dec ecx
			jne next_term
			fstp st(0)
			fmul st, st(0)
			fxch st(1)
			mov ebx, i
			fmul st, st(0)
			faddp st(1), st
			fstp dword ptr [edi]
			add edi, 4
			fstp st(0)
			dec ebx
			mov i, ebx
			jne next_weight
	}
	for (i = 0; i < order; i++)
	{
		if (weights[i] < 1e-12f)
			weights[i] = 4000.0f;
		else
			weights[i] = (float)pow(1.0f / weights[i], 0.3f);
	}
	weights[order - 2] *= 0.64f;
	weights[order - 1] *= 0.16f;
}

// Multi-stage vector quantiser that keeps the best eight paths from stage to stage. Gives the best one back, or with `all` all
// eight.
// @retail 0x34fdb6
HRESULT vector_quantize_stages(const float *target, const float *weights, float *out, const float *codebook, int stages, const int *sizes, word *indices,
	int order, int all, const float *gains, const float *offsets)
{
	int sse = cpu_has_sse();
	int paths[8][4];
	int old_paths[8][4];
	float sums[8][32];
	float best[8];
	float distance;
	const float *vectors, *gain, *bias;
	const float *from;
	float *sum;
	int kept;
	int stage, i, k, m, count;

	// Loops instead of memset, for the compiler only
	for (i = 0; i < 8; i++)
		for (k = 0; k < 4; k++)
			paths[i][k] = 0;
	for (i = 0; i < 8; i++)
		for (k = 0; k < 4; k++)
			old_paths[i][k] = 0;
	for (i = 0; i < 8; i++)
		for (m = 0; m < 32; m++)
			sums[i][m] = 0.0f;
	vectors = codebook;
	gain = gains;
	kept = 1;
	bias = offsets;
	for (stage = 0; stage < stages; stage++)
	{
		for (i = 0; i < 8; i++)
			best[i] = 1e30f;
		if (stage > 0)
			vectors += sizes[stage - 1] * order;
		for (i = 0; i < kept; i++)
		{
			from = vectors;
			sum = sums[i];
			for (k = 0; k < sizes[stage]; k++)
			{
				// Distance = sum of weights * (sum + bias + gain * vector - target)^2, in ways of their own for order 5, 6, 10 and multiples of 4
				__asm
				{
					mov eax, sse
					cmp eax, 0
					je no_sse
					mov edi, from
					mov ecx, order
					cmp ecx, 5
					jne not_five
					mov esi, gain
					movss xmm0, [esi]
					fld dword ptr [esi]
					shufps xmm0, xmm0, 0
					mov esi, bias
					movss xmm1, [esi]
					fld dword ptr [esi]
					shufps xmm1, xmm1, 0
					fldz
					mov esi, weights
					mov ebx, target
					mov edx, sum
					fld dword ptr [edx]
					fadd st, st(2)
					movups xmm2, xmmword ptr [edx + 4]
					addps xmm2, xmm1
					fld dword ptr [edi]
					fmul st, st(4)
					movups xmm3, xmmword ptr [edi + 4]
					mulps xmm3, xmm0
					faddp st(1), st
					addps xmm2, xmm3
					fsub dword ptr [ebx]
					fmul st, st(0)
					movups xmm3, xmmword ptr [ebx + 4]
					subps xmm2, xmm3
					mulps xmm2, xmm2
					fmul dword ptr [esi]
					movups xmm4, xmmword ptr [esi + 4]
					mulps xmm2, xmm4
					faddp st(1), st
					movaps xmm0, xmm2
					shufps xmm0, xmm0, 0xe
					addps xmm2, xmm0
					movaps xmm0, xmm2
					shufps xmm0, xmm0, 1
					addps xmm2, xmm0
					movss distance, xmm2
					fadd distance
					fstp distance
					fstp st(0)
					fstp st(0)
					jmp measured
				not_five:
					cmp ecx, 6
					jne not_six
					mov esi, gain
					movss xmm0, [esi]
					fld dword ptr [esi]
					shufps xmm0, xmm0, 0
					mov esi, bias
					movss xmm1, [esi]
					fld dword ptr [esi]
					shufps xmm1, xmm1, 0
					fldz
					mov esi, weights
					mov ebx, target
					mov edx, sum
					fld dword ptr [edx]
					fadd st, st(2)
					movups xmm2, xmmword ptr [edx + 8]
					addps xmm2, xmm1
					fld dword ptr [edi]
					fmul st, st(4)
					movups xmm3, xmmword ptr [edi + 8]
					mulps xmm3, xmm0
					faddp st(1), st
					addps xmm2, xmm3
					fsub dword ptr [ebx]
					fmul st, st(0)
					movups xmm3, xmmword ptr [ebx + 8]
					subps xmm2, xmm3
					mulps xmm2, xmm2
					fmul dword ptr [esi]
					movups xmm4, xmmword ptr [esi + 8]
					mulps xmm2, xmm4
					faddp st(1), st
					fld dword ptr [edx + 4]
					fadd st, st(2)
					movaps xmm0, xmm2
					fld dword ptr [edi + 4]
					fmul st, st(4)
					shufps xmm0, xmm0, 0xe
					faddp st(1), st
					addps xmm2, xmm0
					fsub dword ptr [ebx + 4]
					movaps xmm0, xmm2
					fmul st, st(0)
					shufps xmm0, xmm0, 1
					fmul dword ptr [esi + 4]
					addps xmm2, xmm0
					faddp st(1), st
					movss distance, xmm2
					fadd distance
					fstp distance
					fstp st(0)
					fstp st(0)
					jmp measured
				not_six:
					cmp ecx, 0xa
					jne not_ten
					mov esi, gain
					movss xmm0, [esi]
					fld dword ptr [esi]
					shufps xmm0, xmm0, 0
					mov esi, bias
					movss xmm1, [esi]
					fld dword ptr [esi]
					shufps xmm1, xmm1, 0
					fldz
					mov esi, weights
					mov ebx, target
					mov edx, sum
					fld dword ptr [edx]
					fadd st, st(2)
					movups xmm2, xmmword ptr [edx + 8]
					addps xmm2, xmm1
					fld dword ptr [edi]
					fmul st, st(4)
					movups xmm3, xmmword ptr [edi + 8]
					mulps xmm3, xmm0
					faddp st(1), st
					addps xmm2, xmm3
					fsub dword ptr [ebx]
					fmul st, st(0)
					movups xmm3, xmmword ptr [ebx + 8]
					subps xmm2, xmm3
					mulps xmm2, xmm2
					fmul dword ptr [esi]
					movups xmm4, xmmword ptr [esi + 8]
					mulps xmm2, xmm4
					faddp st(1), st
					fld dword ptr [edx + 4]
					fadd st, st(2)
					movups xmm3, xmmword ptr [edx + 0x18]
					addps xmm3, xmm1
					fld dword ptr [edi + 4]
					fmul st, st(4)
					movups xmm4, xmmword ptr [edi + 0x18]
					mulps xmm4, xmm0
					faddp st(1), st
					addps xmm3, xmm4
					fsub dword ptr [ebx + 4]
					fmul st, st(0)
					movups xmm4, xmmword ptr [ebx + 0x18]
					subps xmm3, xmm4
					mulps xmm3, xmm3
					fmul dword ptr [esi + 4]
					movups xmm4, xmmword ptr [esi + 0x18]
					mulps xmm3, xmm4
					faddp st(1), st
					addps xmm2, xmm3
					movaps xmm0, xmm2
					shufps xmm0, xmm0, 0xe
					addps xmm2, xmm0
					movaps xmm0, xmm2
					shufps xmm0, xmm0, 1
					addps xmm2, xmm0
					movss distance, xmm2
					fadd distance
					fstp distance
					fstp st(0)
					fstp st(0)
					jmp measured
				not_ten:
					mov eax, ecx
					shr eax, 2
					shl eax, 2
					cmp eax, ecx
					jne any_order
					mov esi, gain
					movss xmm0, [esi]
					shufps xmm0, xmm0, 0
					mov esi, bias
					movss xmm1, [esi]
					shufps xmm1, xmm1, 0
					mov esi, weights
					mov ebx, target
					mov edx, sum
					xorps xmm7, xmm7
					shr ecx, 2
				next_four:
					movups xmm2, xmmword ptr [edx]
					addps xmm2, xmm1
					add edx, 0x10
					movups xmm3, xmmword ptr [edi]
					mulps xmm3, xmm0
					add edi, 0x10
					addps xmm2, xmm3
					movups xmm4, xmmword ptr [ebx]
					subps xmm2, xmm4
					add ebx, 0x10
					mulps xmm2, xmm2
					movups xmm4, xmmword ptr [esi]
					mulps xmm2, xmm4
					add esi, 0x10
					dec ecx
					addps xmm7, xmm2
					jne next_four
					movaps xmm0, xmm7
					shufps xmm0, xmm0, 0xe
					addps xmm7, xmm0
					movaps xmm0, xmm7
					shufps xmm0, xmm0, 1
					addps xmm7, xmm0
					movss distance, xmm7
					jmp measured
				any_order:
					mov esi, gain
					fld dword ptr [esi]
					mov esi, bias
					fld dword ptr [esi]
					fldz
					mov esi, weights
					mov edi, target
					mov ebx, from
					mov edx, sum
					jmp next_term
				add_term:
					faddp st(1), st
				next_term:
					fld dword ptr [edx + ecx*4 - 4]
					fadd st, st(2)
					fld dword ptr [ebx + ecx*4 - 4]
					fmul st, st(4)
					faddp st(1), st
					fsub dword ptr [edi + ecx*4 - 4]
					fmul st, st(0)
					fmul dword ptr [esi + ecx*4 - 4]
					dec ecx
					jne add_term
					faddp st(1), st
					fstp distance
					fstp st(0)
					fstp st(0)
					jmp measured
				no_sse:
					xor eax, eax
					mov esi, gain
					fld dword ptr [esi]
					mov esi, bias
					fld dword ptr [esi]
					fldz
					mov ecx, order
					mov esi, weights
					mov edi, target
					mov ebx, from
					mov edx, sum
					jmp next_term_x87
				add_term_x87:
					faddp st(1), st
				next_term_x87:
					fld dword ptr [edx + ecx*4 - 4]
					fadd st, st(2)
					fld dword ptr [ebx + ecx*4 - 4]
					fmul st, st(4)
					faddp st(1), st
					fsub dword ptr [edi + ecx*4 - 4]
					fmul st, st(0)
					fmul dword ptr [esi + ecx*4 - 4]
					dec ecx
					jne add_term_x87
					faddp st(1), st
					fstp distance
					fstp st(0)
					fstp st(0)
				measured:
				}
				from += order;
				// Puts the distance into the sorted list of the best eight, with the path that leads to it
				__asm
				{
					fld distance
					mov ecx, 7
					lea esi, best
					fcom dword ptr [esi + ecx*4]
					fnstsw ax
					test ah, 1
					je too_far
				next_place:
					fcom dword ptr [esi + ecx*4 - 4]
					fnstsw ax
					test ah, 1
					je found_place
					dec ecx
					jne next_place
				found_place:
					neg ecx
					add ecx, 8
					mov eax, stage
					cmp eax, 0
					je first_stage
					cmp eax, 1
					je second_stage
					cmp eax, 2
					je third_stage
					lea edi, best
					lea ebx, paths
					dec ecx
					je place_free
				move_down:
					fld dword ptr [edi + 0x18]
					fstp dword ptr [edi + 0x1c]
					sub edi, 4
					mov edx, 4
				move_index:
					mov eax, [ebx + 0x6c]
					mov [ebx + 0x7c], eax
					sub ebx, 4
					dec edx
					jne move_index
					dec ecx
					jne move_down
				place_free:
					fstp dword ptr [edi + 0x1c]
					mov eax, i
					mov edx, 4
					mul edx
					mov edx, eax
					lea esi, old_paths
					mov ecx, stage
					dec ecx
					jl store_last
				copy_index:
					mov eax, [esi + edx*4]
					mov [ebx + 0x70], eax
					add esi, 4
					add ebx, 4
					dec ecx
					jge copy_index
				store_last:
					mov eax, k
					mov [ebx + 0x70], eax
					jmp inserted
				first_stage:
					lea edi, best
					lea ebx, paths
					dec ecx
					je place_free_1
				move_down_1:
					fld dword ptr [edi + 0x18]
					fstp dword ptr [edi + 0x1c]
					sub edi, 4
					mov eax, [ebx + 0x60]
					mov [ebx + 0x70], eax
					sub ebx, 0x10
					dec ecx
					jne move_down_1
				place_free_1:
					fstp dword ptr [edi + 0x1c]
					mov eax, k
					mov [ebx + 0x70], eax
					jmp inserted
				second_stage:
					lea edi, best
					lea ebx, paths
					dec ecx
					je place_free_2
				move_down_2:
					fld dword ptr [edi + 0x18]
					fstp dword ptr [edi + 0x1c]
					sub edi, 4
					mov eax, [ebx + 0x60]
					mov [ebx + 0x70], eax
					mov eax, [ebx + 0x64]
					mov [ebx + 0x74], eax
					sub ebx, 0x10
					dec ecx
					jne move_down_2
				place_free_2:
					fstp dword ptr [edi + 0x1c]
					mov eax, i
					mov edx, 4
					mul edx
					mov edx, eax
					lea esi, old_paths
					mov eax, [esi + edx*4]
					mov [ebx + 0x70], eax
					mov eax, k
					mov [ebx + 0x74], eax
					jmp inserted
				third_stage:
					lea edi, best
					lea ebx, paths
					dec ecx
					je place_free_3
				move_down_3:
					fld dword ptr [edi + 0x18]
					fstp dword ptr [edi + 0x1c]
					sub edi, 4
					mov eax, [ebx + 0x60]
					mov [ebx + 0x70], eax
					mov eax, [ebx + 0x64]
					mov [ebx + 0x74], eax
					mov eax, [ebx + 0x68]
					mov [ebx + 0x78], eax
					sub ebx, 0x10
					dec ecx
					jne move_down_3
				place_free_3:
					fstp dword ptr [edi + 0x1c]
					mov eax, i
					mov edx, 4
					mul edx
					mov edx, eax
					lea esi, old_paths
					mov eax, [esi + edx*4]
					mov [ebx + 0x70], eax
					mov eax, [esi + edx*4 + 4]
					mov [ebx + 0x74], eax
					mov eax, k
					mov [ebx + 0x78], eax
					jmp inserted
				too_far:
					fstp st(0)
				inserted:
				}
			}
		}
		kept = kept * sizes[stage] < 8 ? kept * sizes[stage] : 8;
		for (i = 0; i < kept; i++)
		{
			memset(sums[i], 0, sizeof(sums[i]));
			from = codebook;
			for (k = 0; k <= stage; k++)
			{
				if (k > 0)
					from += sizes[k - 1] * order;
				old_paths[i][k] = paths[i][k];
				for (m = 0; m < order; m++)
					sums[i][m] = ((gains[k] * from[old_paths[i][k] * order + m]) + sums[i][m]) + offsets[k];
			}
		}
		gain++;
		bias++;
	}
	count = all == 1 ? 8 : 1;
	for (i = 0; i < count; i++)
	{
		for (k = 0; k < stages; k++)
			indices[i * stages + k] = (word)old_paths[i][k];
		for (m = 0; m < order; m++)
			out[i * order + m] = sums[i][m];
	}
	return k_wmav_ok;
}

// Quantises the line spectral frequencies of one frame or of three: the last one alone, the first two from it and the
// superframe before. k_wmav_fail for other counts, orders and sample rates.
// @retail 0x350490
HRESULT lsf_quantize(short samples_per_second, short order, word *widths, word *indices, short frames, float **lsfs, float **out,
	float **lpcs, float **filters, float *previous)
{
	float residual[3][16];
	float weights[3][16];
	float pair_weights[32];
	float last[16];
	float pair[32];
	float best_a[16], best_b[16], a[16], b[16];
	HRESULT result;
	int n = 0;
	int rate_index, i, j, k, l, m, index, last_frame;
	float scale, bias, error, least, weight, difference_a, difference_b;
	const word *table;

	if (frames != 1 && frames != 3)
		return k_wmav_fail;
	if (order <= 1 || order > 16)
		return k_wmav_fail;
	switch (samples_per_second)
	{
	case 8000:
		rate_index = 0;
		break;
	case 11025:
		rate_index = 1;
		break;
	case 16000:
		rate_index = 2;
		break;
	case 22050:
		rate_index = 3;
		break;
	default:
		return k_wmav_fail;
	}
	for (i = 0; i < 10; i++)
	{
		widths[i] = 0;
		indices[i] = 0;
	}
	for (l = 0; l < frames; l++)
	{
		for (j = 0; j < order; j++)
			residual[l][j] = lsfs[l][j] - g_lsf_means[rate_index][j];
		lsf_weights(lsfs[l], lpcs[l], weights[l], order);
	}
	last_frame = frames - 1;
	if (order == 10)
	{
		if (samples_per_second == 8000)
		{
			result = vector_quantize_stages(residual[last_frame], weights[last_frame], out[last_frame], g_encoder_lsf_vectors_at_8k,
					g_lsf_10_stages, g_lsf_10_sizes, indices, 10, 0,
				g_encoder_lsf_gains_at_8k, g_encoder_lsf_offsets_at_8k);
			if (result != k_wmav_ok)
				return result;
			for (i = 0; i < g_lsf_10_stages; i++)
				widths[n++] = g_lsf_10_widths[i];
		}
		else if (samples_per_second == 11025)
		{
			result = vector_quantize_stages(residual[last_frame], weights[last_frame], out[last_frame], g_encoder_lsf_vectors_at_11k,
					g_lsf_10_stages, g_lsf_10_sizes, indices, 10, 0,
				g_encoder_lsf_gains_at_11k, g_encoder_lsf_offsets_at_11k);
			if (result != k_wmav_ok)
				return result;
			for (i = 0; i < g_lsf_10_stages; i++)
				widths[n++] = g_lsf_10_widths[i];
		}
		else
			return k_wmav_fail;
	}
	else if (order == 16)
	{
		if (samples_per_second == 16000)
		{
			result = vector_quantize_stages(residual[last_frame], weights[last_frame], out[last_frame], g_encoder_lsf_low_vectors_at_16k,
					g_lsf_16_low_stages, g_lsf_16_low_sizes, indices, g_lsf_16_low_length, 0,
				g_encoder_lsf_low_gains_at_16k, g_encoder_lsf_low_offsets_at_16k);
			if (result != k_wmav_ok)
				return result;
			for (i = 0; i < g_lsf_16_low_stages; i++)
				widths[n++] = g_lsf_16_low_widths[i];
			result = vector_quantize_stages(residual[last_frame] + g_lsf_16_middle_start, weights[last_frame] + g_lsf_16_middle_start,
					out[last_frame] + g_lsf_16_middle_start, g_encoder_lsf_middle_vectors_at_16k, g_lsf_16_middle_stages, g_lsf_16_middle_sizes,
					&indices[n], g_lsf_16_middle_length, 0,
				g_encoder_lsf_middle_gains_at_16k, g_encoder_lsf_middle_offsets_at_16k);
			if (result != k_wmav_ok)
				return result;
			for (i = 0; i < g_lsf_16_middle_stages; i++)
				widths[n++] = g_lsf_16_middle_widths[i];
			result = vector_quantize_stages(residual[last_frame] + g_lsf_16_high_start, weights[last_frame] + g_lsf_16_high_start,
					out[last_frame] + g_lsf_16_high_start, g_encoder_lsf_high_vectors_at_16k, g_lsf_16_high_stages, g_lsf_16_high_sizes,
					&indices[n], g_lsf_16_high_length, 0,
				g_encoder_lsf_high_gains_at_16k, g_encoder_lsf_high_offsets_at_16k);
			if (result != k_wmav_ok)
				return result;
			for (i = 0; i < g_lsf_16_high_stages; i++)
				widths[n++] = g_lsf_16_high_widths[i];
		}
		else if (samples_per_second == 22050)
		{
			result = vector_quantize_stages(residual[last_frame], weights[last_frame], out[last_frame], g_encoder_lsf_low_vectors_at_22k,
					g_lsf_16_low_stages, g_lsf_16_low_sizes, indices, g_lsf_16_low_length, 0,
				g_encoder_lsf_low_gains_at_22k, g_encoder_lsf_low_offsets_at_22k);
			if (result != k_wmav_ok)
				return result;
			for (i = 0; i < g_lsf_16_low_stages; i++)
				widths[n++] = g_lsf_16_low_widths[i];
			result = vector_quantize_stages(residual[last_frame] + g_lsf_16_middle_start, weights[last_frame] + g_lsf_16_middle_start,
					out[last_frame] + g_lsf_16_middle_start, g_encoder_lsf_middle_vectors_at_22k, g_lsf_16_middle_stages, g_lsf_16_middle_sizes,
					&indices[n], g_lsf_16_middle_length, 0,
				g_encoder_lsf_middle_gains_at_22k, g_encoder_lsf_middle_offsets_at_22k);
			if (result != k_wmav_ok)
				return result;
			for (i = 0; i < g_lsf_16_middle_stages; i++)
				widths[n++] = g_lsf_16_middle_widths[i];
			result = vector_quantize_stages(residual[last_frame] + g_lsf_16_high_start, weights[last_frame] + g_lsf_16_high_start,
					out[last_frame] + g_lsf_16_high_start, g_encoder_lsf_high_vectors_at_22k, g_lsf_16_high_stages, g_lsf_16_high_sizes,
					&indices[n], g_lsf_16_high_length, 0,
				g_encoder_lsf_high_gains_at_22k, g_encoder_lsf_high_offsets_at_22k);
			if (result != k_wmav_ok)
				return result;
			for (i = 0; i < g_lsf_16_high_stages; i++)
				widths[n++] = g_lsf_16_high_widths[i];
		}
		else
			return k_wmav_fail;
	}
	else
		return k_wmav_fail;
	if (frames == 3)
	{
		switch (samples_per_second)
		{
		case 8000:
			table = g_mixtures_8k;
			scale = g_mixture_scale_8k;
			bias = g_mixture_offset_8k;
			break;
		case 11025:
			table = g_mixtures_11k;
			scale = g_mixture_scale_11k;
			bias = g_mixture_offset_11k;
			break;
		case 16000:
			table = g_mixtures_16k;
			scale = g_mixture_scale_16k;
			bias = g_mixture_offset_16k;
			break;
		case 22050:
			table = g_mixtures_22k;
			scale = g_mixture_scale_22k;
			bias = g_mixture_offset_22k;
			break;
		}
		for (l = 0; l < order; l++)
			last[l] = previous[l] - g_lsf_means[rate_index][l];
		least = 1e30f;
		index = 0;
		for (i = 0; i < g_lsf_mixture_count; i++)
		{
			error = 0.0f;
			for (j = 0; j < order; j++)
			{
				weight = table[i * order * 2 + j] * scale + bias;
				a[j] = (1.0f - weight) * out[2][j] + weight * last[j];
				weight = table[(i * 2 + 1) * order + j] * scale + bias;
				b[j] = (1.0f - weight) * out[2][j] + weight * last[j];
				difference_a = (float)(residual[0][j] - a[j]);
				difference_b = (float)(residual[1][j] - b[j]);
				error = (error + (difference_a * difference_a) * weights[0][j]) + (difference_b * difference_b) * weights[1][j];
			}
			if (error < least)
			{
				least = error;
				index = i;
				for (j = 0; j < order; j++)
				{
					best_a[j] = a[j];
					best_b[j] = b[j];
				}
			}
		}
		indices[n] = (word)index;
		widths[n] = g_lsf_mixture_width;
		n++;
		for (i = 0; i < order; i++)
		{
			pair[i * 2] = (residual[0][i] - best_a[i]) * -1.0f;
			pair[i * 2 + 1] = (residual[1][i] - best_b[i]) * -1.0f;
			pair_weights[i * 2] = weights[0][i];
			pair_weights[i * 2 + 1] = weights[1][i];
		}
		if (order == 10)
		{
		if (samples_per_second == 8000)
		{
			result = vector_quantize_stages(pair, pair_weights, pair, g_encoder_pair_vectors_at_8k, g_pair_10_stages, g_pair_10_sizes, &indices[n], 20, 0,
				g_encoder_pair_gains_at_8k, g_encoder_pair_offsets_at_8k);
			if (result != k_wmav_ok)
				return result;
			for (i = 0; i < g_pair_10_stages; i++)
				widths[n++] = g_pair_10_widths[i];
		}
		else if (samples_per_second == 11025)
		{
			result = vector_quantize_stages(pair, pair_weights, pair, g_encoder_pair_vectors_at_11k, g_pair_10_stages, g_pair_10_sizes, &indices[n], 20, 0,
				g_encoder_pair_gains_at_11k, g_encoder_pair_offsets_at_11k);
			if (result != k_wmav_ok)
				return result;
			for (i = 0; i < g_pair_10_stages; i++)
				widths[n++] = g_pair_10_widths[i];
		}
		else
			return k_wmav_fail;
		}
		else if (order == 16)
		{
		if (samples_per_second == 16000)
		{
			result = vector_quantize_stages(pair, pair_weights, pair, g_encoder_pair_low_vectors_at_16k, g_pair_16_low_stages,
					g_pair_16_low_sizes, &indices[n], g_pair_16_low_length, 0,
				g_encoder_pair_low_gains_at_16k, g_encoder_pair_low_offsets_at_16k);
			if (result != k_wmav_ok)
				return result;
			for (i = 0; i < g_pair_16_low_stages; i++)
				widths[n++] = g_pair_16_low_widths[i];
			result = vector_quantize_stages(pair + g_pair_16_middle_start, pair_weights + g_pair_16_middle_start, pair + g_pair_16_middle_start,
					g_encoder_pair_middle_vectors_at_16k, g_pair_16_middle_stages, g_pair_16_middle_sizes, &indices[n], g_pair_16_middle_length, 0,
				g_encoder_pair_middle_gains_at_16k, g_encoder_pair_middle_offsets_at_16k);
			if (result != k_wmav_ok)
				return result;
			for (i = 0; i < g_pair_16_middle_stages; i++)
				widths[n++] = g_pair_16_middle_widths[i];
			result = vector_quantize_stages(pair + g_pair_16_high_start, pair_weights + g_pair_16_high_start, pair + g_pair_16_high_start,
					g_encoder_pair_high_vectors_at_16k, g_pair_16_high_stages, g_pair_16_high_sizes, &indices[n], g_pair_16_high_length, 0,
				g_encoder_pair_high_gains_at_16k, g_encoder_pair_high_offsets_at_16k);
			if (result != k_wmav_ok)
				return result;
			for (i = 0; i < g_pair_16_high_stages; i++)
				widths[n++] = g_pair_16_high_widths[i];
		}
		else if (samples_per_second == 22050)
		{
			result = vector_quantize_stages(pair, pair_weights, pair, g_encoder_pair_low_vectors_at_22k, g_pair_16_low_stages,
					g_pair_16_low_sizes, &indices[n], g_pair_16_low_length, 0,
				g_encoder_pair_low_gains_at_22k, g_encoder_pair_low_offsets_at_22k);
			if (result != k_wmav_ok)
				return result;
			for (i = 0; i < g_pair_16_low_stages; i++)
				widths[n++] = g_pair_16_low_widths[i];
			result = vector_quantize_stages(pair + g_pair_16_middle_start, pair_weights + g_pair_16_middle_start, pair + g_pair_16_middle_start,
					g_encoder_pair_middle_vectors_at_22k, g_pair_16_middle_stages, g_pair_16_middle_sizes, &indices[n], g_pair_16_middle_length, 0,
				g_encoder_pair_middle_gains_at_22k, g_encoder_pair_middle_offsets_at_22k);
			if (result != k_wmav_ok)
				return result;
			for (i = 0; i < g_pair_16_middle_stages; i++)
				widths[n++] = g_pair_16_middle_widths[i];
			result = vector_quantize_stages(pair + g_pair_16_high_start, pair_weights + g_pair_16_high_start, pair + g_pair_16_high_start,
					g_encoder_pair_high_vectors_at_22k, g_pair_16_high_stages, g_pair_16_high_sizes, &indices[n], g_pair_16_high_length, 0,
				g_encoder_pair_high_gains_at_22k, g_encoder_pair_high_offsets_at_22k);
			if (result != k_wmav_ok)
				return result;
			for (i = 0; i < g_pair_16_high_stages; i++)
				widths[n++] = g_pair_16_high_widths[i];
		}
		else
			return k_wmav_fail;
		}
		else
			return k_wmav_fail;
		for (k = 0; k < order; k++)
		{
			out[0][k] = g_lsf_means[rate_index][k] - pair[k * 2] + best_a[k];
			out[1][k] = g_lsf_means[rate_index][k] - pair[k * 2 + 1] + best_b[k];
		}
	}
	for (m = 0; m < order; m++)
		out[last_frame][m] += g_lsf_means[rate_index][m];
	for (i = 0; i < frames; i++)
	{
		lsf_stabilize(out[i], samples_per_second, order);
		lsf_to_lpc(out[i], filters[i], order);
	}
	if (frames == 3)
		for (i = 0; i < order; i++)
			previous[i] = out[2][i];
	return k_wmav_ok;
}
