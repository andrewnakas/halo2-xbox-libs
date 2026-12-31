// The arithmetic of the assembly with SSE in the speech codec, for native/instead/xvoice: four floats at a time. The console's results come from
// sums of every fourth product, and each step is rounded to a float. In another order a sum has other last bits, so these functions keep the order.
// gcc and clang know such vectors on every processor, and calculate with them in floats, whatever they do with single numbers.
#pragma once

typedef float four __attribute__((vector_size(16)));

static inline four four_load(const float *from)
{
	four v = { from[0], from[1], from[2], from[3] };

	return v;
}

// Four times the same number.
static inline four four_times(float value)
{
	four v = { value, value, value, value };

	return v;
}

static inline void four_store(float *to, four v)
{
	to[0] = v[0];
	to[1] = v[1];
	to[2] = v[2];
	to[3] = v[3];
}

// Adds up the four in the order of the assembly: the first and the third, the second and the fourth, then these two.
static inline float four_sum(four v)
{
	four second_half = { v[2], v[3], v[0], v[0] };
	four odd;

	v += second_half;
	odd = four_times(v[1]);
	v += odd;
	return v[0];
}

// The sum of the products of 16 floats with a filter: one sample between the samples `from`.
static inline float filter_16(const float *from, const float *filter)
{
	four sum = four_times(0.0f);
	int i;

	for (i = 0; i < 16; i += 4)
		sum += four_load(from + i) * four_load(filter + i);
	return four_sum(sum);
}

// Goes on from one place to the next in a search that filters an excitation: `last` is the filtered piece of the place before, with one float in front
// of it; `now` becomes the one that begins one sample earlier, with the new sample `value` in front. Gives the energy of `now` and its product with the
// target. `count` is at least 4 and a multiple of 4.
static inline void filter_next(float *now, const float *last, const float *filter, const float *target, float value, int count, float *energy,
	float *cross)
{
	four squares = four_times(0.0f), products = four_times(0.0f), new_sample = four_times(value);
	int i;

	for (i = 0; i < count; i += 4)
	{
		four v = four_load(filter + i) * new_sample + four_load(last - 1 + i);

		four_store(now + i, v);
		squares += v * v;
		products += v * four_load(target + i);
	}
	*energy = four_sum(squares);
	*cross = four_sum(products);
}

// The sums of the products of `values` with themselves, for four lags from `lag` on, over `count` samples. `values` has three floats more than that.
static inline four correlate_four_lags(const float *values, int lag, int count)
{
	four sum = four_times(0.0f);
	int i;

	for (i = 0; i < count - lag; i++)
		sum += four_load(values + lag + i) * four_times(values[i]);
	return sum;
}
