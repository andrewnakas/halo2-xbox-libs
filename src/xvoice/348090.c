// Low-rate speech codec: quantizing pitch and voicing.
// @flags /O2 /QIf
#include "nelly_lib.h"

double log(double);
double exp(double);

int ScalarQuant(float value, const float *table, int count);
float ScalarLUT(const float *table, int count, int code);
float MidEstPitch(float previous_pitch, float pitch, float previous_voicing, float voicing);

extern const float data_42ca88[8];

static __inline int round_to_int(float value)
{
	int result;

	__asm fld value
	__asm fistp result
	return result;
}

int NellyQuanPitchSC3(float pitch)
{
	float level;

	pitch = pitch > 8.0f ? pitch : 8.0f;
	pitch = pitch > 160.0f ? 160.0f : pitch;
	level = (float)(5.075173854827881 - log(pitch));
	return round_to_int(level * 85.12109375f);
}

float NellyUnQuanPitchSC3(int code)
{
	return (float)exp(5.075173855f - code * 0.01174797f);
}

float function_348120(float previous_pitch, float pitch, float previous_voicing, float voicing)
{
	return MidEstPitch(previous_pitch, pitch, previous_voicing, voicing);
}

// voicing of the second half, and whether the first half is nearer to it or to the frame before
int QuanPvSC3(float previous, float first, float second)
{
	int near_second = 0;
	int code = ScalarQuant(second, data_42ca88, 8);
	float a = previous - first;
	float b = data_42ca88[code] - first;

	if (b * b < a * a)
		near_second = 1;
	return code + near_second * 8;
}

void UnQuanPvSC3(int code, float previous, float *first, float *second)
{
	int near_second = code & 8;

	*second = ScalarLUT(data_42ca88, 8, code - near_second);
	if (near_second == 0)
		*first = previous;
	else
		*first = *second;
}
