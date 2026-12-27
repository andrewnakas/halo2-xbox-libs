// The values of a block made into the spectrum: the weights stretched over a block of another size, values multiplied and noise
// mixed in; the transform back to samples; the line spectrum (LSP) form of the weights.
// @flags /O1 /Oi /Ob1
// @symbol __CIpow 0x372d48
#include "wmadec_lib.h"

double __cdecl sqrt(double);
double __cdecl pow(double, double);
double __cdecl sin(double);
double __cdecl cos(double);
#pragma intrinsic(sqrt, pow, sin, cos)

extern const float data_39b248[], data_39b364[];
extern const float *const g_sines_by_size[];
extern const float data_3a0308[][16], data_3a0348[];
extern float data_55f560[0x1000];
extern float data_55f160[0x100];

#define NOISE_SCALE 1.862645149e-9f       // 2^-29

// the number of the highest bit
#define GET_LOG(log, value) for (log = 0; (dword)(value) >> log > 1; log++)

// a product, rounded to float
#define MUL(a, b) ((float)((a) * (b)))

// a product: the parentheses count, without them the compiler sorts sums of products another way
#define TIMES(a, b) ((a) * (b))
#define MINUS(a, b) ((a) - (b))

// 10^(x/20) from two tables
__forceinline float get_power(long x)
{
	if (x <= 0)
	{
		if (x < -72)
			x = -71;
		return *(data_39b248 - x) / (float)(1 << (-x >> 2));
	}
	if (x >= 50)
		x = 50;
	return data_39b364[x] * (float)(1 << (x >> 2));
}

// a line of the older block in the lines of this one
__forceinline long map_line(long line, long log)
{
	if (log > 6)
		return (line + (1 << (log - 7))) >> (log - 6);
	return line << (6 - log);
}

// x^(-1/4)
__forceinline float get_root(float x)
{
	long bits = *(long *)&x;

	return TIMES(data_55f560[(bits >> 11) & 0xfff], data_55f160[(bits >> 23) & 0xff]);
}

// the next number of a random sequence
__forceinline long get_noise(s_codec *codec)
{
	long value, noise;

	codec->noise_seed = codec->noise_seed * 0x19660d + 0x3c6ef35f;
	value = codec->noise_seed >> 2;
	value += value >> 2;
	noise = value - codec->last_noise;
	codec->last_noise = value;
	return noise;
}

void __stdcall function_390887(s_codec *codec, s_channel *channel)
{
	long *values = channel->field_2c;
	long old_size = codec->next_blocks.sizes[codec->block_index - 1];
	long size = codec->next_blocks.sizes[codec->block_index];
	long ratio, i, j;

	if (old_size > size)
	{
		ratio = old_size / size;
		for (i = 0; i < codec->block_samples; i++)
			values[i] = values[i * ratio];
	}
	else if (old_size < size)
	{
		ratio = size / old_size;
		for (i = codec->block_samples / ratio - 1; i >= 0; i--)
			for (j = 0; j < ratio; j++)
				values[i * ratio + j] = values[i];
	}
}

__forceinline long min_line(long a, long b)
{
	if (a > b)
		a = b;
	return a;
}

__forceinline long get_end(long band, long *edges, long bands, long log, long limit)
{
	long end;

	if (band >= bands)
		return bands;
	end = map_line(edges[band + 1], log);
	if (end > limit)
		end = limit;
	return end;
}

long __stdcall function_39091b(s_codec *codec, s_channel *channel, long *unused)
{
	long i, band = 0, old_band = 0, n = 0, noise_band = 0, line = 0, log = 0;
	short *input = channel->field_0;
	byte *bands = channel->field_8;
	long *steps = (long *)channel->field_10;
	float *weights = (float *)channel->field_c;
	long *levels = channel->field_4;
	long largest = channel->field_34;
	float *to = channel->spectrum;
	s_block_ratio ratio;
	long *edges, *old_edges, *edge;
	long end, stop, count, position;
	double gain;
	float scale, weight;

	ratio.ratio = (codec->field_7c << 6) / codec->next_blocks.sizes[codec->block_index];
	GET_LOG(log, ratio.ratio);
	ratio.log = log;
	count = codec->frame_samples / codec->field_7c;
	GET_LOG(i, count);
	old_edges = codec->all_band_edges + i * 26;
	GET_LOG(i, count);
	ratio.bands = codec->band_counts[i];
	edges = codec->all_band_edges + codec->size_index * 26;
	function_3901ab(codec, channel, edges, old_edges, ratio);
	position = (0 << log) >> 6;
	while (position >= old_edges[old_band + 1])
		old_band++;
	while (edges[band + 1] <= 0)
		band++;
	if (line < codec->first_line)
	{
		gain = codec->gain;
		for (; line < codec->first_line; line++)
			to[line] = (float)(codec->field_340 * (get_noise(codec) * NOISE_SCALE) * pow(10.0, (levels[old_band] - largest) * 0.0625f) * gain);
	}
	while (line < codec->field_3c4)
	{
		position = (line << log) >> 6;
		while (position >= old_edges[old_band + 1])
			old_band++;
		end = get_end(old_band, old_edges, ratio.bands, log, codec->field_3c4);
		scale = function_38c146(codec, channel, old_band);
		for (; line < end; line++, n++)
			to[line] = (input[n] + get_noise(codec) * (NOISE_SCALE * 0.02f)) * scale;
		if (((line + 1) << log) >> 6 >= old_edges[old_band + 1])
			old_band++;
		while (line >= edges[band + 1])
			band++;
	}
	while (line < codec->last_line)
	{
		if (bands[band] == 1)
		{
			weight = MUL(decoder_gain_factor(steps[noise_band]), weights[noise_band]);
			edge = &edges[band + 1];
			stop = *edge < codec->last_line ? *edge : codec->last_line;
			while (line < stop)
			{
				scale = get_power(levels[old_band] - largest) * weight;
				position = (line << log) >> 6;
				while (position >= old_edges[old_band + 1])
					old_band++;
				end = get_end(old_band, old_edges, ratio.bands, log, stop);
				for (; line < end; line++)
					to[line] = scale * (get_noise(codec) * NOISE_SCALE);
				if (((line + 1) << log) >> 6 >= old_edges[old_band + 1])
					old_band++;
			}
			noise_band++;
		}
		else
		{
			position = (line << log) >> 6;
			while (position >= old_edges[old_band + 1])
				old_band++;
			end = get_end(old_band, old_edges, ratio.bands, log, codec->last_line);
			edge = &edges[band + 1];
			if (end > *edge)
				end = *edge;
			scale = function_38c146(codec, channel, old_band);
			for (; line < end; line++, n++)
				to[line] = (input[n] + get_noise(codec) * (NOISE_SCALE * 0.02f)) * scale;
		}
		if (((line + 1) << log) >> 6 >= old_edges[old_band + 1])
			old_band++;
		while (line >= edges[band + 1])
			band++;
	}
	count = codec->block_samples;
	if (line < count)
	{
		stop = ((codec->last_line - 1) << log) >> 6;
		while (stop < old_edges[old_band])
			old_band--;
		scale = function_38c146(codec, channel, old_band) * 0.02f;
		for (; line < count; line++)
			to[line] = scale * (get_noise(codec) * NOISE_SCALE);
	}
	return 0;
}

// the Fourier transform of 2^bits complex values, for memory that is not aligned
void __stdcall function_390ef1(float *values, long bits)
{
	long count = 1 << bits;
	long size = count * 2;
	long step = size;
	long half;
	double angle = 1.0 / count;
	float x;
	float cosine = (float)cos(angle * 3.141592653589793);
	float twice = (float)(sin((float)(angle * -3.141592653589793)) * 2);
	float sine = twice * 0.5f;
	float w, y, z;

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

// The same for memory aligned to 16 bytes, two complex values at a time. The sines and cosines come from one angle by doubling it.
// @asm 0x3911d1
void __stdcall function_3911d1(float *values, long bits)
{
	__asm
	{
		mov esi, values
		mov ecx, bits
		test esi, 0xf
		je aligned
		push ecx
		push esi
		call function_390ef1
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

long __stdcall function_3913cd(s_codec *codec, float *values, float scale, long *out)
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
		table = g_sines_by_size[count>>7];
		scale = cosine;
		cosine *= table[1];
		sine = (float)(-scale * table[0]);
		old_cosine = (float)(scale * table[3]);
		old_sine = (float)(scale * table[2]);
		outer_cosine = table[5];
		outer_sine = table[4];
		twice = -table[10];
	}
	else
	{
		float size = (float)count, *where = &size;
		double period = 1.0f / *where;
		double angle = (float)(period * -0.7853981633974483);

		cosine = (float)((float)cos(angle) * cosine);
		sine = (float)(sin(angle) * gain);
		angle = (float)(period * 2.356194490192345);
		old_cosine = (float)(cos(angle) * gain);
		old_sine = (float)(sin(angle) * gain);
		angle = (float)(period * -3.141592653589793);
		twice = (float)(sin(angle) * 2);
		outer_cosine = (float)cos(angle);
		outer_sine = (float)(twice * -0.5f);
	}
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
	codec->field_400(values, bits - 1);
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

// the sum and the difference polynomial make the polynomial of the filter
void __stdcall function_391656(s_codec *codec, float *a, float *b, float *to, long count)
{
	long i;

	for (i = 1; i <= count / 2; i++)
	{
		to[i - 1] = -((b[i] + a[i]) * 0.5f);
		to[count - i] = -((a[i] - b[i]) * 0.5f);
	}
}

// the product of two symmetrical polynomials with an odd number of coefficients
void __stdcall function_3916ae(s_codec *codec, float *a, long a_count, float *b, long b_count, float *to, long *count)
{
	float product[100];
	long i, j, total;

	for (i = 0; i < a_count && i < b_count; i++)
	{
		product[i] = 0.0f;
		for (j = 0; j <= i; j++)
			product[i] += a[j] * b[i - j];
	}
	total = a_count + b_count;
	for (i = a_count; i < total / 2; i++)
	{
		product[i] = 0.0f;
		for (j = 0; j < a_count; j++)
			product[i] += a[j] * b[i - j];
	}
	*count = total - 1;
	for (i = 0; i < *count / 2; i++)
	{
		to[i] = product[i];
		to[*count - i - 1] = product[i];
	}
	to[*count / 2] = product[*count / 2];
}

// the same for an even number
void __stdcall function_3917c1(s_codec *codec, float *a, long a_count, float *b, long b_count, float *to, long *count)
{
	float product[100];
	long i, j, total;

	for (i = 0; i < a_count && i < b_count; i++)
	{
		product[i] = 0.0f;
		for (j = 0; j <= i; j++)
			product[i] += a[j] * b[i - j];
	}
	total = a_count + b_count;
	for (i = a_count; i < total / 2; i++)
	{
		product[i] = 0.0f;
		for (j = 0; j < a_count; j++)
			product[i] += a[j] * b[i - j];
	}
	*count = total - 1;
	for (i = 0; i < *count / 2; i++)
	{
		to[i] = product[i];
		to[*count - i - 1] = product[i];
	}
}

void __stdcall function_3918c0(s_codec *codec, byte *indices, float *sums, float *differences, long count)
{
	float factor[3];
	float product[100];
	long i, half;
	long terms;

	factor[2] = 1.0f;
	factor[0] = 1.0f;
	product[1] = 1.0f;
	product[0] = 1.0f;
	terms = 2;
	for (i = 0; i < count; i += 2)
	{
		factor[1] = data_3a0308[i][indices[i]];
		function_3917c1(codec, factor, 3, product, terms, product, &terms);
	}
	half = count / 2;
	for (i = 1; i <= count / 2; i++)
		sums[i] = product[i];
	product[0] = 1.0f;
	product[1] = data_3a0308[1][indices[1]];
	product[2] = 1.0f;
	terms = 3;
	for (i = 3; i < count; i += 2)
	{
		factor[1] = data_3a0308[i][indices[i]];
		function_3916ae(codec, factor, 3, product, terms, product, &terms);
	}
	for (i = 1; i <= half; i++)
		differences[i] = product[i] - product[i - 1];
}

void __stdcall function_3919e6(s_codec *codec, byte *indices, float *to, long count)
{
	float sums[12];
	float differences[12];

	function_3918c0(codec, indices, sums, differences, count);
	function_391656(codec, sums, differences, to, count);
}

// the tables of x^(-1/4): one for the mantissa, one for the exponent
void __stdcall function_391a1c(s_codec *codec)
{
	union { float real; long bits; } value;
	long i;

	for (i = 0; i < 0x1000; i++)
	{
		value.bits = (i | 0x7f000) << 11;
		data_55f560[i] = (float)(1.0 / sqrt(sqrt(value.real)));
	}
	for (i = 1; i < 0xff; i++)
	{
		value.bits = i << 23;
		data_55f160[i] = (float)(1.0 / sqrt(sqrt(value.real)));
	}
}

// the response of the filter at i, n - i, n + i and 2n - i; x and y are the sine and the cosine of the angle
void __stdcall function_391a77(long i, const float *filter, float *to, long n, float x, float y)
{
	float difference, sum, a, b, c, d, f, g, h, k, l;
	float double_sine, double_cosine, plus, minus, real, imaginary, last;

	difference = y - x;
	sum = x + y;
	a = TIMES(difference, filter[2]) + TIMES(sum, filter[3]);
	b = TIMES(sum, filter[2]) - TIMES(difference, filter[3]);
	double_sine = TIMES(TIMES(x, y), 2);
	double_cosine = 1.0f - TIMES(TIMES(x, x), 2);
	minus = double_cosine - double_sine;
	plus = double_cosine + double_sine;
	c = TIMES(plus, filter[1]) + TIMES(minus, filter[0]);
	d = TIMES(plus, filter[0]) - TIMES(minus, filter[1]);
	plus = TIMES(double_cosine, x) + TIMES(double_sine, y);
	f = TIMES(double_cosine, y) - TIMES(double_sine, x);
	difference = f - plus;
	sum = f + plus;
	g = TIMES(difference, filter[4]) + TIMES(sum, filter[5]);
	h = TIMES(sum, filter[4]) - TIMES(difference, filter[5]);
	k = filter[6] + filter[7];
	l = filter[6] - filter[7];

	real = (k + g + c + a) * 0.5f;
	imaginary = (l + h + d + b) * 0.5f;
	to[i] = get_root(TIMES(imaginary, imaginary) + TIMES(real, real));
	real = TIMES(b - c - h + k, 0.5f);
	imaginary = TIMES(d + a - g - l, 0.5f);
	to[n - i] = get_root(TIMES(imaginary, imaginary) + TIMES(real, real));
	real = (k - (c + b) + h) * 0.5f;
	imaginary = (a - d - g + l) * 0.5f;
	to[n + i] = get_root(TIMES(imaginary, imaginary) + TIMES(real, real));
	imaginary = (h - d + b - l) * 0.5f;
	last = TIMES(c - a - g + k, 0.5f);
	to[n * 2 - i] = get_root(TIMES(last, last) + TIMES(imaginary, imaginary));
}
