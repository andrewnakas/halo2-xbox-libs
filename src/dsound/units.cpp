// Conversions of units: factor_to_volume turns factors into hundredths of a decibel, factor_to_pitch and rate_to_pitch turn
// speeds and sample rates into pitches.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"

extern "C" double log10(double);

// Converts a number to an integer by cutting its fraction off. The same function stands a second time in reverb.cpp, which says
// why; both must stay equal.
// @retail 0x379d4b
long __stdcall float_to_long(float value)
{
	__asm cvttss2si eax, value
}

// Turns a factor from 0 to 1 into a volume in hundredths of a decibel: 0 at full strength, -10000 (silence) at 0.
// @retail 0x379d54
long __stdcall factor_to_volume(float factor)
{
	if (factor <= 0.0f)
		return k_volume_silent;
	if (factor >= 1.0f)
		return 0;
	return float_to_long((float)log10(factor) * 2000.0f);   // 20 decibels for each power of ten
}

// Returns the pitch that a sample rate needs. The processor plays 48,000 samples a second, so that rate is pitch 0.
// @retail 0x379f7a
long __stdcall rate_to_pitch(dword rate)
{
	c_fpu_state state;
	if (rate == k_processor_rate)
		return 0;
	return factor_to_pitch(rate * (1.0f / k_processor_rate));
}

// Turns a factor on the speed of playing, which must be above 0, into a pitch: 0 for 1, and 4096 more for each octave.
// @retail 0x3801df
long __stdcall factor_to_pitch(float factor)
{
	float octave = k_pitch_octave;
	long pitch;
	__asm
	{
		fld octave
		fld factor
		fyl2x
		fistp pitch
	}
	return pitch;
}
