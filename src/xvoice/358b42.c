// Speech codec "wmav": quantizing the gains of the two code books, and the random code book for silence.
// @flags /O1 /Oi
#include "wmav_lib.h"

double log10(double);
double sqrt(double);
int abs(int);

void fast_convolve(float *out, const float *a, const float *b, short count);
float function_3425b3(const float *a, const float *b, short count);
void float_copy_WMSP(const float *from, float *to, word count);
void compute_sdev(const float *values, float *deviation, word count);

extern const float data_42a570[];        // limits and levels of the gains
extern const float data_430118[];
extern const float data_42a670[];
extern const float data_42aa70[];
extern const float data_430620[];
extern const float data_430218[];       // pairs of gains
extern const float data_430418[];
extern const float data_42f0b8[1000];    // noise

void quantize_fcbgain(const float *levels, const float *limits, short count, float *value, short *index)
{
	short last;

	*index = 0;
	while (count >= 2)
	{
		count /= 2;
		last = count - 1;
		if (*value > limits[last])
		{
			*index += count;
			limits += count;
		}
	}
	*value = levels[*index];
}

void q_gain_Silent_8b_FCB(float *gain, short *index)
{
	float level = (float)log10(*gain);

	quantize_fcbgain(data_42aa70, data_42a670, 256, &level, index);
	*gain = data_430620[*index];
}

void q_gain_Unvoiced_28b_FCB(float *gain, short *index)
{
	quantize_fcbgain(data_430118, data_42a570, 64, gain, index);
}

void q_gain_joint_fcb_acb(float energy, const float *pitch, const float *code, const float *target, const float *filter, short count,
	float *pitch_gain, float *code_gain, short *index, float *error, float scale, float *factor)
{
	float filtered[160];
	float code_energy, target_pitch, target_code, pitch_code, best, value, a, b;
	short i, best_i = 0;

	fast_convolve(filtered, code, filter, count);
	code_energy = function_3425b3(filtered, filtered, count);
	target_pitch = (function_3425b3(target, pitch, count) * 2.0f);
	target_code = (function_3425b3(target, filtered, count) * 2.0f);
	pitch_code = (function_3425b3(pitch, filtered, count) * 2.0f);
	best = -3.402823466e+38f;
	for (i = 0; i < 128; i++)
	{
		a = data_430418[i];
		b = scale * data_430218[i];
		value = (target_code - code_energy * b - pitch_code * a) * b + (target_pitch - a * energy) * a;
		if (value > best)
		{
			best = value;
			best_i = i;
		}
	}
	*pitch_gain = data_430418[best_i];
	*code_gain = (scale * data_430218[best_i]);
	*index = best_i;
	*error = best;
	*factor = data_430218[best_i];
}

void fcb_s(word seed, short count, float *out, const float *target, float *gain, short frame)
{
	dword number = (frame * 1879 + seed) % 0xffff;
	short at;
	float deviation, level;

	at = (short)((word)abs(number * 49995 / (number % 9 * 5 + 6)) % (1000 - count));
	float_copy_WMSP(&data_42f0b8[at], out, count);
	compute_sdev(target, &deviation, count);
	level = (float)sqrt(function_3425b3(out, out, count) / count);
	*gain = (float)(deviation * 0.699999988f) / level;
}
