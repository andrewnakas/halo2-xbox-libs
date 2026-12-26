// Low-rate speech codec: turning the parameters of a frame into numbers and back.
// @flags /O2
#include "nelly_lib.h"

void *memcpy(void *, const void *, unsigned int);

int QuanPvSC3(float previous, float first, float second);
void UnQuanPvSC3(int code, float previous, float *first, float *second);
int NellyQuanPitchSC3(float pitch);
float NellyUnQuanPitchSC3(int code);
float function_348120(float previous_pitch, float pitch, float previous_voicing, float voicing);
int QuanGainSC3(float gain);
float UnQuanGainSC3(int code);
void NellyMSVQEncPred(float *spectrum, int *codes, int count, float voicing);
void NellyMSVQDecPred(int *codes, float *spectrum, int count, float voicing);
float NellyGetDecPrevPvSC(s_nelly_decoder *decoder);
float NellyGetDecPrevPitchSC(s_nelly_decoder *decoder);

void NellyQuantSC3(s_nelly_codes *codes, s_nelly_encoder *encoder, s_nelly_params *params)
{
	s_nelly_half *half = (s_nelly_half *)&params->field_28;
	float pitch;

	codes->field_4 = QuanPvSC3(encoder->field_38, params->field_4[0], half->voicing[0]);
	UnQuanPvSC3(codes->field_4, encoder->field_38, &params->field_4[0], &half->voicing[0]);
	codes->pitch = NellyQuanPitchSC3(half->pitch);
	pitch = NellyUnQuanPitchSC3(codes->pitch);
	half->pitch = pitch;
	params->field_0 = function_348120(encoder->field_3c, pitch, encoder->field_38, half->voicing[0]);
	codes->gain = QuanGainSC3(params->gain);
	memcpy(params->field_84, params->field_54, sizeof(params->field_84));
	NellyMSVQEncPred(params->field_54, codes->field_c, 12, half->voicing[0]);
	encoder->field_38 = half->voicing[0];
	encoder->field_3c = half->pitch;
}

void NellyUnQuantSC3(s_nelly_codes *codes, s_nelly_decoder *decoder, s_nelly_params *params)
{
	s_nelly_half *half = (s_nelly_half *)&params->field_28;
	float voicing = NellyGetDecPrevPvSC(decoder);
	float previous = NellyGetDecPrevPitchSC(decoder);
	float pitch;

	UnQuanPvSC3(codes->field_4, voicing, &params->field_4[0], &half->voicing[0]);
	pitch = NellyUnQuanPitchSC3(codes->pitch);
	half->pitch = pitch;
	params->field_0 = function_348120(previous, pitch, voicing, half->voicing[0]);
	params->gain = UnQuanGainSC3(codes->gain);
	NellyMSVQDecPred(codes->field_c, params->field_54, 12, half->voicing[0]);
}
