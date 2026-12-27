// The code vectors of silence and of unvoiced speech: pieces of a table of 1000 random values. For silence the seed says where, for unvoiced
// speech the encoder searches the best piece.
// @flags /O1 /Oi
#include "wmav_lib.h"

double sqrt(double);
int abs(int);

float speech_dot_product(const float *a, const float *b, short count);
void float_copy(const float *from, float *to, word count);
void mean_magnitude(const float *values, float *deviation, word size);
int cpu_has_sse(void);
float dot_product(const float *a, const float *b, short count);
void speech_convolve(float *out, const float *a, const float *b, short count);

extern const float g_noise[1000];

// Where the noise of a part begins, from the seed and the number of the part.
// @retail 0x351ecc
short noise_position(word seed, word part, word count)
{
	word x = (seed + part * 1879) % 65535;
	word n = x % 9 * 5 + 6;
	word y = x * 49995 / n;

	return y % (1000 - count);
}

// Noise for silence: the place in the noise comes from the seed, only the gain is coded.
// @retail 0x358cff
void noise_code_for_silence(word seed, short count, float *out, const float *target, float *gain, short frame)
{
	dword number = (frame * 1879 + seed) % 0xffff;
	short at;
	float deviation, level;

	at = (short)((word)abs(number * 49995 / (number % 9 * 5 + 6)) % (1000 - count));
	float_copy(&g_noise[at], out, count);
	mean_magnitude(target, &deviation, count);
	level = (float)sqrt(speech_dot_product(out, out, count) / count);
	*gain = (float)(deviation * 0.699999988f) / level;
}

// Finds the piece of the noise that fits the target best.
// @retail 0x358d9f
void noise_code_search(const float *target, const float *filter, short count, float *out, float *gain, short *index)
{
	float work[2][161];
	float energy, cross, filtered, best_energy, best_cross, best, value, target_energy, limit;
	float *now, *last, *swap;
	const float *noise;
	int i, k, best_i;

	target_energy = dot_product(target, target, count);
	work[0][0] = 0.0f;
	work[1][0] = 0.0f;
	now = &work[0][1];
	last = &work[1][1];
	speech_convolve(last, &g_noise[255], filter, count);
	best_cross = speech_dot_product(target, last, count);
	best_energy = speech_dot_product(last, last, count);
	best = best_cross * best_cross;
	best_i = 255;
	noise = &g_noise[254];
	for (k = 254; k >= 0; k--)
	{
		if (cpu_has_sse())
		{
			__asm
			{
				mov eax, noise
				movss xmm0, [eax]
				shufps xmm0, xmm0, 0
				mov edi, now
				mov ebx, filter
				mov edx, target
				mov esi, last
				sub esi, 4
				movsx ecx, count
				shr ecx, 2
				xorps xmm6, xmm6
				xorps xmm7, xmm7
			next:
				movups xmm1, [ebx]
				mulps xmm1, xmm0
				add ebx, 16
				movups xmm4, [esi]
				addps xmm1, xmm4
				movups [edi], xmm1
				movaps xmm2, xmm1
				mulps xmm1, xmm1
				add esi, 16
				add edi, 16
				movups xmm5, [edx]
				mulps xmm2, xmm5
				addps xmm6, xmm1
				add edx, 16
				dec ecx
				addps xmm7, xmm2
				jne next
				movaps xmm4, xmm6
				shufps xmm4, xmm4, 14
				addps xmm6, xmm4
				movaps xmm5, xmm7
				shufps xmm5, xmm5, 14
				addps xmm7, xmm5
				movaps xmm4, xmm6
				shufps xmm4, xmm4, 1
				addps xmm6, xmm4
				movaps xmm5, xmm7
				shufps xmm5, xmm5, 1
				addps xmm7, xmm5
				movss energy, xmm6
				movss cross, xmm7
			}
		}
		else
		{
			now[0] = *noise;
			energy = now[0] * now[0];
			cross = now[0] * target[0];
			for (i = 1; i < count; i++)
			{
				now[i] = filter[i] * *noise + last[i - 1];
				energy += now[i] * now[i];
				cross += now[i] * target[i];
			}
		}
		filtered = cross * cross;
		if (filtered * best_energy > energy * best)
		{
			best = filtered;
			best_i = k;
			*(int *)&best_cross = *(int *)&cross;
			best_energy = energy;
		}
		swap = last;
		last = now;
		now = swap;
		noise--;
	}
	for (i = 0; i < count; i++)
		out[i] = g_noise[best_i + i];
	*index = (short)best_i;
	value = 1.0f / best_energy;
	limit = (float)(sqrt(value * target_energy) * 0.699999988079071);
	value *= best_cross;
	if (value > limit)
		limit = value;
	*gain = limit;
}
