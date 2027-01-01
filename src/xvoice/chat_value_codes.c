// Chat codec: pitch, voicing and gain as numbers and back.
// @flags /O2 /QIf
#include "chat_codec.h"

double log(double);
double exp(double);

#define k_pitch_numbers 85.12109375f    // 255 / ln(160 / 8): this many numbers for a factor of e
#define k_voicing_count 8                // values of a voicing in the table g_voicings
#define k_gain_count 64                  // values of a gain in the table g_gains

// Returns the number of a pitch, 0 to 255: 0 is 160 samples, and each step is 1.2 percent shorter. 5.075 is the natural logarithm
// of 160.
// @retail 0x348090
int pitch_quantize(float pitch)
{
	float level;

	pitch = pitch > k_pitch_minimum ? pitch : k_pitch_minimum;
	pitch = pitch > k_pitch_maximum ? k_pitch_maximum : pitch;
	level = (float)(5.075173854827881 - log(pitch));
	return round_to_int(level * k_pitch_numbers);
}

// Returns the pitch with this number, in samples. 5.075 is the logarithm of 160 again, 0.01174797 is 1 / k_pitch_numbers.
// @retail 0x3480f0
float pitch_dequantize(int code)
{
	return (float)exp(5.075173855f - code * 0.01174797f);
}

// Estimates the unsent first-half pitch from the previous and current periods, averaging them when they are close.
// @retail 0x348120
float pitch_of_first_half(float previous_pitch, float pitch, float previous_voicing, float voicing)
{
	return pitch_between(previous_pitch, pitch, previous_voicing, voicing);
}

// Returns the number for the voicing of both halves of a frame: that of the nearest of eight values for the second half, plus 8
// if the first half is nearer to this value than to the voicing of the frame before.
// @retail 0x348130
int voicing_quantize(float previous, float first, float second)
{
	int near_second = 0;
	int code = table_find_nearest(second, g_voicings, k_voicing_count);
	float a = previous - first;
	float b = g_voicings[code] - first;

	if (b * b < a * a)
		near_second = 1;
	return code + near_second * k_voicing_count;
}

// Decodes the second half's voicing. The first half keeps the previous value unless bit 3 selects the new one.
// @retail 0x348180
void voicing_dequantize(int code, float previous, float *first, float *second)
{
	int near_second = code & k_voicing_count;

	*second = table_get(g_voicings, k_voicing_count, code - near_second);
	if (near_second == 0)
		*first = previous;
	else
		*first = *second;
}

// Returns the number of the nearest of 64 gains.
// @retail 0x33d3b0
int frame_gain_quantize(float gain)
{
	return table_find_nearest(gain, g_gains, k_gain_count);
}

// Looks up the frame gain by index, using the first gain for any index at or above the table size.
// @retail 0x33d3d0
float frame_gain_dequantize(int index)
{
	return table_get(g_gains, k_gain_count, index);
}
