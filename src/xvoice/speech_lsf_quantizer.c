// Codes the line spectral frequencies of a superframe: begin with lsf_quantize, at the end. Frequencies are fractions of the
// sample rate, 0 to 0.5.
// Not they themselves are coded but what a guess misses: the mean for the last frame, a mixture of the frames around them for the two
// before. Each stage codes what the ones before it miss. It scales a table entry and adds an offset before adding it to the sum.
// A path is the choice of an entry in each stage so far. Up to eight of the best paths go on to the next stage.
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

	// |A|^2 of the prediction filter A at each frequency, a fraction of the sample rate. In C:
	//
	//	for (i = 0; i < order; i++)
	//	{
	//		real = 1;
	//		imaginary = 0;
	//		for (k = 1; k <= order; k++)
	//		{
	//			real += lpc[k - 1] * cos(2 * pi * lsf[i] * k);
	//			imaginary -= lpc[k - 1] * sin(2 * pi * lsf[i] * k);
	//		}
	//		weights[i] = real * real + imaginary * imaginary;
	//	}
	//
	// Sine and cosine are interpolated from the table, which has 1024 steps for a period: 0x400 bytes, a quarter, after the sine is the cosine.
	// In the second half of the period (0x200) both have the other sign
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

// ---- pieces of the first block of assembly in vector_quantize_stages, the distance
//
// The term of coefficient n is weights[n] * (sum[n] + stage_offset + gain * entry[n] - target[n])^2, and the distance is the sum of all terms. edx:
// the sum so far, edi: the entry, ebx: the target, esi: the weights. xmm0 has the gain four times, xmm1 the offset. The processor's stack of floats
// has the total of its terms on top, below it the offset, then the gain.

// Loads gain and offset into both, starts the total on the stack at 0 and loads the three addresses other than `entry`.
#define START_BOTH \
	__asm mov esi, gain \
	__asm movss xmm0, [esi] \
	__asm fld dword ptr [esi] \
	__asm shufps xmm0, xmm0, 0 \
	__asm mov esi, stage_offset \
	__asm movss xmm1, [esi] \
	__asm fld dword ptr [esi] \
	__asm shufps xmm1, xmm1, 0 \
	__asm fldz \
	__asm mov esi, weights \
	__asm mov ebx, target \
	__asm mov edx, sum

// Five terms at once, their instructions interleaved: that of coefficient `one` goes to the total on the stack of floats, those of the four
// coefficients from `four` on into the register `terms`. `a` and `b` are registers for what is in between.
#define ONE_TERM_AND_FOUR(one, four, terms, a, b) \
	__asm fld dword ptr [edx + one * 4]                /* sum + offset */ \
	__asm fadd st, st(2) \
	__asm movups terms, xmmword ptr [edx + four * 4] \
	__asm addps terms, xmm1 \
	__asm fld dword ptr [edi + one * 4]                /* + gain * entry */ \
	__asm fmul st, st(4) \
	__asm movups a, xmmword ptr [edi + four * 4] \
	__asm mulps a, xmm0 \
	__asm faddp st(1), st \
	__asm addps terms, a \
	__asm fsub dword ptr [ebx + one * 4]               /* - target, squared */ \
	__asm fmul st, st(0) \
	__asm movups a, xmmword ptr [ebx + four * 4] \
	__asm subps terms, a \
	__asm mulps terms, terms \
	__asm fmul dword ptr [esi + one * 4]               /* * weight */ \
	__asm movups b, xmmword ptr [esi + four * 4] \
	__asm mulps terms, b \
	__asm faddp st(1), st

// Adds the four floats of an SSE register into its lowest one. The gain in xmm0 is lost.
#define ADD_TOGETHER(four) \
	__asm movaps xmm0, four \
	__asm shufps xmm0, xmm0, 0xe \
	__asm addps four, xmm0 \
	__asm movaps xmm0, four \
	__asm shufps xmm0, xmm0, 1 \
	__asm addps four, xmm0

// The term of coefficient `one` on the stack of floats, and ADD_TOGETHER(four), interleaved.
#define ONE_TERM_AND_ADD_TOGETHER(one, four) \
	__asm fld dword ptr [edx + one * 4] \
	__asm fadd st, st(2) \
	__asm movaps xmm0, four \
	__asm fld dword ptr [edi + one * 4] \
	__asm fmul st, st(4) \
	__asm shufps xmm0, xmm0, 0xe \
	__asm faddp st(1), st \
	__asm addps four, xmm0 \
	__asm fsub dword ptr [ebx + one * 4] \
	__asm movaps xmm0, four \
	__asm fmul st, st(0) \
	__asm shufps xmm0, xmm0, 1 \
	__asm fmul dword ptr [esi + one * 4] \
	__asm addps four, xmm0 \
	__asm faddp st(1), st

// The distance: what SSE has added up, in xmm2, plus the total on the stack of floats, which is empty afterward.
#define DISTANCE_FROM_BOTH \
	__asm movss distance, xmm2 \
	__asm fadd distance \
	__asm fstp distance \
	__asm fstp st(0) \
	__asm fstp st(0)

// The whole distance with the stack of floats alone, one term after the other from the last coefficient, ecx - 1, to the first. Here edi has the
// target and ebx the entry. The jump into the loop goes to `next`, because there is no term to add yet.
#define DISTANCE_WITHOUT_SSE(add, next) \
	__asm jmp next \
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

// ---- pieces of the second block, the sorted list
//
// edi and ebx begin at the last place of the list and go up by a place with each one that moves down: edi for best_distances, of which edi + 0x1c is the
// place itself and edi + 0x18 the one above, ebx for `paths`, where a place is a row of 0x10 bytes, ebx + 0x70 the row itself and ebx + 0x60
// the one above. `n` is the stage whose entry is meant. esi and edx lead to the old path that the new one goes on from.
#define LAST_PLACE \
	__asm lea edi, best_distances \
	__asm lea ebx, paths
#define DISTANCE_MOVES_DOWN \
	__asm fld dword ptr [edi + 0x18] \
	__asm fstp dword ptr [edi + 0x1c] \
	__asm sub edi, 4
#define ENTRY_MOVES_DOWN(n) \
	__asm mov eax, [ebx + 0x60 + n * 4] \
	__asm mov [ebx + 0x70 + n * 4], eax
#define FIND_OLD_PATH \
	__asm mov eax, path \
	__asm mov edx, 4 \
	__asm mul edx \
	__asm mov edx, eax \
	__asm lea esi, old_paths
#define ENTRY_FROM_OLD_PATH(n) \
	__asm mov eax, [esi + edx*4 + n * 4] \
	__asm mov [ebx + 0x70 + n * 4], eax
#define NEW_ENTRY(n) \
	__asm mov eax, entry_index \
	__asm mov [ebx + 0x70 + n * 4], eax

// Moves the ecx - 1 last places down by one and puts the distance into the place that is free then. `entries_move_down` is an ENTRY_MOVES_DOWN for
// each stage so far, `move_down` and `place_free` must be other names for each use.
#define MAKE_ROOM(move_down, place_free, entries_move_down) \
	LAST_PLACE \
	__asm dec ecx \
	__asm je place_free \
	__asm move_down: \
	DISTANCE_MOVES_DOWN \
	entries_move_down \
	__asm sub ebx, 0x10 \
	__asm dec ecx \
	__asm jne move_down \
	__asm place_free: \
	__asm fstp dword ptr [edi + 0x1c]

// ----

// Codes a vector in stages and keeps the best eight paths from stage to stage. In each stage every path so far is tried with every entry: a first
// block of assembly computes the distance from the target, a second one puts it into the sorted list of the best eight; then the sums of these
// paths are made for the next stage. `out` receives the vector of the best path and `indices` its entries, one for each stage. If `all` is 1,
// which no caller asks for, they receive the vectors and the entries of all eight, one path after the other. Each stage has a gain
// and an offset for its entries. `order` is the length of the vectors, at most 32, `stages` at most 4. Always returns k_wmav_ok.
// @retail 0x34fdb6
HRESULT vector_quantize_stages(const float *target, const float *weights, float *out, const float *codebook, int stages, const int *sizes, short *indices,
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
	int stage, path, entry_index, j, n, result_count;

	for (path = 0; path < k_paths; path++)
	{
		for (j = 0; j < k_most_stages; j++)
		{
			paths[path][j] = 0;
			old_paths[path][j] = 0;
		}
	}
	for (path = 0; path < k_paths; path++)
		for (n = 0; n < k_most_length; n++)
			sums[path][n] = 0.0f;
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
				// The distance. SSE takes four coefficients at a time: all of them if the order is a multiple of 4; for order 5, 6 and 10 the first one
				// or two go through the processor's stack of floats. Other orders use only that, and so does a processor without SSE.
				__asm
				{
					mov eax, sse
					cmp eax, 0
					je no_sse
					mov edi, entry
					mov ecx, order
					cmp ecx, 5
					jne not_five
					START_BOTH
					ONE_TERM_AND_FOUR(0, 1, xmm2, xmm3, xmm4)       // coefficient 0, and 1 to 4
					ADD_TOGETHER(xmm2)
					DISTANCE_FROM_BOTH
					jmp measured
				not_five:
					cmp ecx, 6
					jne not_six
					START_BOTH
					ONE_TERM_AND_FOUR(0, 2, xmm2, xmm3, xmm4)       // coefficient 0, and 2 to 5
					ONE_TERM_AND_ADD_TOGETHER(1, xmm2)              // coefficient 1
					DISTANCE_FROM_BOTH
					jmp measured
				not_six:
					cmp ecx, 0xa
					jne not_ten
					START_BOTH
					ONE_TERM_AND_FOUR(0, 2, xmm2, xmm3, xmm4)       // coefficient 0, and 2 to 5
					ONE_TERM_AND_FOUR(1, 6, xmm3, xmm4, xmm4)       // coefficient 1, and 6 to 9
					addps xmm2, xmm3
					ADD_TOGETHER(xmm2)
					DISTANCE_FROM_BOTH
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
					movups xmm2, xmmword ptr [edx]    // sum + offset
					addps xmm2, xmm1
					add edx, 0x10
					movups xmm3, xmmword ptr [edi]    // + gain * entry
					mulps xmm3, xmm0
					add edi, 0x10
					addps xmm2, xmm3
					movups xmm4, xmmword ptr [ebx]    // - target, squared
					subps xmm2, xmm4
					add ebx, 0x10
					mulps xmm2, xmm2
					movups xmm4, xmmword ptr [esi]    // * weight
					mulps xmm2, xmm4
					add esi, 0x10
					dec ecx
					addps xmm7, xmm2                  // the total
					jne next_four
					ADD_TOGETHER(xmm7)
					movss distance, xmm7
					jmp measured
				any_order:
					mov esi, gain
					fld dword ptr [esi]
					mov esi, stage_offset
					fld dword ptr [esi]
					fldz
					mov esi, weights
					mov edi, target
					mov ebx, entry
					mov edx, sum
					DISTANCE_WITHOUT_SSE(add_term, next_term)
					jmp measured
				no_sse:                 // the same once more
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
					DISTANCE_WITHOUT_SSE(add_term_x87, next_term_x87)
				measured:
				}
				entry += order;
				// Puts the distance into the sorted list of the best eight, with the path that leads to it:
				//     if (distance < best_distances[7])
				//     {
				//         for (place = 7; place > 0 && distance < best_distances[place - 1]; place--)
				//             the distance and the path of place - 1 move down to `place`
				//         best_distances[place] = distance;
				//         paths[place] = the entries of old_paths[path], then entry_index
				//     }
				// A path has an entry for each stage so far. The first three stages have code of their own, which moves and copies just these.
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
					LAST_PLACE          // the fourth stage: all four entries, moved and copied by loops
					dec ecx
					je place_free
				move_down:
					DISTANCE_MOVES_DOWN
					mov edx, 4
				move_index:             // from the last entry of a row to the first, so ebx goes back by a row
					mov eax, [ebx + 0x6c]
					mov [ebx + 0x7c], eax
					sub ebx, 4
					dec edx
					jne move_index
					dec ecx
					jne move_down
				place_free:
					fstp dword ptr [edi + 0x1c]
					FIND_OLD_PATH
					mov ecx, stage
					dec ecx
					jl store_last
				copy_index:
					ENTRY_FROM_OLD_PATH(0)
					add esi, 4
					add ebx, 4
					dec ecx
					jge copy_index
				store_last:
					NEW_ENTRY(0)
					jmp inserted
				first_stage:
					MAKE_ROOM(move_down_1, place_free_1, ENTRY_MOVES_DOWN(0))
					NEW_ENTRY(0)
					jmp inserted
				second_stage:
					MAKE_ROOM(move_down_2, place_free_2, ENTRY_MOVES_DOWN(0) ENTRY_MOVES_DOWN(1))
					FIND_OLD_PATH
					ENTRY_FROM_OLD_PATH(0)
					NEW_ENTRY(1)
					jmp inserted
				third_stage:
					MAKE_ROOM(move_down_3, place_free_3, ENTRY_MOVES_DOWN(0) ENTRY_MOVES_DOWN(1) ENTRY_MOVES_DOWN(2))
					FIND_OLD_PATH
					ENTRY_FROM_OLD_PATH(0)
					ENTRY_FROM_OLD_PATH(1)
					NEW_ENTRY(2)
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
			for (n = 0; n < k_most_length; n++)
				sums[path][n] = 0.0f;
			entry = codebook;
			for (j = 0; j <= stage; j++)
			{
				if (j > 0)
					entry += sizes[j - 1] * order;
				old_paths[path][j] = paths[path][j];
				for (n = 0; n < order; n++)
					sums[path][n] = gains[j] * entry[old_paths[path][j] * order + n] + sums[path][n] + offsets[j];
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
		for (n = 0; n < order; n++)
			out[path * order + n] = sums[path][n];
	}
	return k_wmav_ok;
}

// Codes one vector for lsf_quantize: finds its entries in the code book `book` (g_lsf_10 stands for g_lsf_10_stages, g_lsf_10_sizes, g_lsf_10_widths)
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

// The same with the code books that belong to the order and the sample rate: of `kind` lsf for the last frame, whose vector has a value for each
// frequency, or of `kind` pair for the first two frames, whose vector has two. At order 10 the vector is coded as a whole, at order 16 in three
// parts. lsf_quantize fails if the rate does not go with the order.
#define CODE_BY_ORDER_AND_RATE(from, weights, to, kind, length_10, first_index) \
	if (order == 10) \
	{ \
		if (samples_per_second == 8000) \
		{ \
			CODE_VECTOR(from, weights, to, length_10, g_##kind##_10, g_encoder_##kind, 8k, first_index) \
		} \
		else if (samples_per_second == 11025) \
		{ \
			CODE_VECTOR(from, weights, to, length_10, g_##kind##_10, g_encoder_##kind, 11k, first_index) \
		} \
		else \
			return k_wmav_fail; \
	} \
	else if (order == 16) \
	{ \
		if (samples_per_second == 16000) \
		{ \
			CODE_THREE_PARTS(from, weights, to, g_##kind##_16, g_encoder_##kind, 16k, first_index) \
		} \
		else if (samples_per_second == 22050) \
		{ \
			CODE_THREE_PARTS(from, weights, to, g_##kind##_16, g_encoder_##kind, 22k, first_index) \
		} \
		else \
			return k_wmav_fail; \
	} \
	else \
		return k_wmav_fail;

// Codes the line spectral frequencies of three frames, or of a single one. The last frame is coded by itself, the first two
// as a mixture of it and of the last frame of the superframe before (`previous`, as the decoder has it) and what the mixture misses. `lpcs` are
// the prediction filters, from which the weights come. `out` receives the frequencies as the decoder will have them and `filters` their
// prediction filters. After three frames `previous` becomes the last one of them; a single frame leaves it as it is.
// Returns k_wmav_fail for another count, order or sample rate, and for a rate that does not go with the order.
//
// `indices` and `widths` have k_most_numbers places each, for the numbers of the packet and their bits: those of the last frame, then the
// number of the mixture and those of what it misses. encoder_write_lsf writes 8 numbers for order 10 and 9 for order 16. Unused places are 0.
// @retail 0x350490
HRESULT lsf_quantize(short samples_per_second, short order, word *widths, short *indices, short frames, float **lsfs, float **out,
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
	int rate_index, i, frame, best_mixture, last_frame;
	int n;                                  // the number of a frequency, in each block a variable of its own: docs/STEERED.md
	float scale, offset, error, least_error, share, first_difference, second_difference;
	const word *mixtures;

	if (frames != 1 && frames != 3)
		return k_wmav_fail;
	if (order <= 1 || order > 16)
		return k_wmav_fail;
	// The sample rate selects the row of mean frequencies.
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
	for (frame = 0; frame < frames; frame++)
	{
		int n;

		for (n = 0; n < order; n++)
			differences[frame][n] = lsfs[frame][n] - g_lsf_means[rate_index][n];
		lsf_weights(lsfs[frame], lpcs[frame], weights[frame], order);
	}
	last_frame = frames - 1;
	// 2. The last frame
	CODE_BY_ORDER_AND_RATE(differences[last_frame], weights[last_frame], out[last_frame], lsf, 10, indices)
	// 3. The first two frames as a mixture of the last one and of the superframe before: share * before + (1 - share) * last. Each frequency has a share
	// of its own, so a mixture has two rows of shares, for the first and for the second frame. The mixture that fits best is taken.
	if (frames == 3)
	{
		int n;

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
		for (n = 0; n < order; n++)
			previous_difference[n] = previous[n] - g_lsf_means[rate_index][n];
		least_error = k_huge_distance;
		best_mixture = 0;
		// Keep the mixture with the least weighted error over both frames.
		for (i = 0; i < g_lsf_mixture_count; i++)
		{
			int n;

			error = 0.0f;
			for (n = 0; n < order; n++)
			{
				share = mixtures[i * order * 2 + n] * scale + offset;
				first_mixture[n] = (1.0f - share) * out[2][n] + share * previous_difference[n];
				share = mixtures[(i * 2 + 1) * order + n] * scale + offset;
				second_mixture[n] = (1.0f - share) * out[2][n] + share * previous_difference[n];
				first_difference = (float)(differences[0][n] - first_mixture[n]);
				second_difference = (float)(differences[1][n] - second_mixture[n]);
				error += (first_difference * first_difference) * weights[0][n];
				error += (second_difference * second_difference) * weights[1][n];
			}
			if (error < least_error)
			{
				int n;

				least_error = error;
				best_mixture = i;
				for (n = 0; n < order; n++)
				{
					best_first[n] = first_mixture[n];
					best_second[n] = second_mixture[n];
				}
			}
		}
		// 4. What must be subtracted from the mixture, a pair for each frequency, one value for each frame; coded like the last frame
		indices[index_count] = (word)best_mixture;
		widths[index_count] = g_lsf_mixture_width;
		index_count++;
		for (n = 0; n < order; n++)
		{
			correction[n * 2] = (differences[0][n] - best_first[n]) * -1.0f;
			correction[n * 2 + 1] = (differences[1][n] - best_second[n]) * -1.0f;
			pair_weights[n * 2] = weights[0][n];
			pair_weights[n * 2 + 1] = weights[1][n];
		}
		CODE_BY_ORDER_AND_RATE(correction, pair_weights, correction, pair, 2 * 10, &indices[index_count])
		// 5. The first two frames as the decoder will have them
		for (n = 0; n < order; n++)
		{
			out[0][n] = g_lsf_means[rate_index][n] - correction[n * 2] + best_first[n];
			out[1][n] = g_lsf_means[rate_index][n] - correction[n * 2 + 1] + best_second[n];
		}
	}
	// 6. The mean comes back to the last frame, all frames get their filters, and the last one of three is kept for the next superframe
	for (n = 0; n < order; n++)
		out[last_frame][n] += g_lsf_means[rate_index][n];
	for (frame = 0; frame < frames; frame++)
	{
		lsf_stabilize(out[frame], samples_per_second, order);
		lsf_to_lpc(out[frame], filters[frame], order);
	}
	if (frames == 3)
	{
		int n;

		for (n = 0; n < order; n++)
			previous[n] = out[2][n];
	}
	return k_wmav_ok;
}
