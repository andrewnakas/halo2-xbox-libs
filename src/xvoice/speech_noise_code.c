// The code vectors of silence and of unvoiced speech: pieces of a table of 1000 random values that encoder and decoder both
// have. For silence the seed tells which piece it is and only the gain is coded; for unvoiced speech the encoder looks for
// the best piece and codes its place.
// @flags /O1 /Oi
#include "wmav_functions.h"

#define k_noise_values 1000                               // in g_noise
#define k_seed_step 1879                                  // from part to part
#define k_place_factor 49995                              // scatters the numbers that come one after the other,
#define PLACE_DIVISOR(number) ((number) % 9 * 5 + 6)      // and so does this

double sqrt(double);
int abs(int);

extern const float g_noise[k_noise_values];

// Returns where the noise of a silent part begins in g_noise, from the seed and the number of the part; for the decoder.
// noise_code_for_silence should compute the same for the encoder. As in the original this function and noise_code_for_silence
// part ways if `number` is above 42953, because `number * k_place_factor` is signed here and overflows, while it is unsigned
// there. Silent frames have one part, so `number` is the seed, which counts the frames and starts over after k_noise_seeds of them: at
// 8000 Hz the decoder puts other noise into silence than the encoder has reckoned with from minute 14 to minute 22, and again each time
// after that. No mail of the game lasts longer than 15 seconds.
// @retail 0x351ecc
short noise_position(word seed, word part, word count)
{
	word number = (seed + part * k_seed_step) % k_noise_seeds;
	word divisor = PLACE_DIVISOR(number);
	word place = number * k_place_factor / divisor;

	return place % (k_noise_values - count);
}

// Gives the noise of a silent part as it is in the table, and apart from it the gain. With that the root of the mean square of the noise would be
// 0.7 times the mean magnitude of the target, which counts as at least 1. The place in the noise comes from the seed, see noise_position.
// @retail 0x358cff
void noise_code_for_silence(word seed, short count, float *out, const float *target, float *gain, short part)
{
	dword number = (part * k_seed_step + seed) % k_noise_seeds;
	short at;
	float magnitude, noise_level;

	at = (short)((word)abs(number * k_place_factor / PLACE_DIVISOR(number)) % (k_noise_values - count));
	float_copy(&g_noise[at], out, count);
	mean_magnitude(target, &magnitude, count);
	noise_level = (float)sqrt(speech_dot_product(out, out, count) / count);
	*gain = (float)(magnitude * 0.699999988f) / noise_level;
}

// Finds the piece of the noise, one of 256, that fits the target best after the filter, and then its gain. A piece may also win with the
// opposite sign, though the gain is never negative: it is at least 0.7 of what would give the piece the energy of the target. `out` gets the piece
// as it is in the table and `index` the number for the packet. `filter` is the response of the filters to a single pulse
// (weighting_impulse_response), and its first value must be 1. `count` must be above 0, and a multiple of 4 for SSE.
// The filtered pieces are found from one another: a piece that begins one value earlier is the last one, moved by a sample,
// plus the filter's response to the new value.
// @retail 0x358d9f
void noise_code_search(const float *target, const float *filter, short count, float *out, float *gain, short *index)
{
	float work[2][k_most_frame_samples + 1];
	float energy, cross, cross_squared, best_energy, best_cross, best_cross_squared, inverse_energy, fitted_gain, target_energy, limit;
	float *filtered_now, *filtered_last, *swap;
	const float *noise;
	int j, place, best_place;

	target_energy = dot_product(target, target, count);
	work[0][0] = 0.0f;
	work[1][0] = 0.0f;
	filtered_now = &work[0][1];
	filtered_last = &work[1][1];
	// The last piece in full, then backward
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
			// xmm0: the new value of the noise, four times. xmm6 collects the energy of the filtered piece, xmm7 its product with the target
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
				// each was made as four sums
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
		// Keep the largest cross * cross / energy; multiplied out, no division is needed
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
	// The gain that fits best, but not below the limit
	inverse_energy = 1.0f / best_energy;
	limit = (float)(sqrt(inverse_energy * target_energy) * 0.699999988079071);
	fitted_gain = inverse_energy * best_cross;
	if (fitted_gain > limit)
		limit = fitted_gain;
	*gain = limit;
}
