// The code vectors of silence and of unvoiced speech: pieces of a table of 1000 random values. For silence the seed says where, for unvoiced
// speech the encoder searches the best piece.
// @flags /O1 /Oi
#include "wmav_lib.h"

#define k_noise_values 1000                               // in g_noise
#define k_noise_places 256                                // where a piece for unvoiced speech may begin
#define k_noise_seeds 0xffff
#define k_seed_step 1879                                  // from part to part

double sqrt(double);
int abs(int);

float speech_dot_product(const float *a, const float *b, short count);
void float_copy(const float *from, float *to, word count);
void mean_magnitude(const float *values, float *deviation, word size);
int cpu_has_sse(void);
float dot_product(const float *a, const float *b, short count);
void speech_convolve(float *out, const float *a, const float *b, short count);

extern const float g_noise[1000];

// Where the noise of a part begins in g_noise, from the seed and the number of the part. noise_code_for_silence does the same for the
// encoder.
// @retail 0x351ecc
short noise_position(word seed, word part, word count)
{
	word number = (seed + part * k_seed_step) % k_noise_seeds;
	word divisor = number % 9 * 5 + 6;
	word place = number * 49995 / divisor;

	return place % (k_noise_values - count);
}

// Noise for silence: the place in the noise comes from the seed, only the gain is coded. The root of the mean
// square of the noise becomes 0.7 times the mean magnitude of the target.
// @retail 0x358cff
void noise_code_for_silence(word seed, short count, float *out, const float *target, float *gain, short part)
{
	dword number = (part * k_seed_step + seed) % k_noise_seeds;
	short at;
	float magnitude, noise_level;

	at = (short)((word)abs(number * 49995 / (number % 9 * 5 + 6)) % (k_noise_values - count));
	float_copy(&g_noise[at], out, count);
	mean_magnitude(target, &magnitude, count);
	noise_level = (float)sqrt(speech_dot_product(out, out, count) / count);
	*gain = (float)(magnitude * 0.699999988f) / noise_level;
}

// Finds the piece of the noise, one of 256, that fits the target best, and its gain. The energy of the filtered piece is found sample by
// sample: a piece that begins one value earlier is the last one shifted, plus the response to the new value. The gain is at least 0.7 of
// what gives the energy of the target.
// @retail 0x358d9f
void noise_code_search(const float *target, const float *filter, short count, float *out, float *gain, short *index)
{
	float work[2][k_most_frame_samples + 1];
	float energy, cross, cross_squared, best_energy, best_cross, best_cross_squared, value, target_energy, limit;
	float *filtered_now, *filtered_last, *swap;
	const float *noise;
	int j, place, best_place;

	target_energy = dot_product(target, target, count);
	work[0][0] = 0.0f;
	work[1][0] = 0.0f;
	filtered_now = &work[0][1];
	filtered_last = &work[1][1];
	// the last piece in full, then backwards
	speech_convolve(filtered_last, &g_noise[k_noise_places - 1], filter, count);
	best_cross = speech_dot_product(target, filtered_last, count);
	best_energy = speech_dot_product(filtered_last, filtered_last, count);
	best_cross_squared = best_cross * best_cross;
	best_place = k_noise_places - 1;
	noise = &g_noise[k_noise_places - 2];
	for (place = k_noise_places - 2; place >= 0; place--)
	{
		if (cpu_has_sse())
		{
			__asm
			{
				mov eax, noise
				movss xmm0, [eax]
				shufps xmm0, xmm0, 0
				mov edi, filtered_now
				mov ebx, filter
				mov edx, target
				mov esi, filtered_last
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
			filtered_now[0] = *noise;
			energy = filtered_now[0] * filtered_now[0];
			cross = filtered_now[0] * target[0];
			for (j = 1; j < count; j++)
			{
				filtered_now[j] = filter[j] * *noise + filtered_last[j - 1];
				energy += filtered_now[j] * filtered_now[j];
				cross += filtered_now[j] * target[j];
			}
		}
		cross_squared = cross * cross;
		// the largest cross * cross / energy, without a division
		if (cross_squared * best_energy > energy * best_cross_squared)
		{
			best_cross_squared = cross_squared;
			best_place = place;
			*(int *)&best_cross = *(int *)&cross;
			best_energy = energy;
		}
		swap = filtered_last;
		filtered_last = filtered_now;
		filtered_now = swap;
		noise--;
	}
	for (j = 0; j < count; j++)
		out[j] = g_noise[best_place + j];
	*index = (short)best_place;
	// the gain
	value = 1.0f / best_energy;
	limit = (float)(sqrt(value * target_energy) * 0.699999988079071);
	value *= best_cross;
	if (value > limit)
		limit = value;
	*gain = limit;
}
