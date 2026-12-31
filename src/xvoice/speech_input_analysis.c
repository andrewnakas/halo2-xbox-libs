// Finds out what the encoder must know about its new input before it codes: high-pass filter, linear prediction, pitch and
// class of every part, then of every frame. Begin with encoder_analyze_parts and encoder_classify_frames.
// speech_encoder.c calls encoder_filter_input and encoder_analyze_parts for each packet, then encoder_collect_filters and
// encoder_classify_frames for each superframe in it. part_smooth_class and part_smooth_pitch compare a part with its neighbors.
// @flags /O1 /Oi
#include "wmav_functions.h"

double fabs(double);
void *memset(void *, int, unsigned int);
#pragma intrinsic(fabs, memset)

#define IS_VOICED(type) ((type) == k_class_voiced || (type) == k_class_transition)

// 100 for each 1.0 of correlation that a candidate of a part misses.
#define CORRELATION_COST(part, candidate) (1.0f - part.candidate_values[candidate]) * 100.0f

#define k_unseen_parts 3                                  // parts at the end of the input that the window of the linear prediction does not reach yet

// How the loudness moves around a part, for part_smooth_pitch
enum e_trend
{
	_trend_steady,
	_trend_beginning,                                     // speech begins: the parts after it tell the pitch better
	_trend_ending                                         // speech ends: the parts before it do
};

extern const float g_high_pass_zeros_22k[][5], g_high_pass_poles_22k[5], g_high_pass_zeros_16k[][5], g_high_pass_poles_16k[5],
	g_high_pass_zeros_11k[][5], g_high_pass_poles_11k[5], g_high_pass_zeros_8k[][5],
	g_high_pass_poles_8k[5];                     // high-pass filters. The first row of the zeros is the full filter, the last one lets everything through

// Runs the high-pass filter over the new input, from raw_input to `filtered`: over a packet of samples after the lookahead,
// the first time over the lookahead too.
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

// Finds the high-pass filter that belongs to a sample rate, for encoder_blend_input_at_transitions: the poles, and the zeros as a table of `steps` +
// 1 rows, from the full filter to one that lets everything through. An unknown rate gets the filter of 8000 Hz.
static __forceinline void find_filter_table(int samples_per_second, int *steps, const float **poles, const float **zeros)
{
	switch (samples_per_second)
	{
	case 22050:
		*steps = 240;
		*poles = g_high_pass_poles_22k;
		*zeros = g_high_pass_zeros_22k[0];
		break;
	case 16000:
		*steps = 120;
		*poles = g_high_pass_poles_16k;
		*zeros = g_high_pass_zeros_16k[0];
		break;
	case 11025:
		*poles = g_high_pass_poles_11k;
		*zeros = g_high_pass_zeros_11k[0];
		*steps = 32;
		break;
	case 8000:
		*poles = g_high_pass_poles_8k;
		*zeros = g_high_pass_zeros_8k[0];
		*steps = 32;
		break;
	default:
		*poles = g_high_pass_poles_8k;
		*zeros = g_high_pass_zeros_8k[0];
		*steps = 32;
		break;
	}
}

static __forceinline void convert_samples(short *to, const float *from, int count)
{
	int i;

	for (i = 0; i < count; i++)
		to[i] = (short)from[i];
}

// The first sample of the music in a superframe, counted like input_position.
#define MUSIC_PLACE(superframe) (superframe->input_position + superframe->music_offset)

#define k_table_row (k_high_pass_order + 1)               // zeros in a row of the filter's table

// Lets the high-pass filter come in or go out without a click where speech and music meet: runs it once more, with
// coefficients that change step by step, and puts the result into the encoder's input. encoder_cut_superframes marks no
// superframe as music or transition in this build, so nothing happens here.
// @retail 0x344c54
void encoder_blend_input_at_transitions(s_wmav_encoder *encoder)
{
	int music_samples = encoder->music_samples;
	int speech_samples = encoder->superframe_length;
	const float *poles, *zeros, *row;
	const s_wmav_superframe *meeting;       // the superframe in which speech and music meet
	const short *in;
	short *converted, *first_converted;
	float *out, *first_out;
	float state[7];
	int steps, step_samples;
	int copy_from_start, next_row, count;
	int i, n, index;

	// 1. The table of the filter, and the samples for each of its rows; the 480 samples of a superframe can be divided by each number of steps
	find_filter_table(encoder->samples_per_second, &steps, &poles, &zeros);
	step_samples = speech_samples / steps;
	// 2. Each superframe: where the filter begins to change, with which row, and in which direction it goes through the table (next_row). And how
	// many of the filtered samples become the encoder's input at the end
	for (i = 0; i < encoder->ready_superframes; i++)
	{
		const s_wmav_superframe *here = &encoder->superframes[i];

		copy_from_start = 0;
		if (encoder->superframes[i].is_transition == 1)
		{
			// The filter goes out, from the first row on, where the next superframe has its music_offset. And from the start of this one
			// on, what encoder_filter_input made is copied too (copy_from_start).
			first_converted = encoder->input + here->input_position;
			first_out = encoder->filtered + here->input_position;
			count = music_samples;
			copy_from_start = 1;
			index = i + 1;
			next_row = k_table_row;
			row = zeros;
		}
		else
		{
			int after_music, next;

			// No music in it
			if (here->music_offset < 0)
				continue;
			after_music = here[-1].is_transition == 1;
			next = here[1].type;
			if (after_music == 1 && next == k_superframe_speech)
			{
				// Between two pieces of speech the filter just stays
				converted = encoder->input + here->input_position;
				out = encoder->filtered + here->input_position;
				count = music_samples * 2;
				next_row = 0;
			}
			else
			{
				if (after_music == 1)
					continue;
				if (next == k_superframe_music)
					count = music_samples * 2 - here[1].samples;
				else
					count = music_samples * 2 - here->samples;
				// The filter comes in, from the last row back
				index = i;
				row = zeros + steps * k_table_row;
				next_row = -k_table_row;
			}
		}
		// 3. Half a superframe in front of the place, only to fill the state of the filter; then another row for each step
		if (next_row != 0)
		{
			meeting = &encoder->superframes[index];
			in = encoder->raw_input + MUSIC_PLACE(meeting) - speech_samples / 2;
			out = encoder->filtered + MUSIC_PLACE(meeting);
			memset(state, 0, sizeof(state));
			lattice_filter(in, out, state, poles, row, speech_samples / 2, k_high_pass_order);
			in += speech_samples / 2;
			converted = encoder->input + MUSIC_PLACE(meeting);
			row += next_row;
			for (n = 0; n < steps; n++)
			{
				lattice_filter(in, out, state, poles, row, step_samples, k_high_pass_order);
				convert_samples(converted, out, step_samples);
				row += next_row;
				in += step_samples;
				out += step_samples;
				converted += step_samples;
			}
			if (copy_from_start)
			{
				converted = first_converted;
				out = first_out;
			}
		}
		// 4. The samples after it as encoder_filter_input has filtered them; with copy_from_start those from the start of the superframe on
		convert_samples(converted, out, count);
	}
}

// Copies the three results of the linear prediction from a part to `frame`.
#define COLLECT_FROM(part) \
	for (i = 0; i < encoder->filter_order; i++) \
	{ \
		encoder->filters[frame][i] = encoder->part_analyses[part].filter[i]; \
		encoder->lsfs[frame][i] = encoder->part_analyses[part].lsf[i]; \
		encoder->reflections[frame][i] = encoder->part_analyses[part].reflections[i]; \
	}

// Takes the prediction filter, the line spectral frequencies and the reflection coefficients of each frame of a superframe
// from the analysis of its parts. If a frame has two parts, those of the second one count.
// @retail 0x3435d2
void encoder_collect_filters(s_wmav_encoder *encoder, int superframe)
{
	int frame, i;

	for (frame = 0; frame < encoder->superframe_frames; frame++)
	{
		if (encoder->frame_parts == 2)
		{
			COLLECT_FROM((superframe * encoder->superframe_frames + frame) * 2 + 1)
		}
		else
		{
			COLLECT_FROM(superframe * encoder->superframe_frames + frame)
		}
	}
}

#define k_long_pitch 90.0f                                // samples; a shorter pitch takes the place of a longer one than this more easily

// `share` becomes what the linear prediction leaves of the energy of a frame or part, 0 to 1. `n` counts its reflection coefficients.
#define FIND_RESIDUAL_SHARE(share, coefficients, n) \
	share = 1.0f; \
	for (n = 0; n < encoder->filter_order; n++) \
	{ \
		share = (float)(share * (1.0f - coefficients[n] * coefficients[n])); \
	}

// Makes a voiced or transition frame unvoiced if it does not look like one. At 16000 Hz the linear prediction has to leave
// much of its energy, and it has to be quiet or without a clear pitch. At 8000 Hz with 500 or 625 bytes a second it has to be
// quiet and without sharp peaks, and either the prediction leaves much of its energy or it crosses zero often. At other rates
// nothing happens.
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
		// How loud the part is, from the level of noise (0) to that of speech (1)
		level = (part->energy - encoder->pitch_analysis.noise_level) / (encoder->pitch_analysis.speech_level - encoder->pitch_analysis.noise_level);
		FIND_RESIDUAL_SHARE(residual_share, encoder->reflections[frame], i)
		if (residual_share > 0.2f && (level < 0.2f || encoder->part_analyses[first_part].correlation < 0.9f))
			encoder->frame_types[frame] = k_class_unvoiced;
	}
	if (encoder->samples_per_second == 8000 && (encoder->bytes_per_second == 500 || encoder->bytes_per_second == 625)
		&& encoder->frame_types[frame] > k_class_unvoiced)
	{
		int first_part = (superframe * encoder->superframe_frames + frame) * encoder->frame_parts;

		energy = MAX(encoder->part_analyses[first_part].energy, encoder->part_analyses[first_part + 1].energy);
		level = (energy - encoder->pitch_analysis.noise_level) / (encoder->pitch_analysis.speech_level - encoder->pitch_analysis.noise_level);
		if (level < 0.5f)
		{
			FIND_RESIDUAL_SHARE(residual_share, encoder->reflections[frame], i)
			crossings = MIN(encoder->part_analyses[first_part].zero_crossings, encoder->part_analyses[first_part + 1].zero_crossings);
			value = MAX(encoder->part_analyses[first_part].peakiness, encoder->part_analyses[first_part + 1].peakiness);
			if ((residual_share > 0.6f || crossings > 0.5f) && value < 1.4f)
				encoder->frame_types[frame] = k_class_unvoiced;
		}
	}
}

// Corrects the class of a part, part[0], by the one before and by those after it; it reads part[1] to part[5]. The energy
// and the class of the part before come from part_smooth_pitch. The counts of the voiced parts before and of the silent ones
// are kept for the next call.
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
		// After a long silence: a part that is not loud, with silence after it too, is silence
		count = 0;
		for (i = 1; i <= 5; i++)
		{
			if (part[i].type == k_class_silence)
				count++;
		}
		if (count >= 4 && energy < encoder->pitch_analysis.noise_level * 0.6f + encoder->pitch_analysis.speech_level * 0.4f)
			type = k_class_silence;
	}
	// Speech does not break off at once
	if (IS_VOICED(last_type) && type == k_class_silence)
		type = k_class_unvoiced;
	if (last_type == k_class_voiced && next_type == k_class_voiced && type == k_class_unvoiced)
		type = k_class_voiced;
	// Speech begins: the energy goes up three times in a row, or once by much
	if (voiced_before <= 1 && (IS_VOICED(next_type) || IS_VOICED(part[2].type)))
	{
		if ((energy - last_energy > 0.0f && next_energy - energy > 0.0f && third_energy - next_energy > 0.0f &&
			(next_energy - last_energy > rise || third_energy - energy > rise)) || energy - last_energy > rise ||
			next_energy - energy > large_rise)
			type = k_class_transition;
	}
	// Speech ends: the energy goes down three times in a row
	if (IS_VOICED(last_type) && !(IS_VOICED(next_type) && IS_VOICED(part[2].type)))
	{
		if (energy - last_energy < 0.0f && next_energy - energy < 0.0f && third_energy - next_energy < 0.0f &&
			(next_energy - last_energy < -rise || third_energy - energy < -rise))
			type = k_class_transition;
	}
	// A single voiced part between parts without pitch
	if ((last_type == k_class_silence || last_type == k_class_unvoiced) && (next_type == k_class_silence || next_type == k_class_unvoiced)
		&& type == k_class_voiced)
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

// For step 1 of part_smooth_pitch: the best two candidates of a part whose next one has a pitch, by the way on. First each candidate of the next part gets
// its costs, with the way to the one after it if that has a pitch too; then each candidate of this part, with the way to the next one.
__forceinline void find_next_best(s_wmav_part *part, int third_type, int *next_best, int *next_second)
{
	int i, k;

	if (IS_VOICED(third_type))
	{
		for (i = 0; i < k_pitch_candidates; i++)
		{
			k = pitch_nearest_candidate(part[1].candidates[i], &part[2]);
			part[1].costs[i] = CORRELATION_COST(part[1], i);
			part[1].costs[i] += (float)absolute(part[1].candidates[i] - part[2].candidates[k]);
			part[1].costs[i] += CORRELATION_COST(part[2], k);
		}
	}
	else
	{
		for (i = 0; i < k_pitch_candidates; i++)
			part[1].costs[i] = CORRELATION_COST(part[1], i);
	}
	for (i = 0; i < k_pitch_candidates; i++)
	{
		k = pitch_nearest_candidate(part[0].candidates[i], &part[1]);
		part[0].costs[i] = CORRELATION_COST(part[0], i);
		part[0].costs[i] += (float)absolute(part[0].candidates[i] - part[1].candidates[k]);
		part[0].costs[i] += part[1].costs[k];
	}
	find_two_lowest(part[0].costs, k_pitch_candidates, next_best, next_second);
}

// Step 2 of part_smooth_pitch. Speech begins if fewer than two parts with pitch come just before this one; if the energy goes up in each of the three steps
// from the part before to the second one after, and by more than 8 dB in two of them that follow each other; or if one of the last two steps
// alone goes up by more than 12 dB. If it does not begin, it ends if one of the next two parts has no pitch, or if the energy goes down in
// three such steps.
__forceinline int find_trend(int pitched_before, int next_type, int third_type, float last_energy, float energy, float next_energy, float third_energy)
{
	int trend;

	trend = _trend_steady;
	if (pitched_before == 0 || pitched_before == 1 || (energy - last_energy > 0.0f && next_energy - energy > 0.0f && third_energy - next_energy > 0.0f &&
		(next_energy - last_energy > 8.0f || third_energy - energy > 8.0f)) || next_energy - energy > 12.0f || third_energy - next_energy > 12.0f)
		trend = _trend_beginning;
	else if (!IS_VOICED(next_type) || !IS_VOICED(third_type) || (energy - last_energy < 0.0f && next_energy - energy < 0.0f &&
		third_energy - next_energy < 0.0f && (next_energy - last_energy < -8.0f || third_energy - energy < -8.0f)))
		trend = _trend_ending;
	return trend;
}

// Step 7 of part_smooth_pitch, for a voiced part: a clear pitch takes the place of the oldest of the last four; one that is not clear moves them slowly to 40
// samples. Entry 0 becomes their average.
__forceinline void update_average_pitches(s_wmav_encoder *encoder, const s_wmav_part *part)
{
	float value;
	int i;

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

// Step 6 of part_smooth_pitch: a candidate becomes single_pitch if it correlates nearly as well as the best one so far: `share` tells how nearly.
#define TAKE_SINGLE_PITCH(candidate, share) \
	if (part[0].candidate_values[candidate] > best_value * share) \
	{ \
		best_value = part[0].candidate_values[candidate]; \
		part[0].single_pitch = part[0].candidates[candidate]; \
	}

// The choices of part_smooth_pitch: a candidate becomes the pitch, or the second opinion; or that is the pitch itself, so that there is none.
#define TAKE_PITCH(candidate) \
	{ \
		pitch = part[0].candidates[candidate]; \
		value = part[0].candidate_values[candidate]; \
	}
#define TAKE_OTHER(candidate) \
	{ \
		other_pitch = part[0].candidates[candidate]; \
		other_value = part[0].candidate_values[candidate]; \
	}
#define TAKE_PITCH_AS_OTHER \
	{ \
		other_pitch = pitch; \
		other_value = value; \
	}

// Steps 3a and 3b of part_smooth_pitch, for the two ways to look at a part: from the last pitch, and on through the next parts. `leader` is the best
// candidate of the way that counts more here and becomes the pitch, `leader_second` its second best, `follower` the best candidate of the other
// way; -1 stands for none, and then `best` steps in. The second opinion is the first of these that is not the leader itself: `best`, the
// follower, `leader_second`. If `leader_second` is much worse, by more than `much`, `second` takes its place, or if that is as bad there is
// no second opinion.
#define LET_LEAD(leader, leader_second, follower, much) \
	if (leader < 0) \
	{ \
		TAKE_PITCH(best) \
		if (follower < 0) \
		{ \
			TAKE_OTHER(second) \
			goto chosen; \
		} \
		TAKE_OTHER(follower) \
		goto chosen; \
	} \
	TAKE_PITCH(leader) \
	if (best != leader) \
	{ \
		TAKE_OTHER(best) \
		goto chosen; \
	} \
	if (follower >= 0) \
	{ \
		TAKE_OTHER(follower) \
		goto chosen; \
	} \
	TAKE_OTHER(leader_second) \
	if (part[0].candidate_values[leader] - part[0].candidate_values[leader_second] > much) \
	{ \
		if (part[0].candidate_values[leader] - part[0].candidate_values[second] < much) \
			TAKE_OTHER(second) \
		else \
			TAKE_PITCH_AS_OTHER \
	} \
	goto chosen;

// Sets the two pitches of a part, part[0], both as lags in samples. `pitch` runs evenly from the part before to the two
// after it: one of the part's candidates, or at the end of speech the last pitch. single_pitch looks at this part and the
// average pitch only: the candidate with the best correlation, or in its place a shorter one of which it is a multiple, or
// one near the average; and the average itself if the part hardly has a pitch. No other function reads single_pitch.
// Class, energy and pitch of the part are kept for the next call.
// @retail 0x34434a
void part_smooth_pitch(s_wmav_encoder *encoder, s_wmav_part *part)
{
	float last_pitch = encoder->last_part_pitch;
	float last_energy = encoder->last_part_energy;
	float energy = part[0].energy;
	int next_type = part[1].type;
	float next_energy = part[1].energy;
	int last_type = encoder->last_part_type;
	int pitched_before = encoder->pitched_count;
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
		pitched_before++;
		if (pitched_before > k_most_counted_parts)
			pitched_before = k_most_counted_parts;
	}
	else
		pitched_before = 0;
	// 1. The best two candidates by three measures; a cost is CORRELATION_COST, and 1 for each sample of change in the pitch. best, second: by
	// the correlation alone.
	for (i = 0; i < k_pitch_candidates; i++)
		part[0].costs[i] = CORRELATION_COST(part[0], i);
	find_two_lowest(part[0].costs, k_pitch_candidates, &best, &second);
	// last_best, last_second: with the way from the last pitch; -1 if the part before had none
	last_best = last_second = -1;
	if (IS_VOICED(last_type))
	{
		for (i = 0; i < k_pitch_candidates; i++)
		{
			part[0].costs[i] = CORRELATION_COST(part[0], i);
			part[0].costs[i] += (float)absolute(last_pitch - part[0].candidates[i]);
		}
		find_two_lowest(part[0].costs, k_pitch_candidates, &last_best, &last_second);
	}
	// next_best, next_second: with the way on through the next one or two parts, each time to the candidate that pitch_nearest_candidate gives;
	// -1 if the next part has no pitch
	next_best = next_second = -1;
	if (IS_VOICED(next_type))
		find_next_best(part, third_type, &next_best, &next_second);
	// 2. Does speech begin or end here?
	trend = find_trend(pitched_before, next_type, third_type, last_energy, energy, next_energy, third_energy);
	// 3. Two candidates to choose from: `pitch` with the correlation `value`, and `other_pitch` as a second opinion, which step 4 takes if the
	// first one may be a multiple of it. They begin as the best two, but each of the steps 3a, 3b and 3c sets both anew, and one of these always
	// comes to its turn.
	TAKE_PITCH(best)
	TAKE_OTHER(second)
	// 3a. Where speech begins, next_best leads: the way on counts most
	if (trend == _trend_beginning)
	{
		LET_LEAD(next_best, next_second, last_best, 0.35f)
	}
	// 3b. Where speech ends, last_best leads: the way from the last pitch counts most. As in the original this step and the next one ask whether
	// there is a last_best. There always is: without a pitch before, speech begins
	if (trend == _trend_ending)
	{
		LET_LEAD(last_best, last_second, next_best, 0.35)
	}
	// 3c. In between last_best leads too, if next_best, next_second or one of the two best correlations is the same candidate; else next_best, if it
	// has the best correlation; and if no two agree, last_best again
	if (pitched_before > 0)
	{
		if (next_best == last_best)
		{
			TAKE_PITCH(last_best)
			if (best != last_best)
				TAKE_OTHER(best)
			else
				TAKE_PITCH_AS_OTHER
		}
		else if (last_best == best)
		{
			TAKE_PITCH(last_best)
			if (next_best >= 0)
			{
				TAKE_OTHER(next_best)
				if (part[0].candidate_values[last_best] - part[0].candidate_values[next_best] > 0.35 &&
					part[0].candidate_values[last_best] - part[0].candidate_values[last_second] < 0.35)
					TAKE_OTHER(last_second)
			}
			else if (part[0].candidate_values[last_second] > part[0].candidate_values[second])
				TAKE_OTHER(last_second)
			else
				TAKE_OTHER(second)
		}
		else if (last_best == second)
		{
			TAKE_PITCH(last_best)
			if (next_best == best)
				TAKE_OTHER(next_best)
			else if (next_best == last_second)
				TAKE_OTHER(next_best)
			else if (next_best == second)       // as in the original: never true, because last_best is `second` here, and next_best is not last_best
				TAKE_OTHER(next_best)
			else
				TAKE_OTHER(best)
		}
		else if (last_best == next_second)
		{
			TAKE_PITCH(last_best)
			TAKE_OTHER(next_best)
		}
		else if (next_best == best)
		{
			TAKE_PITCH(next_best)
			TAKE_OTHER(last_best)
		}
		else if (last_best >= 0)
		{
			TAKE_PITCH(last_best)
			TAKE_OTHER(best)
		}
		else if (next_best >= 0)
		{
			TAKE_PITCH(next_best)
			TAKE_OTHER(best)
		}
		else
		{
			TAKE_PITCH(best)
			TAKE_OTHER(second)
		}
	}
chosen:
	// 4. If the other pitch is a whole fraction of the first, that one may be a multiple only: the shorter lag wins if it correlates better,
	// or very well, or nearly as well and goes on from the last pitch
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
	// 5. No jump of more than 30 percent at the end of speech, that is after a voiced part and if one of the next two has no pitch: the last
	// pitch stays, but only if the candidate that pitch_nearest_candidate finds for it, which may be far away, correlates by more than 0.4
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
	// what the next part needs to know of this one
	encoder->last_part_type = part[0].type;
	encoder->last_part_energy = part[0].energy;
	encoder->last_part_pitch = result;
	encoder->last_part_correlation = result_value;
	encoder->pitched_count = pitched_before;
	part[0].pitch = result;
	// 6. single_pitch: the candidate with the best correlation, unless it is a multiple of another one that is nearly as good. A candidate
	// near the average pitch needs less, and the best one need not be a multiple of it. From here on `value` is how far the best pitch is
	// from being the `k`-fold of a candidate, as a part of itself; with a variable of its own the places on the stack change (docs/STEERED.md)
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
				factor = part[0].single_pitch > k_long_pitch ? 0.8f : 0.85f;
				TAKE_SINGLE_PITCH(i, factor)
			}
			distance = (float)absolute(part[0].candidates[i] - encoder->average_pitches[0]);
			if (distance / part[0].candidates[i] < 0.2f)
			{
				if (part[0].single_pitch > k_long_pitch)
					factor = value < 0.2f ? 0.5f : 0.7f;
				else
					factor = value < 0.2f ? 0.55f : 0.75f;
				TAKE_SINGLE_PITCH(i, factor)
			}
		}
	}
	// 7. The average of the last pitches, which stands in for one that is not clear at all
	if (part[0].type == k_class_voiced)
		update_average_pitches(encoder, part);
	if (part[0].correlation < 0.5f)
		part[0].single_pitch = encoder->average_pitches[0];
}

// Two steps of encoder_analyze_parts for part i. Linear prediction with a window that begins at `start`: the filter, how much it leaves of
// the energy, and the line spectral frequencies. `start` can be below 0, in front of the new input. The function ends if the prediction fails.
#define PREDICT_PART(start) \
	autocorrelate_windowed(encoder->filtered + (int)(start), correlation, encoder->filter_order + 1, \
		encoder->window_size, encoder->lag_window, encoder->window); \
	levinson_durbin(correlation, encoder->part_analyses[i].filter, encoder->part_analyses[i].reflections, encoder->last_filter, encoder->filter_order); \
	FIND_RESIDUAL_SHARE(encoder->part_analyses[i].residual_share, encoder->part_analyses[i].reflections, k) \
	result = lpc_to_lsf(encoder->part_analyses[i].filter, encoder->part_analyses[i].lsf, encoder->last_lsf, encoder->order); \
	if (result) \
		return result;
// Pitch and class.
#define FIND_PITCH_AND_CLASS(samples) \
	part_analyze(&encoder->pitch_analysis, samples, &encoder->part_analyses[i]); \
	pitch_track_energy_levels(&encoder->pitch_analysis, encoder->part_analyses[i].power); \
	part_classify(&encoder->pitch_analysis, &encoder->part_analyses[i]);
// The same, and noted for the music.
#define CLASSIFY_PART \
	FIND_PITCH_AND_CLASS(encoder->filtered + i * part_samples) \
	if (encoder->mode == k_wmav_music_mode_2) \
	{ \
		encoder->part_types[i] = (byte)encoder->part_analyses[i].type; \
		encoder->part_energies[i] = encoder->part_analyses[i].energy; \
	}

// Finds linear prediction, pitch and class of all parts of the new input. The first time that is the whole input, later the
// parts of the newest packet. The last three parts get their linear prediction only with the next packet, since its window
// reaches beyond them. Returns 0, or the error of lpc_to_lsf.
// @retail 0x343aab
int encoder_analyze_parts(s_wmav_encoder *encoder)
{
	int part_samples = encoder->frame_samples / encoder->frame_parts;
	float correlation[20];
	int quarter, i, k, first_new, result;

	if (encoder->frame_parts == 1)
		// In a frame with one part the window lies a quarter of a part later
		quarter = part_samples / 4;
	else
		quarter = 0;
	if (encoder->state == k_encoder_new)
	{
		pitch_prime_energy_levels(&encoder->pitch_analysis, encoder->filtered, encoder->part_analysis_count);
		// The first part
		i = 0;
		PREDICT_PART(part_samples / 2 - encoder->window_size / 2 + quarter)
		FIND_PITCH_AND_CLASS(encoder->filtered)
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
		// The other parts: first the filters, then pitch and class
		for (i = 1; i < encoder->part_analysis_count - k_unseen_parts; i++)
		{
			PREDICT_PART(part_samples / 2 - encoder->window_size / 2 + i * part_samples + quarter)
		}
		for (i = 1; i < encoder->part_analysis_count; i++)
		{
			CLASSIFY_PART
		}
	}
	else
	{
		int frames = encoder->packet_superframes * encoder->superframe_frames;

		// The parts of the packet before have moved down (speech_encoder_encode); new are those from first_new on
		first_new = encoder->part_analysis_count - encoder->frame_parts * frames;
		if (encoder->mode == k_wmav_music_mode_2)
		{
			for (i = encoder->part_analysis_count / -2; i < encoder->part_analysis_count - encoder->frame_parts * frames; i++)
			{
				encoder->part_types[i] = encoder->part_types[encoder->frame_parts * frames + i];
				encoder->part_energies[i] = encoder->part_energies[encoder->frame_parts * frames + i];
			}
		}
		// first the filters, also of the three parts that the packet before has left open, then pitch and class
		for (i = first_new - k_unseen_parts; i < encoder->part_analysis_count - k_unseen_parts; i++)
		{
			PREDICT_PART(part_samples / 2 - encoder->window_size / 2 + i * part_samples + quarter)
		}
		for (i = first_new; i < encoder->part_analysis_count; i++)
		{
			CLASSIFY_PART
		}
	}
	return 0;
}

// Smooths class and pitch of the parts of a frame, from part `start` on.
#define SMOOTH_PARTS(start) \
	for (i = 0; i < encoder->frame_parts; i++) \
	{ \
		part_smooth_class(encoder, &encoder->part_analyses[start + i]); \
		part_smooth_pitch(encoder, &encoder->part_analyses[start + i]); \
	}

// Finds class, pitch and correlation of each frame of a superframe from those of its parts. First it smooths class and pitch
// of the parts of the superframe that lies a packet later, so the next packet is known by then; at the start of a stream it
// does so for this superframe too. Returns k_wmav_unexpected if a frame does not have one or two parts.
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
			SMOOTH_PARTS(first_part)
		}
	}
	for (frame = 0; frame < encoder->superframe_frames; frame++)
	{
		first_part = (superframe * encoder->superframe_frames + frame) * encoder->frame_parts;
		SMOOTH_PARTS(first_part + packet_parts)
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
		// Two parts: the pitch of the second one, unless the first correlates much better; then that one, or the mean if both are close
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
					// as in the original the correlation that goes with this mean pitch is not a mean itself, but twice half of
					// the first part's: it comes out more than 0.2 above the mean, so that search_warp_residual may take the
					// pitch for clearer than it is
					encoder->frame_correlations[frame] = (float)(encoder->part_analyses[first_part].correlation * 0.5f)
						+ (float)(encoder->part_analyses[first_part].correlation * 0.5f);
				}
			}
		}
		else
			return k_wmav_unexpected;
		encoder_check_unvoiced(encoder, superframe, frame);
		// A voiced frame is a transition if its pitch jumps by more than a tenth after a voiced frame or a transition. The test for a fifth
		// comes first, but the second one includes it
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
	// The search goes through the frames once more and begins with the old values
	encoder->last_frame_type = old_frame_type;
	encoder->last_frame_pitch = old_frame_pitch;
	return k_wmav_ok;
}
