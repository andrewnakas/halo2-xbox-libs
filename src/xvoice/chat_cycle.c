// Chat codec: one period of the voice from its harmonics, reading it at any speed, and joining two blocks.
// @flags /O2 /QIf
#include "chat_codec.h"

void *memset(void *, int, unsigned int);

extern const float g_spline_weights[64][4];       // four values for each of 64 positions

// Makes one period of the voice from the levels and phases of its harmonics.
// @retail 0x367b60
void cycle_from_harmonics(const float *amplitudes, const int *phases, int count, float *out, int order, const float *table,
	const float *sines,
	const float *cosines)
{
	int size = 1 << order;
	int i, j;
	float value;

	memset(out, 0, (size + 2) * sizeof(float));
	for (i = 0, j = 2; i < count; i++, j += 2)
	{
		value = amplitudes[i] * table[i];
		out[j] = value * sines[phases[i]];
		out[j + 1] = -(value * cosines[phases[i]]);
	}
	fft_inverse(out, order, k_fft_no_division);
}

// Reads a period of 2^`order` samples again and again, `step` further each time, with a cubic B-spline between them. Returns
// where it ended, as a part of the period. `cycle` needs room for one more value in front and three behind; they are filled in here.
// @retail 0x367920
float cycle_resample(float *out, int count, float *cycle, int order, float step, float start)
{
	int size = 1 << order;
	int mask = (1 << (order + 16)) - 1;
	int increment, position;
	float value;
	const float *from, *factors;

	cycle[size] = cycle[0];
	cycle[size + 1] = cycle[1];
	cycle[size + 2] = cycle[2];
	cycle[-1] = cycle[size - 1];
	increment = (int)(step * 65536.0f);
	position = (int)(size * start * 65536.0f) & mask;
	while (count-- > 0)
	{
		factors = g_spline_weights[(position >> 10) & 63];
		from = cycle + (position >> 16) - 1;
		value = (float)(*from++ * *factors++);
		value += (float)(*from++ * *factors++);
		*out++ = (value + (float)(from[0] * factors[0])) + (float)(from[1] * factors[1]);
		position = (position + increment) & mask;
	}
	return (position >> order) * 1.52587891e-05f;
}

// Fades from the end of one block to the begin of the next and adds that to `out`.
// @retail 0x3676f0
void overlap_add(const float *a, const float *b, int count, int size, float *out)
{
	int rest = size - count;
	int i;
	float step, up, down;

	if (rest & 1)
		*out++ += *a++;
	rest >>= 1;
	for (i = rest; i > 0; i--)
		*out++ += *a++;
	step = count > 0 ? 1.0f / count : 0.0f;
	up = 0.0f;
	down = 1.0f;
	for (i = count; i > 0; i--)
	{
		*out++ += (*a++ * down) + (*b++ * up);
		up += step;
		down -= step;
	}
	for (i = rest; i > 0; i--)
		*out++ += *b++;
}
