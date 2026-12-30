// The parameters of effects, from natural units such as hertz and decibels. Begin with XAudioSetEffectData, which the
// title calls; reverb_convert does the same for the listener's reverb. The reverb's own calculation is in reverb.cpp.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"
#include "layout_checks.h"

extern "C"
{
	double pow(double, double);
	double sin(double);
	double cos(double);
	double sinh(double);
}

// @symbol __CIpow 0x372d48
// @symbol __CIsinh 0x372d2c

inline dword reverb_parameters_size() { return sizeof(((s_reverb_program *)0)->parameters); }

extern dword g_prepare_before_conversion;

extern double g_two_pi;

// Kinds of effects whose parameters the title may give in natural units.
enum e_effect { _effect_two_filters = 4, _effect_filter = 10, _effect_reverb = 12 };

struct s_effect_description
{
	dword type;
	union
	{
		struct { float frequency, gain, q; } filter;
		struct { float volume, frequency_1, gain_1, q_1, frequency_2, gain_2, q_2; } filters;
		s_reverb_values reverb;
		byte data[1];
	};
};
CHECK_SIZE(s_effect_description, 0x34);

// The same as the effect takes it: after the type 0x14 bytes for a filter, 0x2c for two filters, 0x108 for the reverb, though more may be
// written there (see XAudioSetEffectData).
struct s_effect_result { dword type; byte data[1]; };
CHECK_SIZE(s_effect_result, 0x8);

// Gives the title the values that went to the effect, if it wants them.
#define COPY_RESULT(values, size) \
	if (out) \
	{ \
		out->type = description->type; \
		memcpy(out->data, values, size); \
	}

enum { k_filter_offset = 0x1c };   // where an effect with filters has them in its state, in bytes; with two filters their volume is in front of them

// Turns a value from -1 to 1 into a signed 24-bit fraction, the numbers of the signal processors. Values beyond that are clamped.
// Between -1 and 0 the result is one below the usual one, because the executable only flips the bits of the amount: -0.5 gives
// 0xbfffff, not 0xc00000.
// @retail 0x379fc4
static dword __stdcall to_fraction_24(double value)
{
	if (value >= 1.0)
		return k_fraction_24_largest;
	if (value <= -1.0)
		return k_fraction_24_lowest;
	if (value >= 0.0)
		return (dword)(value * k_fraction_24_one) & k_fraction_24_mask;
	return k_fraction_24_mask - (dword)(value * -k_fraction_24_one);
}

// Calculates the five coefficients of a peaking filter, which raises or lowers one band of frequencies: `frequency` is its middle
// in hertz, `gain` the change in decibels, and a larger `q`, which must not be 0, makes the band narrower. The effect takes the
// coefficients halved, as 24-bit fractions.
// @retail 0x37a032
static void __stdcall compute_peaking_filter(float frequency, float q, float gain, dword *out)
{
	double amplitude = pow(10.0, gain * 0.025);   // the square root of the gain as a factor
	double angle = g_two_pi * (frequency / (double)k_processor_rate);
	double alpha = sinh(1.0 / (q + q)) * sin(angle);
	double middle = cos(angle) * -2.0;
	double low = alpha / amplitude;
	double scale = 0.5 / (low + 1.0);
	double high = alpha * amplitude;
	out[0] = to_fraction_24((high + 1.0) * scale);
	out[1] = to_fraction_24(scale * middle);
	out[2] = to_fraction_24((1.0 - high) * scale);
	out[3] = to_fraction_24(-(scale * middle));
	out[4] = to_fraction_24(-((1.0 - low) * scale));
}

// Turns the title's values for a filter, two filters or the reverb into those of the effect and hands them to it. The title calls
// this directly; it must have loaded an image with at least one effect before. `out` may be null; else it gets the values, also if the
// effect could not take them. Fails if there is no device, no such effect, or no such type. Only for the reverb it returns 0, and leaves
// `out` as it was, if the effect's state cannot be read, also because there is no such effect.
//
// As in the original the number of bytes that go to the effect and to `out` for the reverb can become wrong. It is a static variable,
// `reverb_parameter_bytes`, and lies at the same address as two others, which hold the number of samples in an output ring; each of the three
// is set when its own function runs for the first time. If restart_signal_processors, which runs after an error, does so for the first time
// after this function, the 0x108 here become 0x800: from then on both get 1,784 bytes too many, of what lies in memory behind the parameters.
// @symbol ?reverb_parameter_bytes@?1??XAudioSetEffectData@@YGJKPBUs_effect_description@@PAUs_effect_result@@@Z@4KA 0x385768
// @retail 0x37ba6f
extern "C" HRESULT __stdcall XAudioSetEffectData(dword effect, const s_effect_description *description, s_effect_result *out)
{
	HRESULT result = 0;
	static dword reverb_parameter_bytes = reverb_parameters_size();     // shares its address with others, see c_hardware::init_ring_registers
	union
	{
		dword filter[5];
		struct { dword volume; dword filter_1[5]; dword filter_2[5]; } filters;
	};
	if (!g_sound_device)
		result = k_dserr_invalidcall;
	else
	{
		switch (description->type)
		{
		case _effect_reverb:
		{
			s_reverb_program program;
			s_reverb reverb;
			c_reverb_converter converter;
			// the state of the effect as it is, with the new parameters and the order to read them
			if (FAILED(g_sound_device->get_effect_data(effect, 0, &program, k_reverb_parameters)))
				break;
			reverb.values = description->reverb;
			converter.convert(&reverb, &program);
			program.flags |= k_reverb_changed;
			result = g_sound_device->set_effect_data(effect, k_reverb_flags, &program.flags, sizeof(program.flags), k_effect_deferred);
			if (SUCCEEDED(result))
				result = g_sound_device->set_effect_data(effect, k_reverb_parameters, program.parameters, reverb_parameter_bytes, k_effect_deferred);
			if (SUCCEEDED(result))
				result = g_sound_device->commit_effect_data();
			COPY_RESULT(program.parameters, reverb_parameter_bytes)
			break;
		}
		case _effect_filter:
		{
			compute_peaking_filter(description->filter.frequency, description->filter.q, description->filter.gain, filter);
			result = g_sound_device->set_effect_data(effect, k_filter_offset, filter, sizeof(filter), 0);
			COPY_RESULT(filter, sizeof(filter))
			break;
		}
		case _effect_two_filters:
		{
			filters.volume = to_fraction_24(description->filters.volume);
			compute_peaking_filter(description->filters.frequency_1, description->filters.q_1, description->filters.gain_1, filters.filter_1);
			compute_peaking_filter(description->filters.frequency_2, description->filters.q_2, description->filters.gain_2, filters.filter_2);
			result = g_sound_device->set_effect_data(effect, k_filter_offset, &filters, sizeof(filters), 0);
			COPY_RESULT(&filters, sizeof(filters))
			break;
		}
		default:
			result = k_dserr_invalidcall;
			break;
		}
	}
	return result;
}

// Calculates the parameters of the reverb effect from the listener's reverb. `program` must hold the state of the effect, as for
// c_reverb_converter::convert. Also works in a deferred procedure. The functions of the converter are in another file: this one
// does not see their bodies.
// @retail 0x37b138
void __stdcall reverb_convert(const s_reverb *reverb, s_reverb_program *program)
{
	c_reverb_converter converter;
	c_fpu_state state;
	if (g_prepare_before_conversion)
		converter.prepare();      // never runs, because nothing sets the switch. Without a program yet it would write anywhere
	converter.convert(reverb, program);
}
