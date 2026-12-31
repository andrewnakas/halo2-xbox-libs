// The post filter, which hides the noise of the codec: begin with post_filter_block, at the end. It raises the harmonics of
// the pitch and the formants (the peaks of the spectrum that the mouth forms) of the decoded speech and keeps its loudness.
// The formant filter works in the spectrum, on 128 values: up to 80 of them are the block, the rest is room for the end of
// the filter's response, which is added to the next block (the overlap).
// @flags /O1 /Oi
#include "wmav_functions.h"

typedef int (*t_fft)(float *values, int bits);

// The memory, k_post_filter_state floats: the histories of the prediction filter (16) and of the synthesis filter (16), the old residual
// (416), the new one (160), the gain that keeps the loudness, the last two inputs and outputs of the high-pass filter, and the overlap (160).
// k_new_residual counts from the history of the synthesis filter, the other places count from the new residual.
enum { k_new_residual = 432, k_gain = 160, k_in_1 = 161, k_in_2 = 162, k_out_1 = 164, k_out_2 = 165, k_overlap = 167 };

double fabs(double);
double sqrt(double);
double log(double);
void *memset(void *, int, unsigned int);
#pragma intrinsic(fabs, sqrt, log, memset)

#define k_transform_width 7                               // the transforms have 1 << 7 values
#define k_transform_size 128
#define k_spectrum_values (k_transform_size / 2 + 1)      // 65 complex ones, for half the spectrum
#define k_most_filtered_samples 80                        // of a block; one that is only copied, in silence, may have more
#define k_lag_range 3                                     // samples around the coded lag in which the best one is looked for
#define k_harmonics_share 0.6f                            // weight of the signal a pitch lag ago

static const float g_tenth = 0.1f;
static const float g_ten = 10.0f;
static const float g_log10_of_2 = 0.30103f;
static const float g_decibels_of_amplitude = -20.0f;
static const float g_decibels_of_power = -10.0f;
// By the shape that the format asks for, the stronger the larger, and by the mode of the filter (k_post_filter_silence and so on), which makes no
// difference here.
extern const float g_post_filter_exponents[12][4];
extern const float g_post_filter_divisors[12][4];      // the same for all shapes

// Finds the phases of a filter from its amplitudes, for the filter that answers as early as possible (minimum phase). `phase` holds the
// natural logarithms of the 65 amplitudes and gets the phases; it needs room for the 130 floats of the transform. The values are mirrored to a
// full period, transformed, turned by a quarter in the complex plane and transformed back, which is a Hilbert transform. Returns the error of
// the first transform only.
static HRESULT turn_phase(float *phase, t_fft forward, t_fft inverse)
{
	float value;
	HRESULT result;
	short i;

	for (i = 0; i < 64; i++)
		phase[k_transform_size - i] = phase[i];
	result = forward(phase, k_transform_width);
	if (result != k_wmav_ok)
		return result;
	for (i = 1; i < 64; i++)
	{
		value = phase[2 * i];
		phase[2 * i] = -phase[2 * i + 1];
		phase[2 * i + 1] = value;
	}
	phase[0] = 0.0f;
	phase[1] = 0.0f;
	inverse(phase, k_transform_width);
	return k_wmav_ok;
}

// Gives the values the loudness of the input, by a gain that each sample brings nearer to the wanted one, by a hundredth of the difference.
// Wanted is the sum of the magnitudes of the input divided by that of the values, or 0 if these are all 0. `loudness` is the gain, kept from
// block to block. `count` must be above 0.
__forceinline void keep_loudness(const float *input, float *values, float *loudness, int count)
{
	float in_sum, out_sum, ratio, gain;
	double step;
	int i;
	int left = count;

	__asm
	{
		fldz
		fldz
		mov ecx, left
		mov esi, input
		mov edi, values
	next_sum:
		fld dword ptr [esi]
		fabs
		faddp st(1), st
		add esi, 4
		fld dword ptr [edi]
		fabs
		add edi, 4
		dec ecx
		faddp st(2), st
		jne next_sum
		fstp in_sum
		fstp out_sum
	}
	ratio = out_sum == 0.0f ? 0.0f : in_sum / out_sum;
	i = 0;
	if (count > 0)
	{
		step = ratio * 0.01;
		gain = *loudness;
		do
		{
			gain = (float)(0.99 * gain + step);
			values[i] *= gain;
			i++;
		} while (i < count);
		*loudness = gain;
	}
}

// Multiplies a spectrum by another one. As the real transform leaves them, the first and the last value are real, with 63
// complex ones between them. Each of these has its real part first, and the product of two is:
//
//	real = spectrum.real * factor.real - spectrum.imaginary * factor.imaginary
//	imaginary = spectrum.real * factor.imaginary + spectrum.imaginary * factor.real
// @asm 0x34c802
// @retail 0x34c802
void spectrum_multiply(float *spectrum, const float *factor)
{
	__asm
	{
		mov esi, spectrum
		mov edi, factor
		fld dword ptr [esi]
		fmul dword ptr [edi]
		mov ecx, 64
		dec ecx
		add edi, 8
		fstp dword ptr [esi]
		add esi, 8
	next:
		fld dword ptr [esi]
		fmul dword ptr [edi]
		fld dword ptr [esi + 4]
		fmul dword ptr [edi + 4]
		fsubp st(1), st
		fld dword ptr [esi]
		fmul dword ptr [edi + 4]
		fld dword ptr [esi + 4]
		fmul dword ptr [edi]
		add esi, 8
		add edi, 8
		dec ecx
		faddp st(1), st
		fstp dword ptr [esi - 4]
		fstp dword ptr [esi - 8]
		jne next
		fld dword ptr [esi]
		fmul dword ptr [edi]
		fstp dword ptr [esi]
	}
}

// Measures how much a filter leans to low frequencies: the correlation of neighbors divided by the energy, from -1 to 1.
// `filter` is without its leading 1, which counts here. The test for a filter without energy is never true for that
// reason. Always returns k_wmav_ok.
// @retail 0x34c850
static HRESULT filter_tilt(const float *filter, word order, float *tilt)
{
	float coefficient = filter[0];
	float energy = (float)(coefficient * coefficient) + 1.0f;
	float neighbors = filter[0] * filter[1];
	int i;

	for (i = 1; i < order - 1; i++)
	{
		coefficient = filter[i];
		energy += coefficient * coefficient;
		neighbors += filter[i] * filter[i + 1];
	}
	coefficient = filter[order - 1];
	energy += coefficient * coefficient;
	neighbors += filter[0];
	if (energy == 0.0f)
	{
		*tilt = 0.0f;
		return k_wmav_fail;
	}
	*tilt = neighbors / energy;
	return k_wmav_ok;
}

// Makes the final formant filter from its spectrum: goes back to the impulse response, keeps `count` values of it, takes a part
// of its tilt out if wanted, gives it the energy one, and transforms it to a spectrum again. Returns the error of that last
// transform; the one of the first is ignored. As in the original filter_tilt counts a 1 in front of the response, though none
// belongs there: the tilt (the slope of the spectrum), which only streams with k_wmav_flag_tilt have taken out, comes out too
// high, and too much of the low frequencies goes with it.
// @retail 0x34c8cf
static HRESULT response_finish(float *response, short count, int take_tilt_out, t_fft forward, t_fft inverse)
{
	float work[k_transform_size];
	float tilt, energy, gain;
	HRESULT result;
	short i;

	inverse(response, k_transform_width);
	float_clear(&response[count], (word)(2 * k_spectrum_values - count));
	// a filter of order 1 against the tilt
	if (take_tilt_out)
	{
		response[count - 1] = 0.0f;
		result = filter_tilt(response, count, &tilt);
		if (result != k_wmav_ok)
			return result;
		tilt = (float)(tilt * -0.2);
		work[0] = response[0];
		for (i = 1; i < count - 1; i++)
			work[i] = tilt * response[i - 1] + response[i];
		work[count - 1] = tilt * response[count - 2];
		for (i = 0; i < count; i++)
			response[i] = work[i];
	}
	// energy one
	energy = 0.0f;
	for (i = 0; i < count; i++)
		energy += response[i] * response[i];
	if (energy == 0.0f)
		gain = 1.0f;
	else
		gain = (float)sqrt(1.0f / energy);
	for (i = 0; i < count; i++)
		response[i] *= gain;
	return forward(response, k_transform_width);
}

// Two to the power of y * log2(x), that is x to the power of y, for the two numbers on the processor's stack of floats: x on top, y below it. The
// result goes to [esi]; esi goes on to the next number, and ecx, which counts them, sets the flags for the jump.
#define EXP2_OF_PRODUCT \
	__asm fyl2x \
	__asm fld st(0) \
	__asm frndint \
	__asm fsub st(1), st \
	__asm fxch st(1) \
	__asm f2xm1 \
	__asm add esi, 4 \
	__asm dec ecx \
	__asm fld1 \
	__asm faddp st(1), st \
	__asm fscale \
	__asm fstp st(1) \
	__asm fstp dword ptr [esi - 4]

// Makes the formant filter as a spectrum. The synthesis filter's gain at each frequency is taken in decibels and squeezed, so
// that the peaks of the speech are raised only a little; the phases are those of minimum phase, and the response is cut to
// `count` samples. `shape` and `mode` choose the row and the column of the tables for the squeezing. Returns k_wmav_fail if the
// spectrum is flat, unless its level lies outside of -15 to 15 dB; else the error of a forward transform, those of the inverse ones are not
// looked at.
// @retail 0x34c9dc
static HRESULT formant_filter_response(const float *filter, float *response, short count, word shape, int take_tilt_out, t_fft forward, t_fft inverse,
	word order, short mode)
{
	float spectrum[2 * k_spectrum_values];
	float phase[2 * k_spectrum_values];
	float most, least, range, one_by_range, divisor = 1.47f, exponent = 0.25f;
	float squeezed_range, to_power_of_10, to_power_of_e;          // see step 3
	float *phases, *amplitudes;
	short i;
	HRESULT result;

	if (shape < 12)
	{
		divisor = g_post_filter_divisors[shape][mode];
		exponent = g_post_filter_exponents[shape][mode];
	}
	// 1. The spectrum of the prediction filter, with its leading 1
	spectrum[0] = 1.0f;
	for (i = 0; i < order; i++)
		spectrum[i + 1] = filter[i];
	for (i = order + 1; i < 2 * k_spectrum_values; i++)
		spectrum[i] = 0.0f;
	result = forward(spectrum, k_transform_width);
	if (result != k_wmav_ok)
		return result;
	// 2. In decibels, upside down: what the synthesis filter gives at each frequency, -10 * log10(real^2 + imaginary^2). The first and the last value are
	// real, the 63 between them complex.
	__asm
	{
		lea esi, spectrum
		mov edi, esi
		fld g_log10_of_2
		fld dword ptr [esi]
		fabs
		fyl2x
		fmul g_decibels_of_amplitude
		add esi, 8
		mov ecx, k_spectrum_values - 2
		fstp dword ptr [edi]
	next_log:
		fld g_log10_of_2
		fld dword ptr [esi]
		fmul dword ptr [esi]
		fld dword ptr [esi + 4]
		fmul dword ptr [esi + 4]
		faddp st(1), st
		fyl2x
		add esi, 8
		add edi, 4
		dec ecx
		fmul g_decibels_of_power
		fstp dword ptr [edi]
		jne next_log
		fld g_log10_of_2
		fld dword ptr [esi]
		fabs
		fyl2x
		fmul g_decibels_of_amplitude
		fstp dword ptr [edi + 4]
	}
	// 3. Squeezed: each value is brought into 0.1 to 1.1, ((value - least) / range + 0.1), and raised to the power of `exponent`
	most = -15.0f;
	least = 15.0f;
	for (i = 0; i < k_spectrum_values; i++)
	{
		if (most < spectrum[i])
			most = spectrum[i];
		if (least > spectrum[i])
			least = spectrum[i];
	}
	range = most - least;
	// The peaks and valleys that were `range` decibels apart come `squeezed_range` decibels apart. A squeezed value times this, divided by 20, is the
	// amplitude's logarithm to the base 10: to_power_of_10 is both numbers in one, and to_power_of_e the same for the natural logarithm.
	squeezed_range = range / divisor;
	if (most == least)
		return k_wmav_fail;
	one_by_range = (float)(1.0 / range);
	to_power_of_10 = squeezed_range * 0.05f;
	to_power_of_e = (float)((log(10.0) * 0.05) * squeezed_range);
	// the power is 2 to exponent * log2(value): the processor scales by the whole part (fscale) and calculates the rest (f2xm1)
	__asm
	{
		lea esi, spectrum
		mov ecx, k_spectrum_values
	next_power:
		fld exponent
		fld dword ptr [esi]
		fsub least
		fmul one_by_range
		fadd g_tenth
		EXP2_OF_PRODUCT
		jne next_power
	}
	for (i = 0; i < k_spectrum_values; i++)
		phase[i] = to_power_of_e * spectrum[i];
	// 4. The amplitudes: spectrum[i] = 10 ^ (spectrum[i] * to_power_of_10), calculated in the same way
	__asm
	{
		lea esi, spectrum
		mov ecx, k_spectrum_values
	next_exp:
		fld dword ptr [esi]
		fmul to_power_of_10
		fld g_ten
		EXP2_OF_PRODUCT
		jne next_exp
	}
	// 5. The phases that belong to them, then both together as complex numbers: amplitude * cos(phase) and amplitude * sin(phase)
	result = turn_phase(phase, forward, inverse);
	if (result != k_wmav_ok)
		return result;
	phases = phase;
	amplitudes = spectrum;
	__asm
	{
		mov ecx, k_spectrum_values
		mov esi, amplitudes
		mov edi, response
		mov ebx, phases
	next_value:
		fld dword ptr [ebx]
		fcos
		fmul dword ptr [esi]
		fld dword ptr [ebx]
		fsin
		add ebx, 4
		fmul dword ptr [esi]
		add esi, 4
		add edi, 8
		dec ecx
		fstp dword ptr [edi - 4]
		fstp dword ptr [edi - 8]
		jne next_value
	}
	return response_finish(response, count, take_tilt_out, forward, inverse);
}

// The high-pass filter of post_filter_block: the next output from this input and the last two, and from the last two outputs.
#define HIGH_PASS(in, in_1, in_2, out_1, out_2) \
	(b0 * in) + (b1 * in_1) + (b0 * in_2) - (a1 * out_1) - (a2 * out_2)

// For post_filter_block: how strong the pitch is at the best lag, 0 to 1: the product of the residual with itself a lag ago, divided by the energy there.
// The product cannot be below 0, because the search for the lag begins at 0, though that is tested here.
__forceinline float find_pitch_gain(const float *residual, int best_lag, float best_product, short count)
{
	float energy = dot_product(residual - best_lag, residual - best_lag, count);

	if (best_product * energy == 0.0f)
		return 0.0f;
	else if (best_product < 0.0f)
		return 0.0f;
	else if (best_product > energy)
		return 1.0f;
	else
		return best_product / energy;
}

// Loops over the values of a block. ADD_VALUES adds two rows from their beginning on. The other two work on the places from `first` on up to `end`:
// COPY_VALUES copies them, and CLEAR_VALUES sets them to 0. They count with `i` of the function they stand in, but CLEAR_VALUES with an index of its
// own, because of the compiler: docs/STEERED.md.
#define ADD_VALUES(end, to, a, b) \
	for (i = 0; i < end; i++) \
		to[i] = a[i] + b[i];
#define COPY_VALUES(first, end, to, from) \
	for (i = first; i < end; i++) \
		to[i] = from[i];
#define CLEAR_VALUES(first, end, to) \
	{ \
		int n; \
	\
		for (n = first; n < end; n++) \
			to[n] = 0.0f; \
	}

// For post_filter_block: takes the block out of the inverse transform, with the overlap of the blocks before added to its first values. What lies
// after the block, `tail_count` values, becomes the new overlap. If the old one reaches beyond the block too, both are added where they meet, and the
// rest of the longer one follows.
static __forceinline void join_overlap(float *mixed, const float *spectrum, float *overlap, short *overlap_left, short count, short tail_count)
{
	short left;
	int i;

	left = *overlap_left;
	if (left <= count)
	{
		ADD_VALUES(*overlap_left, mixed, overlap, spectrum)
		COPY_VALUES(left, count, mixed, spectrum)
		COPY_VALUES(0, tail_count, overlap, (spectrum + count))
		CLEAR_VALUES(tail_count, k_most_frame_samples, overlap)
		*overlap_left = tail_count;
	}
	else
	{
		short both;

		ADD_VALUES(count, mixed, overlap, spectrum)
		both = MIN(left - count, tail_count);
		for (i = 0; i < both; i++)
			overlap[i] = overlap[count + i] + spectrum[count + i];
		if (both == *overlap_left - count)
		{
			COPY_VALUES(both, tail_count, overlap, (spectrum + count))
		}
		else
		{
			COPY_VALUES(both, *overlap_left - count, overlap, (overlap + count))
		}
		left = MAX(*overlap_left - count, tail_count);
		CLEAR_VALUES(left, k_most_frame_samples, overlap)
		*overlap_left = left;
	}
}

// Runs the post filter over a block of decoded speech, 16 to 80 samples (up to 160 in mode k_post_filter_silence), a multiple
// of 4. It raises the harmonics of the pitch in mode k_post_filter_pitch and the formants in all modes but
// k_post_filter_silence, keeps the loudness, and takes the lowest frequencies out if `high_pass` is above 8. If it is not
// enabled it copies the block and looks at nothing else.
//
// `lag` is the pitch in samples, `state` the memory, `history` how many samples of the residual it keeps for the next block, at most 416, and
// `overlap_left` how many values of the overlap are still to be added.
//
// Returns k_wmav_bad_argument if `input`, `out`, `filter` or `state` is null, or for a count, a mode or an order (2 to 16) out of range. With
// SSE only the orders 10 and 16 work, and nothing here checks that. If a step fails, `out` stays as it was, though the histories may have
// moved on, and the result is still k_wmav_ok. Only the inverse transforms in turn_phase and response_finish are not asked for an error.
// @retail 0x34ccbf
HRESULT post_filter_block(const float *input, float *out, const float *filter, float *state, short lag, short count, short mode, word order,
	short history, short min_lag, short max_lag, word shape, int take_tilt_out, byte high_pass, t_fft forward, t_fft inverse, short *overlap_left,
	int enabled)
{
	float work[k_most_order + k_most_frame_samples];
	float response[2 * k_spectrum_values];
	float spectrum[2 * k_transform_size];
	float mixed[k_most_frame_samples];
	float shaped[k_most_order + 1];
	short tail_count;
	float tilt, pitch_gain, normalize, best_product, product;
	int i, tried_lag;
	int best_lag;
	short left;
	// the numbers of HIGH_PASS
	float b0 = 0.939805806f, b1 = -1.879583359f, a1 = -1.933073521f, a2 = 0.935891986f;
	float *synthesis, *out_history, *residual, *overlap;
	int history_size;

	if (!enabled)
	{
		float_copy(input, out, count);
		return k_wmav_ok;
	}
	if (count < 16 || count > k_most_frame_samples || (count > k_most_filtered_samples && mode != k_post_filter_silence) || mode < 0 || mode > k_post_filter_music
		|| order <= 1 || order > k_most_order)
		return k_wmav_bad_argument;
	// How much of the filter's response goes on after the block; block and response must fit into one transform
	if (count <= k_most_filtered_samples)
		tail_count = MIN(count - 1, k_transform_size - 1 - count);
	else
		tail_count = 0;
	memset(work, 0, sizeof(work));
	if (state == 0 || input == 0 || out == 0 || filter == 0)
		return k_wmav_bad_argument;
	// 1. The residual, and in it the lag that fits best
	out_history = state + k_most_order;
	residual = out_history + k_new_residual;
	if (prediction_filter(residual, input, filter, state, count, order))
		goto done;
	if (mode != k_post_filter_pitch)
	{
		best_lag = 0;
		pitch_gain = 0.0f;
	}
	else
	{
		best_product = 0.0f;
		best_lag = lag;
		for (tried_lag = (short)MAX(min_lag, lag - k_lag_range); tried_lag <= (short)MIN(max_lag, lag + k_lag_range); tried_lag++)
		{
			product = dot_product(residual, residual - tried_lag, count);
			if (best_product < product)
			{
				best_product = product;
				best_lag = tried_lag;
			}
		}
		pitch_gain = find_pitch_gain(residual, best_lag, best_product, count);
	}
	// 2. The harmonics: a share of the residual a lag ago, and back to speech
	normalize = (float)(1.0 / (k_harmonics_share * pitch_gain + 1.0));
	for (i = 0; i < count; i++)
		mixed[i] = (pitch_gain * residual[i - best_lag] * k_harmonics_share + residual[i]) * normalize;
	history_size = order;
	synthesis_filter(&work[history_size], mixed, filter, out_history, count, order, 1, 1);
	// 3. The prediction filter with a filter against its tilt, which makes the order one higher
	COPY_VALUES(0, order, shaped, filter)
	if (filter_tilt(shaped, order, &tilt) != k_wmav_ok)
		goto done;
	tilt = (float)(tilt * -0.7);
	overlap = residual + k_overlap;
	synthesis = &work[order];
	shaped[0] = tilt + filter[0];
	for (i = 1; i < order; i++)
		shaped[i] = tilt * filter[i - 1] + filter[i];
	shaped[order] = tilt * filter[order - 1];
	// 4. The formants. Silence only gets the overlap that is left from the blocks before; what does not fit into this block moves to the start
	// of the overlap for the next one.
	if (mode == k_post_filter_silence)
	{
		left = *overlap_left;
		if (left != 0)
		{
			if (left <= count)
			{
				ADD_VALUES(*overlap_left, mixed, synthesis, overlap)
				COPY_VALUES(left, count, mixed, synthesis)
				*overlap_left = 0;
				CLEAR_VALUES(0, k_most_frame_samples, overlap)
			}
			else
			{
				ADD_VALUES(count, mixed, synthesis, overlap)
				*overlap_left -= count;
				COPY_VALUES(0, *overlap_left, overlap, (overlap + count))
				CLEAR_VALUES(*overlap_left, k_most_frame_samples, overlap)
			}
		}
		else
		{
			COPY_VALUES(0, count, mixed, synthesis)
		}
	}
	else
	{
		// Multiply the spectra of speech and filter
		if (formant_filter_response(shaped, response, tail_count, shape, take_tilt_out, forward, inverse, order + 1, mode) != k_wmav_ok)
			goto done;
		float_copy(synthesis, spectrum, count);
		CLEAR_VALUES(count, 2 * k_transform_size, spectrum)
		if (forward(spectrum, k_transform_width) != 0)
			goto done;
		spectrum_multiply(spectrum, response);
		spectrum[1] = 0.0f;
		spectrum[k_transform_size + 1] = 0.0f;
		if (inverse(spectrum, k_transform_width) != 0)
			goto done;
		CLEAR_VALUES(k_transform_size, 2 * k_transform_size, spectrum)
		join_overlap(mixed, spectrum, overlap, overlap_left, count, tail_count);
	}
	// 5. Loudness and high-pass filter
	keep_loudness(input, mixed, &residual[k_gain], count);
	if (high_pass <= 8)
	{
		COPY_VALUES(0, count, out, mixed)
	}
	else
	{
		out[0] = HIGH_PASS(mixed[0], residual[k_in_1], residual[k_in_2], residual[k_out_1], residual[k_out_2]);
		out[1] = HIGH_PASS(mixed[1], mixed[0], residual[k_in_1], out[0], residual[k_out_1]);
		for (i = 2; i < count; i++)
			out[i] = HIGH_PASS(mixed[i], mixed[i - 1], mixed[i - 2], out[i - 1], out[i - 2]);
		residual[k_in_1] = mixed[count - 1];
		residual[k_in_2] = mixed[count - 2];
		residual[k_out_1] = out[count - 1];
		residual[k_out_2] = out[count - 2];
	}
	// The residual moves on: its end is the past of the next block
	float_copy(&residual[count - history], residual - history, history);
done:
	return k_wmav_ok;
}
