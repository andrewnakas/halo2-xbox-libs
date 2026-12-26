// Speech codec "wmav": from a prediction filter to its line spectral frequencies. The roots of two polynomials in cos(x) are looked for in
// steps over a table of cosines, one polynomial after the other in turn; two secant steps make each root exact.
// @flags /O1 /Oi
#include "wmav_lib.h"

double fabs(double);
double cos(double);
#pragma intrinsic(fabs, cos)

extern const float data_431180[200][5];  // cosines for order 10
extern const float data_432120[320][8];  // for order 16

// value of a polynomial, by Chebyshev's recurrence
// @asm 0x34f788
float dspChevfun(float x, const float *polynomial, int order)
{
	__asm
	{
		mov ecx, order
		sar ecx, 1
		dec ecx
		mov edx, polynomial
		lea ebx, [edx + ecx*4]
		fld dword ptr [ebx]
		sub ebx, 4
		fld1
		fld x
	next:
		fld st(0)
		fmul dword ptr [ebx]
		sub ebx, 4
		dec ecx
		faddp st(3), st
		fxch st(1)
		fld x
		fmul st, st(2)
		fadd st, st(0)
		fsubp st(1), st
		fchs
		jne next
		faddp st(2), st
		fstp st(0)
	}
}

int dspLPCtoLSP(const float *filter, float *lsp, float *previous, int order)
{
	float difference[8];
	float sum[8];
	float step, first, last, value;
	float share, start, x, size_first, size_value, size_middle;
	float *polynomial;
	int steps, found, half;
	int i;

	if (order != 10 && order != 16)
		return 0x80010004;
	steps = 200;
	if (order == 16)
		steps = 320;
	sum[0] = filter[0] + filter[order - 1] - 1.0f;
	difference[0] = filter[0] - filter[order - 1] + 1.0f;
	i = 1;
	half = order / 2;
	for (; i < half; i++)
	{
		sum[i] = filter[order - 1 - i] + filter[i] - sum[i - 1];
		difference[i] = filter[i] - filter[order - 1 - i] + difference[i - 1];
	}
	sum[half - 1] = sum[half - 1] * 0.5f;
	difference[half - 1] = (float)(difference[half - 1] * 0.5f);
	found = 0;
	polynomial = sum;
	share = 3.141592741f;
	step = share / steps;
	if (order == 10)
	{
		last = first = dspChevfun(1.0f, polynomial, order);
		for (i = 1; i < steps;)
		{
			__asm
			{
				mov eax, i
				mov ecx, 20
				mul ecx
				lea ebx, data_431180
				lea esi, [ebx + eax]
				mov edi, polynomial
				fld dword ptr [esi]
				fld dword ptr [esi + 4]
				fmul dword ptr [edi]
				mov eax, i
				faddp st(1), st
				fld dword ptr [esi + 8]
				fmul dword ptr [edi + 4]
				inc eax
				faddp st(1), st
				fld dword ptr [esi + 12]
				fmul dword ptr [edi + 8]
				mov i, eax
				faddp st(1), st
				fld dword ptr [esi + 16]
				fmul dword ptr [edi + 12]
				faddp st(1), st
				fadd dword ptr [edi + 16]
				fstp value
			}
			if (last * value > 0.0f)
				first = value;
			else
			{
				size_value = (float)fabs(value);
				size_first = (float)fabs(first);
				share = step * size_value / (size_first + size_value);
				start = (i - 1) * step;
				x = start - share;
				last = dspChevfun((float)cos(x), polynomial, 10);
				if (fabs(last) > 0.00001f)
				{
					if (last * first > 0.0f)
					{
						first = last;
						size_middle = (float)fabs(last);
						x = start - ((size_value * share) / (size_middle + size_value));
					}
					else
					{
						value = last;
						size_middle = (float)fabs(last);
						x = (((step - share) * size_first) / (size_middle + size_first)) + (i - 2) * step;
					}
				}
				lsp[found++] = (float)(x * 0.159154937f);
				if (found >= 10)
					break;
				polynomial = polynomial == difference ? sum : difference;
				__asm
				{
					mov eax, i
					dec eax
					mov ecx, 20
					mul ecx
					lea ebx, data_431180
					lea esi, [ebx + eax]
					mov edi, polynomial
					fld dword ptr [esi]
					fld dword ptr [esi + 4]
					fmul dword ptr [edi]
					faddp st(1), st
					fld dword ptr [esi + 8]
					fmul dword ptr [edi + 4]
					faddp st(1), st
					fld dword ptr [esi + 12]
					fmul dword ptr [edi + 8]
					faddp st(1), st
					fld dword ptr [esi + 16]
					fmul dword ptr [edi + 12]
					faddp st(1), st
					fadd dword ptr [edi + 16]
					fst last
					fstp first
				}
			}
		}
	}
	else
	{
		last = first = dspChevfun(1.0f, polynomial, order);
		for (i = 1; i < steps;)
		{
			__asm
			{
				mov eax, i
				shl eax, 5
				lea ebx, data_432120
				lea esi, [ebx + eax]
				mov edi, polynomial
				fld dword ptr [esi]
				fld dword ptr [esi + 4]
				fmul dword ptr [edi]
				mov eax, i
				faddp st(1), st
				fld dword ptr [esi + 8]
				fmul dword ptr [edi + 4]
				inc eax
				faddp st(1), st
				fld dword ptr [esi + 12]
				fmul dword ptr [edi + 8]
				mov i, eax
				faddp st(1), st
				fld dword ptr [esi + 16]
				fmul dword ptr [edi + 12]
				faddp st(1), st
				fld dword ptr [esi + 20]
				fmul dword ptr [edi + 16]
				faddp st(1), st
				fld dword ptr [esi + 24]
				fmul dword ptr [edi + 20]
				faddp st(1), st
				fld dword ptr [esi + 28]
				fmul dword ptr [edi + 24]
				faddp st(1), st
				fadd dword ptr [edi + 28]
				fstp value
			}
			if (last * value > 0.0f)
				first = value;
			else
			{
				size_value = (float)fabs(value);
				size_first = (float)fabs(first);
				share = step * size_value / (size_first + size_value);
				start = (i - 1) * step;
				x = start - share;
				last = dspChevfun((float)cos(x), polynomial, order);
				if (fabs(last) > 0.00001f)
				{
					if (last * first > 0.0f)
					{
						first = last;
						size_middle = (float)fabs(last);
						x = start - ((size_value * share) / (size_middle + size_value));
					}
					else
					{
						value = last;
						size_middle = (float)fabs(last);
						x = (((step - share) * size_first) / (size_middle + size_first)) + (i - 2) * step;
					}
				}
				lsp[found++] = (float)(x * 0.159154937f);
				if (found >= order)
					break;
				polynomial = polynomial == difference ? sum : difference;
				__asm
				{
					mov eax, i
					dec eax
					shl eax, 5
					lea ebx, data_432120
					lea esi, [ebx + eax]
					mov edi, polynomial
					fld dword ptr [esi]
					fld dword ptr [esi + 4]
					fmul dword ptr [edi]
					faddp st(1), st
					fld dword ptr [esi + 8]
					fmul dword ptr [edi + 4]
					faddp st(1), st
					fld dword ptr [esi + 12]
					fmul dword ptr [edi + 8]
					faddp st(1), st
					fld dword ptr [esi + 16]
					fmul dword ptr [edi + 12]
					faddp st(1), st
					fld dword ptr [esi + 20]
					fmul dword ptr [edi + 16]
					faddp st(1), st
					fld dword ptr [esi + 24]
					fmul dword ptr [edi + 20]
					faddp st(1), st
					fld dword ptr [esi + 28]
					fmul dword ptr [edi + 24]
					faddp st(1), st
					fadd dword ptr [edi + 28]
					fst last
					fstp first
				}
			}
		}
	}
	if (found < order)
	{
		for (i = 0; i < order; i++)
			lsp[i] = previous[i];
	}
	else
	{
		for (i = 0; i < order; i++)
			previous[i] = lsp[i];
	}
	return 0;
}
