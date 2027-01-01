// How well a pitch fits the spectrum of a frame.
//
// The C version of the assembly in src/xvoice/chat_pitch_list.c, whose other functions choose among the scores.
#include <math.h>
#include "codecs.h"

#define k_circle 256                        // samples per cycle in g_circle
#define k_spectrum_circle 512               // bins per 8000 Hz at the codec sample rate
#define k_tiny 1e-16f                       // initial value of both sums and floor for each peak score

extern const float g_circle[k_circle + k_circle / 4];
extern const short g_pitches_times_64[k_pitch_count];
extern const int g_pitch_distances[k_pitch_count];

// Track harmonics in units of 1/4096 of a spectrum bin. Track peaks in units of 1/32768 of a harmonic interval.
// The low 15 bits of a peak position give its phase in that interval.
#define k_place_bits 12
#define k_harmonic_distance 0x8000

// Scores a pitch by matching harmonics to spectral peaks. Each harmonic owns the interval halfway to its neighbors.
// Weight each peak by 1 + cos(phase), from 2 at the harmonic to 0 at the boundary. Keep the highest weighted level p.
// For level m at the rounded harmonic bin, sum p*m and m*m separately from k_tiny. Scale half the first sum minus 3/8 of the second.
// `distance` is the harmonic spacing in 1/4096 bins. Multiplying a bin by `times_64` maps it into peak units
// because (512 / pitch) * (pitch * 64) = 32768.
static float rate(int distance, int times_64, const int *peaks, const float *levels, int count, float scale)
{
	const float *cosine = g_circle + k_circle / 4;
	float products = k_tiny, squares = k_tiny;
	int window_end = k_harmonic_distance / 2, position = distance + (1 << k_place_bits) / 2, harmonic;

	// Skip peaks below the first window. The half-bin bias in position rounds each harmonic to its nearest bin.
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

// Scores a pitch period in samples. Use the codec's range of 8 to 160 samples.
// Round the period separately to 128ths for harmonic spacing and 64ths for peak phase.
// Supply increasing peak indices ending in 0x7fff. This marker ends the search. The code ignores `peak_count`.
// `levels` must cover all actual peaks and all bins below `count`.
// Stands for pitch_rate (0x366890).
float pitch_rate(float pitch, const int *peaks, int peak_count, const float *levels, int count, float scale)
{
	int period_128ths = (int)rint(pitch * 128.0);
	int distance = (k_spectrum_circle << k_place_bits) * 128 / period_128ths;

	(void)peak_count;
	return rate(distance, (int)rint(pitch * 64.0), peaks, levels, count, scale);
}

// Scores all 89 pitches using precomputed spacings and periods. The peak list has the same end marker as in pitch_rate.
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
