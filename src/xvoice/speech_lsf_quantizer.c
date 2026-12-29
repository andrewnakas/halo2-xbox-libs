// Codes the line spectral frequencies of a superframe: begin with lsf_quantize, at the end. Frequencies are fractions of the
// sample rate, 0 to 0.5.
// A vector of them is coded in stages: it is the sum of one entry from each stage's table, and each stage codes what the ones
// before it miss. A path is the choice of an entry in each stage so far; the best eight paths go on from stage to stage.
// Errors weigh more where they would be heard.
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
#include "wmav_functions.h"

double pow(double, double);

#define k_paths 8                                         // that are kept from stage to stage
#define k_most_stages 4
#define k_most_length 32                                  // of a vector: a pair of 16
#define k_huge_distance 1e30f
#define k_most_numbers 10                                 // room for indices in a superframe

extern const float g_sine[0x401];      // sine, a period in 1024 steps
extern const float g_lsf_means[4][16];      // mean line spectral frequencies, a row for each sample rate from 8000 to 22050 Hz

// The mixtures of the superframe before with this one: its shares in the first and in the second frame, with their scale and offset
extern const float g_mixture_scale_22k, g_mixture_offset_22k, g_mixture_scale_16k, g_mixture_offset_16k, g_mixture_scale_11k,
	g_mixture_offset_11k, g_mixture_scale_8k, g_mixture_offset_8k;
extern const word g_mixtures_22k[], g_mixtures_16k[], g_mixtures_11k[], g_mixtures_8k[];
extern const word g_lsf_mixture_width;              // bits of an index into these
extern const int g_lsf_mixture_count;               // entries
extern const int g_pair_16_middle_start, g_pair_16_high_start;  // where the parts of the vectors start
extern const int g_pair_16_low_length, g_pair_16_middle_length, g_pair_16_high_length;
extern const int g_lsf_16_middle_start, g_lsf_16_high_start;
extern const int g_lsf_16_low_length, g_lsf_16_middle_length, g_lsf_16_high_length;     // how long they are

// The code books: for each one the width of the indices, the count of stages, and the entries of each stage. low, middle and high are the
// parts of 16 coefficients, `pair` is what the mixture misses in the first two frames. The linker folded constants with equal contents, so
// some names stand for one address, and the compiler must not know that.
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

// Tells how much an error in each line spectral frequency would be heard: the gain of the synthesis filter there, 1 / |A|^2,
// to the power of 0.3, or 4000 where A is almost 0. The two highest frequencies count less.
// @retail 0x34fc71
void lsf_weights(const float *lsf, const float *lpc, float *weights, word order)
{
	int i, table_index;
	float scale = 512.0f;       // steps of the table for half a period: the loop counts a frequency in half periods

	// |A|^2 of the prediction filter A at each frequency; sine and cosine are interpolated from the table, which has 1024 steps for a period:
	// 0x400 bytes, a quarter, after the sine is the cosine. In the second half of the period (0x200) both have the other sign
	__asm
	{
			movsx ebx, order
			mov i, ebx
			mov edi, weights
			mov edx, lsf
		next_weight:            // a frequency; the two sums of its terms, real and imaginary part, stay on the stack of floats
			fld dword ptr [edx]
			fadd st, st(0)
			add edx, 4
			fld1
			fldz
			movsx ecx, order
			mov esi, lpc
			lea ebx, [g_sine]
			fld st(2)
		next_term:              // a coefficient of the filter times cosine and sine of its angle
			fld st(0)
			fmul scale
			fist table_index
			fisub table_index
			fld1
			fsub st, st(1)
			mov eax, table_index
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
			fmul st, st(0)      // the squares of both parts together are |A|^2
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
	// the gain from it, and its power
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

// A loop of vector_quantize_stages, which computes the distance with the processor's stack of floats, from the last coefficient to the first. The
// jump into it goes to `next`.
#define ADD_TERMS_X87(add, next) \
	__asm add: \
	__asm faddp st(1), st \
	__asm next: \
	__asm fld dword ptr [edx + ecx*4 - 4] \
	__asm fadd st, st(2) \
	__asm fld dword ptr [ebx + ecx*4 - 4] \
	__asm fmul st, st(4) \
	__asm faddp st(1), st \
	__asm fsub dword ptr [edi + ecx*4 - 4] \
	__asm fmul st, st(0) \
	__asm fmul dword ptr [esi + ecx*4 - 4] \
	__asm dec ecx \
	__asm jne add \
	__asm faddp st(1), st \
	__asm fstp distance \
	__asm fstp st(0) \
	__asm fstp st(0)

// Codes a vector in stages and keeps the best eight paths from stage to stage. In each stage every path so far is tried with every entry: a first
// block of assembly computes the distance from the target, a second one puts it into the sorted list of the best eight; then the sums of these
// paths are made for the next stage. `out` receives the vector of the best path and `indices` its entries, one for each stage. If `all` is 1,
// which no caller asks for, they receive the vectors and the entries of all eight, one path after the other. Each stage has a gain
// and an offset for its entries. `order` is the length of the vectors, at most 32, `stages` at most 4. Always returns k_wmav_ok.
// @retail 0x34fdb6
HRESULT vector_quantize_stages(const float *target, const float *weights, float *out, const float *codebook, int stages, const int *sizes, word *indices,
	int order, int all, const float *gains, const float *offsets)
{
	int sse = cpu_has_sse();
	int paths[k_paths][k_most_stages];
	int old_paths[k_paths][k_most_stages];
	float sums[k_paths][k_most_length];
	float best_distances[k_paths];
	float distance;
	const float *vectors, *gain, *stage_offset;
	const float *entry;
	float *sum;
	int path_count;
	int stage, path, entry_index, j, m, result_count;

	for (path = 0; path < k_paths; path++)
	{
		for (j = 0; j < k_most_stages; j++)
		{
			paths[path][j] = 0;
			old_paths[path][j] = 0;
		}
	}
	for (path = 0; path < k_paths; path++)
		for (m = 0; m < k_most_length; m++)
			sums[path][m] = 0.0f;
	vectors = codebook;
	gain = gains;
	path_count = 1;
	stage_offset = offsets;
	// 1. Stage by stage: each path so far with each entry of the stage
	for (stage = 0; stage < stages; stage++)
	{
		for (path = 0; path < k_paths; path++)
			best_distances[path] = k_huge_distance;
		if (stage > 0)
			vectors += sizes[stage - 1] * order;
		for (path = 0; path < path_count; path++)
		{
			entry = vectors;
			sum = sums[path];
			for (entry_index = 0; entry_index < sizes[stage]; entry_index++)
			{
				// The distance: the sum of weight * (sum so far + offset + gain * entry - target)^2. SSE takes four coefficients at a time: all of
				// them if the order is a multiple of 4; for order 5, 6 and 10 the first 1 or 2 go through the processor's stack of floats. Other
				// orders use only that, and so does a processor without SSE
				__asm
				{
					mov eax, sse
					cmp eax, 0
					je no_sse
					mov edi, entry
					mov ecx, order
					cmp ecx, 5          // five: one with the stack of floats, four with SSE
					jne not_five
					mov esi, gain
					movss xmm0, [esi]
					fld dword ptr [esi]
					shufps xmm0, xmm0, 0
					mov esi, stage_offset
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
					cmp ecx, 6          // six: two and four
					jne not_six
					mov esi, gain
					movss xmm0, [esi]
					fld dword ptr [esi]
					shufps xmm0, xmm0, 0
					mov esi, stage_offset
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
					cmp ecx, 0xa        // ten: two and twice four
					jne not_ten
					mov esi, gain
					movss xmm0, [esi]
					fld dword ptr [esi]
					shufps xmm0, xmm0, 0
					mov esi, stage_offset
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
				not_ten:                // a multiple of four: all with SSE
					mov eax, ecx
					shr eax, 2
					shl eax, 2
					cmp eax, ecx
					jne any_order
					mov esi, gain
					movss xmm0, [esi]
					shufps xmm0, xmm0, 0
					mov esi, stage_offset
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
				any_order:              // one after the other, from the last to the first
					mov esi, gain
					fld dword ptr [esi]
					mov esi, stage_offset
					fld dword ptr [esi]
					fldz
					mov esi, weights
					mov edi, target
					mov ebx, entry
					mov edx, sum
					jmp next_term
					ADD_TERMS_X87(add_term, next_term)
					jmp measured
				no_sse:                 // the same loop once more
					xor eax, eax
					mov esi, gain
					fld dword ptr [esi]
					mov esi, stage_offset
					fld dword ptr [esi]
					fldz
					mov ecx, order
					mov esi, weights
					mov edi, target
					mov ebx, entry
					mov edx, sum
					jmp next_term_x87
					ADD_TERMS_X87(add_term_x87, next_term_x87)
				measured:
				}
				entry += order;
				// Puts the distance into the sorted list of the best eight, with the path that leads to it: worse ones move down by one place. The
				// first three stages copy only the entries that a path has by then. A path is a row of `paths`, 0x10 bytes: ebx + 0x60 is the last
				// but one, ebx + 0x70 the last, and ebx goes back by a row with each place
				__asm
				{
					fld distance
					mov ecx, 7
					lea esi, best_distances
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
				found_place:            // ecx, the place, becomes how many places of the list are from here to its end
					neg ecx
					add ecx, 8
					mov eax, stage
					cmp eax, 0
					je first_stage
					cmp eax, 1
					je second_stage
					cmp eax, 2
					je third_stage
					lea edi, best_distances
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
					mov eax, path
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
					mov eax, entry_index
					mov [ebx + 0x70], eax
					jmp inserted
				first_stage:            // a path has one entry
					lea edi, best_distances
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
					mov eax, entry_index
					mov [ebx + 0x70], eax
					jmp inserted
				second_stage:           // two entries: the first one from the old path
					lea edi, best_distances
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
					mov eax, path
					mov edx, 4
					mul edx
					mov edx, eax
					lea esi, old_paths
					mov eax, [esi + edx*4]
					mov [ebx + 0x70], eax
					mov eax, entry_index
					mov [ebx + 0x74], eax
					jmp inserted
				third_stage:            // three entries
					lea edi, best_distances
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
					mov eax, path
					mov edx, 4
					mul edx
					mov edx, eax
					lea esi, old_paths
					mov eax, [esi + edx*4]
					mov [ebx + 0x70], eax
					mov eax, [esi + edx*4 + 4]
					mov [ebx + 0x74], eax
					mov eax, entry_index
					mov [ebx + 0x78], eax
					jmp inserted
				too_far:
					fstp st(0)
				inserted:
				}
			}
		}
		// 2. The new paths and the sums of their entries
		path_count = path_count * sizes[stage] < k_paths ? path_count * sizes[stage] : k_paths;
		for (path = 0; path < path_count; path++)
		{
			for (m = 0; m < k_most_length; m++)
				sums[path][m] = 0.0f;
			entry = codebook;
			for (j = 0; j <= stage; j++)
			{
				if (j > 0)
					entry += sizes[j - 1] * order;
				old_paths[path][j] = paths[path][j];
				for (m = 0; m < order; m++)
					sums[path][m] = gains[j] * entry[old_paths[path][j] * order + m] + sums[path][m] + offsets[j];
			}
		}
		gain++;
		stage_offset++;
	}
	// 3. The result
	result_count = all == 1 ? k_paths : 1;
	for (path = 0; path < result_count; path++)
	{
		for (j = 0; j < stages; j++)
			indices[path * stages + j] = (word)old_paths[path][j];
		for (m = 0; m < order; m++)
			out[path * order + m] = sums[path][m];
	}
	return k_wmav_ok;
}

// One vector for lsf_quantize: finds its entries in the code book `book` (g_lsf_10 stands for g_lsf_10_stages, g_lsf_10_sizes, g_lsf_10_widths)
// with the vectors, gains and offsets that `tables` has for a sample rate, and appends the indices and their widths for the packet.
#define CODE_VECTOR(from, weights, to, length, book, tables, rate, first_index) \
	result = vector_quantize_stages(from, weights, to, tables##_vectors_at_##rate, book##_stages, book##_sizes, first_index, length, 0, \
		tables##_gains_at_##rate, tables##_offsets_at_##rate); \
	if (result != k_wmav_ok) \
		return result; \
	for (i = 0; i < book##_stages; i++) \
		widths[index_count++] = book##_widths[i];

// The same for a vector of order 16, whose low, middle and high frequencies have a code book each.
#define CODE_THREE_PARTS(from, weights, to, book, tables, rate, first_index) \
	CODE_VECTOR(from, weights, to, book##_low_length, book##_low, tables##_low, rate, first_index) \
	CODE_VECTOR(from + book##_middle_start, weights + book##_middle_start, to + book##_middle_start, book##_middle_length, book##_middle, \
		tables##_middle, rate, &indices[index_count]) \
	CODE_VECTOR(from + book##_high_start, weights + book##_high_start, to + book##_high_start, book##_high_length, book##_high, \
		tables##_high, rate, &indices[index_count])

// Codes the line spectral frequencies of three frames, or of a single one. The last frame is coded by itself, the first two
// as a mixture of it and of the last frame of the superframe before (`previous`, as the decoder has it) and what the mixture misses. `lpcs` are
// the prediction filters, from which the weights come. `out` receives the frequencies as the decoder will have them and `filters` their
// prediction filters; `indices` and `widths`, ten each, receive the numbers for the packet and their bits. After three frames
// `previous` becomes the last one of them; a single frame leaves it as it is.
// Returns k_wmav_fail for another count, order or sample rate, and for a rate that does not go with the order.
// @retail 0x350490
HRESULT lsf_quantize(short samples_per_second, short order, word *widths, word *indices, short frames, float **lsfs, float **out,
	float **lpcs, float **filters, float *previous)
{
	float differences[k_most_superframe_frames][k_most_order];
	float weights[k_most_superframe_frames][k_most_order];
	float pair_weights[2 * k_most_order];
	float previous_difference[k_most_order];
	float correction[2 * k_most_order];
	float best_first[k_most_order], best_second[k_most_order], first_mixture[k_most_order], second_mixture[k_most_order];
	HRESULT result;
	int index_count = 0;
	int rate_index, i, j, k, m, n, best_mixture, last_frame;
	float scale, offset, error, least_error, share, first_difference, second_difference;
	const word *mixtures;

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
	// 1. The distances of all frequencies from their mean, and their weights
	for (i = 0; i < k_most_numbers; i++)
	{
		widths[i] = 0;
		indices[i] = 0;
	}
	for (k = 0; k < frames; k++)
	{
		for (j = 0; j < order; j++)
			differences[k][j] = lsfs[k][j] - g_lsf_means[rate_index][j];
		lsf_weights(lsfs[k], lpcs[k], weights[k], order);
	}
	last_frame = frames - 1;
	// 2. The last frame: ten frequencies at once, or sixteen in three parts
	if (order == 10)
	{
		if (samples_per_second == 8000)
		{
			CODE_VECTOR(differences[last_frame], weights[last_frame], out[last_frame], 10, g_lsf_10, g_encoder_lsf, 8k, indices)
		}
		else if (samples_per_second == 11025)
		{
			CODE_VECTOR(differences[last_frame], weights[last_frame], out[last_frame], 10, g_lsf_10, g_encoder_lsf, 11k, indices)
		}
		else
			return k_wmav_fail;
	}
	else if (order == 16)
	{
		if (samples_per_second == 16000)
		{
			CODE_THREE_PARTS(differences[last_frame], weights[last_frame], out[last_frame], g_lsf_16, g_encoder_lsf, 16k, indices)
		}
		else if (samples_per_second == 22050)
		{
			CODE_THREE_PARTS(differences[last_frame], weights[last_frame], out[last_frame], g_lsf_16, g_encoder_lsf, 22k, indices)
		}
		else
			return k_wmav_fail;
	}
	else
		return k_wmav_fail;
	// 3. The first two frames as a mixture of the last one and of the superframe before: the pair of shares that fits best. Each frequency
	// has a share of its own.
	if (frames == 3)
	{
		switch (samples_per_second)
		{
		case 8000:
			mixtures = g_mixtures_8k;
			scale = g_mixture_scale_8k;
			offset = g_mixture_offset_8k;
			break;
		case 11025:
			mixtures = g_mixtures_11k;
			scale = g_mixture_scale_11k;
			offset = g_mixture_offset_11k;
			break;
		case 16000:
			mixtures = g_mixtures_16k;
			scale = g_mixture_scale_16k;
			offset = g_mixture_offset_16k;
			break;
		case 22050:
			mixtures = g_mixtures_22k;
			scale = g_mixture_scale_22k;
			offset = g_mixture_offset_22k;
			break;
		}
		for (k = 0; k < order; k++)
			previous_difference[k] = previous[k] - g_lsf_means[rate_index][k];
		least_error = k_huge_distance;
		best_mixture = 0;
		for (i = 0; i < g_lsf_mixture_count; i++)
		{
			error = 0.0f;
			for (j = 0; j < order; j++)
			{
				share = mixtures[i * order * 2 + j] * scale + offset;
				first_mixture[j] = (1.0f - share) * out[2][j] + share * previous_difference[j];
				share = mixtures[(i * 2 + 1) * order + j] * scale + offset;
				second_mixture[j] = (1.0f - share) * out[2][j] + share * previous_difference[j];
				first_difference = (float)(differences[0][j] - first_mixture[j]);
				second_difference = (float)(differences[1][j] - second_mixture[j]);
				error += (first_difference * first_difference) * weights[0][j];
				error += (second_difference * second_difference) * weights[1][j];
			}
			if (error < least_error)
			{
				least_error = error;
				best_mixture = i;
				for (j = 0; j < order; j++)
				{
					best_first[j] = first_mixture[j];
					best_second[j] = second_mixture[j];
				}
			}
		}
		// 4. What must be subtracted from the mixture, a pair for each frequency, one value for each frame; coded like the last frame
		indices[index_count] = (word)best_mixture;
		widths[index_count] = g_lsf_mixture_width;
		index_count++;
		for (i = 0; i < order; i++)
		{
			correction[i * 2] = (differences[0][i] - best_first[i]) * -1.0f;
			correction[i * 2 + 1] = (differences[1][i] - best_second[i]) * -1.0f;
			pair_weights[i * 2] = weights[0][i];
			pair_weights[i * 2 + 1] = weights[1][i];
		}
		if (order == 10)
		{
			if (samples_per_second == 8000)
			{
				CODE_VECTOR(correction, pair_weights, correction, 20, g_pair_10, g_encoder_pair, 8k, &indices[index_count])
			}
			else if (samples_per_second == 11025)
			{
				CODE_VECTOR(correction, pair_weights, correction, 20, g_pair_10, g_encoder_pair, 11k, &indices[index_count])
			}
			else
				return k_wmav_fail;
		}
		else if (order == 16)
		{
			if (samples_per_second == 16000)
			{
				CODE_THREE_PARTS(correction, pair_weights, correction, g_pair_16, g_encoder_pair, 16k, &indices[index_count])
			}
			else if (samples_per_second == 22050)
			{
				CODE_THREE_PARTS(correction, pair_weights, correction, g_pair_16, g_encoder_pair, 22k, &indices[index_count])
			}
			else
				return k_wmav_fail;
		}
		else
			return k_wmav_fail;
		// 5. The first two frames as the decoder will have them
		for (n = 0; n < order; n++)
		{
			out[0][n] = g_lsf_means[rate_index][n] - correction[n * 2] + best_first[n];
			out[1][n] = g_lsf_means[rate_index][n] - correction[n * 2 + 1] + best_second[n];
		}
	}
	// 6. The mean comes back to the last frame, all frames get their filters, and the last one of three is kept for the next superframe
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
