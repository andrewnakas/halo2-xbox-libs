// Chat codec: one period of the voice from its harmonics, reading it at any speed, and joining two blocks.
// @flags /O2 /QIf
#include "chat_codec.h"

void *memset(void *, int, unsigned int);

#define k_spline_bits 6
#define k_spline_positions 64                     // between two samples: 2^k_spline_bits
#define k_fraction_bits 16                        // of a position in the period
#define k_one_sample 65536.0f                     // 2^k_fraction_bits

extern const float g_spline_weights[k_spline_positions][4]; // of the four neighbors

// Makes one period of the voice, 2^`order` samples, from the levels and phases of its harmonics; `out` needs room for two values
// more. `phases` are places in the tables of `sines` and `cosines`. `corrections` makes the upper harmonics louder, by as much
// as the spline in cycle_resample takes from them.
// @retail 0x367b60
void cycle_from_harmonics(const float *amplitudes, const int *phases, int count, float *out, int order, const float *corrections,
	const float *sines, const float *cosines)
{
	int size = 1 << order;
	int i, j;
	float value;

	memset(out, 0, (size + 2) * sizeof(float));
	for (i = 0, j = 2; i < count; i++, j += 2)
	{
		value = amplitudes[i] * corrections[i];
		out[j] = value * sines[phases[i]];
		out[j + 1] = -(value * cosines[phases[i]]);
	}
	fft_inverse(out, order, k_fft_no_division);
}

// Writes `count` samples by reading the same period of 2^`order` samples repeatedly. Each step advances by `step` input samples. A cubic B-spline
// combines four neighboring samples with weights that depend on the position between samples. `start` and the returned position are fractions of
// one period. `cycle` needs room for one extra value before the period and three after it. This function fills them in.
// @retail 0x367920
float cycle_resample(float *out, int count, float *cycle, int order, float step, float start)
{
	int size = 1 << order;
	int mask = (1 << (order + k_fraction_bits)) - 1;
	int increment, position;
	float value;
	const float *from, *factors;

	cycle[size] = cycle[0];
	cycle[size + 1] = cycle[1];
	cycle[size + 2] = cycle[2];
	cycle[-1] = cycle[size - 1];
	increment = (int)(step * k_one_sample);
	position = (int)(size * start * k_one_sample) & mask;
	while (count-- > 0)
	{
		factors = g_spline_weights[(position >> (k_fraction_bits - k_spline_bits)) & (k_spline_positions - 1)];
		from = cycle + (position >> k_fraction_bits) - 1;
		value = (float)(*from++ * *factors++);
		value += (float)(*from++ * *factors++);
		*out++ = (value + (float)(from[0] * factors[0])) + (float)(from[1] * factors[1]);
		position = (position + increment) & mask;
	}
	return (position >> order) * (1.0f / k_one_sample);
}

// Fades from the end of one block to the beginning of the next and adds that to `out`. Of `size` samples `count` in the
// middle are faded; those in front are taken from `a` alone, those after from `b`.
// @retail 0x3676f0
void overlap_add(const float *a, const float *b, int count, int size, float *out)
{
	int rest = size - count;
	int i;
	float step, up, down;

	if (rest & 1)
		*out++ += *a++;
	rest >>= 1;                          // from here on those on one side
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
