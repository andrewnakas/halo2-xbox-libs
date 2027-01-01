// The variables that the two voice codecs of src/xvoice only declare: those that begin empty, those that point to others, and tables that are calculated. The
// other tables come from the executable, see from_executable.c.
#include "chat_codec.h"
#include "ipps_lib.h"
#include "wmav_lib.h"
#include "values.h"

// ---- what begins empty: the Fourier transforms of the chat codec (chat_fft.c)

s_fft_spec *g_fft_512, *g_fft_256, *g_fft_128, *g_fft_64, *g_fft_512_plain, *g_fft_256_plain, *g_fft_128_plain, *g_fft_64_plain;
byte *g_fft_work;
int g_fft_users;

// ---- what is calculated

int g_frame_steps[] = { k_chat_codec_frame_bytes, k_chat_codec_frame_bytes, 0 };        // a list with the sizes of one packet

enum { k_circle = 256, k_turns = 1024, k_harmonics = 128 };
WRITABLE(float, g_circle, k_circle / 4 + k_circle + 1);                       // a sine from 0 on; a quarter further on it is the cosine
const float *const g_sine_table = writable_g_circle;
const float *const g_cosine_table = writable_g_circle + k_circle / 4;
WRITABLE(float, g_fourier_turns, 2 * (k_turns / 4 + 1));                      // the cosine and the sine of each angle of a quarter
WRITABLE(float, g_cycle_correction, k_harmonics);                             // how much stronger each harmonic is made

CALCULATED(int, g_frame_steps, g_frame_steps, 3, 0x4188a8)
CALCULATED(float, g_circle, writable_g_circle, 321, 0x43aaf8)
CALCULATED(float, g_fourier_turns, writable_g_fourier_turns, 514, 0x42cc88)
CALCULATED(float, g_cycle_correction, writable_g_cycle_correction, 128, 0x43b008)

static const double k_pi = 3.14159265358979323846;

// Returns the sine of `place` steps, of which `circle` make a whole circle. It is brought back to the first quarter, so that it is exactly 0 where it has to be.
static double sine(int place, int circle)
{
	place %= circle;
	if (place > circle / 2)
		return -sine(place - circle / 2, circle);
	return sin(2 * k_pi * (place > circle / 4 ? circle / 2 - place : place) / circle);
}

// Every bit is that of the original on any computer: a double has 29 bits more than a float, and none of these numbers is so near to the middle between two
// floats that the last places of `sin` could decide.
BEFORE_MAIN(calculate_tables)
{
	for (int i = 0; i <= k_circle + k_circle / 4; i++)
		writable_g_circle[i] = (float)sine(i, k_circle);
	for (int i = 0; i <= k_turns / 4; i++)
	{
		writable_g_fourier_turns[2 * i] = (float)sine(k_turns / 4 - i, k_turns);
		writable_g_fourier_turns[2 * i + 1] = (float)sine(i, k_turns);
	}
	// The spline between the samples of a period makes high harmonics weaker, so they are made stronger before: chat_cycle.c
	for (int i = 0; i < k_harmonics; i++)
	{
		double angle = k_pi * (i + 1) / 256, weaker = sin(angle) / angle;
		writable_g_cycle_correction[i] = (float)(0.5 / (weaker * weaker * weaker * weaker));
	}
}

// ---- the code books of the chat codec: which tables belong together. Their lengths are read

#define ARRAYS(type, ...) extern type __VA_ARGS__;
ARRAYS(float, g_voiced_predictor_1[], g_voiced_predictor_2[], g_voiced_predictor_3[], g_voiced_predictor_4[], g_voiced_predictor_5[])
ARRAYS(float, g_unvoiced_predictor_1[], g_unvoiced_predictor_2[], g_unvoiced_predictor_3[], g_unvoiced_predictor_4[], g_unvoiced_predictor_5[])
const float *const g_voiced_predictors[6] =           // there is nothing before the first pair
	{ 0, g_voiced_predictor_1, g_voiced_predictor_2, g_voiced_predictor_3, g_voiced_predictor_4, g_voiced_predictor_5 };
const float *const g_unvoiced_predictors[6] =
	{ 0, g_unvoiced_predictor_1, g_unvoiced_predictor_2, g_unvoiced_predictor_3, g_unvoiced_predictor_4, g_unvoiced_predictor_5 };

#define TWO_STAGES(book, address) \
	ARRAYS(float, book##_pairs[], book##_turns[], book##_second[], book##_second_special[]) \
	ARRAYS(int, book##_special[]) \
	WRITABLE(s_pair_code_book, book, 1) = { { 0, book##_pairs, book##_turns, 0, book##_second, book##_second_special, 0, book##_special } }; \
	RECORDS(book, 1, address, "daadaada")
TWO_STAGES(g_voiced_code_book, 0x42bb2c)
TWO_STAGES(g_unvoiced_code_book, 0x42bf7c)
TWO_STAGES(g_code_book_2, 0x42c2d8)
TWO_STAGES(g_code_book_3, 0x42c5ac)
TWO_STAGES(g_code_book_4, 0x42c840)

ARRAYS(float, g_code_book_5_pairs[], g_code_book_6_pairs[])
WRITABLE(s_small_code_book, g_code_book_5, 1) = { { 0, g_code_book_5_pairs } };
WRITABLE(s_small_code_book, g_code_book_6, 1) = { { 0, g_code_book_6_pairs } };
RECORDS(g_code_book_5, 1, 0x42ca60, "da")
RECORDS(g_code_book_6, 1, 0x42ca68, "da")
const s_small_code_book *const g_small_code_books[2] = { writable_g_code_book_5, writable_g_code_book_6 };

// ---- the bit rates of the speech codec: each has the layout and the analysis of its sample rate

#define RATE(khz) { .layout = &g_layout_##khz, .analysis = &g_analysis_##khz }
#define RATES(khz, count, address, ...) \
	extern const s_wmav_layout g_layout_##khz; \
	extern const s_wmav_analysis g_analysis_##khz; \
	WRITABLE(s_wmav_rate, g_rates_##khz, count) = { __VA_ARGS__ }; \
	RECORDS(g_rates_##khz, count, address, "dwwdwdwaa")
RATES(8k, 3, 0x418a38, RATE(8k), RATE(8k), RATE(8k))
RATES(11k, 1, 0x418a98, RATE(11k))
RATES(16k, 2, 0x418ab8, RATE(16k), RATE(16k))
RATES(22k, 1, 0x418af8, RATE(22k))
WRITABLE(s_wmav_rates, g_speech_rates, 4) =
	{ { .rates = writable_g_rates_8k }, { .rates = writable_g_rates_11k }, { .rates = writable_g_rates_16k }, { .rates = writable_g_rates_22k } };
RECORDS(g_speech_rates, 4, 0x418ff8, "dwwa")

// ---- the code books of the speech codec's encoder, which finds each table through a pointer for the sample rate. The two higher rates share theirs, and so do
// the two lower ones

#define BOOK(kind, part, book, rate) \
	const float *g_encoder_##kind##part##_offsets_at_##rate = g_##kind##_##book##_offsets; \
	const float *g_encoder_##kind##part##_gains_at_##rate = g_##kind##_##book##_gains; \
	const float *g_encoder_##kind##part##_vectors_at_##rate = g_##kind##_##book##_float_vectors;
#define TWO_RATES(kind, part, book, rate, lower) \
	ARRAYS(const float, g_##kind##_##book##_offsets[], g_##kind##_##book##_gains[], g_##kind##_##book##_float_vectors[]) \
	BOOK(kind, part, book, rate) \
	BOOK(kind, part, book, lower)
#define WHOLE_CODE_BOOK(kind) \
	TWO_RATES(kind, _low, 16_low, 22k, 16k) \
	TWO_RATES(kind, _middle, 16_middle, 22k, 16k) \
	TWO_RATES(kind, _high, 16_high, 22k, 16k) \
	TWO_RATES(kind, , 10, 11k, 8k)
WHOLE_CODE_BOOK(lsf)                                   // one frame at a time
WHOLE_CODE_BOOK(pair)                                  // two frames together
