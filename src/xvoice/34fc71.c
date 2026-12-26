// Speech codec "wmav": quantisation of the line spectral frequencies of a superframe: weights of the coefficients, multi-stage vector
// quantiser that keeps the best eight paths, and the choice of code books by sample rate.
// @flags /O1 /Oi
#include "wmav_lib.h"
// @symbol __CIpow 0x372d48

double pow(double, double);
void *memset(void *, int, unsigned int);
#pragma intrinsic(memset)

int g_SupportSSE1(void);
void prvStabilizeLSP_WMSP(float *lsp, int samples_per_second, short order);
void dspLSPtoLPC_WMSP(const float *lsp, float *filter, int order);

extern const float data_434928[0x401];      // sine, a period in 1024 steps
extern const float data_42d5b8[4][16];      // mean line spectral frequencies

// scale, bias and code book of the interpolation between two superframes: weights of the first and of the second frame
extern const float data_42d54c, data_42d550, data_42d554, data_42d558, data_42d55c, data_42d560, data_42d564, data_42d568;
extern const word data_42d6b8[], data_42deb8[], data_42e6b8[], data_42ebb8[];
extern const word data_42d490;              // bits of an index into these
extern const int data_42d494;               // entries
extern const int data_42d498, data_42d49c;  // where the parts of the vectors start
extern const int data_42d4a0, data_42d4a4, data_42d4a8;
extern const int data_42d4ac, data_42d4b0;
extern const int data_42d4dc, data_42d4e0, data_42d4e4;     // how long they are

// multi-stage code books: bits of the indices, stages, entries of each stage
// (a, b, c: the parts of 16 coefficients; d, e, f: of the residual of two frames; the linker folded those with equal contents)
extern const word data_c_42d4b4[], data_d_42d4b4[], data_e_42d4b4[], data_f_42d4b4[], data_b_42d4c0[], data_a_42d4cc[], data_42d4e8[], data_42d500[];
extern const int data_c_42d4bc, data_d_42d4bc, data_e_42d4bc, data_f_42d4bc, data_a_42d4d8, data_b_42d4d8, data_42d4fc, data_42d518;
extern const int data_c_42d4b8[], data_d_42d4b8[], data_e_42d4b8[], data_f_42d4b8[], data_b_42d4c4[], data_a_42d4d0[], data_42d4f0[], data_42d508[];

// gains and offsets of the stages
extern const float *data_46448c, *data_464490, *data_464494, *data_464498, *data_46449c, *data_4644a0, *data_4644a4, *data_4644a8,
	*data_4644ac, *data_4644b0, *data_4644b4, *data_4644b8, *data_4644bc, *data_4644c0, *data_4644c4, *data_4644c8;
extern const float *data_4644ec, *data_4644f0, *data_4644f4, *data_4644f8, *data_4644fc, *data_464500, *data_464504, *data_464508,
	*data_46450c, *data_464510, *data_464514, *data_464518, *data_46451c, *data_464520, *data_464524, *data_464528;
// their vectors
extern const float *data_4644cc, *data_4644d0, *data_4644d4, *data_4644d8, *data_4644dc, *data_4644e0, *data_4644e4, *data_4644e8;
extern const float *data_46452c, *data_464530, *data_464534, *data_464538, *data_46453c, *data_464540, *data_464544, *data_464548;

void prvCalculatePA_LSPWeights(const float *lsp, const float *lpc, float *weights, word order)
{
	int i, n;
	float scale = 512.0f;

	// |A(e^jw)|^2 of the prediction filter at each frequency; sine and cosine interpolated from the table
	__asm
	{
			movsx ebx, order
			mov i, ebx
			mov edi, weights
			mov edx, lsp
		next_weight:
			fld dword ptr [edx]
			fadd st, st(0)
			add edx, 4
			fld1
			fldz
			movsx ecx, order
			mov esi, lpc
			lea ebx, [data_434928]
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

HRESULT prvMSVQ8(const float *target, const float *weights, float *out, const float *codebook, int stages, const int *sizes, word *indices,
	int order, int all, const float *gains, const float *offsets)
{
	int sse = g_SupportSSE1();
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
				// distance = sum of weights * (sum + bias + gain * vector - target)^2, in ways of their own for order 5, 6, 10 and multiples of 4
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
				// put the distance into the sorted list of the best eight, with the path that leads to it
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
	return WMAV_OK;
}

HRESULT prvLSPQuantization(short samples_per_second, short order, word *widths, word *indices, short frames, float **lsps, float **out,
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
	int kind, i, j, k, l, m, index, last_frame;
	float scale, bias, error, least, weight, difference_a, difference_b;
	const word *table;

	if (frames != 1 && frames != 3)
		return WMAV_FAIL;
	if (order <= 1 || order > 16)
		return WMAV_FAIL;
	switch (samples_per_second)
	{
	case 8000:
		kind = 0;
		break;
	case 11025:
		kind = 1;
		break;
	case 16000:
		kind = 2;
		break;
	case 22050:
		kind = 3;
		break;
	default:
		return WMAV_FAIL;
	}
	for (i = 0; i < 10; i++)
	{
		widths[i] = 0;
		indices[i] = 0;
	}
	for (l = 0; l < frames; l++)
	{
		for (j = 0; j < order; j++)
			residual[l][j] = lsps[l][j] - data_42d5b8[kind][j];
		prvCalculatePA_LSPWeights(lsps[l], lpcs[l], weights[l], order);
	}
	last_frame = frames - 1;
	if (order == 10)
	{
		if (samples_per_second == 8000)
		{
			result = prvMSVQ8(residual[last_frame], weights[last_frame], out[last_frame], data_464548, data_42d518, data_42d508, indices, 10, 0,
				data_464528, data_464524);
			if (result != WMAV_OK)
				return result;
			for (i = 0; i < data_42d518; i++)
				widths[n++] = data_42d500[i];
		}
		else if (samples_per_second == 11025)
		{
			result = prvMSVQ8(residual[last_frame], weights[last_frame], out[last_frame], data_464544, data_42d518, data_42d508, indices, 10, 0,
				data_464520, data_46451c);
			if (result != WMAV_OK)
				return result;
			for (i = 0; i < data_42d518; i++)
				widths[n++] = data_42d500[i];
		}
		else
			return WMAV_FAIL;
	}
	else if (order == 16)
	{
		if (samples_per_second == 16000)
		{
			result = prvMSVQ8(residual[last_frame], weights[last_frame], out[last_frame], data_464540, data_a_42d4d8, data_a_42d4d0, indices, data_42d4dc, 0,
				data_464518, data_464514);
			if (result != WMAV_OK)
				return result;
			for (i = 0; i < data_a_42d4d8; i++)
				widths[n++] = data_a_42d4cc[i];
			result = prvMSVQ8(residual[last_frame] + data_42d4ac, weights[last_frame] + data_42d4ac, out[last_frame] + data_42d4ac, data_46453c, data_b_42d4d8, data_b_42d4c4, &indices[n], data_42d4e0, 0,
				data_464510, data_46450c);
			if (result != WMAV_OK)
				return result;
			for (i = 0; i < data_b_42d4d8; i++)
				widths[n++] = data_b_42d4c0[i];
			result = prvMSVQ8(residual[last_frame] + data_42d4b0, weights[last_frame] + data_42d4b0, out[last_frame] + data_42d4b0, data_464538, data_c_42d4bc, data_c_42d4b8, &indices[n], data_42d4e4, 0,
				data_464508, data_464504);
			if (result != WMAV_OK)
				return result;
			for (i = 0; i < data_c_42d4bc; i++)
				widths[n++] = data_c_42d4b4[i];
		}
		else if (samples_per_second == 22050)
		{
			result = prvMSVQ8(residual[last_frame], weights[last_frame], out[last_frame], data_464534, data_a_42d4d8, data_a_42d4d0, indices, data_42d4dc, 0,
				data_464500, data_4644fc);
			if (result != WMAV_OK)
				return result;
			for (i = 0; i < data_a_42d4d8; i++)
				widths[n++] = data_a_42d4cc[i];
			result = prvMSVQ8(residual[last_frame] + data_42d4ac, weights[last_frame] + data_42d4ac, out[last_frame] + data_42d4ac, data_464530, data_b_42d4d8, data_b_42d4c4, &indices[n], data_42d4e0, 0,
				data_4644f8, data_4644f4);
			if (result != WMAV_OK)
				return result;
			for (i = 0; i < data_b_42d4d8; i++)
				widths[n++] = data_b_42d4c0[i];
			result = prvMSVQ8(residual[last_frame] + data_42d4b0, weights[last_frame] + data_42d4b0, out[last_frame] + data_42d4b0, data_46452c, data_c_42d4bc, data_c_42d4b8, &indices[n], data_42d4e4, 0,
				data_4644f0, data_4644ec);
			if (result != WMAV_OK)
				return result;
			for (i = 0; i < data_c_42d4bc; i++)
				widths[n++] = data_c_42d4b4[i];
		}
		else
			return WMAV_FAIL;
	}
	else
		return WMAV_FAIL;
	if (frames == 3)
	{
		switch (samples_per_second)
		{
		case 8000:
			table = data_42ebb8;
			scale = data_42d564;
			bias = data_42d568;
			break;
		case 11025:
			table = data_42e6b8;
			scale = data_42d55c;
			bias = data_42d560;
			break;
		case 16000:
			table = data_42deb8;
			scale = data_42d554;
			bias = data_42d558;
			break;
		case 22050:
			table = data_42d6b8;
			scale = data_42d54c;
			bias = data_42d550;
			break;
		}
		for (l = 0; l < order; l++)
			last[l] = previous[l] - data_42d5b8[kind][l];
		least = 1e30f;
		index = 0;
		for (i = 0; i < data_42d494; i++)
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
		widths[n] = data_42d490;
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
			result = prvMSVQ8(pair, pair_weights, pair, data_4644e8, data_42d4fc, data_42d4f0, &indices[n], 20, 0,
				data_4644c8, data_4644c4);
			if (result != WMAV_OK)
				return result;
			for (i = 0; i < data_42d4fc; i++)
				widths[n++] = data_42d4e8[i];
		}
		else if (samples_per_second == 11025)
		{
			result = prvMSVQ8(pair, pair_weights, pair, data_4644e4, data_42d4fc, data_42d4f0, &indices[n], 20, 0,
				data_4644c0, data_4644bc);
			if (result != WMAV_OK)
				return result;
			for (i = 0; i < data_42d4fc; i++)
				widths[n++] = data_42d4e8[i];
		}
		else
			return WMAV_FAIL;
		}
		else if (order == 16)
		{
		if (samples_per_second == 16000)
		{
			result = prvMSVQ8(pair, pair_weights, pair, data_4644e0, data_d_42d4bc, data_d_42d4b8, &indices[n], data_42d4a0, 0,
				data_4644b8, data_4644b4);
			if (result != WMAV_OK)
				return result;
			for (i = 0; i < data_d_42d4bc; i++)
				widths[n++] = data_d_42d4b4[i];
			result = prvMSVQ8(pair + data_42d498, pair_weights + data_42d498, pair + data_42d498, data_4644dc, data_e_42d4bc, data_e_42d4b8, &indices[n], data_42d4a4, 0,
				data_4644b0, data_4644ac);
			if (result != WMAV_OK)
				return result;
			for (i = 0; i < data_e_42d4bc; i++)
				widths[n++] = data_e_42d4b4[i];
			result = prvMSVQ8(pair + data_42d49c, pair_weights + data_42d49c, pair + data_42d49c, data_4644d8, data_f_42d4bc, data_f_42d4b8, &indices[n], data_42d4a8, 0,
				data_4644a8, data_4644a4);
			if (result != WMAV_OK)
				return result;
			for (i = 0; i < data_f_42d4bc; i++)
				widths[n++] = data_f_42d4b4[i];
		}
		else if (samples_per_second == 22050)
		{
			result = prvMSVQ8(pair, pair_weights, pair, data_4644d4, data_d_42d4bc, data_d_42d4b8, &indices[n], data_42d4a0, 0,
				data_4644a0, data_46449c);
			if (result != WMAV_OK)
				return result;
			for (i = 0; i < data_d_42d4bc; i++)
				widths[n++] = data_d_42d4b4[i];
			result = prvMSVQ8(pair + data_42d498, pair_weights + data_42d498, pair + data_42d498, data_4644d0, data_e_42d4bc, data_e_42d4b8, &indices[n], data_42d4a4, 0,
				data_464498, data_464494);
			if (result != WMAV_OK)
				return result;
			for (i = 0; i < data_e_42d4bc; i++)
				widths[n++] = data_e_42d4b4[i];
			result = prvMSVQ8(pair + data_42d49c, pair_weights + data_42d49c, pair + data_42d49c, data_4644cc, data_f_42d4bc, data_f_42d4b8, &indices[n], data_42d4a8, 0,
				data_464490, data_46448c);
			if (result != WMAV_OK)
				return result;
			for (i = 0; i < data_f_42d4bc; i++)
				widths[n++] = data_f_42d4b4[i];
		}
		else
			return WMAV_FAIL;
		}
		else
			return WMAV_FAIL;
		for (k = 0; k < order; k++)
		{
			out[0][k] = data_42d5b8[kind][k] - pair[k * 2] + best_a[k];
			out[1][k] = data_42d5b8[kind][k] - pair[k * 2 + 1] + best_b[k];
		}
	}
	for (m = 0; m < order; m++)
		out[last_frame][m] += data_42d5b8[kind][m];
	for (i = 0; i < frames; i++)
	{
		prvStabilizeLSP_WMSP(out[i], samples_per_second, order);
		dspLSPtoLPC_WMSP(out[i], filters[i], order);
	}
	if (frames == 3)
		for (i = 0; i < order; i++)
			previous[i] = out[2][i];
	return WMAV_OK;
}
