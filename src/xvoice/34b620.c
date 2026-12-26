// Low-rate speech codec: from the spectrum parameters of a frame to its envelope.
// @flags /O2 /QIf
#include "nelly_lib.h"

void ASK2K(int order, const float *in, float *out);
void NellyKsToAs(const float *reflection, float *filter, int order);
void NellyAsToCs(float gain, const float *filter, int order, float *cepstrum, int count);
void NellyCsToEnv(const float *cepstrum, int count, int size, float *spectrum);
void NellyDemultiplex(const float *spectrum, float *magnitude, float *phase, int count);
void PostFilter(float *magnitude, float gain, const float *reflection);

void NellyAskToEnv(const float *parameters, float gain, float *magnitude, float *phase, float *reflection, float *filter)
{
	float spectrum[130];
	float cepstrum[44];

	ASK2K(12, parameters, reflection);
	NellyKsToAs(reflection, filter, 12);
	NellyAsToCs(gain, filter, 12, cepstrum, 44);
	NellyCsToEnv(cepstrum, 44, 7, spectrum);
	NellyDemultiplex(spectrum, magnitude, phase, 64);
	PostFilter(magnitude, gain, reflection);
}
