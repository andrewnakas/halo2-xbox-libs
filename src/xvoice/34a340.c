// Low-rate speech codec: linear prediction from a logarithmic spectrum, and drawing lines through the peaks of a spectrum.
// @flags /O2 /QIf
#include "nelly_lib.h"

void NellyWarpSC36(const float *in, float *out);
float fInvLog2(float value);
float fLog2(float value);
void ippNellyRealInverseFft(float *data, int order, int flag);
void ScaleVector(const float *in, int count, float factor, float *out);
void NellyDurbin(const float *correlation, int order, float *coefficients, float *reflections, float *error);

static __inline int round_to_int(float value)
{
	int result;

	__asm fld value
	__asm fistp result
	return result;
}

void LogEnvelopeToAs(float *envelope, int order, float *gain, float *coefficients, float *reflections)
{
	float spectrum[130];
	float error;
	float *out;
	int i;

	NellyWarpSC36(envelope, envelope);
	out = spectrum;
	for (i = 0; i < 256; i += 4)
	{
		*out++ = fInvLog2(envelope[i]);
		*out++ = 0.0f;
	}
	spectrum[128] = fInvLog2(envelope[255]);
	spectrum[129] = 0.0f;
	ippNellyRealInverseFft(spectrum, 7, 2);
	ScaleVector(spectrum, order, 0.999998987f, spectrum);
	NellyDurbin(spectrum, order, coefficients, reflections, &error);
	*gain = fLog2(error) * 0.5f;
}

void linearinterp(float spacing, float *envelope, int count)
{
	float work[328];
	float last = (float)(count - 1);
	float position, slope;
	float *positions;
	int *indices;
	int number, i, k;

	number = (int)(last / spacing) + 1;
	if (number > 80)
		number = 80;
	positions = work + number + 4;
	indices = (int *)(work + number * 2 + 8);
	position = 0.0f;
	for (i = 0; i < number; i++)
	{
		k = round_to_int(position);
		work[i] = fLog2(envelope[k]);
		positions[i] = position;
		indices[i] = k;
		position += spacing;
	}
	work[number] = fLog2(envelope[count - 1]);
	positions[number] = last;
	indices[number] = count;
	number++;
	for (i = 1; i < number; i++)
	{
		slope = (work[i] - work[i - 1]) / (positions[i] - positions[i - 1]);
		for (k = indices[i - 1]; k < indices[i]; k++)
			envelope[k] = (k - positions[i - 1]) * slope + work[i - 1];
	}
}
