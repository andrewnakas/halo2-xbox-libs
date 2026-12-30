// How well a pitch fits the spectrum of a frame.
//
// The C version of the assembly in src/xvoice/chat_pitch_list.c, whose other functions choose among the scores.
#include <math.h>
#include "codecs.h"

#define k_circle 256                        // entries of the cosine for a circle
#define k_spectrum_circle 512               // this many places of the spectrum are 8000 Hz: the harmonics of a pitch are 512 / pitch places apart
#define k_tiny 1e-16f                       // where the sums begin, so that they are never 0

extern const float g_circle[k_circle + k_circle / 4];
extern const short g_pitches_times_64[k_pitch_count];
extern const int g_pitch_distances[k_pitch_count];

// Places are whole numbers that count small parts. Those of the harmonics count 4096ths of a place in the spectrum. Those of the peaks count 32768ths
// of the distance from one harmonic to the next, so that their lower 15 bits say where a peak lies between two harmonics.
#define k_place_bits 12
#define k_harmonic_distance 0x8000

// Gives a pitch, the length of a period in samples, a score: how well its harmonics meet the peaks of the spectrum. Each harmonic below place `count`
// looks at the peaks up to half way to its neighbors: a peak counts with its level times 1 plus a cosine, which is 2 at the harmonic and 0 half
// way to the next, and the best one is taken. With p for that and m for the level at the harmonic itself, the score is the sum of
// p * m / 2 - m * m * 3 / 8 over all harmonics, times `scale`.
// distance: from one harmonic to the next, in 4096ths. times_64: the pitch times 64; a place times that is in 32768ths of the distance, since
// 512 / pitch places times it are 32768.
static float rate(int distance, int times_64, const int *peaks, const float *levels, int count, float scale)
{
	const float *cosine = g_circle + k_circle / 4;
	float products = k_tiny, squares = k_tiny;
	int window_end = k_harmonic_distance / 2, position = distance + (1 << k_place_bits) / 2, harmonic;

	// Half way to the first harmonic its window begins. The peaks in front of it do not count.
	while (*peaks * times_64 < window_end)
	{
		peaks++;
	}
	for (; (harmonic = position >> k_place_bits) < count; position += distance)
	{
		float best = k_tiny, level = levels[harmonic];

		window_end += k_harmonic_distance;
		for (; *peaks * times_64 < window_end; peaks++)
		{
			int part = *peaks * times_64 % k_harmonic_distance;      // where the peak lies between two harmonics
			float value = (cosine[part * k_circle / k_harmonic_distance] + 1.0f) * levels[*peaks];

			best = best > value ? best : value;
		}
		products += best * level;
		squares += level * level;
	}
	return (products * 0.5f - squares * 0.375f) * scale;
}

// Gives a pitch a score. `peaks` has the places of the peaks, rising, and behind them one of 7fffh, which ends the search; `peak_count` is not
// used. `levels` has a value for each of these places and for those below `count`. The pitch must be above 1/128, or it is 0 when it is rounded to
// 64ths, and the search never ends; those of the codec lie between 8 and 160.
// Stands for pitch_rate (0x366890).
float pitch_rate(float pitch, const int *peaks, int peak_count, const float *levels, int count, float scale)
{
	int distance = (k_spectrum_circle << k_place_bits) * 128 / (int)rint(pitch * 128.0);

	(void)peak_count;
	return rate(distance, (int)rint(pitch * 64.0), peaks, levels, count, scale);
}

// Gives all pitches of the table a score, as pitch_rate does.
// Stands for pitch_rate_all (0x3669a0).
void pitch_rate_all(float *scores, const int *peaks, int peak_count, const float *levels, int count, float scale)
{
	int i;

	(void)peak_count;
	for (i = 0; i < k_pitch_count; i++)
	{
		scores[i] = rate(g_pitch_distances[i], g_pitches_times_64[i], peaks, levels, count, scale);
	}
}
