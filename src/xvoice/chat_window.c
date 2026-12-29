// Chat codec: windows. A window is a row of factors for the samples that are transformed: large in the middle, small at both ends.
// @flags /O2 /QIf
#include "chat_codec.h"

double cos(double);

// Multiplies samples by a window of which only the first half is stored; the middle too, if `count` is odd.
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

// Multiplies samples, at least four, by the window a - b cos(2 pi i / (count - 1)), from both ends at once. The cosines are not
// looked up: the next term b cos(..) is always the last one times twice the first cosine, less the one before; three
// variables take turns for that.
// @retail 0x349a10
void window_cosine(float *samples, int count, float a, float b)
{
	float *end = samples + count - 1;
	int half = count >> 1;
	float term_0 = b;
	float cosine = (float)cos(k_two_pi / (count - 1));
	float term_1 = b * cosine;
	float term_2, factor;
	int i;

	cosine += cosine;
	factor = a - term_0;
	*samples++ *= factor;
	*end-- *= factor;
	factor = a - term_1;
	*samples++ *= factor;
	*end-- *= factor;
	for (i = 2; i + 2 < half; i += 3)
	{
		term_2 = (float)(term_1 * cosine) - term_0;
		factor = a - term_2;
		*samples++ *= factor;
		*end-- *= factor;
		term_0 = (float)(term_2 * cosine) - term_1;
		factor = a - term_0;
		*samples++ *= factor;
		*end-- *= factor;
		term_1 = (float)(term_0 * cosine) - term_2;
		factor = a - term_1;
		*samples++ *= factor;
		*end-- *= factor;
	}
	if (i < half)
	{
		term_2 = (float)(term_1 * cosine) - term_0;
		factor = a - term_2;
		*samples++ *= factor;
		*end-- *= factor;
		i++;
		if (i < half)
		{
			term_0 = (float)(term_2 * cosine) - term_1;
			factor = a - term_0;
			*samples++ *= factor;
			*end-- *= factor;
		}
	}
	if (count & 1)
		*samples *= a + b;
}

// Multiplies samples by a Hamming window whose sum is about 1.
// @retail 0x349b90
void window_hamming(float *samples, int count)
{
	float scale = 2.0f / count;

	window_cosine(samples, count, scale * 0.54f, scale * 0.46f);
}

// Tells how many samples the window has for a pitch: at least 161 and two and a half periods, but at most 261, which is less
// than that for a pitch above 104. The equal ends stand here for the compiler only.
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
