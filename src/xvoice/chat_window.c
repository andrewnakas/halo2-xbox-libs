// Chat codec: windows for the samples that are transformed.
// @flags /O2 /QIf
#include "chat_codec.h"

double cos(double);

// Multiplies samples with a window of which only the first half is stored.
// @retail 0x349880
void window_symmetric(const float *in, const float *window, float *out, int count)
{
	int half = count >> 1;
	const float *in_end = in + count - 1;
	float *out_end = out + count - 1;

	for (; half > 0; half--)
	{
		*out++ = *in++ * *window;
		*out_end-- = *in_end-- * *window++;
	}
	if (count & 1)
		*out = *in * *window;
}

// Multiplies samples with the window a - b cos(2 pi i / (count - 1)).
// @retail 0x349a10
void window_cosine(float *samples, int count, float a, float b)
{
	float *end = samples + count - 1;
	int half = count >> 1;
	float x = b;
	float cosine = (float)cos(k_two_pi / (count - 1));
	float y = b * cosine;
	float z, factor;
	int i;

	cosine += cosine;
	factor = a - x;
	*samples++ *= factor;
	*end-- *= factor;
	factor = a - y;
	*samples++ *= factor;
	*end-- *= factor;
	for (i = 2; i + 2 < half; i += 3)
	{
		z = (float)(y * cosine) - x;
		factor = a - z;
		*samples++ *= factor;
		*end-- *= factor;
		x = (float)(z * cosine) - y;
		factor = a - x;
		*samples++ *= factor;
		*end-- *= factor;
		y = (float)(x * cosine) - z;
		factor = a - y;
		*samples++ *= factor;
		*end-- *= factor;
	}
	if (i < half)
	{
		z = (float)(y * cosine) - x;
		factor = a - z;
		*samples++ *= factor;
		*end-- *= factor;
		i++;
		if (i < half)
		{
			x = (float)(z * cosine) - y;
			factor = a - x;
			*samples++ *= factor;
			*end-- *= factor;
		}
	}
	if (count & 1)
		*samples *= a + b;
}

// Multiplies samples with a Hamming window whose sum is about 1.
// @retail 0x349b90
void window_hamming(float *samples, int count)
{
	float scale = 2.0f / count;

	window_cosine(samples, count, scale * 0.54f, scale * 0.46f);
}

// How many samples the window has for a pitch: at least two and a half periods, but 261 at most, which is less than that for a pitch
// above 104. 161 at least.
// @retail 0x349c50
int window_length_for_pitch(float pitch)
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
