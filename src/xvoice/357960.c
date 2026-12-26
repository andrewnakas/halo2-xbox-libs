// Low-rate speech codec: small numeric helpers, linear prediction, warping of a spectrum, peaks.
// @flags /O2 /QIf
#include "nelly_lib.h"

void ScaleVector(const float *in, int count, float factor, float *out);
float fQuadRoot(float value);

void ScaleAndCompress(const float *in, int count, float scale, float *out)
{
	int i;

	if (scale == 0.0f)
		scale = 1.0f;
	else
		scale = 1.0f / scale;
	ScaleVector(in, count, scale, out);
	for (i = 0; i < count; i++)
		out[i] = fQuadRoot(out[i]);
}

// top of the parabola through three values
float QuadraticPeak(float before, float middle, float after, float *height)
{
	float curve = (before + after) * 0.5f - middle;
	float slope = (after - before) * 0.5f;
	float at;

	if (curve != 0.0f)
		at = -(slope / (curve + curve));
	else
		at = 0.0f;
	*height = (at * curve + slope) * at + middle;
	return at;
}

float fLog2(float value)
{
	__asm
	{
		fld value
		fxtract
		faddp st(1), st
		fld1
		fsubp st(1), st
	}
}

float fInvLog2(float value)
{
	int bits;

	__asm
	{
		push eax
		movss xmm0, value
		cvttss2si eax, xmm0
		mov bits, eax
		add eax, 127
		shl eax, 23
		and eax, 0x7f800000
		fld value
		fild bits
		fsubp st(1), st
		fld1
		faddp st(1), st
		fstp bits
		mov ebx, bits
		and ebx, 0x7fffff
		or eax, ebx
		mov bits, eax
		fld bits
		pop eax
	}
}

void NellyDurbin(const float *correlation, int order, float *coefficients, float *reflections, float *error)
{
	float work[19];
	float left = correlation[0];
	float *now, *before, *swap;
	float sum;
	int i, k, j;

	if (left == 0.0f)
		left = 9.99999991e-38f;
	if (order & 1)
	{
		now = work;
		before = coefficients;
	}
	else
	{
		now = coefficients;
		before = work;
	}
	before[0] = 1.0f;
	now[0] = 1.0f;
	for (i = 0; i < order; i++)
	{
		sum = 0.0f;
		j = i + 1;
		for (k = 0; k <= i; k++)
			sum += now[k] * correlation[i + 1 - k];
		sum /= left;
		if (sum > 0.999899983f)
			sum = 0.999899983f;
		else if (sum < -0.999899983f)
			sum = -0.999899983f;
		*reflections++ = sum;
		swap = now;
		now = before;
		before = swap;
		now[i + 1] = -sum;
		for (k = 1, j = i; k <= i; k++, j--)
			now[k] = before[k] - sum * before[j];
		left *= 1.0f - sum * sum;
	}
	*error = left;
}

void NellyWarpSC36(const float *in, float *out)
{
	dword at;
	dword i;

	out += 255;
	at = 256 * 162 + 128;
	for (i = 255; i > 86; i--)
	{
		at -= 162;
		*out-- = in[((((at >> 8) + 65) * i + 209) >> 8) + 29];
	}
	at = 87 * 203 + 128;
	i = 87;
	while (i--)
	{
		at -= 203;
		*out-- = in[at >> 8];
	}
}

float CalcWarpedFreq(float frequency)
{
	if (frequency > 97.0f)
		return (1.40234375f - frequency * 0.00160217285f) * frequency + 1.7890625f;
	return frequency * 1.26953125f;
}

void PeakPick(const float *values, int from, int to, int limit, int *peaks, int *count)
{
	int number = 0;
	int i;

	for (i = from + 1; i < to - 1; i++)
	{
		if (values[i] >= values[i - 1] && values[i] > values[i + 1])
		{
			*peaks++ = i;
			i++;
			number++;
			if (number == limit)
				break;
		}
	}
	*count = number;
}
