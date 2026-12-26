// Low-rate speech codec: pitch and voicing of the first half of a frame.
// @flags /O2 /QIf
#include "nelly_lib.h"

double fabs(double);

float MidEstPitch(float previous_pitch, float pitch, float previous_voicing, float voicing);
int NellyAdaptiveWindow(float pitch);
void GetFrameSpCBM(s_circular_buffer *buffer, int offset, int count, float *samples);
void HammingWindowNormSC(float *samples, int count);
float TDPitchRefine(const float *samples, int count, float pitch, float *peak, float share);

static float function_34aaa0(float *last_peak, float previous_voicing, float voicing, float peak, float middle_peak)
{
	float result;

	if (*last_peak < 0.1f)
		*last_peak = 0.1f;
	if (peak < 0.1f)
		peak = 0.1f;
	if (fabs(voicing - previous_voicing) < 0.15000000596046448)
		result = (previous_voicing + voicing) * 0.5f;
	else
	{
		if (middle_peak < 0.35f)
			result = voicing > previous_voicing ? previous_voicing / *last_peak : voicing / peak;
		else
			result = voicing > previous_voicing ? voicing / peak : previous_voicing / *last_peak;
		result *= middle_peak;
	}
	if (result < 0.0f)
		result = 0.0f;
	else if (result > 1.0f)
		result = 1.0f;
	*last_peak = peak;
	return result;
}

void MidFrameParam(s_nelly_encoder *encoder, s_nelly_params *params, int offset, int ready, float peak, int vocal_fry)
{
	s_circular_buffer *input;
	float samples[261];
	float pitch, middle_peak;
	int count;

	pitch = MidEstPitch(encoder->field_34, params->field_28, encoder->field_30, params->field_2c[0]);
	if (vocal_fry == 1)
		pitch *= 2.0f;
	input = encoder->input;
	count = NellyAdaptiveWindow(pitch);
	GetFrameSpCBM(input, offset, count, samples);
	HammingWindowNormSC(samples, count);
	params->field_0 = TDPitchRefine(samples, count, pitch, &middle_peak, 0.1f);
	if (vocal_fry == 1)
		params->field_0 *= 0.5f;
	params->field_4[0] = function_34aaa0((float *)&encoder->field_1c, encoder->field_30, params->field_2c[0], peak, middle_peak);
}
