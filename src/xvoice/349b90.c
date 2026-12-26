// Low-rate speech codec: Hamming window, scaling, and the length of the window for a pitch.
// @flags /O2 /QIf
#include "nelly_lib.h"

void WindowKernel(float *samples, int count, float a, float b);

void HammingWindowNormSC(float *samples, int count)
{
	float scale = 2.0f / count;

	WindowKernel(samples, count, scale * 0.54f, scale * 0.46f);
}

void ScaleVector(const float *in, int count, float factor, float *out)
{
	for (; count > 0; count--)
		*out++ = factor * *in++;
}

int NellyAdaptiveWindow(float pitch)
{
	if (pitch > 96.0f)
		return 261;
	if (pitch > 88.0f)
		return 241;
	if (pitch > 80.0f)
		return 221;
	if (pitch > 72.0f)
		return 201;
	if (pitch > 64.0f)
		return 181;
	if (pitch > 56.0f)
		return 161;
	if (pitch > 48.0f)
		return 161;
	if (pitch > 40.0f)
		return 161;
	if (pitch > 32.0f)
		return 161;
	return 161;
}
