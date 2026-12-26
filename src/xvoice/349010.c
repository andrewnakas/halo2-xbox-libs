// Low-rate speech codec: finds the pitch in the spectrum of a frame.
// @flags /O2 /QIf
#include "nelly_lib.h"

typedef struct                  // 8 bytes
{
	float pitch;                 // 0x0   of the last frame
	float field_4;
} s_pitch_state;

int __stdcall ippsMinIndx_32f(const float *values, int count, float *value, int *index);
void MagSqIL(const float *spectrum, int count, float *magnitudes);
void SelectPeaks(float *magnitudes, int count, int *peaks, int *peak_count, float value);
float powerpoly_125(float value);
int SelectPitchCandidates(float *magnitudes, int count, int *peaks, int peak_count, float *pitches, float *values, float pitch, float value,
	int *chosen);
int FindBand4VoicLD(int count, float pitch);
float VoicingLD(float pitch, const float *spectrum, int band);

extern const float data_42cae8[0x59];

void GetPitchTable(const float **table, int *count)
{
	*table = data_42cae8;
	*count = 0x59;
}

short NellyInitLDPDA(s_pitch_state **state)
{
	*state = NCISysAlloc(sizeof(s_pitch_state), 0x800e);
	if (*state == 0)
		return 1;
	(*state)->pitch = 100.0f;
	(*state)->field_4 = 0.0f;
	return 0;
}

short NellyFreeLDPDA(s_pitch_state **state)
{
	if (*state != 0)
		NCISysFree(*state, 0x800e);
	return 0;
}

// where the last twentieth of the energy starts
static int function_349090(const float *values, int count)
{
	float sum = 0.0f;
	float limit;
	int last = count - 1;
	int i;

	for (i = last; i >= 0; i--)
		sum += values[i];
	limit = sum * 0.05f;
	sum = 0.0f;
	for (i = last; i >= 0; i--)
	{
		sum += values[i];
		if (sum >= limit)
			break;
	}
	i += 2;
	return i < 0x4c ? 0x4c : i;
}

float NellyLDPDA(const float *spectrum, s_pitch_state *state)
{
	float magnitudes[102];
	int peaks[51];
	float values[3];
	float pitches[3];
	float voicing[3];
	float scale;
	int i, count, peak_count, last, chosen, band, best;

	MagSqIL(spectrum, 102, magnitudes);
	ippsMinIndx_32f(magnitudes, 102, &scale, &i);
	count = function_349090(magnitudes, 0x60);
	SelectPeaks(magnitudes, count, peaks, &peak_count, scale);
	if (scale > 0.0f)
		scale = 1.0f / scale;
	for (i = count - 1; i >= 0; i--)
	{
		magnitudes[i] *= scale;
		magnitudes[i] = powerpoly_125(magnitudes[i]);
	}
	last = SelectPitchCandidates(magnitudes, count, peaks, peak_count, pitches, values, state->pitch, state->field_4, &chosen);
	band = FindBand4VoicLD(count, pitches[last - 1]);
	for (i = last - 1; i >= 0; i--)
		voicing[i] = VoicingLD(pitches[i], spectrum, band);
	last--;
	best = 0;
	if (chosen < last)
	{
		if (chosen == 0 || voicing[0] * 0.75f <= voicing[chosen])
		{
			if (voicing[chosen] * 1.1f <= voicing[last])
				best = last;
			else
				best = chosen;
		}
	}
	else if (voicing[0] * 0.88f <= voicing[last])
		best = last;
	state->pitch = pitches[best];
	state->field_4 = values[best];
	return state->pitch;
}
