// Line spectral frequencies, another form of a prediction filter that can be interpolated and coded without making the filter
// unstable: lpc_to_lsf turns a filter into them, lsf_to_lpc turns them back. The other functions interpolate them, keep them
// in order, and use them for the encoder.
// @flags /O1 /Oi
#include "wmav_functions.h"

void *memcpy(void *, const void *, unsigned int);
double fabs(double);
double cos(double);
#pragma intrinsic(memcpy, fabs, cos)

#define k_pi 3.141592741f
#define k_two_pi 6.283185482f
#define k_one_by_two_pi 0.159154937f
#define k_steps_10 200                                    // steps from 0 to pi in which lpc_to_lsf looks for roots, order 10
#define k_steps_16 320

extern const float g_lsf_means[4][16];  // mean line spectral frequencies, a row for each sample rate from 8000 to 22050 Hz
extern const float g_cosines_10[k_steps_10][5];  // cosines for order 10
extern const float g_cosines_16[k_steps_16][8];  // for order 16

// Interpolates between the line spectral frequencies of two frames; `weight` is the share of `to`, 0 to 1.
// @retail 0x343193
void lsf_interpolate(float *out, const float *from, const float *to, float weight, word order)
{
	short i;

	for (i = 0; i < order; i++)
		out[i] = (float)(1.0 - weight) * from[i] + weight * to[i];
}

// Puts line spectral frequencies in order and, as far as there is room, apart, so that the filter is stable. The first one is at least 0.00075 of
// the sample rate and each next one at least 1/160 above the one before; then the last one is limited to 0.49925. That limit may bring the last
// one close to the one in front of it or below it. Then they are sorted, and the last one may be above the limit after all.
// @retail 0x3432e8
void lsf_stabilize(float *lsf, dword samples_per_second, word count)
{
	float hertz[k_most_order];
	float rate = (float)samples_per_second;
	float distance = (float)(0.00625f * rate);
	float lowest = (float)((float)rate * 0.00075f);
	float highest = (rate) * 0.499249995f;
	float value;
	short i, j;
	word order = MIN(MAX(count, 1), k_most_order);

	for (i = 0; i < order; i++)
		hertz[i] = rate * lsf[i];
	hertz[0] = MAX(hertz[0], lowest);
	for (i = 0; i < order - 1; i++)
		hertz[i + 1] = MAX(hertz[i + 1], hertz[i] + distance);
	hertz[order - 1] = MIN(hertz[order - 1], highest);
	for (i = 0; i < order; i++)
		lsf[i] = 1.0f / rate * hertz[i];
	// The limit of the last one may have broken the order: then sort them
	for (i = 1; i < order; i++)
	{
		if (lsf[i] < lsf[i - 1])
		{
			for (i = 1; i < order; i++)
			{
				value = lsf[i];
				for (j = i - 1; j >= 0 && value < lsf[j]; j--)
					lsf[j + 1] = lsf[j];
				lsf[j + 1] = value;
			}
			break;
		}
	}
}

// Multiplies the factors 1 - 2 * cosine * z + z * z over `count` cosines, which gives one of the two polynomials of
// lsf_to_lpc. The product is symmetric, so only its lower half is written, without the leading 1. One factor more makes each coefficient
// c[j] into c[j] - 2 * cosine * c[j - 1] + c[j - 2]; for the middle one c[j] is the same as c[j - 2], hence twice that.
// @retail 0x3431d5
static void lsf_expand_polynomial(const float *cosines, float *coefficients, int count)
{
	short i, j;
	float b;

	b = -(2.0f * cosines[0]);
	coefficients[0] = b;
	b = -(2.0f * cosines[1]);
	coefficients[1] = b * coefficients[0] + 2.0f;
	coefficients[0] -= 2.0f * cosines[1];
	for (i = 2; i < count; i++)
	{
		b = -(2.0f * cosines[i]);
		coefficients[i] = 2.0f * coefficients[i - 2] + b * coefficients[i - 1];
		for (j = i - 1; j > 1; j--)
			coefficients[j] = (b * coefficients[j - 1] + coefficients[j]) + coefficients[j - 2];
		coefficients[1] = b * coefficients[0] + coefficients[1] + 1.0f;
		coefficients[0] -= 2.0f * cosines[i];
	}
}

// Turns line spectral frequencies into a prediction filter of `order` coefficients, 10 or 16 in this codec; for an odd order it
// does nothing. The first, third and so on give one polynomial, the others the second one; the first is multiplied by 1 + z, the
// second by 1 - z, and the filter is half of their sum.
// @retail 0x343441
void lsf_to_lpc(const float *lsf, float *filter, int order)
{
	float even[8], odd[8], sum[8], difference[8];
	int half;
	int i;

	if (order % 2 == 0)
	{
		half = order / 2;
		for (i = 0; i < half; i++)
		{
			even[i] = (float)cosine(lsf[2 * i] * k_two_pi);
			odd[i] = (float)cosine(lsf[2 * i + 1] * k_two_pi);
		}
		lsf_expand_polynomial(even, sum, half);
		lsf_expand_polynomial(odd, difference, half);
		// times 1 + z and 1 - z; the two arrays serve again for the results
		even[0] = sum[0] + 1.0f;
		odd[0] = difference[0] - 1.0f;
		for (i = 1; i < half; i++)
		{
			even[i] = sum[i - 1] + sum[i];
			odd[i] = difference[i] - difference[i - 1];
		}
		for (i = 0; i < half; i++)
		{
			filter[i] = (odd[i] + even[i]) * 0.5f;
			filter[order - 1 - i] = (even[i] - odd[i]) * 0.5f;
		}
	}
}

// Computes the value of one of the two polynomials of lpc_to_lsf at an angle a, whose cosine is `x`: cos(n * a) + polynomial[0] * cos((n - 1) * a)
// + ... + polynomial[n - 1], where n is half the order. The cosines come one from another by the recurrence of Chebyshev's polynomials. In C:
//
//	sum = polynomial[n - 1];
//	before = 1;                         // cos(0)
//	cosine = x;                         // cos(a)
//	for (i = n - 2; i >= 0; i--)
//	{
//		sum += cosine * polynomial[i];
//		next = 2 * x * cosine - before;
//		before = cosine;
//		cosine = next;
//	}
//	return sum + cosine;
// @asm 0x34f788
// @retail 0x34f788
float chebyshev_value(float x, const float *polynomial, int order)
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
		fld x                   // on the stack of floats now, the top first: cosine, before, sum
	next:
		fld st(0)
		fmul dword ptr [ebx]
		sub ebx, 4
		dec ecx
		faddp st(3), st         // sum += cosine * polynomial[i]
		fxch st(1)
		fld x
		fmul st, st(2)
		fadd st, st(0)
		fsubp st(1), st
		fchs                    // the top is 2 * x * cosine - before, and cosine is the second
		jne next
		faddp st(2), st         // sum += cosine; the rest goes, and the sum is the result
		fstp st(0)
	}
}

// Finds the root between the last two steps in lpc_to_lsf: where a straight line between the two values crosses 0, and then, if the value
// there (`reference`, for the moment) is more than 0.00001 from 0, the same once more between that place and the end on the other side.
// `angle` becomes the root.
#define FIND_ROOT(order) \
	here_magnitude = (float)fabs(here); \
	before_magnitude = (float)fabs(before); \
	distance_back = step * here_magnitude / (before_magnitude + here_magnitude); \
	interval_end = (i - 1) * step; \
	angle = interval_end - distance_back; \
	reference = chebyshev_value((float)cos(angle), polynomial, order); \
	if (fabs(reference) > 0.00001f) \
	{ \
		if (reference * before > 0.0f) \
		{ \
			before = reference; \
			middle_magnitude = (float)fabs(reference); \
			angle = interval_end - ((here_magnitude * distance_back) / (middle_magnitude + here_magnitude)); \
		} \
		else \
		{ \
			here = reference; \
			middle_magnitude = (float)fabs(reference); \
			angle = (((step - distance_back) * before_magnitude) / (middle_magnitude + before_magnitude)) + (i - 2) * step; \
		} \
	}

// ---- pieces of the assembly in lpc_to_lsf: the value of a polynomial at a step. esi is the step's row in the table of cosines, edi the polynomial

// Lead to the row of step number eax, for order 10 and for order 16.
#define FIND_ROW_10 \
	__asm mov ecx, 20 \
	__asm mul ecx \
	__asm lea ebx, g_cosines_10 \
	__asm lea esi, [ebx + eax] \
	__asm mov edi, polynomial
#define FIND_ROW_16 \
	__asm shl eax, 5 \
	__asm lea ebx, g_cosines_16 \
	__asm lea esi, [ebx + eax] \
	__asm mov edi, polynomial

// The value is cosine 0, whose coefficient is 1, plus the products of cosine n and coefficient n - 1, plus the last coefficient. PRODUCT puts such a
// product on the stack of floats, ADD_PRODUCT adds it to what is there.
#define PRODUCT(n) \
	__asm fld dword ptr [esi + n * 4] \
	__asm fmul dword ptr [edi + n * 4 - 4]
#define ADD_PRODUCT(n) \
	PRODUCT(n) \
	__asm faddp st(1), st

// ----

// Turns a prediction filter into its line spectral frequencies, as fractions of the sample rate. They are the angles at which
// one of two polynomials is 0, taken in turn; the search goes over a table of cosines in small steps. If not all of them are
// found, `lsf` gets the ones of the call before (`previous`), which the caller must have set before the first call; else `previous` becomes
// the new ones. Returns 0 in both cases, and k_wmav_unexpected for an order that is neither 10 nor 16.
// @retail 0x34f7c2
int lpc_to_lsf(const float *filter, float *lsf, float *previous, int order)
{
	float difference[8];
	float sum[8];
	float step, before, reference, here;
	float distance_back, interval_end, angle, before_magnitude, here_magnitude, middle_magnitude;
	float *polynomial;
	int steps, found, half;
	int i;

	if (order != 10 && order != 16)
		return k_wmav_unexpected;
	steps = k_steps_10;
	if (order == 16)
		steps = k_steps_16;
	// 1. The two polynomials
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
	distance_back = k_pi;
	step = distance_back / steps;
	// 2. Step by step from angle 0 to the last step in front of pi. `before` is the value at the last step, `here` at this one, `reference` the
	// one where the search for this root began: if the sign of `here` differs from it, the root lies between the last two steps. The next root
	// belongs to the other polynomial, whose search begins at the last step. Each step has a row of the table: the cosines of the angle's
	// multiples, 5 floats (20 bytes) for order 10 and 8 (32 bytes, a shift by 5) for order 16. The two branches do the same, one for each order.
	if (order == 10)
	{
		reference = before = chebyshev_value(1.0f, polynomial, order);
		for (i = 1; i < steps;)
		{
			// `here`: the row of the table times the polynomial; i goes on to the next step
			__asm
			{
				mov eax, i
				FIND_ROW_10
				fld dword ptr [esi]
				PRODUCT(1)
				mov eax, i
				faddp st(1), st
				PRODUCT(2)
				inc eax
				faddp st(1), st
				PRODUCT(3)
				mov i, eax
				faddp st(1), st
				ADD_PRODUCT(4)
				fadd dword ptr [edi + 16]
				fstp here
			}
			if (reference * here > 0.0f)
				before = here;
			else
			{
				FIND_ROOT(10)
				lsf[found++] = (float)(angle * k_one_by_two_pi);
				if (found >= 10)
					break;
				// the other polynomial, from the same step on; that is i - 1 by now
				polynomial = polynomial == difference ? sum : difference;
				__asm
				{
					mov eax, i
					dec eax
					FIND_ROW_10
					fld dword ptr [esi]
					ADD_PRODUCT(1)
					ADD_PRODUCT(2)
					ADD_PRODUCT(3)
					ADD_PRODUCT(4)
					fadd dword ptr [edi + 16]
					fst reference
					fstp before
				}
			}
		}
	}
	else
	{
		reference = before = chebyshev_value(1.0f, polynomial, order);
		for (i = 1; i < steps;)
		{
			// `here`: the row of the table times the polynomial; i goes on to the next step
			__asm
			{
				mov eax, i
				FIND_ROW_16
				fld dword ptr [esi]
				PRODUCT(1)
				mov eax, i
				faddp st(1), st
				PRODUCT(2)
				inc eax
				faddp st(1), st
				PRODUCT(3)
				mov i, eax
				faddp st(1), st
				ADD_PRODUCT(4)
				ADD_PRODUCT(5)
				ADD_PRODUCT(6)
				ADD_PRODUCT(7)
				fadd dword ptr [edi + 28]
				fstp here
			}
			if (reference * here > 0.0f)
				before = here;
			else
			{
				FIND_ROOT(order)
				lsf[found++] = (float)(angle * k_one_by_two_pi);
				if (found >= order)
					break;
				// the other polynomial, from the same step on; that is i - 1 by now
				polynomial = polynomial == difference ? sum : difference;
				__asm
				{
					mov eax, i
					dec eax
					FIND_ROW_16
					fld dword ptr [esi]
					ADD_PRODUCT(1)
					ADD_PRODUCT(2)
					ADD_PRODUCT(3)
					ADD_PRODUCT(4)
					ADD_PRODUCT(5)
					ADD_PRODUCT(6)
					ADD_PRODUCT(7)
					fadd dword ptr [edi + 28]
					fst reference
					fstp before
				}
			}
		}
	}
	// 3. The result
	if (found < order)
	{
		for (i = 0; i < order; i++)
			lsf[i] = previous[i];
	}
	else
	{
		for (i = 0; i < order; i++)
			previous[i] = lsf[i];
	}
	return 0;
}

// Leaves the function with an error if the encoder has another order or other tables than belong to its sample rate. `row` becomes the row of
// g_lsf_means for this rate.
#define CHECK_LSF_TABLES \
	switch (encoder->samples_per_second) \
	{ \
	case 8000: \
		kind = 0; \
		order = 10; \
		row = 0; \
		break; \
	case 11025: \
		kind = 1; \
		order = 10; \
		row = 1; \
		break; \
	case 16000: \
		kind = 0; \
		order = 16; \
		row = 2; \
		break; \
	case 22050: \
		kind = 1; \
		order = 16; \
		row = 3; \
		break; \
	default: \
		return k_wmav_bad_format; \
	} \
	if (kind != encoder->mean_kind || kind != encoder->prediction_kind || order != encoder->order) \
		return k_wmav_fail;

// Codes the line spectral frequencies of a superframe and makes the filters that the decoder will have. Returns k_wmav_bad_format
// for an unknown sample rate, k_wmav_fail if the encoder has another order or other tables than belong to its rate, else the
// result of lsf_quantize.
// @retail 0x343748
HRESULT encoder_quantize_lsf(s_wmav_encoder *encoder)
{
	word kind, order;
	int row;                  // not used here

	CHECK_LSF_TABLES
	return lsf_quantize((short)encoder->samples_per_second, encoder->order, encoder->lsf_widths, encoder->lsf_indices, encoder->superframe_frames,
		encoder->lsfs, encoder->quantized_lsfs, encoder->filters, encoder->quantized_filters, encoder->last_quantized_lsf);
}

// Forgets the line spectral frequencies of the superframe before: the mean stands in for them. Errors as in encoder_quantize_lsf.
// @retail 0x3437f1
HRESULT encoder_reset_last_lsf(s_wmav_encoder *encoder)
{
	word kind, order;
	int row;

	CHECK_LSF_TABLES
	memcpy(encoder->last_quantized_lsf, g_lsf_means[row], encoder->order * sizeof(float));
	return k_wmav_ok;
}
