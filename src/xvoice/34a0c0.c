// Low-rate speech codec: pitch between two frames.
// @flags /O2 /QIf
#include "nelly_lib.h"

float MidEstPitch(float previous_pitch, float pitch, float previous_voicing, float voicing)
{
	float best, best_voicing;

	if (previous_pitch * 1.25f >= pitch && previous_pitch * 0.8f <= pitch)
		return (previous_pitch + pitch) * 0.5f;
	if (previous_voicing > voicing)
	{
		best = previous_pitch;
		best_voicing = previous_voicing;
	}
	else
	{
		best = pitch;
		best_voicing = voicing;
	}
	if (best < 30.0f && best_voicing * best * 0.5f < 1.0f)
		return pitch > previous_pitch ? pitch : previous_pitch;
	return best;
}
