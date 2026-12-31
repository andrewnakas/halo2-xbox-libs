// The variables that src/wmadec only declares: those that begin empty, and tables that are calculated. The other tables come from the executable:
// from_executable.c.
#include "wmadec_lib.h"
#include "values.h"

// ---- what begins empty

float g_root_exponents[k_exponents], g_root_mantissas[k_mantissas];
dword g_transform_without_sse;

// ---- what is calculated. The sources declare these as constants, so they have other names here, and those for the linker

static const double k_pi = 3.14159265358979323846;

dword filled_low_bits[33] LINKED_AS(g_low_bits);
float filled_gain_powers[19] LINKED_AS(g_gain_powers);
float filled_window_64[64] LINKED_AS(g_window_64), filled_window_128[128] LINKED_AS(g_window_128), filled_window_256[256] LINKED_AS(g_window_256);
float filled_window_512[512] LINKED_AS(g_window_512), filled_window_1024[1024] LINKED_AS(g_window_1024), filled_window_2048[2048] LINKED_AS(g_window_2048);

// For transforms and windows of 64 << n samples: by the size divided by 128. The sizes are powers of two, so the other places are empty.
enum { k_sizes = 6, k_sines = 13 };
static float g_sines[k_sizes][k_sines];
const float *const g_sines_by_size[17] =
{
	[0] = g_sines[0], [1] = g_sines[1], [2] = g_sines[2], [4] = g_sines[3], [8] = g_sines[4], [16] = g_sines[5],
};

CALCULATED(uint32_t, g_low_bits, filled_low_bits, 33, 0x392830)
CALCULATED(float, g_gain_powers, filled_gain_powers, 19, 0x39b630)
CALCULATED(float, g_window_64, filled_window_64, 64, 0x39afc8)
CALCULATED(float, g_window_128, filled_window_128, 128, 0x39adc8)
CALCULATED(float, g_window_256, filled_window_256, 256, 0x39a9c8)
CALCULATED(float, g_window_512, filled_window_512, 512, 0x39a1c8)
CALCULATED(float, g_window_1024, filled_window_1024, 1024, 0x3991c8)
CALCULATED(float, g_window_2048, filled_window_2048, 2048, 0x3971c8)
CALCULATED(float, g_sines_64, g_sines[0], 13, 0x39b0c8)
CALCULATED(float, g_sines_128, g_sines[1], 13, 0x39b0fc)
CALCULATED(float, g_sines_256, g_sines[2], 13, 0x39b130)
CALCULATED(float, g_sines_512, g_sines[3], 13, 0x39b164)
CALCULATED(float, g_sines_1024, g_sines[4], 13, 0x39b198)
CALCULATED(float, g_sines_2048, g_sines[5], 13, 0x39b1cc)

// Fills a window in: where two blocks overlap over `size` samples the old one fades out and the new one fades in, along a quarter of a sine wave. The first
// half has a minus, because the samples there are taken off the overlap.
static void make_window(float *window, int size)
{
	for (int i = 0; i < size; i++)
		window[i] = (float)((i < size / 2 ? -1 : 1) * sin((i + 0.5) * k_pi / (2 * size)));
}

// Fills the sines and cosines for one size in, in the order that wmadec_lib.h names: of 1, 3, 4, 8 and 2 times the angle pi / (4 * size), then twice the sine
// of 4 times the angle, and those of 16 times the angle.
static void make_sines(float *sines, int size)
{
	static const int k_times[] = { 1, 3, 4, 8, 2 };
	const double angle = k_pi / (4 * size);

	for (int i = 0; i < 5; i++)
	{
		sines[2 * i] = (float)sin(k_times[i] * angle);
		sines[2 * i + 1] = (float)cos(k_times[i] * angle);
	}
	sines[10] = (float)(2 * sin(4 * angle));
	sines[11] = (float)sin(16 * angle);
	sines[12] = (float)cos(16 * angle);
}

// Every bit is that of the original on any computer: a double has 29 bits more than a float, and none of these numbers is so near to the middle between two
// floats that the last places of `sin` and `cos` could decide.
AT_THE_START(calculate_tables)
{
	float *const windows[k_sizes] = { filled_window_64, filled_window_128, filled_window_256, filled_window_512, filled_window_1024, filled_window_2048 };

	for (int i = 0; i < k_sizes; i++)
	{
		make_window(windows[i], 64 << i);
		make_sines(g_sines[i], 64 << i);
	}
	for (int i = 0; i < 33; i++)
		filled_low_bits[i] = i < 32 ? (1u << i) - 1 : 0xffffffff;
	for (int i = 0; i < 19; i++)
		filled_gain_powers[i] = 1 << (i + 4);
}
