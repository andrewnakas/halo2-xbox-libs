// The product of two spectra, with which the speech codec filters its output.
//
// The C version of the assembly in src/xvoice/speech_post_filter.c.
#include "codecs.h"

#define k_complex_numbers 63

// Multiplies a spectrum by another one. As the real transform leaves them, the first and the last value are real, with 63 complex ones between
// them: 0 is the first value, 1 is not used, then come pairs, and 128 is the last value.
// Stands for spectrum_multiply (0x34c802).
void spectrum_multiply(float *spectrum, const float *factor)
{
	int i;

	spectrum[0] *= factor[0];
	for (i = 1; i <= k_complex_numbers; i++)
	{
		double re = spectrum[2 * i], im = spectrum[2 * i + 1], factor_re = factor[2 * i], factor_im = factor[2 * i + 1];

		spectrum[2 * i] = (float)(re * factor_re - im * factor_im);
		spectrum[2 * i + 1] = (float)(re * factor_im + im * factor_re);
	}
	spectrum[2 * i] *= factor[2 * i];
}
