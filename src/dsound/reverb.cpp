// The reverb. The listener's public I3DL2 values become the parameters of the reverb effect: begin with
// c_reverb_converter::convert, at the end. sound_3d_reverb calculates for each voice how loud and how dampened it is itself, and
// how loud and dampened it goes to the reverb.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"
#include "layout_checks.h"

extern "C"
{
	double cos(double);
	double sqrt(double);
	double log10(double);
}
#pragma intrinsic(cos, sqrt, log10)

struct s_reflection
{
	float volume;
	float unknown_04;             // nothing reads it
	float delay;                  // as a part of the delay of the late reverb
	float line_delay;             // of its tap in the lines 4 to 7, in seconds: this,
	float line_delay_slope;       // and this much more for each second of the late reverb's delay
};
CHECK_SIZE(s_reflection, 0x14);

const float g_fraction_24 = 8388608.0f;
const float g_fraction_16 = 65536.0f;
extern s_reflection g_reflections[k_reverb_reflection_lines];      // the four early reflections
extern float g_diffusion_signs[k_reverb_mix_lines][2];            // with which sign the diffusion goes into the two factors of each line
extern float g_echo_times[2][k_reverb_echo_lines];                // the two taps of each echo line, in seconds at the largest spacing

// c_reverb_converter::set_echo_delays: how the spacing of the echoes, a number without a unit, becomes a factor from 0 to 1
#define k_least_spacing     1.0f          // the limits that convert sets
#define k_most_spacing      60.0f
#define k_silent_factor 1e-05f            // counts as silence; its logarithm is not taken
#define k_no_spacing        0.8f          // this one gives 0,
#define k_largest_spacing   2.5f          // this one and all above it 1
#define k_spacing_to_factor 0.588235259f  // 1 / (2.5 - 0.8)

const float k_two_pi = 6.283185482f;
const float k_reverb_rate = 24000.0f;     // samples a second; the reverb runs at half of the processor's rate

// Converts a number to an integer by cutting its fraction off. It stands here and not with the other conversions in units.cpp for
// the compiler: the code of the functions below depends on which registers this one leaves alone (docs/STEERED.md).
// @retail 0x379d4b
long __stdcall float_to_long(float value)
{
	__asm cvttss2si eax, value
}

// Turns a volume in hundredths of a decibel into a factor; 0 gives 1.
// @retail 0x383167
float __stdcall volume_to_factor(long volume)
{
	float exponent = volume * 0.0005f;     // of ten: 20 decibels are one power
	float base = 3.3219280948873626f;      // the logarithm of ten to the base of two
	float one = 1.0f;
	float whole;
	float result;
	float unused;
	// 10 ^ exponent is 2 ^ (base * exponent). The processor calculates powers of two only for exponents from -1 to 1, so this one is split:
	// result = 2 ^ whole * 2 ^ (base * exponent - whole), where `whole` is base * exponent rounded
	__asm
	{
		fld base
		fmul exponent
		frndint
		fst whole
		fwait
		fld1
		fscale              // 2 ^ whole
		fxch st(1)
		fstp unused
		fld base
		fmul exponent
		fsub whole
		f2xm1               // 2 ^ that, minus 1
		fadd one
		fmulp st(1), st
		fstp result
		fwait
	}
	return result;
}

// Returns the pole of a low-pass filter. `high` is its power at some frequency as a share of that at 0 Hz, and must be below 1; `c`
// is the cosine of that frequency's angle, a full circle for the sample rate.
__forceinline double pole_from_power(double c, double high)
{
	return (1.0 - c * high - sqrt(2.0 * ((1.0 - c) * high) - (1.0 - c * c) * high * high)) / (1.0 - high);
}

// Calculates the two coefficients of a low-pass filter. `volume` is that at 0 Hz, and `high_volume`, which is 0 or below, is
// added to it at `frequency`; both in hundredths of a decibel. `frequency` is in hertz, `rate` in samples a second.
// @retail 0x383436
void c_reverb_converter::compute_low_pass(long volume, long high_volume, float frequency, float rate, float *pole, float *gain)
{
	double angle = frequency / rate * k_two_pi;
	if (volume <= k_volume_silent)
	{
		*pole = 0.0f;
		*gain = 0.0f;
	}
	else if (volume == 0 && high_volume == 0)
	{
		*pole = 0.0f;
		*gain = 1.0f;
	}
	else if (high_volume == 0)
	{
		*pole = 0.0f;
		*gain = volume_to_factor(volume);
	}
	else
	{
		double low = volume_to_factor(volume);
		double high = volume_to_factor(high_volume * 2);
		double c = cos(angle);
		double p = pole_from_power(c, high);
		*pole = (float)p;
		*gain = (float)((1.0 - p) * low);
	}
}

// Calculates the pole of a low-pass filter that adds `high_volume` at `frequency`, as a 16-bit fraction, at most 0xffff. The
// result is 0, no filter, if there is nothing to dampen, or nothing to hear because `volume` is silence. Units as in
// compute_low_pass.
// @retail 0x3834f3
long __stdcall low_pass_pole(long volume, long high_volume, float frequency, float rate)
{
	long result = 0;
	// worded for the compiler: the executable reads the parameter from the stack here, and again further down
	if (volume > k_volume_silent && *(volatile long *)&high_volume != 0)
	{
		double c = cos(frequency / rate * k_two_pi);
		double high = volume_to_factor(high_volume * 2);
		float pole = (float)pole_from_power(c, high);
		if (pole >= 1.0f)
			result = 0xffff;
		else
			result = float_to_long(pole * g_fraction_16);
	}
	return result;
}

// Calculates what the reverb values of a voice come to: volume and low-pass filter of the direct sound, and of what goes to the
// reverb. `distance` is in units of the title's space, `hf_reference` in hertz. The volumes are not limited here; compute_volumes
// does that.
// @retail 0x38368b
void __stdcall sound_3d_reverb(float distance, float room_rolloff, float hf_reference, const s_voice_reverb *reverb,
	long *direct_volume, long *reverb_volume, long *direct_filter, long *reverb_filter)
{
	const s_voice_reverb_values *values = &reverb->values;
	distance = distance * values->room_rolloff_factor * room_rolloff;
	float obstruction = values->obstruction * values->obstruction_lf_ratio;
	float occlusion = values->occlusion * values->occlusion_lf_ratio;
	*direct_volume = float_to_long(obstruction + occlusion) + values->direct;
	float high_obstruction = values->obstruction * (1.0f - values->obstruction_lf_ratio);
	float high_occlusion = values->occlusion * (1.0f - values->occlusion_lf_ratio);
	long high = float_to_long(high_obstruction + high_occlusion) + values->direct_hf;
	high = limit(high, k_volume_silent, 0);
	float room = occlusion;
	if (distance > 1.0f)
	{
		long volume;
		if (distance <= k_silent_factor)       // never true here
			volume = k_volume_silent;
		else
			volume = float_to_long((float)log10(distance) * k_volume_per_power_of_ten);
		room = volume + occlusion;    // makes up for the loss with the distance, which compute_volumes adds
	}
	*reverb_volume = float_to_long(room) + values->room;
	// as in the original this adds room, not room_hf, which the title can set for each voice: that value has no effect
	long high_room = float_to_long(high_occlusion) + values->room;
	high_room = limit(high_room, k_volume_silent, 0);
	*direct_filter = low_pass_pole(0, high, hf_reference, k_processor_rate);
	*reverb_filter = low_pass_pole(0, high_room, hf_reference, k_processor_rate);
}

// Prepares the parameters that came from the effect: turns the ends of the delay lines from bytes into samples, four bytes each,
// sets field_1a4 and clears field_0 of the filters. Must run only once for the same parameters, because it changes the ends in
// place.
// @retail 0x3833e9
void c_reverb_converter::prepare()
{
	dword i;
	for (i = 0; i < k_reverb_lines; i++)
	{
		program->lines[i].end--;
		program->lines[i].end >>= 2;
		program->lines[i].end++;
	}
	program->field_1a4 = 4;
	for (i = 0; i < k_reverb_filters; i++)
		program->filters[i].field_0 = 0;
}

// Sets the low-pass filter in front of the reverb: `volume` is that of the sound at `frequency`, 0 at 0 Hz.
// @retail 0x38357f
void c_reverb_converter::set_input_filter(long volume, float frequency)
{
	float pole, gain;
	compute_low_pass(0, volume, frequency, k_processor_rate, &pole, &gain);
	program->filters[_reverb_filter_input].pole = float_to_long(pole * g_fraction_24);
	program->filters[_reverb_filter_input].gain = float_to_long(gain * g_fraction_24);
}

// Sets the volumes of the four early reflections. `factor` is that of all together, 1 = full strength.
// @retail 0x383243
void c_reverb_converter::set_reflections_volume(float factor)
{
	for (long i = 0; i < k_reverb_reflection_lines; i++)
		program->reflections_volumes[i] = float_to_long(factor * g_reflections[i].volume * g_fraction_16);
}

// Sets the first reflection delay in seconds, truncating to whole samples at the reverb rate.
// @retail 0x38327c
void c_reverb_converter::set_reflections_delay(float seconds)
{
	program->taps[0] = float_to_long(seconds * k_reverb_rate);
}

// Sets the volume of the late reverb as a factor, 1 = full strength.
// @retail 0x38329a
void c_reverb_converter::set_reverb_volume(float factor)
{
	float fraction = factor * g_fraction_16;
	program->reverb_volume = float_to_long(fraction);
	program->reverb_volume_2 = float_to_long(fraction);
}

// Sets when the late reverb starts, counted from the first reflection, and the times of the four reflections in between.
// @retail 0x3832d2
void c_reverb_converter::set_reverb_delay(float seconds)
{
	long i;
	program->reverb_tap = float_to_long(seconds * k_reverb_rate);
	for (i = 0; i < k_reverb_reflection_lines; i++)
		program->taps[i + 1] = float_to_long(program->reverb_tap * g_reflections[i].delay);
	for (i = 0; i < k_reverb_reflection_lines; i++)
		program->line_taps[i] = float_to_long((seconds * g_reflections[i].line_delay_slope + g_reflections[i].line_delay) * k_reverb_rate);
}

// Sets the taps of the four echo lines, and that of line 12. The larger `spacing` is, the further apart are the echoes: at 0.8
// all taps would be 0, and from 2.5 on they stay the same.
// @retail 0x3831b5
void c_reverb_converter::set_echo_delays(float spacing)
{
	float factor = spacing < k_largest_spacing ? (spacing - k_no_spacing) * k_spacing_to_factor : 1.0f;
	for (long i = 0; i < k_reverb_echo_lines; i++)
		for (long j = 0; j < 2; j++)
			(&program->echo_taps[i].first)[j] = float_to_long(factor * g_echo_times[j][i] * k_reverb_rate);
	program->late_tap = float_to_long(factor * k_reverb_rate);
}

// Calculates the filter for a delay of `samples`, so that the reverb dies away in `decay` seconds. With a `ratio` below 1 high
// frequencies die away sooner: at `frequency`, in hertz, in this part of that time. A larger one changes nothing.
// @retail 0x3835e0
void c_reverb_converter::compute_decay_filter(s_reverb_filter *out, dword samples, float decay, float ratio, float frequency)
{
	float pole, gain;
	// the delay in seconds; `decay` is the time in which the reverb falls by 60 decibels
	float volume = (samples * RECIPROCAL(k_reverb_rate)) / decay * -6000.0f;
	long low = float_to_long(volume);
	if (ratio < 1.0f)
		volume /= ratio;
	long high = float_to_long(volume) - low;
	compute_low_pass(low, high, frequency, k_reverb_rate, &pole, &gain);
	out->pole = float_to_long(pole * g_fraction_24);
	out->gain = float_to_long(gain * g_fraction_24);
}

// Sets the filters with which the reverb dies away: three for a quarter of the delay at the last tap, two for that whole delay, and one
// for each of the lines 8 to 11, for the length of the line.
// @retail 0x3837ba
void c_reverb_converter::set_decay_filters(float decay, float ratio, float frequency)
{
	s_reverb_filter filter;
	long i;
	compute_decay_filter(&filter, program->late_tap >> 2, decay, ratio, frequency);
	for (i = 0; i < k_reverb_quarter_filters; i++)
	{
		program->filters[i + _reverb_filters_quarter].pole = filter.pole;
		program->filters[i + _reverb_filters_quarter].gain = filter.gain;
	}
	compute_decay_filter(&filter, program->late_tap, decay, ratio, frequency);
	for (i = 0; i < k_reverb_last_filters; i++)
	{
		program->filters[i + _reverb_filters_last].pole = filter.pole;
		program->filters[i + _reverb_filters_last].gain = filter.gain;
	}
	for (i = 0; i < k_reverb_late_lines; i++)
		compute_decay_filter(&program->filters[i + _reverb_filters_late], program->lines[i + k_reverb_line_late].end, decay, ratio, frequency);
}

// Sets how much the lines are mixed with each other, from 0, not at all, to 1.
// @retail 0x38336c
void c_reverb_converter::set_diffusion(float diffusion)
{
	for (long i = 0; i < k_reverb_mix_lines; i++)
		for (long j = 0; j < 2; j++)
			program->mix_factors[i][j] = float_to_long(diffusion * g_diffusion_signs[i][j] * g_fraction_24);
	program->mixed_factor = float_to_long(diffusion * (0.2f * g_fraction_24));
	program->straight_factor = float_to_long((1.0f - diffusion) * g_fraction_24);
}

// Rounds a number of samples to a multiple of four: a rest of three goes up, a smaller one down.
#define TO_FOUR_SAMPLES(samples) (((samples) + 1) & ~3)

// Calculates all parameters of the reverb effect from the public reverb values. `to` must hold the state of the effect as
// get_data has read it: the calculation needs the ends of the delay lines in it, in bytes, and leaves them there in samples. The
// taps, the places of the lines where the effect reads, come out in bytes.
// @retail 0x3838a4
void c_reverb_converter::convert(const s_reverb *reverb, s_reverb_program *to)
{
	long i;
	dword k;
	program = to;
	// 1. Filters, volumes and delays, each by a function of its own
	float diffusion = reverb->values.diffusion * 0.01f;
	// How far apart the echoes are: further in a room that sounds longer, closer in a dense one. For set_echo_delays all from k_largest_spacing on
	// is equal, so rooms with a decay time of 1.5 s or more get the same echoes, and the density only counts between 1.1 and 1.5 s
	float spacing = (2.0f - reverb->values.density * 0.01f) * ((reverb->values.decay_time - 1.0f) * 5.0f);
	if (spacing < k_least_spacing)
		spacing = k_least_spacing;
	if (spacing > k_most_spacing)
		spacing = k_most_spacing;
	prepare();
	set_input_filter(reverb->values.room_hf, reverb->values.hf_reference);
	set_reflections_volume(volume_to_factor(reverb->values.reflections + reverb->values.room));
	set_reflections_delay(reverb->values.reflections_delay);
	set_reverb_volume(volume_to_factor(reverb->values.reverb + reverb->values.room));
	set_reverb_delay(reverb->values.reverb_delay);
	set_echo_delays(spacing);
	set_decay_filters(reverb->values.decay_time, reverb->values.decay_hf_ratio, reverb->values.hf_reference);
	set_diffusion(diffusion);

	// 2. All times become multiples of four samples; after that `end` of each line is the number of its last sample
	for (k = 0; k < k_reverb_lines; k++)
		program->lines[k].end = TO_FOUR_SAMPLES(program->lines[k].end);
	for (i = 0; i < k_reverb_reflection_taps; i++)
		program->taps[i] = TO_FOUR_SAMPLES(program->taps[i]);
	for (i = 0; i < k_reverb_echo_taps; i++)
		(&program->echo_taps[0].first)[i] = TO_FOUR_SAMPLES((&program->echo_taps[0].first)[i]);
	program->reverb_tap = TO_FOUR_SAMPLES(program->reverb_tap);
	for (i = 0; i < k_reverb_reflection_lines; i++)
		program->line_taps[i] = TO_FOUR_SAMPLES(program->line_taps[i]);
	program->late_tap = TO_FOUR_SAMPLES(program->late_tap);
	for (k = 0; k < k_reverb_lines; k++)
		program->lines[k].end--;

	// 3. The other reflections, and the late reverb, were counted from the first reflection: now from the direct sound
	for (i = 1; i < k_reverb_reflection_taps; i++)
		program->taps[i] += program->taps[0];
	program->reverb_tap += program->taps[0];

	// 4. The two taps of each echo line shall count from the second tap of the line before; those of the first line count from 0. As this
	// loop changes the taps, `previous_second` keeps that second tap as it was before. If one of the two then lies past the end of the
	// line, both become smaller by the same factor, so that the later one lies at the end; rounded to four samples afterward it can be
	// one past it again
	dword previous_second = 0;
	for (i = 0; i < k_reverb_echo_lines; i++)
	{
		dword second = program->echo_taps[i].second;
		dword first = program->echo_taps[i].first;
		dword longest = first > program->echo_taps[i].second ? first : program->echo_taps[i].second;
		if (longest - previous_second > program->lines[i].end)
		{
			float scale = (float)program->lines[i].end / (float)(longest - previous_second);
			program->echo_taps[i].first = float_to_long((float)(program->echo_taps[i].first - previous_second) * scale);
			program->echo_taps[i].second = float_to_long((float)(program->echo_taps[i].second - previous_second) * scale);
			for (long j = 0; j < 2; j++)
			{
				dword *value = &program->echo_taps[i].first + j;
				*value = TO_FOUR_SAMPLES(*value);
			}
		}
		else
		{
			program->echo_taps[i].first -= previous_second;
			program->echo_taps[i].second -= previous_second;
		}
		previous_second = second;
	}

	// 5. The taps of the reflections and the last one must not lie past the end of their lines, and the eight mix factors must stay between
	// -1 and 1
	for (i = 0; i < k_reverb_reflection_lines; i++)
		if (program->line_taps[i] > program->lines[i + k_reverb_line_reflections].end)
			program->line_taps[i] = program->lines[i + k_reverb_line_reflections].end;
	if (program->late_tap > program->lines[k_reverb_line_late_tap].end)
		program->late_tap = program->lines[k_reverb_line_late_tap].end;
	for (i = 0; i < k_reverb_mix_factors; i++)
	{
		if (program->all_mix_factors[i] > k_fraction_24_largest)
			program->all_mix_factors[i] = k_fraction_24_largest;
		else if (program->all_mix_factors[i] < -k_fraction_24_largest)
			program->all_mix_factors[i] = -k_fraction_24_largest;
	}

	// 6. All taps become bytes, four for each sample, because the effect counts in bytes
	for (k = 0; k < k_reverb_reflection_taps; k++)
		program->taps[k] <<= 2;
	program->reverb_tap <<= 2;
	for (k = 0; k < k_reverb_echo_taps; k++)
		(&program->echo_taps[0].first)[k] <<= 2;
	for (k = 0; k < k_reverb_reflection_lines; k++)
		program->line_taps[k] <<= 2;
	program->late_tap <<= 2;
}
