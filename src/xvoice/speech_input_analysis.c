// What the encoder finds out about its new input before it codes: high-pass filter, linear prediction, pitch and class of every part, then of
// every frame. Begin with encoder_analyse_parts and encoder_classify_frames.
// @flags /O1 /Oi
#include "wmav_lib.h"

double fabs(double);
void *memset(void *, int, unsigned int);
#pragma intrinsic(fabs, memset)

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define IS_VOICED(type) ((type) == k_class_voiced || (type) == k_class_transition)

double absolute(double value);
void pitch_prime_energy_levels(s_wmav_pitch_analysis *pitch, const float *samples, int parts);
void part_analyse(s_wmav_pitch_analysis *pitch, const float *samples, s_wmav_part *part);
void pitch_track_energy_levels(s_wmav_pitch_analysis *pitch, float energy);
void part_classify(s_wmav_pitch_analysis *pitch, s_wmav_part *sub);
void find_two_lowest(const float *values, int count, int *best, int *second);
int pitch_nearest_candidate(float pitch, s_wmav_part *part);
float pitch_multiple_error(float a, float b);

#define k_high_pass_order 4
#define k_most_counted_parts 500
#define k_unseen_parts 3                                  // parts at the end of the input that the window of the linear prediction does not reach yet

// How the loudness moves around a part, for part_smooth_pitch
enum e_trend
{
	_trend_steady,
	_trend_beginning,                                     // speech begins: the parts behind it tell the pitch better
	_trend_ending                                         // speech ends: the parts in front of it do
};

void autocorrelate_windowed(const float *samples, float *correlation, int count, dword total, const float *lag_window, const float *window);
float levinson_durbin(const float *correlation, float *filter, float *reflection, float *previous, int order);
int lpc_to_lsf(const float *filter, float *lsf, float *previous, int order);
void high_pass_filter(const short *in, float *out, float *state, int count, dword samples_per_second);
void lattice_filter(const short *in, float *out, float *state, const float *poles, const float *zeros, int count, int order);

extern const float g_high_pass_zeros_22k[][5], g_high_pass_poles_22k[5], g_high_pass_zeros_16k[][5], g_high_pass_poles_16k[5],
	g_high_pass_zeros_11k[][5], g_high_pass_poles_11k[5], g_high_pass_zeros_8k[][5],
	g_high_pass_poles_8k[5];                     // high-pass filters that fade in and out

// Runs the high-pass filter over the new input, from raw_input to filtered: over a packet of samples behind the lookahead, the first time
// over the lookahead too.
// @retail 0x343573
void encoder_filter_input(s_wmav_encoder *encoder)
{
	int count = encoder->superframe_frames * encoder->packet_superframes * encoder->frame_samples;

	if (encoder->state == k_encoder_new)
		high_pass_filter(encoder->raw_input, encoder->filtered, encoder->high_pass_state, count + encoder->lookahead_samples,
			encoder->samples_per_second);
	else
		high_pass_filter(encoder->raw_input + encoder->lookahead_samples, encoder->filtered + encoder->lookahead_samples, encoder->high_pass_state, count,
			encoder->samples_per_second);
}

// Where speech and music meet: runs the high-pass filter once more, with coefficients that change step by step, so that the filter comes in
// or goes out without a click, and puts the result into the encoder's input. encoder_cut_superframes marks no superframe as music or
// transition in this build, so nothing happens here.
// @retail 0x344c54
void encoder_blend_input_at_transitions(s_wmav_encoder *encoder)
{
	int music_samples = encoder->music_samples;
	int speech_samples = encoder->superframe_length;
	const float *poles, *zeros, *filter;
	const s_wmav_superframe *begin;
	const short *in;
	short *converted, *first_converted;
	float *out, *first_out;
	float state[7];
	int steps, step, rest;
	int both, direction, count;
	int i, j, n, index;

	// tables of steps + 1 rows, from no filter to the full one
	switch (encoder->samples_per_second)
	{
	case 22050:
		steps = 240;
		poles = g_high_pass_poles_22k;
		zeros = g_high_pass_zeros_22k[0];
		break;
	case 16000:
		steps = 120;
		poles = g_high_pass_poles_16k;
		zeros = g_high_pass_zeros_16k[0];
		break;
	case 11025:
		poles = g_high_pass_poles_11k;
		zeros = g_high_pass_zeros_11k[0];
		steps = 32;
		break;
	case 8000:
		poles = g_high_pass_poles_8k;
		zeros = g_high_pass_zeros_8k[0];
		steps = 32;
		break;
	default:
		poles = g_high_pass_poles_8k;
		zeros = g_high_pass_zeros_8k[0];
		steps = 32;
		break;
	}
	// samples for each row; what the division leaves is worked out, but not used
	step = speech_samples / steps;
	rest = speech_samples % steps;
	for (i = 0; i < encoder->ready_superframes; i++)
	{
		const s_wmav_superframe *here = &encoder->superframes[i];

		both = 0;
		if (encoder->superframes[i].is_transition == 1)
		{
			// The filter comes in, from the first row on, where the next superframe has its music_offset. What the filter gave before
			// counts from the start of this one.
			first_converted = encoder->input + here->input_position;
			first_out = encoder->filtered + here->input_position;
			count = music_samples;
			both = 1;
			index = i + 1;
			direction = k_high_pass_order + 1;
			filter = zeros;
		}
		else
		{
			int after_music, next;

			// no music in it
			if (here->music_offset < 0)
				continue;
			after_music = here[-1].is_transition == 1;
			next = here[1].type;
			// between two pieces of speech the filter just stays
			if (after_music == 1 && next == k_superframe_speech)
			{
				converted = encoder->input + here->input_position;
				out = encoder->filtered + here->input_position;
				count = music_samples * 2;
				goto convert;
			}
			if (after_music == 1)
				continue;
			if (next == k_superframe_music)
				count = music_samples * 2 - here[1].samples;
			else
				count = music_samples * 2 - here->samples;
			// the filter goes out, from the full row back
			index = i;
			filter = zeros + steps * (k_high_pass_order + 1);
			direction = -(k_high_pass_order + 1);
		}
		// half a superframe in front of the place, only to fill the state of the filter
		begin = &encoder->superframes[index];
		in = encoder->raw_input + (begin->input_position + begin->music_offset) - speech_samples / 2;
		out = encoder->filtered + (begin->input_position + begin->music_offset);
		memset(state, 0, sizeof(state));
		lattice_filter(in, out, state, poles, filter, speech_samples / 2, k_high_pass_order);
		in += speech_samples / 2;
		converted = encoder->input + (begin->input_position + begin->music_offset);
		// now with another row for each step
		filter += direction;
		for (n = 0; n < steps; n++)
		{
			lattice_filter(in, out, state, poles, filter, step, k_high_pass_order);
			for (j = 0; j < step; j++)
				converted[j] = (short)out[j];
			filter += direction;
			in += step;
			out += step;
			converted += step;
		}
		if (both)
		{
			converted = first_converted;
			out = first_out;
		}
convert:
		for (j = 0; j < count; j++)
			converted[j] = (short)out[j];
	}
}

// Takes prediction filter, line spectral frequencies and reflection coefficients of a superframe's frames from the analysis of the parts:
// those of the second part if a frame has two.
// @retail 0x3435d2
void encoder_collect_filters(s_wmav_encoder *encoder, int superframe)
{
	int frame, i;

	for (frame = 0; frame < encoder->superframe_frames; frame++)
	{
		if (encoder->frame_parts == 2)
		{
			for (i = 0; i < encoder->filter_order; i++)
			{
				encoder->filters[frame][i] = encoder->part_analyses[(superframe * encoder->superframe_frames + frame) * 2 + 1].filter[i];
				encoder->lsfs[frame][i] = encoder->part_analyses[(superframe * encoder->superframe_frames + frame) * 2 + 1].lsf[i];
				encoder->reflections[frame][i] = encoder->part_analyses[(superframe * encoder->superframe_frames + frame) * 2 + 1].reflections[i];
			}
		}
		else
		{
			for (i = 0; i < encoder->filter_order; i++)
			{
				encoder->filters[frame][i] = encoder->part_analyses[superframe * encoder->superframe_frames + frame].filter[i];
				encoder->lsfs[frame][i] = encoder->part_analyses[superframe * encoder->superframe_frames + frame].lsf[i];
				encoder->reflections[frame][i] = encoder->part_analyses[superframe * encoder->superframe_frames + frame].reflections[i];
			}
		}
	}
}

// Makes a voiced or transition frame unvoiced if the linear prediction leaves much of its energy: at 16000 Hz if it is quiet or has no
// clear pitch, at 8000 Hz with 500 or 625 bytes a second if it is quiet and has no sharp peaks. At other rates nothing happens.
// @retail 0x34388b
void encoder_check_unvoiced(s_wmav_encoder *encoder, int superframe, int frame)
{
	const s_wmav_part *part;
	float level, residual_share, energy, crossings, value;
	int i;

	if (encoder->samples_per_second == 16000 && encoder->frame_types[frame] > k_class_unvoiced)
	{
		int first_part = superframe * encoder->superframe_frames + frame;

		part = &encoder->part_analyses[first_part];
		// where the energy lies between the levels of noise (0) and speech (1)
		level = (part->energy - encoder->pitch_analysis.noise_level) / (encoder->pitch_analysis.speech_level - encoder->pitch_analysis.noise_level);
		// what the prediction leaves of the energy, 0 to 1
		residual_share = 1.0f;
		for (i = 0; i < encoder->filter_order; i++)
		{
			value = encoder->reflections[frame][i];
			residual_share = (float)(residual_share * (1.0f - value * value));
		}
		if (residual_share > 0.2f && (level < 0.2f || encoder->part_analyses[first_part].correlation < 0.9f))
			encoder->frame_types[frame] = k_class_unvoiced;
	}
	if (encoder->samples_per_second == 8000 && (encoder->bytes_per_second == 500 || encoder->bytes_per_second == 625) && encoder->frame_types[frame] > k_class_unvoiced)
	{
		int first_part = (superframe * encoder->superframe_frames + frame) * encoder->frame_parts;

		energy = MAX(encoder->part_analyses[first_part].energy, encoder->part_analyses[first_part + 1].energy);
		level = (energy - encoder->pitch_analysis.noise_level) / (encoder->pitch_analysis.speech_level - encoder->pitch_analysis.noise_level);
		if (level < 0.5f)
		{
			residual_share = 1.0f;
			for (i = 0; i < encoder->filter_order; i++)
			{
				value = encoder->reflections[frame][i];
				residual_share = (float)(residual_share * (1.0f - value * value));
			}
			crossings = MIN(encoder->part_analyses[first_part].zero_crossings, encoder->part_analyses[first_part + 1].zero_crossings);
			value = MAX(encoder->part_analyses[first_part].peakiness, encoder->part_analyses[first_part + 1].peakiness);
			if ((residual_share > 0.6f || crossings > 0.5f) && value < 1.4f)
				encoder->frame_types[frame] = k_class_unvoiced;
		}
	}
}

// Corrects the class of a part (part[0]) by the part before and by those behind it, of which part[1] to part[5] are read. Keeps count of
// the voiced parts in front and of the silent ones for the next call; the energy and the class of the part before come from
// part_smooth_pitch.
// @retail 0x3440cd
void part_smooth_class(s_wmav_encoder *encoder, s_wmav_part *part)
{
	float rise, large_rise;
	float energy, last_energy, next_energy, third_energy;
	int silent_before, voiced_before;
	int type, last_type, next_type;
	int count, i;

	if (encoder->pitch_analysis.speech_level - encoder->pitch_analysis.noise_level > 30.0f)
	{
		// dB
		rise = 8.0f;
		large_rise = 12.0f;
	}
	else
	{
		rise = 5.0f;
		large_rise = 10.0f;
	}
	silent_before = encoder->silence_count;
	energy = part[0].energy;
	type = part[0].type;
	last_type = encoder->last_part_type;
	last_energy = encoder->last_part_energy;
	next_type = part[1].type;
	next_energy = part[1].energy;
	third_energy = part[2].energy;
	if (last_type == k_class_voiced)
		voiced_before = encoder->voiced_count + 1;
	else
		voiced_before = 0;
	if (voiced_before > k_most_counted_parts)
		voiced_before = k_most_counted_parts;
	if (silent_before > 20 && type != k_class_silence)
	{
		// after a long silence: a part that is not loud, with silence behind it, is silence too
		count = 0;
		for (i = 1; i <= 5; i++)
		{
			if (part[i].type == k_class_silence)
				count++;
		}
		if (count >= 4 && energy < encoder->pitch_analysis.noise_level * 0.6f + encoder->pitch_analysis.speech_level * 0.4f)
			type = k_class_silence;
	}
	// speech does not break off at once
	if (IS_VOICED(last_type) && type == k_class_silence)
		type = k_class_unvoiced;
	if (last_type == k_class_voiced && next_type == k_class_voiced && type == k_class_unvoiced)
		type = k_class_voiced;
	// speech begins: the energy goes up three times in a row, or once by much
	if (voiced_before <= 1 && (IS_VOICED(next_type) || IS_VOICED(part[2].type)))
	{
		if ((energy - last_energy > 0.0f && next_energy - energy > 0.0f && third_energy - next_energy > 0.0f &&
			(next_energy - last_energy > rise || third_energy - energy > rise)) || energy - last_energy > rise ||
			next_energy - energy > large_rise)
			type = k_class_transition;
	}
	// speech ends: the energy goes down three times in a row
	if (IS_VOICED(last_type) && !(IS_VOICED(next_type) && IS_VOICED(part[2].type)))
	{
		if (energy - last_energy < 0.0f && next_energy - energy < 0.0f && third_energy - next_energy < 0.0f &&
			(next_energy - last_energy < -rise || third_energy - energy < -rise))
			type = k_class_transition;
	}
	// a single voiced part between parts without pitch
	if ((last_type == k_class_silence || last_type == k_class_unvoiced) && (next_type == k_class_silence || next_type == k_class_unvoiced) && type == k_class_voiced)
		type = k_class_transition;
	part[0].type = type;
	if (type == k_class_silence)
		silent_before++;
	else
		silent_before = 0;
	if (silent_before > k_most_counted_parts)
		silent_before = k_most_counted_parts;
	encoder->voiced_count = voiced_before;
	encoder->silence_count = silent_before;
}

// Chooses the pitch of a part (part[0]) among its candidates so that it runs evenly from the part before to the two behind it. Sets pitch,
// the pitch as it goes on from its neighbours, and single_pitch, the best candidate without multiples; both are lags in samples. Remembers
// the part for the next call.
// @retail 0x34434a
void part_smooth_pitch(s_wmav_encoder *encoder, s_wmav_part *part)
{
	float last_pitch = encoder->last_part_pitch;
	float last_energy = encoder->last_part_energy;
	float energy = part[0].energy;
	int next_type = part[1].type;
	float next_energy = part[1].energy;
	int last_type = encoder->last_part_type;
	int voiced_before = encoder->pitched_count;
	int third_type = part[2].type;
	float third_energy = part[2].energy;
	int best, second;
	int last_best, last_second;
	int next_best, next_second;
	int trend;
	float pitch, value, other_pitch, other_value;
	float result, result_value, longer, distance, factor, best_value;
	int i, k;

	if (IS_VOICED(last_type))
	{
		voiced_before++;
		if (voiced_before > k_most_counted_parts)
			voiced_before = k_most_counted_parts;
	}
	else
		voiced_before = 0;
	// 1. The best two candidates by three measures; a cost is 100 for each 1.0 of missing correlation, and 1 for each sample of change in
	// the pitch. best, second: by the correlation alone.
	for (i = 0; i < k_pitch_candidates; i++)
		part[0].costs[i] = (1.0f - part[0].candidate_values[i]) * 100.0f;
	find_two_lowest(part[0].costs, k_pitch_candidates, &best, &second);
	// last_best, last_second: with the way from the last pitch; -1 if the part before had none
	last_best = last_second = -1;
	if (IS_VOICED(last_type))
	{
		for (i = 0; i < k_pitch_candidates; i++)
		{
			part[0].costs[i] = (1.0f - part[0].candidate_values[i]) * 100.0f;
			part[0].costs[i] += (float)absolute(last_pitch - part[0].candidates[i]);
		}
		find_two_lowest(part[0].costs, k_pitch_candidates, &last_best, &last_second);
	}
	// next_best, next_second: with the way on to the best candidates of the next one or two parts; -1 if the next part has no pitch
	next_best = next_second = -1;
	if (IS_VOICED(next_type))
	{
		if (IS_VOICED(third_type))
		{
			for (i = 0; i < k_pitch_candidates; i++)
			{
				k = pitch_nearest_candidate(part[1].candidates[i], &part[2]);
				part[1].costs[i] = (1.0f - part[1].candidate_values[i]) * 100.0f;
				part[1].costs[i] += (float)absolute(part[1].candidates[i] - part[2].candidates[k]);
				part[1].costs[i] += (1.0f - part[2].candidate_values[k]) * 100.0f;
			}
		}
		else
		{
			for (i = 0; i < k_pitch_candidates; i++)
				part[1].costs[i] = (1.0f - part[1].candidate_values[i]) * 100.0f;
		}
		for (i = 0; i < k_pitch_candidates; i++)
		{
			k = pitch_nearest_candidate(part[0].candidates[i], &part[1]);
			part[0].costs[i] = (1.0f - part[0].candidate_values[i]) * 100.0f;
			part[0].costs[i] += (float)absolute(part[0].candidates[i] - part[1].candidates[k]);
			part[0].costs[i] += part[1].costs[k];
		}
		find_two_lowest(part[0].costs, k_pitch_candidates, &next_best, &next_second);
	}
	// 2. Does speech begin or end here?
	trend = _trend_steady;
	if (voiced_before == 0 || voiced_before == 1 || (energy - last_energy > 0.0f && next_energy - energy > 0.0f && third_energy - next_energy > 0.0f &&
		(next_energy - last_energy > 8.0f || third_energy - energy > 8.0f)) || next_energy - energy > 12.0f || third_energy - next_energy > 12.0f)
		trend = _trend_beginning;
	else if (!IS_VOICED(next_type) || !IS_VOICED(third_type) || (energy - last_energy < 0.0f && next_energy - energy < 0.0f &&
		third_energy - next_energy < 0.0f && (next_energy - last_energy < -8.0f || third_energy - energy < -8.0f)))
		trend = _trend_ending;
	// 3. Two candidates to choose from: `pitch` with the correlation `value`, and `other_pitch` as a second opinion. At a beginning
	// next_best leads, at an end last_best, in between the one on which most of the measures agree.
	pitch = part[0].candidates[best];
	value = part[0].candidate_values[best];
	other_pitch = part[0].candidates[second];
	other_value = part[0].candidate_values[second];
	if (trend == _trend_beginning)
	{
		if (next_best < 0)
		{
			pitch = part[0].candidates[best];
			value = part[0].candidate_values[best];
			if (last_best < 0)
			{
				other_pitch = part[0].candidates[second];
				other_value = part[0].candidate_values[second];
			}
			else
			{
				other_pitch = part[0].candidates[last_best];
				other_value = part[0].candidate_values[last_best];
				goto done;                      // this and the two below change nothing, they are for the compiler only
			}
		}
		else
		{
			pitch = part[0].candidates[next_best];
			value = part[0].candidate_values[next_best];
			if (best != next_best)
			{
				other_pitch = part[0].candidates[best];
				other_value = part[0].candidate_values[best];
			}
			else if (last_best >= 0)
			{
				other_pitch = part[0].candidates[last_best];
				other_value = part[0].candidate_values[last_best];
			}
			else
			{
				other_pitch = part[0].candidates[next_second];
				other_value = part[0].candidate_values[next_second];
				if (part[0].candidate_values[next_best] - part[0].candidate_values[next_second] > 0.35f)
				{
					if (part[0].candidate_values[next_best] - part[0].candidate_values[second] < 0.35f)
					{
						other_pitch = part[0].candidates[second];
						other_value = part[0].candidate_values[second];
					}
					else
					{
						other_pitch = pitch;
						other_value = value;
						goto done;
					}
				}
			}
		}
	}
	else if (trend == _trend_ending)
	{
		if (last_best < 0)
		{
			pitch = part[0].candidates[best];
			value = part[0].candidate_values[best];
			if (next_best < 0)
			{
				other_pitch = part[0].candidates[second];
				other_value = part[0].candidate_values[second];
			}
			else
			{
				other_pitch = part[0].candidates[next_best];
				other_value = part[0].candidate_values[next_best];
			}
		}
		else
		{
			pitch = part[0].candidates[last_best];
			value = part[0].candidate_values[last_best];
			if (best != last_best)
			{
				other_pitch = part[0].candidates[best];
				other_value = part[0].candidate_values[best];
			}
			else if (next_best >= 0)
			{
				other_pitch = part[0].candidates[next_best];
				other_value = part[0].candidate_values[next_best];
			}
			else
			{
				other_pitch = part[0].candidates[last_second];
				other_value = part[0].candidate_values[last_second];
				if (part[0].candidate_values[last_best] - part[0].candidate_values[last_second] > 0.35)
				{
					if (part[0].candidate_values[last_best] - part[0].candidate_values[second] < 0.35)
					{
						other_pitch = part[0].candidates[second];
						other_value = part[0].candidate_values[second];
					}
					else
					{
						other_pitch = pitch;
						other_value = value;
						goto done;
					}
				}
			}
		}
	}
	else if (voiced_before > 0)
	{
		if (next_best == last_best)
		{
			pitch = part[0].candidates[last_best];
			value = part[0].candidate_values[last_best];
			if (best != last_best)
			{
				other_pitch = part[0].candidates[best];
				other_value = part[0].candidate_values[best];
			}
			else
			{
				other_pitch = pitch;
				other_value = value;
			}
		}
		else if (last_best == best)
		{
			pitch = part[0].candidates[last_best];
			value = part[0].candidate_values[last_best];
			if (next_best >= 0)
			{
				other_pitch = part[0].candidates[next_best];
				other_value = part[0].candidate_values[next_best];
				if (part[0].candidate_values[last_best] - part[0].candidate_values[next_best] > 0.35 &&
					part[0].candidate_values[last_best] - part[0].candidate_values[last_second] < 0.35)
				{
					other_pitch = part[0].candidates[last_second];
					other_value = part[0].candidate_values[last_second];
				}
			}
			else if (part[0].candidate_values[last_second] > part[0].candidate_values[second])
			{
				other_pitch = part[0].candidates[last_second];
				other_value = part[0].candidate_values[last_second];
			}
			else
			{
				other_pitch = part[0].candidates[second];
				other_value = part[0].candidate_values[second];
			}
		}
		else if (last_best == second)
		{
			pitch = part[0].candidates[last_best];
			value = part[0].candidate_values[last_best];
			if (next_best == best)
			{
				other_pitch = part[0].candidates[next_best];
				other_value = part[0].candidate_values[next_best];
			}
			else if (next_best == last_second)
			{
				other_pitch = part[0].candidates[next_best];
				other_value = part[0].candidate_values[next_best];
			}
			else if (next_best == second)
			{
				other_pitch = part[0].candidates[next_best];
				other_value = part[0].candidate_values[next_best];
			}
			else
			{
				other_pitch = part[0].candidates[best];
				other_value = part[0].candidate_values[best];
			}
		}
		else if (last_best == next_second)
		{
			pitch = part[0].candidates[last_best];
			value = part[0].candidate_values[last_best];
			other_pitch = part[0].candidates[next_best];
			other_value = part[0].candidate_values[next_best];
		}
		else if (next_best == best)
		{
			pitch = part[0].candidates[next_best];
			value = part[0].candidate_values[next_best];
			other_pitch = part[0].candidates[last_best];
			other_value = part[0].candidate_values[last_best];
		}
		else if (last_best >= 0)
		{
			pitch = part[0].candidates[last_best];
			value = part[0].candidate_values[last_best];
			other_pitch = part[0].candidates[best];
			other_value = part[0].candidate_values[best];
		}
		else if (next_best >= 0)
		{
			pitch = part[0].candidates[next_best];
			value = part[0].candidate_values[next_best];
			other_pitch = part[0].candidates[best];
			other_value = part[0].candidate_values[best];
		}
		else
		{
			pitch = part[0].candidates[best];
			value = part[0].candidate_values[best];
			other_pitch = part[0].candidates[second];
			other_value = part[0].candidate_values[second];
		}
	}
done:
	// 4. If the other pitch is a whole fraction of the first, that one may be a multiple only: the shorter lag wins if it correlates nearly
	// as well and goes on from the last pitch, or very well
	result = pitch;
	result_value = value;
	if (other_pitch < pitch && pitch_multiple_error(pitch, other_pitch) < 0.1f)
	{
		if (other_value > value || other_value > 0.9f || (other_value > value - 0.1f &&
			fabs(other_pitch - last_pitch) / MAX(other_pitch, last_pitch) < 0.1f))
		{
			result = other_pitch;
			result_value = other_value;
		}
	}
	// 5. No jump of more than 30 percent at the end of speech, if the last pitch is still possible
	if (last_type == k_class_voiced)
	{
		longer = MAX(result, last_pitch);
		if (fabs(result - last_pitch) / longer > 0.3f)
		{
			if (!IS_VOICED(next_type) || !IS_VOICED(third_type))
			{
				k = pitch_nearest_candidate(last_pitch, part);
				if (k >= 0 && part[0].candidate_values[k] > 0.4f)
					result = last_pitch;
			}
		}
	}
	encoder->last_part_type = part[0].type;
	encoder->last_part_energy = part[0].energy;
	encoder->last_part_pitch = result;
	encoder->last_part_correlation = result_value;
	encoder->pitched_count = voiced_before;
	part[0].pitch = result;
	// 6. single_pitch: the best candidate, unless another one of which it is a multiple is nearly as good; near the average pitch a
	// candidate needs less
	part[0].single_pitch = part[0].candidates[0];
	best_value = part[0].candidate_values[0];
	for (i = 1; i < k_pitch_candidates; i++)
	{
		if (part[0].candidate_values[i] > best_value)
		{
			part[0].single_pitch = part[0].candidates[i];
			best_value = part[0].candidate_values[i];
		}
	}
	for (i = k_pitch_candidates - 1; i >= 0; i--)
	{
		k = (int)(part[0].single_pitch / part[0].candidates[i] + 0.5f);
		if (k != 1)
		{
			value = (float)(absolute(k * part[0].candidates[i] - part[0].single_pitch) / part[0].single_pitch);
			if (value < 0.2f)
			{
				factor = part[0].single_pitch > 90.0f ? 0.8f : 0.85f;
				if (part[0].candidate_values[i] > best_value * factor)
				{
					best_value = part[0].candidate_values[i];
					part[0].single_pitch = part[0].candidates[i];
				}
			}
			distance = (float)absolute(part[0].candidates[i] - encoder->average_pitches[0]);
			if (distance / part[0].candidates[i] < 0.2f)
			{
				if (part[0].single_pitch > 90.0f)
					factor = value < 0.2f ? 0.5f : 0.7f;
				else
					factor = value < 0.2f ? 0.55f : 0.75f;
				if (part[0].candidate_values[i] > best_value * factor)
				{
					best_value = part[0].candidate_values[i];
					part[0].single_pitch = part[0].candidates[i];
				}
			}
		}
	}
	// 7. The average of the last four clear pitches; without a clear one they go slowly to 40 samples
	if (part[0].type == k_class_voiced)
	{
		if (part[0].correlation >= 0.8f)
		{
			for (i = 1; i < 4; i++)
				encoder->average_pitches[i] = encoder->average_pitches[i + 1];
			encoder->average_pitches[4] = part[0].pitch;
		}
		else
		{
			for (i = 1; i < 5; i++)
				encoder->average_pitches[i] = encoder->average_pitches[i] * 0.95f + 2.0f;
		}
		value = encoder->average_pitches[1];
		for (i = 2; i < 5; i++)
			value += encoder->average_pitches[i];
		encoder->average_pitches[0] = value * 0.25f;
	}
	if (part[0].correlation < 0.5f)
		part[0].single_pitch = encoder->average_pitches[0];
}

// Linear prediction, pitch and class of all parts of the new input. The first time that is the whole input, later the last packet's worth
// of parts. The last three parts get their linear prediction only with the next packet. Returns 0, or the error of lpc_to_lsf.
// @retail 0x343aab
int encoder_analyse_parts(s_wmav_encoder *encoder)
{
	int part_samples = encoder->frame_samples / encoder->frame_parts;
	float correlation[20];
	int quarter, i, k, first_new, result;
	float value;

	if (encoder->frame_parts == 1)
		// a frame with one part: the window lies a quarter of a part later
		quarter = part_samples / 4;
	else
		quarter = 0;
	if (encoder->state == k_encoder_new)
	{
		pitch_prime_energy_levels(&encoder->pitch_analysis, encoder->filtered, encoder->part_analysis_count);
		// the first part
		i = 0;
		autocorrelate_windowed(encoder->filtered + (part_samples / 2 - encoder->window_size / 2 + quarter), correlation, encoder->filter_order + 1,
			encoder->window_size, encoder->lag_window, encoder->window);
		levinson_durbin(correlation, encoder->part_analyses[i].filter, encoder->part_analyses[i].reflections, encoder->last_filter, encoder->filter_order);
		encoder->part_analyses[i].residual_share = 1.0f;
		for (k = 0; k < encoder->filter_order; k++)
		{
			encoder->part_analyses[i].residual_share *= 1.0f - encoder->part_analyses[i].reflections[k] * encoder->part_analyses[i].reflections[k];
		}
		result = lpc_to_lsf(encoder->part_analyses[i].filter, encoder->part_analyses[i].lsf, encoder->last_lsf, encoder->order);
		if (result)
			return result;
		part_analyse(&encoder->pitch_analysis, encoder->filtered, &encoder->part_analyses[i]);
		pitch_track_energy_levels(&encoder->pitch_analysis, encoder->part_analyses[i].power);
		part_classify(&encoder->pitch_analysis, &encoder->part_analyses[i]);
		if (encoder->mode == k_wmav_music_mode_2)
		{
			for (i = encoder->part_analysis_count / -2; i < 0; i++)
			{
				encoder->part_types[i] = k_class_silence;
				encoder->part_energies[i] = -50.0f;
			}
			encoder->part_types[0] = (byte)encoder->part_analyses[0].type;
			encoder->part_energies[0] = encoder->part_analyses[0].energy;
		}
		// the other parts: first the filters, then pitch and class
		for (i = 1; i < encoder->part_analysis_count - k_unseen_parts; i++)
		{
			autocorrelate_windowed(encoder->filtered + (part_samples / 2 - encoder->window_size / 2 + i * part_samples + quarter), correlation, encoder->filter_order + 1,
				encoder->window_size, encoder->lag_window, encoder->window);
			levinson_durbin(correlation, encoder->part_analyses[i].filter, encoder->part_analyses[i].reflections, encoder->last_filter, encoder->filter_order);
			encoder->part_analyses[i].residual_share = 1.0f;
			for (k = 0; k < encoder->filter_order; k++)
			{
				encoder->part_analyses[i].residual_share *= 1.0f - encoder->part_analyses[i].reflections[k] * encoder->part_analyses[i].reflections[k];
			}
			result = lpc_to_lsf(encoder->part_analyses[i].filter, encoder->part_analyses[i].lsf, encoder->last_lsf, encoder->order);
			if (result)
				return result;
		}
		for (i = 1; i < encoder->part_analysis_count; i++)
		{
			part_analyse(&encoder->pitch_analysis, encoder->filtered + i * part_samples, &encoder->part_analyses[i]);
			pitch_track_energy_levels(&encoder->pitch_analysis, encoder->part_analyses[i].power);
			part_classify(&encoder->pitch_analysis, &encoder->part_analyses[i]);
			if (encoder->mode == k_wmav_music_mode_2)
			{
				encoder->part_types[i] = (byte)encoder->part_analyses[i].type;
				encoder->part_energies[i] = encoder->part_analyses[i].energy;
			}
		}
	}
	else
	{
		int frames = encoder->packet_superframes * encoder->superframe_frames;

		// the parts of the packet before have moved down (speech_encoder_encode); new are those from first_new on
		first_new = encoder->part_analysis_count - encoder->frame_parts * frames;
		if (encoder->mode == k_wmav_music_mode_2)
		{
			for (i = encoder->part_analysis_count / -2; i < encoder->part_analysis_count - encoder->frame_parts * frames; i++)
			{
				encoder->part_types[i] = encoder->part_types[encoder->frame_parts * frames + i];
				encoder->part_energies[i] = encoder->part_energies[encoder->frame_parts * frames + i];
			}
		}
		for (i = first_new - k_unseen_parts; i < encoder->part_analysis_count - k_unseen_parts; i++)
		{
			autocorrelate_windowed(encoder->filtered + (part_samples / 2 - encoder->window_size / 2 + i * part_samples + quarter), correlation, encoder->filter_order + 1,
				encoder->window_size, encoder->lag_window, encoder->window);
			levinson_durbin(correlation, encoder->part_analyses[i].filter, encoder->part_analyses[i].reflections, encoder->last_filter, encoder->filter_order);
			encoder->part_analyses[i].residual_share = 1.0f;
			for (k = 0; k < encoder->filter_order; k++)
			{
				encoder->part_analyses[i].residual_share *= 1.0f - encoder->part_analyses[i].reflections[k] * encoder->part_analyses[i].reflections[k];
			}
			result = lpc_to_lsf(encoder->part_analyses[i].filter, encoder->part_analyses[i].lsf, encoder->last_lsf, encoder->order);
			if (result)
				return result;
		}
		for (i = first_new; i < encoder->part_analysis_count; i++)
		{
			part_analyse(&encoder->pitch_analysis, encoder->filtered + i * part_samples, &encoder->part_analyses[i]);
			pitch_track_energy_levels(&encoder->pitch_analysis, encoder->part_analyses[i].power);
			part_classify(&encoder->pitch_analysis, &encoder->part_analyses[i]);
			if (encoder->mode == k_wmav_music_mode_2)
			{
				encoder->part_types[i] = (byte)encoder->part_analyses[i].type;
				encoder->part_energies[i] = encoder->part_analyses[i].energy;
			}
		}
	}
	return 0;
}

// Class, pitch and correlation of each frame of a superframe from those of its parts. First class and pitch of the parts are smoothed, for
// the superframe that lies a packet later (so the next packet is known), at the start of a stream for this one too. k_wmav_unexpected
// unless a frame has one or two parts.
// @retail 0x344ef5
HRESULT encoder_classify_frames(s_wmav_encoder *encoder, int superframe)
{
	int old_frame_type = encoder->last_frame_type;
	float old_frame_pitch = encoder->last_frame_pitch;
	int packet_parts = encoder->packet_superframes * encoder->frame_parts * encoder->superframe_frames;
	int frame, first_part, i;
	float longer;

	if (encoder->state == k_encoder_new)
	{
		for (frame = 0; frame < encoder->superframe_frames; frame++)
		{
			first_part = (superframe * encoder->superframe_frames + frame) * encoder->frame_parts;
			for (i = 0; i < encoder->frame_parts; i++)
			{
				part_smooth_class(encoder, &encoder->part_analyses[first_part + i]);
				part_smooth_pitch(encoder, &encoder->part_analyses[first_part + i]);
			}
		}
	}
	for (frame = 0; frame < encoder->superframe_frames; frame++)
	{
		first_part = (superframe * encoder->superframe_frames + frame) * encoder->frame_parts;
		for (i = 0; i < encoder->frame_parts; i++)
		{
			part_smooth_class(encoder, &encoder->part_analyses[first_part + packet_parts + i]);
			part_smooth_pitch(encoder, &encoder->part_analyses[first_part + packet_parts + i]);
		}
		// The class of the frame: transition if one of its parts is that, else voiced, unvoiced, silence, in this order
		encoder->frame_types[frame] = k_class_silence;
		for (i = 0; i < encoder->frame_parts; i++)
		{
			if (encoder->part_analyses[first_part + i].type == k_class_transition)
			{
				encoder->frame_types[frame] = k_class_transition;
				break;
			}
			else if (encoder->part_analyses[first_part + i].type == k_class_voiced)
				encoder->frame_types[frame] = k_class_voiced;
			else if (encoder->part_analyses[first_part + i].type == k_class_unvoiced)
			{
				if (encoder->frame_types[frame] != k_class_voiced)
					encoder->frame_types[frame] = k_class_unvoiced;
			}
		}
		if (encoder->frame_parts == 1)
		{
			encoder->frame_pitches[frame] = encoder->part_analyses[first_part].pitch;
			encoder->frame_correlations[frame] = encoder->part_analyses[first_part].correlation;
		}
		// two parts: the pitch of the second one, unless the first correlates much better; then that one, or the mean if both are close
		else if (encoder->frame_parts == 2)
		{
			encoder->frame_pitches[frame] = encoder->part_analyses[first_part + 1].pitch;
			encoder->frame_correlations[frame] = encoder->part_analyses[first_part + 1].correlation;
			if (encoder->part_analyses[first_part + 1].correlation + 0.4f < encoder->part_analyses[first_part].correlation)
			{
				if (fabs(encoder->part_analyses[first_part].pitch - encoder->part_analyses[first_part + 1].pitch) > 15.0)
				{
					encoder->frame_pitches[frame] = encoder->part_analyses[first_part].pitch;
					encoder->frame_correlations[frame] = encoder->part_analyses[first_part].correlation;
				}
				else
				{
					encoder->frame_pitches[frame] = (encoder->part_analyses[first_part + 1].pitch + encoder->part_analyses[first_part].pitch) * 0.5f;
					// as in the original: twice half of the first part's correlation, where the pitch takes the mean of both
					encoder->frame_correlations[frame] = (float)(encoder->part_analyses[first_part].correlation * 0.5f) + (float)(encoder->part_analyses[first_part].correlation * 0.5f);
				}
			}
		}
		else
			return k_wmav_unexpected;
		encoder_check_unvoiced(encoder, superframe, frame);
		// A voiced frame whose pitch jumps, by a fifth behind a voiced frame, by a tenth in any case, is a transition. The second test
		// includes the first.
		if (encoder->last_frame_type == k_class_voiced && encoder->frame_types[frame] == k_class_voiced)
		{
			longer = MAX(encoder->last_frame_pitch, encoder->frame_pitches[frame]);
			if (fabs(encoder->last_frame_pitch - encoder->frame_pitches[frame]) / longer > 0.2)
				encoder->frame_types[frame] = k_class_transition;
		}
		if ((encoder->last_frame_type == k_class_voiced || encoder->last_frame_type == k_class_transition) && encoder->frame_types[frame] == k_class_voiced)
		{
			longer = MAX(encoder->last_frame_pitch, encoder->frame_pitches[frame]);
			if (fabs(encoder->last_frame_pitch - encoder->frame_pitches[frame]) / longer > 0.1)
				encoder->frame_types[frame] = k_class_transition;
		}
		encoder->last_frame_type = encoder->frame_types[frame];
		encoder->last_frame_pitch = encoder->frame_pitches[frame];
		for (i = 0; i < encoder->frame_parts; i++)
			encoder->part_analyses[first_part + i].type = encoder->frame_types[frame];
	}
	// the search of the frames goes through them once more
	encoder->last_frame_type = old_frame_type;
	encoder->last_frame_pitch = old_frame_pitch;
	return k_wmav_ok;
}
