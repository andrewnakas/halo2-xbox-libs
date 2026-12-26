// Low-rate speech codec: how well a pitch explains the peaks of a spectrum, and the widening of the resonances of a prediction filter.
// The two cost functions are hand-written SSE in retail: one block of inline assembly in a C function each (no VC intrinsic code: loop
// tests behind their loads, values kept in xmm registers across both loops, x87 code only for the conversions).
// @flags /O2 /QIf
#include "nelly_lib.h"

extern const float data_43abf8[];       // cosine of k/256 half turns
extern const float data_43b264;         // 128.0
extern const float data_43b268;         // 64.0
extern const float data_43b26c;         // 1.0e-16, in place of 0
extern const float data_43b270;         // 1.0
extern const float data_43b274;         // 0.5
extern const float data_43b278;         // 0.375
extern const short data_43b280[];       // the pitches of the table, times 64
extern const int data_43b338[];         // 2^28 divided by twice these

// Each multiple of the pitch below `count` has a window of one pitch around it; the best peak in it, weighted by the cosine of its distance,
// is compared with the spectrum at the multiple itself. Positions are fixed-point numbers: peak * pitch with 2^15 for a whole turn, the
// multiple in 1/4096.
// @asm 0x366890
float CalcCostFunc(float pitch, const int *peaks, int peak_count, const float *magnitudes, int count, float scale)
{
	float cost;
	int index;
	int distance;
	int factor;
	int position;

	__asm
	{
		fld pitch
		fld st(0)
		fmul data_43b264
		fistp position
		fmul data_43b268
		fistp factor
		mov eax, 10000000h
		cdq
		idiv position
		mov distance, eax
		mov esi, eax
		movss xmm6, data_43b26c
		movss xmm7, data_43b270
		movaps xmm4, xmm6
		movaps xmm5, xmm6
		mov ebx, factor
		mov edi, peaks
		mov edx, [edi]
		imul edx, ebx
		mov ecx, 4000h          // end of the window: half a pitch
		cmp edx, ecx
		jge first
	skip:
		mov edx, [edi + 4]
		add edi, 4
		imul edx, ebx
		cmp edx, ecx
		jl skip
	first:
		add esi, 800h
		mov position, esi
		sar esi, 12
		cmp esi, count
		mov index, esi
		jge done
		mov eax, magnitudes
	multiple:
		add ecx, 8000h
		movaps xmm1, xmm6
		cmp edx, ecx
		jge weigh
		mov esi, [edi]
	peak:
		and edx, 7fffh
		sar edx, 7
		movss xmm0, data_43abf8[edx * 4]
		addss xmm0, xmm7
		mulss xmm0, [eax + esi * 4]
		mov esi, [edi + 4]
		add edi, 4
		mov edx, esi
		imul edx, ebx
		maxss xmm1, xmm0
		cmp edx, ecx
		jl peak
	weigh:
		mov esi, index
		movss xmm0, [eax + esi * 4]
		mov esi, position
		mulss xmm1, xmm0
		add esi, distance
		mov position, esi
		addss xmm4, xmm1
		sar esi, 12
		mulss xmm0, xmm0
		cmp esi, count
		mov index, esi
		addss xmm5, xmm0
		jl multiple
	done:
		mulss xmm4, data_43b274
		mulss xmm5, data_43b278
		subss xmm4, xmm5
		mulss xmm4, scale
		movss cost, xmm4
		fld cost                // the result; there is no `return`
	}
}

// the same for all 89 pitches of the table, from the last to the first
// @asm 0x3669a0
void CalcCostFuncBulk(float *costs, const int *peaks, int peak_count, const float *magnitudes, int count, float scale)
{
	int index;
	int position;
	int distance;
	int entry;

	__asm
	{
		mov eax, 58h
		movss xmm6, data_43b26c
		movss xmm7, data_43b270
		movss xmm2, data_43b274
		movss xmm3, data_43b278
	pitches:
		mov entry, eax
		mov esi, data_43b338[eax * 4]
		movsx ebx, word ptr data_43b280[eax * 2]
		mov distance, esi
		movaps xmm4, xmm6
		movaps xmm5, xmm6
		mov edi, peaks
		mov edx, [edi]
		imul edx, ebx
		mov ecx, 4000h
		cmp edx, ecx
		jge first
	skip:
		mov edx, [edi + 4]
		add edi, 4
		imul edx, ebx
		cmp edx, ecx
		jl skip
		mov peaks, edi          // the next pitches are higher: these peaks lie below their windows, too
	first:
		add esi, 800h
		mov position, esi
		sar esi, 12
		cmp esi, count
		mov index, esi
		jge done
		mov eax, magnitudes
	multiple:
		add ecx, 8000h
		movaps xmm1, xmm6
		cmp edx, ecx
		jge weigh
		mov esi, [edi]
	peak:
		and edx, 7fffh
		sar edx, 7
		movss xmm0, data_43abf8[edx * 4]
		addss xmm0, xmm7
		mulss xmm0, [eax + esi * 4]
		mov esi, [edi + 4]
		add edi, 4
		mov edx, esi
		imul edx, ebx
		maxss xmm1, xmm0
		cmp edx, ecx
		jl peak
	weigh:
		mov esi, index
		movss xmm0, [eax + esi * 4]
		mov esi, position
		mulss xmm1, xmm0
		add esi, distance
		mov position, esi
		addss xmm4, xmm1
		sar esi, 12
		mulss xmm0, xmm0
		cmp esi, count
		mov index, esi
		addss xmm5, xmm0
		jl multiple
	done:
		mulss xmm4, xmm2
		mov eax, entry
		mulss xmm5, xmm3
		mov esi, costs
		subss xmm4, xmm5
		mulss xmm4, scale
		movss [esi + eax * 4], xmm4
		dec eax
		jge pitches
	}
}

// multiplies coefficient i of a filter by factor^i
void BandExpand(const float *in, float *out, int order, float factor)
{
	float power = 1.0f;
	int i;

	for (i = 0; i <= order; i++)
	{
		*out++ = *in++ * power;
		power *= factor;
	}
}
