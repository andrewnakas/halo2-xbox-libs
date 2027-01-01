// The stereo output of the music decoder. Its C version in in_c/wmadec has short records of its own, which hold only what it uses. This gives it copies
// in that form and puts back what it has changed. The names that both headers have are changed for the short one.
#define s_codec s_short_codec
#define s_channel s_short_channel
#define stereo_write_samples_16 write_stereo
#define fourier_transform_sse transform_of_short_codec
#include "../../in_c/wmadec/output_fast.c"
#undef s_codec
#undef s_channel
#undef stereo_write_samples_16
#undef fourier_transform_sse
#include "wmadec_lib.h"

// Writes the next samples of both channels to `to`, see src/wmadec/output_fast.c. `unused` is a parameter that all functions have which
// s_codec::write_samples can point to.
long __stdcall stereo_write_samples_16(s_codec *codec, short *to, short *count, dword unused)
{
	s_short_codec copy;
	int i;

	copy.half_block = codec->half_block;
	copy.rise_end = codec->rise_end;
	copy.fall_begin = codec->fall_begin;
	copy.rising_window = codec->rising_window;
	for (i = 0; i < 2; i++)
	{
		copy.channels[i].output_next = codec->channels[i].output_next;
		copy.channels[i].overlap = (const uint16_t *)codec->channels[i].overlap;
		copy.channels[i].overlap_signs = (const uint16_t *)codec->channels[i].overlap_signs;
		copy.channels[i].overlap_next = (const uint16_t *)codec->channels[i].overlap_next;
		copy.channels[i].position = codec->channels[i].position;
	}
	write_stereo(&copy, to, count);
	codec->rising_window = copy.rising_window;
	for (i = 0; i < 2; i++)
	{
		codec->channels[i].output_next = (float *)copy.channels[i].output_next;
		codec->channels[i].overlap_next = (short *)copy.channels[i].overlap_next;
		codec->channels[i].position = (short)copy.channels[i].position;
	}
	return 0;
}
