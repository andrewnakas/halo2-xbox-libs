// Low-rate speech codec: how well a pitch explains the spectrum of a frame.
// @flags /O2 /QIf
#include "nelly_lib.h"

#define SQR(x) ((x) * (x))

typedef struct { float re, im; } s_complex;

extern const float data_43a670[224];    // shape of a spectral line, 32 values for each step of the spectrum

static __inline int round_to_int(float value)
{
	int result;

	__asm fld value
	__asm fistp result
	return result;
}

static __inline float square(float re, float im)
{
	return re * re + im * im;
}

float VoicingLD(float pitch, const s_complex *spectrum, int band)
{
	float sum = 0.0f;
	float spacing = 512.0f / pitch;
	int count = (int)(band / spacing);
	int step = round_to_int(spacing * 32768.0f);
	int half = step >> 1;
	int end = (half + 0x4000) >> 15;
	int position = 0;
	int i;

	for (i = 1; i <= count; i++)
	{
		float power = 1e-16f;
		float rest;
		float value, x, y;
		float re, im;
		int start;
		int at;
		const s_complex *p;

		position += step;
		start = end;
		end = (position + half + 0x4000) >> 15;
		p = &spectrum[(position + 0x4000) >> 15];
		re = p->re;
		im = p->im;
		at = start * 32 - ((position + 0x200) >> 10);
		p = &spectrum[start];
		for (; at <= -112; at += 32)
		{
			power += SQR(p->re) + SQR(p->im);
			p++;
			start++;
		}
		rest = power;
		for (; at < 112 && start < end; at += 32)
		{
			power += SQR(p->re) + SQR(p->im);
			{
			float x = p->re - re * data_43a670[at + 112];
			float y = p->im - im * data_43a670[at + 112];
			rest += SQR(x) + SQR(y);
			}
			p++;
			start++;
		}
		for (; start < end; start++)
		{
			value = SQR(p->re) + SQR(p->im);
			power += value;
			rest += value;
			p++;
		}
		sum += rest / power;
	}
	return 1.0f - sum / count;
}

int FindBand4VoicLD(int count, float pitch)
{
	int band = round_to_int(512.0f / pitch * 3.9f);

	if (band > count)
		band = count;
	return band;
}
