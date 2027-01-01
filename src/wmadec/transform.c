// Turns the spectrum of a block into samples: the inverse modified discrete cosine transform (MDCT), and the Fourier transform that it is
// made of, with SSE and without. Begin with inverse_transform, at the end.
// @flags /O1 /Oi /Ob1
#include "wmadec_lib.h"

double __cdecl sin(double);
double __cdecl cos(double);
#pragma intrinsic(sin, cos)

#define k_pi 3.141592653589793

// A difference, in parentheses like the products of TIMES. Worded for the compiler, as are the terms that do without: docs/STEERED.md.
#define MINUS(a, b) ((a) - (b))

// Exchanges the complex numbers at p and q. Both pointers are at the imaginary part then.
#define SWAP_COMPLEX \
	a = *p; \
	*p = *q; \
	*q = a; \
	p++; \
	q++; \
	a = *p; \
	*p = *q; \
	*q = a;

// Calculates the Fourier transform of 2 ^ bits complex numbers in place, each a real part and then an imaginary part. With n numbers z the
// result number m is the sum of z[k] * e ^ (-2 * pi * i * k * m / n) over all k. Does without SSE.
// @retail 0x390ef1
void __stdcall fourier_transform(float *values, long bits)
{
	long count = 1 << bits;
	long size = count * 2;
	long step = size;
	long half;
	double angle = 1.0 / count;
	float even_sine;
	float cosine = (float)cos(angle * k_pi);
	float twice = (float)(sin((float)(angle * -k_pi)) * 2);
	float sine = twice * 0.5f;
	float even_cosine, odd_cosine, odd_sine;

	// Each pass replaces two numbers that lie `half` apart by their sum and their difference, and turns the difference by an angle that
	// grows from pair to pair: p and q become p + q and (p - q) * (cosine + i * sine). It does two pairs at once, with a sine and a cosine
	// for the first (even) and the second one (odd). For the next pass all angles are twice as large.
	while (step > 4)
	{
		long i, j;

		half = step >> 1;
		even_cosine = 1.0f;
		even_sine = 0.0f;
		odd_cosine = 1.0f - TIMES(sine, twice);
		odd_sine = TIMES(twice, cosine);
		sine = odd_sine;
		cosine = odd_cosine;
		twice = odd_sine + odd_sine;
		// the first two pairs: the angle of the first one is 0
		for (i = 0; i < size; i += step)
		{
			float *p = &values[i], *q = &values[i + half];
			float a, b;

			a = *p - *q;
			*p += *q;
			*q = a;
			p++;
			q++;
			a = MINUS(*p, *q);
			*p += *q;
			*q = a;
			p++;
			q++;
			a = MINUS(*p, *q);
			*p += *q;
			p++;
			q++;
			b = MINUS(*p, *q);
			*p += *q;
			q[-1] = TIMES(a, odd_cosine) - TIMES(b, odd_sine);
			q[0] = TIMES(a, odd_sine) + TIMES(b, odd_cosine);
		}
		for (j = 4; j < half; j += 4)      // Reuse each new pair of angles across all groups.
		{
			long i;

			even_cosine -= TIMES(twice, odd_sine);
			even_sine += TIMES(twice, odd_cosine);
			odd_cosine -= TIMES(twice, even_sine);
			odd_sine += TIMES(twice, even_cosine);
			for (i = j; i <= size; i += step)
			{
				float *p = &values[i], *q = &values[i + half];
				float a, b;

				a = MINUS(*p, *q);
				*p = (*p + *q);
				p++;
				q++;
				b = MINUS(*p, *q);
				*p += *q;
				q[-1] = TIMES(a, even_cosine) - TIMES(b, even_sine);
				q[0] = TIMES(a, even_sine) + TIMES(b, even_cosine);
				p++;
				q++;
				a = MINUS(*p, *q);
				*p += *q;
				p++;
				q++;
				b = MINUS(*p, *q);
				*p += *q;
				q[-1] = TIMES(a, odd_cosine) - TIMES(b, odd_sine);
				q[0] = TIMES(a, odd_sine) + TIMES(b, odd_cosine);
			}
		}
		step = half;
	}
	// the last pass is for neighbors and turns nothing
	if (step > 2)
	{
		long i;

		for (i = 0; i < size; i += 4)
		{
			float *p = &values[i], *q = &values[i + 2];
			float a;

			a = MINUS(*p, *q);
			*p += *q;
			*q = a;
			p++;
			q++;
			a = MINUS(*p, *q);
			*p += *q;
			*q = a;
		}
	}
	// Puts the numbers in order: each goes to the place whose number has the same bits backward. i and j count floats: j / 2 is i / 2
	// backward. Each round does four numbers: i / 2, whose lowest and highest bit are 0, and those that have one of these bits or both.
	if (size > 4)
	{
		long middle = count / 2;
		long i, j = 0, k;

		for (i = 0; i < count; i += 4)
		{
			float *p, *q;
			float a;

			if (i < j)
			{
				p = &values[i];
				q = &values[j];
				SWAP_COMPLEX
				p += count + 1;
				q += count + 1;
				SWAP_COMPLEX
			}
			p = &values[i + 2];
			q = &values[j + count];
			SWAP_COMPLEX
			k = middle;
			while (k <= j)      // Carry from the high bit down to advance the reversed index.
			{
				j -= k;
				k /= 2;
			}
			j += k;
		}
	}
}

// Calculates the same as fourier_transform with SSE, two complex numbers at a time. `values` must be at a multiple of 16 bytes; if
// not it calls fourier_transform. As in the original two complex numbers (bits = 1) at such a place stay as they are, which is not
// their transform; no stream brings that about, because even the smallest block has 64 of them.
// @asm 0x3911d1
// @retail 0x3911d1
void __stdcall fourier_transform_sse(float *values, long bits)
{
	__asm
	{
		mov esi, values
		mov ecx, bits
		test esi, 0xf
		je aligned
		push ecx
		push esi
		call fourier_transform
		jmp done
aligned:
		mov edi, 2
		shl edi, cl
		mov ecx, edi
		cmp ecx, 4
		jle reorder
		// the angle, -pi / (step / 2)
		mov eax, edi
		sar eax, 1
		push eax
		fild word ptr [esp]
		pop eax
		fldpi
		fdivrp st(1), st
		fsincos
		fxch st(1)
		fchs
		fld st(0)
		fadd st(0), st
		sub esp, 0x10
		mov dword ptr [esp + 8], 0
		// The passes are those of fourier_transform. edi = the size of all numbers, ecx = `step` and edx = `half` there, in floats.
pass:
		// st(0) = twice the sine, st(1) = the sine, st(2) = the cosine; first the angle is doubled
		fld st(0)
		fmulp st(2), st
		fmulp st(2), st
		fld1
		fsubrp st(1), st
		fxch st(1)
		fld st(0)
		fadd st(0), st
		fld st(1)
		fstp dword ptr [esp + 0xc]
		fld st(2)
		fstp dword ptr [esp + 4]
		// xmm7 = the cosines of the first and the second number, then their sines; xmm6 = the factors that move these on by one step
		mov dword ptr [esp], 0x3f800000
		movups xmm7, [esp]
		mov dword ptr [esp], 0
		fst dword ptr [esp + 4]
		fchs
		fst dword ptr [esp + 0xc]
		fchs
		movups xmm6, [esp]
		xor eax, eax
		mov edx, ecx
		sar edx, 1
		xorps xmm4, xmm4
		subps xmm4, xmm7
		shufps xmm4, xmm7, 0xdf
		shufps xmm4, xmm4, 0xca
		xorps xmm5, xmm5
		// the first two numbers of each step: only the second one is turned
first:
		movaps xmm0, [esi + eax * 4]
		movaps xmm1, [esi + edx * 4]
		movaps xmm2, xmm0
		addps xmm2, xmm1
		subps xmm0, xmm1
		movaps xmm3, xmm0
		shufps xmm3, xmm3, 0xbe
		mulps xmm3, xmm4
		movaps [esi + eax * 4], xmm2
		add eax, ecx
		movlhps xmm0, xmm3
		movhlps xmm3, xmm5
		addps xmm0, xmm3
		movaps [esi + edx * 4], xmm0
		add edx, ecx
		cmp eax, edi
		jl first
		mov eax, 4
		mov edx, ecx
		sar edx, 1
		cmp eax, edx
		jge halve
		// the next two numbers: new angles, then the same turn in each step
group:
		mov ebx, eax
		add edx, eax
		movaps xmm0, xmm7
		mulps xmm0, xmm6
		shufps xmm0, xmm0, 0x4e
		shufps xmm7, xmm7, 0xb1
		addps xmm7, xmm0
		movaps xmm0, xmm7
		mulps xmm0, xmm6
		shufps xmm0, xmm0, 0x4e
		shufps xmm7, xmm7, 0xb1
		addps xmm7, xmm0
		movaps xmm4, xmm7
		shufps xmm4, xmm4, 0x50
		xorps xmm3, xmm3
		subps xmm3, xmm7
		unpckhps xmm3, xmm7
		// p + q and (p - q) * (cosine + i * sine) for two numbers: xmm4 = both cosines, each twice, xmm3 = -sine and sine of each
pair:
		movaps xmm0, [esi + eax * 4]
		movaps xmm1, [esi + edx * 4]
		movaps xmm2, xmm0
		addps xmm2, xmm1
		subps xmm0, xmm1
		movaps xmm1, xmm0
		mulps xmm0, xmm4
		movaps [esi + eax * 4], xmm2
		add eax, ecx
		shufps xmm1, xmm1, 0xb1
		mulps xmm1, xmm3
		addps xmm0, xmm1
		movaps [esi + edx * 4], xmm0
		add edx, ecx
		cmp eax, edi
		jle pair
		lea eax, [ebx + 4]
		mov edx, ecx
		sar edx, 1
		cmp eax, edx
		jl group
halve:
		mov ecx, edx
		cmp ecx, 4
		jg pass
		emms
		add esp, 0x10
		cmp ecx, 2
		jle reorder
		// the last pass, for neighbors
		xor eax, eax
last:
		movaps xmm0, [esi + eax * 4]
		xorps xmm1, xmm1
		movhlps xmm1, xmm0
		shufps xmm0, xmm1, 0xe4
		movaps xmm2, xmm0
		addps xmm2, xmm1
		subps xmm0, xmm1
		movlhps xmm2, xmm0
		movaps [esi + eax * 4], xmm2
		add eax, 4
		cmp eax, edi
		jl last
		// Puts the numbers in order, as in fourier_transform. eax and ecx are i and j there, so ecx / 2 is eax / 2 with its bits backward.
reorder:
		cmp edi, 4
		jle done
		xor eax, eax
		xor ecx, ecx
		sar edi, 1
		lea ebx, [esi + edi * 4]
swap:
		cmp eax, ecx
		jge one
		movlps xmm0, qword ptr [esi + eax * 4]
		movlps xmm1, qword ptr [esi + ecx * 4]
		movlps xmm2, qword ptr [ebx + eax * 4 + 8]
		movlps xmm3, qword ptr [ebx + ecx * 4 + 8]
		movlps qword ptr [esi + ecx * 4], xmm0
		movlps qword ptr [esi + eax * 4], xmm1
		movlps qword ptr [ebx + ecx * 4 + 8], xmm2
		movlps qword ptr [ebx + eax * 4 + 8], xmm3
one:
		movlps xmm0, qword ptr [esi + eax * 4 + 8]
		movlps xmm1, qword ptr [ebx + ecx * 4]
		movlps qword ptr [ebx + ecx * 4], xmm0
		movlps qword ptr [esi + eax * 4 + 8], xmm1
		mov edx, edi
next:
		sar edx, 1
		cmp edx, ecx
		jg enough
		sub ecx, edx
		jmp next
enough:
		add ecx, edx
		add eax, 4
		cmp eax, edi
		jl swap
done:
	}
}

// The next angle in inverse_transform: the next sine and cosine come from the two before them (see s_oscillator).
#define ADVANCE_ANGLE(old_cosine, old_sine) \
	next_cosine = old_cosine - (float)(twice * sine); \
	next_sine = old_sine + (float)(twice * cosine); \
	old_cosine = cosine; \
	cosine = next_cosine; \
	old_sine = sine; \
	sine = next_sine;

// Turns the spectrum of a block into its samples, in place, with a Fourier transform of half as many complex numbers. From N lines X come
// 2N samples: number n is -scale * the sum of X[k] * cos(pi / N * (n + 1/2 + N / 2) * (k + 1/2)) over all k. Each value stands for two of
// them, so only N are kept; s_channel (wmadec_lib.h) says how the functions in output.c read them. `out`, which may be null, gets 0.
// Returns 0.
// @retail 0x3913cd
long __stdcall inverse_transform(s_codec *codec, float *values, float scale, long *out)
{
	long count = codec->block_samples;
	long half = count / 2;
	long bits, i;
	const float *table;
	double gain;                                  // `scale` once more
	float *first, *last;                          // go from both ends to the middle
	float *saved_odd;                             // where a line from the front waits for the second loop
	float cosine, sine, old_cosine, old_sine, twice, next_cosine, next_sine;
	float old_cosine_2, old_sine_2;               // for the second turn
	float imaginary;                              // of number i, in the last loop of the number at the back (docs/STEERED.md)

	GET_LOG(bits, count);
	gain = scale;
	cosine = (float)gain;                         // `scale` itself for the moment
	first = values;
	last = &values[count - 1];
	saved_odd = last;
	// The start values of ADVANCE_ANGLE. A step is -pi / count, and `twice` is 2 * the sine of that. For the first turn: sine and cosine of the
	// first angle, -pi / 4 / count, and of the one a step before it, times `scale`; for the second turn only those a step before its first
	// angle, which is 0. A table has them for blocks of 64 to 2,048 lines.
	if (count >= 64 && count <= 2048)
	{
		table = g_sines_by_size[count >> 7];
		scale = cosine;
		cosine = scale * table[_cos_1];
		sine = (float)(-scale * table[_sin_1]);
		old_cosine = (float)(scale * table[_cos_3]);
		old_sine = (float)(scale * table[_sin_3]);
		old_cosine_2 = table[_cos_4];
		old_sine_2 = table[_sin_4];
		twice = -table[_twice_sin_4];
	}
	else
	{
		float size = (float)count, *where = &size;          // read through a pointer only for the compiler
		double period = 1.0f / *where;
		double angle = (float)(period * (-k_pi / 4));

		cosine = (float)((float)cos(angle) * cosine);
		sine = (float)(sin(angle) * gain);
		angle = (float)(period * (k_pi * 3 / 4));
		old_cosine = (float)(cos(angle) * gain);
		old_sine = (float)(sin(angle) * gain);
		angle = (float)(period * -k_pi);
		twice = (float)(sin(angle) * 2);
		old_cosine_2 = (float)cos(angle);
		old_sine_2 = (float)(twice * -0.5f);
	}
	// The first turn. Line 2i is the real part and line count - 1 - 2i the imaginary part of the complex number i, which is turned by the angle
	// -pi / count * (i + 1/4) and stored in the lines 2i and 2i + 1. The sines and cosines are already multiplied by `scale`. The first loop
	// does the front half. To save line 2i + 1 from being written over, it moves it to the place where line count - 1 - 2i has just been read.
	// The second loop finds it there, right beside the other line that it needs.
	for (i = 0; i < half / 2; i++)
	{
		float real;

		imaginary = *last;
		*saved_odd = first[1];
		real = first[0];
		saved_odd -= 2;
		last -= 2;
		first[0] = (float)(real * cosine) - (float)(imaginary * sine);
		first[1] = (float)(real * sine) + (float)(imaginary * cosine);
		first += 2;
		ADVANCE_ANGLE(old_cosine, old_sine)
	}
	for (i = 0; i < half / 2; i++)
	{
		float real;

		real = first[0];
		imaginary = first[1];
		first[0] = (float)(real * cosine) - (float)(imaginary * sine);
		first[1] = (float)(imaginary * cosine) + real * sine;
		first += 2;
		ADVANCE_ANGLE(old_cosine, old_sine)
	}
	codec->fourier_transform(values, bits - 1);
	// The second turn, of number i by the angle -pi / count * i, which also puts the results in order: the real part goes to place 2i, the
	// imaginary part, with the opposite sign, to place count - 1 - 2i. Each round does number i and its partner at the back, half - 1 - i, whose
	// parts go to the places of each other. The angles of the partner and of number i + 1 add up to a right angle, so the sine and the cosine of
	// one serve the other in exchanged roles.
	cosine = 1.0f;
	sine = 0.0f;
	first = values;
	last = &values[count - 2];
	for (i = 0; i < half / 2; i++)
	{
		float front_real, front_imaginary, back_real;

		front_real = first[0];
		front_imaginary = first[1];
		back_real = last[0];
		imaginary = last[1];
		first[0] = (float)(front_real * cosine) - (float)(front_imaginary * sine);
		last[1] = (float)((float)(-sine) * front_real) - (float)(front_imaginary * cosine);
		ADVANCE_ANGLE(old_cosine_2, old_sine_2)
		first[1] = (float)(back_real * cosine) + (float)(imaginary * sine);
		last[0] = (float)((float)(-sine) * back_real) + (float)(imaginary * cosine);
		first += 2;
		last -= 2;
	}
	if (out != 0)
		*out = 0;
	return 0;
}
