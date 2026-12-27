// Bends the residual of a frame until its pitch follows a straight line, so that one pitch is enough for the frame. search_warp_residual calls
// the functions of speech_residual_pieces.c for both halves of the frame. It stands alone because the compiler makes other code of it with all
// of them in front.
// @flags /O1 /Oi
#include "wmav_lib.h"

#define k_most_ahead 10                                   // samples behind a half that its last piece may reach
#define k_most_piece 90                                   // a half with them
#define k_outside 80                                      // samples in front of the frame and behind it for which there is a residual

void float_clear(float *values, word count);
void float_copy(const float *from, float *to, word count);
double absolute(double value);
void synthesis_filter(float *to, const float *from, const float *filter, float *history, short count, short order, short load, short save);
void warp_energy_contour(const float *in, float *out, word count, const s_shift_limits *limits);
void warp_lag_contour(float *lags, float from, float to, word count, const s_shift_limits *limits);
void warp_update_shift(word type, float correlation, float *pitch, float *shift, short *direction, short *start, short min_lag, short max_lag,
	const s_shift_limits *limits);
void warp_make_target(float *out, const float *lags, const s_shift_limits *limits);
void warp_half_frame(float *out, float *shift, float correlation, const float *target, const float *residual, short part, short *start, float pitch,
	const float *energy, int bend, const s_shift_limits *limits);

// Shifts the residual of a frame so that its pitch follows the line that the decoder draws, and makes the speech that belongs to it, which
// the search shall hit (work[k_work_speech]). A frame without pitch keeps its residual. The shift goes on from frame to frame.
// @retail 0x34c226
void search_warp_residual(s_wmav_search *search)
{
	float energy[2 * k_most_frame_samples];
	float saved[k_most_frame_samples];           // must stand in front of target: warp_make_target reads the past there
	float target[k_most_frame_samples + k_most_ahead];
	float out[k_most_piece];
	s_shift_limits limits;
	float pitch, difference, scale;
	float *new_pitch;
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
	float_copy(search->last_residual, saved, k_most_frame_samples);
	// 2. The pitch of the frame, corrected so that the shift does not grow, and of its halves
	type = search->type;
	pitch = search->last_pitch;
	warp_update_shift(type, search->correlation, &search->pitch, &search->shift, (short *)&search->shift_direction, (short *)&search->shift_start,
		(word)search->min_lag, (word)search->max_lag, &limits);
	new_pitch = &search->pitch;
	difference = (float)absolute(*new_pitch - pitch);
	if (search->last_type == k_class_unvoiced || search->last_type == k_class_silence || (float)(difference / ((pitch + search->pitch) * 0.5f)) > 0.1f)
		pitch = search->pitch;
	search->half_pitches[0] = (word)(*new_pitch * 0.25f + pitch * 0.75f + 0.5f);
	search->half_pitches[1] = (word)(*new_pitch * 0.75f + pitch * 0.25f + 0.5f);
	// 3. The residual, half by half
	if (type != k_class_silence && type != k_class_unvoiced)
	{
		warp_lag_contour(search->lags, pitch, search->pitch, search->frame_samples, &limits);
		if (search->warp != 0 && search->frame_samples + 2 * k_outside <= 2 * k_most_frame_samples)
			warp_energy_contour(search->residual_before, energy, (word)(search->frame_samples + 2 * k_outside), &limits);
		offset = 0;
		for (i = 0; i < 2; i++)
		{
			if ((short)search->shift_start <= k_most_piece)
				float_copy(search->residual_overrun, out, search->shift_start);
			if (search->warp != 0)
				warp_make_target(&target[offset], &search->lags[offset], &limits);
			warp_half_frame(out, &search->shift, search->correlation, &target[offset], &search->plain_residual[offset], i, (short *)&search->shift_start,
				search->half_pitches[i], &energy[k_outside + offset], search->warp, &limits);
			if (half + offset <= k_most_frame_samples + k_most_ahead)
				float_copy(out, &target[offset], limits.half);
			if ((short)search->shift_start <= k_most_ahead)
				float_copy(&out[half], search->residual_overrun, search->shift_start);
			offset += limits.half;
		}
	}
	else
	{
		if (search->frame_samples <= k_most_frame_samples + k_most_ahead)
			float_copy(search->plain_residual, target, search->frame_samples);
		float_clear(search->lags, search->frame_samples);
	}
	if (search->frame_samples <= k_most_frame_samples)
		float_copy(target, search->residual, search->frame_samples);
	offset = 0;
	// 4. The speech that belongs to it, part by part
	for (i = 0; i < search->parts; i++)
	{
		synthesis_filter(&search->work[search->order + offset], &search->residual[offset], search->filters[i], search->input_history,
			search->part_samples[i], search->order, 1, 1);
		offset += search->part_samples[i];
	}
}
