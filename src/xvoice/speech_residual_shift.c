// search_warp_residual can shift the residual of a frame so that one pitch describes it. Silence and unvoiced frames
// keep their residual. For the other frames it calls warp_half_frame in speech_residual_pieces.c twice, once for each half.
// Then it runs the residual through the synthesis filter, part by part.
// @flags /O1 /Oi
#include "wmav_functions.h"

#define k_most_ahead 10                                   // samples after a half that its last piece may reach
#define k_most_piece 90                                   // a half with them

// Shifts the residual of a frame so that its pitch follows the line that the decoder draws, and makes the speech that belongs
// to it, which the search must meet (k_work_speech). Modes without `warp` shift by whole samples after any samples
// left over from the last half. A frame without pitch keeps its residual. The shift goes on from frame to frame.
// @retail 0x34c226
void search_warp_residual(s_wmav_search *search)
{
	float energy[2 * k_most_frame_samples];
	struct
	{
		float past[k_most_frame_samples];                       // the residual of the last frame: warp_make_target reads it there
		float target[k_most_frame_samples + k_most_ahead];      // what the residual of this one should look like
	} wanted;
	float out[k_most_piece];
	s_shift_limits limits;
	float start_pitch, difference, scale;
	float *end_pitch;
	word type;
	word half;
	short offset;
	short i;

	float_clear(out, k_most_piece);
	// 1. The limits, in samples; `scale` is 1 for a frame of 160
	limits.samples = search->frame_samples;
	half = limits.samples >> 1;
	limits.half = half;
	limits.ahead = limits.samples >> 4;
	scale = limits.samples * 0.00625f;
	limits.half_window = (word)(2.0f * scale);
	limits.far = (word)(4.0f * scale);
	limits.middle = (word)(3.0f * scale);
	limits.near = (word)scale;
	limits.large_shift = (word)(15.0f * scale);
	limits.most_shift = (word)(30.0f * scale);
	limits.pulse_ratio = 0.2963f;
	limits.end_correction = (word)(10.0f * scale);
	limits.begin_correction = (word)(20.0f * scale);
	float_copy(search->last_residual, wanted.past, k_most_frame_samples);
	// 2. The pitch at the end of the frame, corrected so that the shift does not grow, that at its start, and that of its halves. The start has
	// the last pitch, but if there was none or if it is more than a tenth away, the pitch is the same all along
	type = search->type;
	start_pitch = search->last_pitch;
	warp_update_shift(type, search->correlation, &search->pitch, &search->shift, (short *)&search->shift_direction, (short *)&search->shift_start,
		(word)search->min_lag, (word)search->max_lag, &limits);
	end_pitch = &search->pitch;
	difference = (float)absolute(*end_pitch - start_pitch);
	if (search->last_type == k_class_unvoiced || search->last_type == k_class_silence
		|| (float)(difference / ((start_pitch + search->pitch) * 0.5f)) > 0.1f)
		start_pitch = search->pitch;
	search->half_pitches[0] = (word)(*end_pitch * 0.25f + start_pitch * 0.75f + 0.5f);
	search->half_pitches[1] = (word)(*end_pitch * 0.75f + start_pitch * 0.25f + 0.5f);
	// 3. The residual, half by half
	if (type != k_class_silence && type != k_class_unvoiced)
	{
		warp_lag_contour(search->lags, start_pitch, search->pitch, search->frame_samples, &limits);
		if (search->warp != 0 && search->frame_samples + 2 * k_residual_margin <= 2 * k_most_frame_samples)
			warp_energy_contour(search->residual_before, energy, (word)(search->frame_samples + 2 * k_residual_margin), &limits);
		offset = 0;
		for (i = 0; i < 2; i++)
		{
			if ((short)search->shift_start <= k_most_piece)
				float_copy(search->residual_overrun, out, search->shift_start);
			if (search->warp != 0)
				warp_make_target(&wanted.target[offset], &search->lags[offset], &limits);
			warp_half_frame(out, &search->shift, search->correlation, &wanted.target[offset], &search->plain_residual[offset], i, (short *)&search->shift_start,
				search->half_pitches[i], &energy[k_residual_margin + offset], search->warp, &limits);
			if (half + offset <= k_most_frame_samples + k_most_ahead)
				float_copy(out, &wanted.target[offset], limits.half);
			if ((short)search->shift_start <= k_most_ahead)
				float_copy(&out[half], search->residual_overrun, search->shift_start);
			offset += limits.half;
		}
	}
	else
	{
		if (search->frame_samples <= k_most_frame_samples + k_most_ahead)
			float_copy(search->plain_residual, wanted.target, search->frame_samples);
		float_clear(search->lags, search->frame_samples);
	}
	if (search->frame_samples <= k_most_frame_samples)
		float_copy(wanted.target, search->residual, search->frame_samples);
	// 4. The speech that belongs to it, part by part
	offset = 0;
	for (i = 0; i < search->parts; i++)
	{
		synthesis_filter(&search->work[search->order + offset], &search->residual[offset], search->filters[i], search->input_history,
			search->part_samples[i], search->order, 1, 1);
		offset += search->part_samples[i];
	}
}
