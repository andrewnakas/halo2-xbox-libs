// Low-rate speech codec: setting up the encoder and finding the parameters of a frame.
// @flags /O2 /QIf
#include "nelly_lib.h"

void *memset(void *, int, unsigned int);
void *memcpy(void *, const void *, unsigned int);

int InitSpCBM(int size, s_nelly_encoder *encoder);
void FreeSpCBM(s_nelly_encoder *encoder);
void PutFrameSpCBM(s_circular_buffer *buffer, int offset, int count, const float *samples);
void GetFrameSpCBM(s_circular_buffer *buffer, int offset, int count, float *samples);
short NellyInitPreProc(void **state, float factor);
void NellyFreePreProc(void **state);
void NellyPreProcess(const void *input, float *output, int count, void *state, int downsample);
void NellyInitLDPDA(void **state);
void NellyFreeLDPDA(void **state);
float NellyLDPDA(float *spectrum, void *state);
void NellyInitVocalFry(void **state);
void NellyFreeVocalFry(void **state);
short Detect_VocalFry(s_nelly_params *params, void *state, float *coefficients, int order);
void UpdateVF_States(s_nelly_params *params, void *state);
void NellyInitEstOnset(void **state);
void NellyFreeEstOnset(void **state);
int EstOnset(void *state, s_circular_buffer *buffer, int offset, int count, float *work);
int ippNellyInit(void);
int ippNellyInitRealFft(void);
void ippNellyFreeRealFft(void);
float ippNellyDotProd(const float *a, const float *b, int count);
void SymWindowSignal(const float *in, const float *window, float *out, int count);
void NellyFftCenter(float *in, int count, float *out, int order);
int NellyAdaptiveWindow(float pitch);
void ScaleVector(const float *in, int count, float factor, float *out);
void HammingWindowNormSC(float *samples, int count);
void NellyDemultiplex(float *spectrum, float *magnitude, float *phase, int count);
void NellySTFTpeaks(float *magnitude, float *phase, float *envelope, float *frequencies, float *heights, int *count);
void NellySeevocFlattop(float *in, float *frequencies, float *heights, int count, float *out, float spacing);
void NellySTCVoicing(int *state, float *envelope, float *pitch, float *voicing, float *frequencies, float *heights, int count);
void linearinterp(float spacing, float *envelope, int count);
void LogEnvelopeToAs(float *envelope, int order, float *gain, float *coefficients, float *reflections);
void K2ASK(int order, float *reflections, float *spectrum);
float TDPitchRefine(const float *samples, int count, float pitch, float *peak, float share);
float ModifyPv(float peak, float voicing, float previous_voicing, float pitch, float previous_pitch);
void MidFrameParam(s_nelly_encoder *encoder, s_nelly_params *params, int offset, int ready, float peak, int vocal_fry);

extern const float data_418620[];

short NellyInitEncodeSC3(s_nelly_encoder **out, dword value)
{
	s_nelly_encoder *encoder = NCISysAlloc(sizeof(s_nelly_encoder), 0x8008);

	*out = encoder;
	if (encoder == 0)
		return 1;
	encoder->field_40 = value;
	encoder->use_font = 1;
	encoder->font = NCISysAlloc(sizeof(s_voice_font), 0x8009);
	if (encoder->font == 0)
		return 1;
	if (InitSpCBM(0x173, encoder))
		return 1;
	if (NellyInitPreProc(&encoder->preprocess, 0.99f))
		return 1;
	encoder->field_8 = 0;
	NellyInitLDPDA(&encoder->pitch_state);
	NellyInitVocalFry(&encoder->vocal_fry);
	NellyInitEstOnset(&encoder->onset);
	encoder->field_20 = 1;
	encoder->field_28 = 1;
	encoder->field_1c = 0;
	encoder->field_30 = 0.0f;
	encoder->field_34 = 100.0f;
	encoder->field_38 = 0.0f;
	encoder->field_3c = 100.0f;
	if (ippNellyInit())
		return NCI_ERROR_TABLES;
	if (ippNellyInitRealFft())
		return 1;
	return 0;
}

short NellyFreeEncodeSC3(s_nelly_encoder **state)
{
	s_nelly_encoder *encoder = *state;

	if (encoder != 0)
	{
		FreeSpCBM(encoder);
		NellyFreePreProc(&encoder->preprocess);
		NellyFreeLDPDA(&encoder->pitch_state);
		NellyFreeVocalFry(&encoder->vocal_fry);
		NellyFreeEstOnset(&encoder->onset);
		NCISysFree(encoder->font, 0x8009);
		NCISysFree(encoder, 0x8008);
		ippNellyFreeRealFft();
	}
	return 0;
}

// the pitch of the frame; also its energy
static float function_33c2d0(s_circular_buffer *input, void *pitch_state, float *energy)
{
	float samples[514];

	GetFrameSpCBM(input, 145, 291, samples);
	SymWindowSignal(samples, data_418620, samples, 291);
	*energy = ippNellyDotProd(samples, samples, 291) * (1.0f / 291.0f);
	NellyFftCenter(samples, 291, samples, 9);
	return NellyLDPDA(samples, pitch_state);
}

// magnitudes and phases of a window that fits the pitch
static void function_33c360(s_circular_buffer *input, float *spectrum, float pitch, void *onset_state, float *phase, int *width, int *position)
{
	float samples[261];
	int count = NellyAdaptiveWindow(pitch);
	int onset = EstOnset(onset_state, input, 145, count, samples);

	*position = onset;
	GetFrameSpCBM(input, onset + 145, count, samples);
	ScaleVector(samples, count, 2.0f, samples);
	HammingWindowNormSC(samples, count);
	NellyFftCenter(samples, count, spectrum, 9);
	NellyDemultiplex(spectrum, spectrum, phase, 256);
	*width = count;
}

static void function_33c400(s_nelly_encoder *encoder, s_circular_buffer *input, float *magnitude, float *phase, s_nelly_params *params,
	int width, int position, int *vocal_fry, float *peak)
{
	s_voice_font *font = encoder->font;
	float coefficients[100];
	float reflections[100];
	float envelope[256];
	float samples[291];
	float warped[256];
	int count, k;
	float gain = 1.0f;
	s_nelly_half *half = (s_nelly_half *)&params->field_28;
	float spacing;

	for (k = 0; k < 100; k++)
		coefficients[k] = 0.0f;
	for (k = 0; k < 100; k++)
		reflections[k] = 0.0f;
	NellySTFTpeaks(magnitude, phase, envelope, coefficients, reflections, &count);
	spacing = 512.0f / half->pitch;
	NellySeevocFlattop(envelope, coefficients, reflections, count, envelope, spacing);
	NellySTCVoicing(&encoder->field_8, envelope, &half->pitch, half->voicing, coefficients, reflections, count);
	linearinterp(spacing, envelope, 256);
	if (encoder->use_font && (font->field_40 || font->field_42 || font->field_44))
	{
		float scale = font->field_38;
		float *out;
		int i;

		if (scale < 0.0)
			scale = 1.0f;
		LogEnvelopeToAs(envelope, 12, &gain, coefficients, reflections);
		k = 256;
		i = 0;
		out = warped;
		while (k--)
		{
			short from = (short)(i * scale);

			*out = envelope[(short)(i * scale)];
			if (from < 256)
				*out = envelope[from];
			else
				*out = envelope[255];
			i++;
			out++;
		}
		memcpy(envelope, warped, sizeof(warped));
	}
	LogEnvelopeToAs(envelope, 12, &params->gain, coefficients, reflections);
	if (encoder->use_font)
		font->field_3c = params->gain / gain;
	K2ASK(12, reflections, params->field_54);
	GetFrameSpCBM(input, position + 145, width, samples);
	ScaleVector(samples, width, 2.0f, samples);
	HammingWindowNormSC(samples, width);
	TDPitchRefine(samples, width, half->pitch, peak, 0.0f);
	half->voicing[0] = ModifyPv(*peak, half->voicing[0], encoder->field_30, half->pitch, encoder->field_34);
	*vocal_fry = Detect_VocalFry(params, encoder->vocal_fry, coefficients, 12);
	if (*vocal_fry == 1)
		half->pitch *= 0.5f;
}

// applies the voice font to pitch and voicing
static void function_33c6e0(s_voice_font *font, float *voicing, float *pitch)
{
	float frequency;

	if (font->field_44)
	{
		*voicing = font->field_50 * *voicing;
		return;
	}
	if (font->field_42)
	{
		*pitch = 8000.0f / *pitch;
		frequency = *pitch * font->field_4c + font->field_48;
	}
	else
	{
		*pitch = 8000.0f / *pitch;
		frequency = *pitch * font->field_c;
	}
	*pitch = frequency;
	if (frequency < 50.0f)
		*pitch = 50.0f;
	else if (frequency > 1000.0f)
		*pitch = 1000.0f;
	*pitch = 8000.0f / *pitch;
}

short NellyEncodeSC(const void *input, s_nelly_encoder *encoder, s_nelly_params *params, int downsample)
{
	s_circular_buffer *buffer = encoder->input;
	s_voice_font *font = encoder->font;
	float magnitude[514];
	s_nelly_half *half = (s_nelly_half *)&params->field_28;
	int vocal_fry = 0;
	int position = 0;
	int width;
	float peak;

	if ((encoder->field_28 & encoder->field_20) == 0)
		return 1;
	{
		float samples[160];

		NellyPreProcess(input, samples, 160, encoder->preprocess, downsample);
		PutFrameSpCBM(buffer, 0, 160, samples);
	}
	{
		float phase[256];

		half->pitch = function_33c2d0(buffer, encoder->pitch_state, &encoder->field_2c);
		function_33c360(buffer, magnitude, half->pitch, encoder->onset, phase, &width, &position);
		function_33c400(encoder, buffer, magnitude, phase, params, width, position, &vocal_fry, &peak);
	}
	MidFrameParam(encoder, params, 225, (short)encoder->field_28, peak, vocal_fry);
	UpdateVF_States(params, encoder->vocal_fry);
	encoder->field_34 = half->pitch;
	encoder->field_30 = half->voicing[0];
	encoder->field_24 = encoder->field_28;
	if (encoder->use_font && (font->field_40 || font->field_42 || font->field_44))
	{
		float voicing = half->voicing[0];
		float pitch = half->pitch;

		function_33c6e0(font, &voicing, &pitch);
		half->pitch = pitch;
		half->voicing[0] = voicing;
		params->gain = font->field_3c * params->gain;
	}
	return 0;
}
