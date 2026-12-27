// From the spectrum to samples: begin with inverse_transform, at the end.
// @flags /O1 /Oi /Ob1
#include "wmadec_lib.h"

double __cdecl sin(double);
double __cdecl cos(double);
#pragma intrinsic(sin, cos)


#define k_pi 3.141592653589793

// Worded for the compiler: products and differences in parentheses. Without them it sorts sums of products another way.
#define TIMES(a, b) ((a) * (b))
#define MINUS(a, b) ((a) - (b))

// The fast Fourier transform of 2 ^ bits complex numbers, in place. Does without SSE.
// @retail 0x390ef1
void __stdcall fourier_transform(float *values, long bits)
{
	long count = 1 << bits;
	long size = count * 2;
	long step = size;
	long half;
	double angle = 1.0 / count;
	float x;
	float cosine = (float)cos(angle * k_pi);
	float twice = (float)(sin((float)(angle * -k_pi)) * 2);
	float sine = twice * 0.5f;
	float w, y, z;

	// each pass takes sums and differences of numbers that lie `half` apart, and turns the differences
	while (step > 4)
	{
		long i, j;

		half = step >> 1;
		w = 1.0f;
		x = 0.0f;
		y = 1.0f - TIMES(sine, twice);
		z = TIMES(twice, cosine);
		sine = z;
		cosine = y;
		twice = z + z;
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
			q[-1] = TIMES(a, y) - TIMES(b, z);
			q[0] = TIMES(a, z) + TIMES(b, y);
		}
		for (j = 4; j < half; j += 4)
		{
			long i;

			w -= TIMES(twice, z);
			x += TIMES(twice, y);
			y -= TIMES(twice, x);
			z += TIMES(twice, w);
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
				q[-1] = TIMES(a, w) - TIMES(b, x);
				q[0] = TIMES(a, x) + TIMES(b, w);
				p++;
				q++;
				a = MINUS(*p, *q);
				*p += *q;
				p++;
				q++;
				b = MINUS(*p, *q);
				*p += *q;
				q[-1] = TIMES(a, y) - TIMES(b, z);
				q[0] = TIMES(a, z) + TIMES(b, y);
			}
		}
		step = half;
	}
	// the last pass turns nothing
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
	// puts the numbers in order: each goes to the place whose number has the same bits backwards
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
				a = *p;
				*p = *q;
				*q = a;
				p++;
				q++;
				a = *p;
				*p = *q;
				*q = a;
				p += count + 1;
				q += count + 1;
				a = *p;
				*p = *q;
				*q = a;
				p++;
				q++;
				a = *p;
				*p = *q;
				*q = a;
			}
			p = &values[i + 2];
			q = &values[j + count];
			a = *p;
			*p = *q;
			*q = a;
			p++;
			q++;
			a = *p;
			*p = *q;
			*q = a;
			k = middle;
			while (k <= j)
			{
				j -= k;
				k /= 2;
			}
			j += k;
		}
	}
}

// The same for memory at a multiple of 16 bytes, two complex numbers at a time; other memory goes to fourier_transform. The sines
// and cosines come from one angle by doubling it.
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
pass:
		// st(0) = twice the sine, st(1) = the sine, st(2) = the cosine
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
		// the last pass: neighbours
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

// Turns the spectrum of a block into its samples, in place: the inverse MDCT, by way of a Fourier transform of half as many
// complex numbers. The results are as many as the lines; the functions in output.c run through them forth and back to get twice
// as many. `out`, which may be null, gets 0. Returns 0.
// @retail 0x3913cd
long __stdcall inverse_transform(s_codec *codec, float *values, float scale, long *out)
{
	long count = codec->block_samples;
	long half = count / 2;
	long bits, quarter, i;
	const float *table;
	double gain;
	float *first, *last, *middle;
	float a, b, c, d, cosine, sine, old_cosine, old_sine, twice, next_cosine, next_sine;
	float outer_cosine, outer_sine;

	GET_LOG(bits, count);
	gain = scale;
	cosine = (float)gain;
	first = values;
	last = &values[count - 1];
	middle = &values[count - 1];
	if (count >= 64 && count <= 2048)
	{
		table = g_sines_by_size[count >> 7];
		scale = cosine;
		cosine *= table[_cos_1];
		sine = (float)(-scale * table[_sin_1]);
		old_cosine = (float)(scale * table[_cos_3]);
		old_sine = (float)(scale * table[_sin_3]);
		outer_cosine = table[_cos_4];
		outer_sine = table[_sin_4];
		twice = -table[_twice_sin_4];
	}
	else
	{
		float size = (float)count, *where = &size;
		double period = 1.0f / *where;
		double angle = (float)(period * (-k_pi / 4));

		cosine = (float)((float)cos(angle) * cosine);
		sine = (float)(sin(angle) * gain);
		angle = (float)(period * (k_pi * 3 / 4));
		old_cosine = (float)(cos(angle) * gain);
		old_sine = (float)(sin(angle) * gain);
		angle = (float)(period * -k_pi);
		twice = (float)(sin(angle) * 2);
		outer_cosine = (float)cos(angle);
		outer_sine = (float)(twice * -0.5f);
	}
	// Pairs of values, one from the front and one from the back, become complex numbers and are turned by an angle that grows from
	// pair to pair. The oscillator for the angles also brings in `scale`.
	for (i = 0; i < half / 2; i++)
	{
		b = *last;
		*middle = first[1];
		a = first[0];
		middle -= 2;
		last -= 2;
		first[0] = (float)(a * cosine) - (float)(b * sine);
		first[1] = (float)(a * sine) + (float)(b * cosine);
		first += 2;
		next_cosine = old_cosine - (float)(twice * sine);
		next_sine = old_sine + (float)(twice * cosine);
		old_cosine = cosine;
		cosine = next_cosine;
		old_sine = sine;
		sine = next_sine;
	}
	for (i = 0; i < half / 2; i++)
	{
		a = first[0];
		b = first[1];
		first[0] = (float)(a * cosine) - (float)(b * sine);
		first[1] = (float)(b * cosine) + a * sine;
		first += 2;
		next_cosine = old_cosine - (float)(twice * sine);
		next_sine = old_sine + (float)(twice * cosine);
		old_cosine = cosine;
		cosine = next_cosine;
		old_sine = sine;
		sine = next_sine;
	}
	codec->fourier_transform(values, bits - 1);
	// the results are turned once more and put in order, from both ends to the middle
	cosine = 1.0f;
	sine = 0.0f;
	first = values;
	last = &values[count - 2];
	for (i = 0; i < half / 2; i++)
	{
		a = first[0];
		c = first[1];
		d = last[0];
		b = last[1];
		first[0] = (float)(a * cosine) - (float)(c * sine);
		last[1] = (float)((float)(-sine) * a) - (float)(c * cosine);
		next_cosine = outer_cosine - (float)(twice * sine);
		next_sine = outer_sine + (float)(twice * cosine);
		outer_cosine = cosine;
		outer_sine = sine;
		cosine = next_cosine;
		sine = next_sine;
		first[1] = (float)(d * cosine) + (float)(b * sine);
		last[0] = (float)((float)(-sine) * d) + (float)(b * cosine);
		first += 2;
		last -= 2;
	}
	if (out != 0)
		*out = 0;
	return 0;
}
