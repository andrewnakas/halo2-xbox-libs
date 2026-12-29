// The state of the search for a frame's excitation: how it begins for a frame (search_begin_frame) and for each mode that is
// tried (search_begin_mode), and how the winner's state goes on to the next frame (search_hand_on) and to the next superframe
// (search_save_memory, s_wmav_memory).
// @flags /O1 /Oi
// @symbol _do_nothing 0x3361a4
#include "wmav_lib.h"

void *memcpy(void *, const void *, unsigned int);
#pragma intrinsic(memcpy)

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

void srand(unsigned int);
void float_clear(float *values, word count);
void float_copy(const float *from, float *to, word count);
void packet_clear(byte *packet);
void do_nothing(void);    // an empty function; the linker folded all of them into one
void search_note_last_pitch(s_wmav_search *to, const s_wmav_search *from);
void search_load_mode(s_wmav_search *search, short mode);
double absolute(double value);

// The pitch at the end of a frame for the next one: 0 if it has none, else that of the last part or of the frame.
#define TAKE_LAST_PITCH \
	if (from->pitch_coding == k_pitch_none) \
		to->last_pitch = 0.0f; \
	else if (from->pitch_coding == k_pitch_part) \
		to->last_pitch = from->last_and_part_pitches[from->parts]; \
	else \
		to->last_pitch = from->pitch;

extern const s_wmav_speech_mode g_encoder_modes[];

// Sets the start values of what the search keeps from superframe to superframe.
// @retail 0x340de2
void search_memory_init(s_wmav_memory *memory, short order)
{
	short i;

	float_clear(memory->weighting_histories, 3 * k_most_order);
	float_clear(memory->excitation, sizeof(memory->excitation) / sizeof(float));
	float_clear(memory->zeros_history, k_most_order);
	float_clear(memory->poles_history, k_most_order);
	for (i = 0; i < k_most_order; i++)
		memory->last_lsf[i] = memory->last_quantized_lsf[i] = (float)(i + 1) / (order + 1) * 0.5f;
	float_clear(memory->output_history, k_most_order);
	float_clear(memory->post_filter, k_post_filter_state);
	memory->shift = 0.0f;
	memory->seed = 0;
	memory->next_epoch = (word)k_no_epoch;
	memory->last_type = k_class_unvoiced;
	memory->last_pitch = 40.0f;
	memory->shift_direction = 0;
	memory->shift_start = 0;
	float_clear(memory->input_history, k_most_order);
	float_clear(memory->last_residual, k_most_frame_samples);
	do_nothing();
	srand(0);
	for (i = 0; i < k_gain_factors; i++)
		memory->gain_factors[i] = 1.0f;
	memory->post_filter_mode = k_post_filter_silence;
}

// Copies a search up to the end of its old excitation; what stands after it is made anew for each mode. k_wmav_fail if one
// of the two is null.
// @retail 0x340efa
HRESULT search_copy(const s_wmav_search *from, s_wmav_search *to)
{
	if (from == 0 || to == 0)
		return k_wmav_fail;
	if (to != from)
		memcpy(to, from, from->history_samples * sizeof(float) + (int)&((s_wmav_search *)0)->excitation);
	return k_wmav_ok;
}

// Hands on what the next frame of the superframe needs: from the search that won to the one of the frame.
// @retail 0x340f34
void search_hand_on(const s_wmav_search *from, s_wmav_search *to)
{
	to->seed = from->seed;
	float_copy(from->excitation, to->excitation, (word)from->history_samples);
	float_copy(from->weighting_histories, to->weighting_histories, 3 * k_most_order);
	to->next_epoch = from->next_epoch;
	search_note_last_pitch(to, from);
	float_copy(from->residual, to->last_residual, k_most_frame_samples);
	to->shift_start = from->shift_start;
	to->shift = from->shift;
	to->shift_direction = from->shift_direction;
	float_copy(from->residual_overrun, to->residual_overrun, sizeof(to->residual_overrun) / sizeof(float));
	float_copy(from->input_history, to->input_history, from->order);
	float_copy(from->zeros_history, to->zeros_history, from->order);
	float_copy(from->poles_history, to->poles_history, from->order);
	float_copy(from->gain_factors, to->gain_factors, k_gain_factors);
	to->post_filter_mode = from->post_filter_mode;
}

// Saves what the next superframe needs, after the last frame of a superframe.
// @retail 0x341050
void search_save_memory(const s_wmav_search *from, s_wmav_memory *to)
{
	to->seed = from->seed;
	float_copy(from->excitation, to->excitation, (word)from->history_samples);
	float_copy(from->weighting_histories, to->weighting_histories, 3 * k_most_order);
	to->next_epoch = from->next_epoch;
	to->last_type = from->type;
	TAKE_LAST_PITCH
	to->shift_start = from->shift_start;
	to->shift = from->shift;
	to->shift_direction = from->shift_direction;
	float_copy(from->residual_overrun, to->residual_overrun, sizeof(to->residual_overrun) / sizeof(float));
	float_copy(from->input_history, to->input_history, from->order);
	float_copy(from->residual, to->last_residual, from->frame_samples);
	float_copy(from->zeros_history, to->zeros_history, from->order);
	float_copy(from->poles_history, to->poles_history, from->order);
	float_copy(from->quantized_lsf, to->last_quantized_lsf, from->order);
	float_copy(from->lsf, to->last_lsf, from->order);
	float_copy(from->gain_factors, to->gain_factors, k_gain_factors);
	to->post_filter_mode = from->post_filter_mode;
}

// Loads what the last superframe left, before the first frame of a superframe. output_history is not copied but shared. The
// line spectral frequencies are not loaded here, search_begin_frame points to them; post_filter_mode is not loaded at all.
// @retail 0x3411e9
void search_load_memory(s_wmav_memory *from, s_wmav_search *to)
{
	to->seed = from->seed;
	float_copy(from->excitation, to->excitation, (word)to->history_samples);
	float_copy(from->weighting_histories, to->weighting_histories, 3 * k_most_order);
	to->next_epoch = from->next_epoch;
	to->last_type = from->last_type;
	to->last_pitch = from->last_pitch;
	to->shift_start = from->shift_start;
	to->shift = from->shift;
	to->shift_direction = from->shift_direction;
	float_copy(from->residual_overrun, to->residual_overrun, sizeof(to->residual_overrun) / sizeof(float));
	if (to->order <= k_most_order)
	{
		float_copy(from->input_history, to->input_history, to->order);
		float_copy(from->zeros_history, to->zeros_history, to->order);
		float_copy(from->poles_history, to->poles_history, to->order);
	}
	if (to->frame_samples <= k_most_frame_samples)
		float_copy(from->last_residual, to->last_residual, to->frame_samples);
	to->output_history = from->output_history;
	float_copy(from->gain_factors, to->gain_factors, k_gain_factors);
}

// Prepares the search for a frame: input, filters, pitch and class, and for the first frame of a superframe what the one
// before left behind. The pitch is cut to a whole sample within the limits.
// @retail 0x34174c
void search_begin_frame(s_wmav_encoder *encoder, s_wmav_search *search, int superframe, int frame)
{
	word samples = encoder->frame_samples;
	word frames = encoder->superframe_frames;
	short first_sample;

	search->order = encoder->order;
	search->samples_per_second = encoder->samples_per_second;
	search->frame_samples = encoder->frame_samples;
	search->history_samples = encoder->history_samples;
	search->max_lag = encoder->max_lag;
	search->min_lag = encoder->min_lag;
	search->correlation = encoder->frame_correlations[frame];
	search->warp = 1;
	search->pitch = (word)MIN(MAX(encoder->frame_pitches[frame], encoder->min_lag), encoder->max_lag - 1);
	search->type = (word)encoder->frame_types[frame];
	search->lsf = encoder->lsfs[frame];
	search->quantized_lsf = encoder->quantized_lsfs[frame];
	search->next_filter = encoder->filters[frame];
	first_sample = (short)((superframe * frames + frame) * samples);
	search->input = encoder->filtered + first_sample;
	search->output = encoder->output + first_sample;
	packet_clear(search->packet);
	search->mode_bits = encoder->mode_bits;
	if (frame == 0)
	{
		search->last_quantized_lsf = encoder->memory[0].last_quantized_lsf;
		search->last_lsf = encoder->memory[0].last_lsf;
		search_load_memory(encoder->memory, search);
	}
	else
	{
		search->last_quantized_lsf = encoder->quantized_lsfs[frame - 1];
		search->last_lsf = encoder->lsfs[frame - 1];
	}
}

// Prepares the search for the next mode of the list: a copy of the frame's search with the values of the mode and an empty
// packet. k_wmav_fail without a search.
// @retail 0x3418ec
HRESULT search_begin_mode(const s_wmav_mode_choice *choice, const s_wmav_search *from, s_wmav_search **searches, short index)
{
	if (search_copy(from, searches[index]))
		return k_wmav_fail;
	searches[index]->packet_read = 0;
	searches[index]->packet_written = 0;
	search_load_mode(searches[index], (short)choice->modes[index]);
	return k_wmav_ok;
}

// Copies the values of a mode from the table to the search. What the table has for all parts is written for each part.
// @retail 0x3452b4
void search_load_mode(s_wmav_search *search, short mode)
{
	word i;

	search->parts = g_encoder_modes[mode].parts;
	search->warp = g_encoder_modes[mode].warp;
	search->pitch_coding = g_encoder_modes[mode].pitch_coding;
	search->post_filter_class = g_encoder_modes[mode].type;
	search->measure_noise = g_encoder_modes[mode].measure_noise;
	search->weight_in_bits = g_encoder_modes[mode].weight_in;
	search->weight_out_bits = g_encoder_modes[mode].weight_out;
	search->search_width = g_encoder_modes[mode].search_width;
	search->unused_table_value = g_encoder_modes[mode].field_6;
	search->mode_code = search->mode_bits[mode].code;
	search->mode_code_width = search->mode_bits[mode].code_width;
	for (i = 0; i < search->parts; i++)
	{
		search->code_books[i] = g_encoder_modes[mode].code_book;
		search->part_pulses[i] = g_encoder_modes[mode].pulses;
		search->part_samples[i] = search->frame_samples / search->parts;
	}
}

// Gives each part of a frame its pitch, from a line between the last frame's pitch and this one's, at the middle of the part.
// After a frame without pitch, or if the pitch jumps by more than a tenth, the frame's own pitch stands everywhere.
// As in the original the line runs the wrong way: the first part gets most of the new pitch, the last one most of the old one;
// decoder_interpolate_pitch does the same.
// @retail 0x3453b8
void search_interpolate_pitch(s_wmav_search *search)
{
	word end = 0;
	word parts = search->parts;
	float last_pitch = search->last_pitch;
	float difference = (float)absolute(search->pitch - last_pitch);
	float share;
	word i;

	if (search->last_type == k_class_unvoiced || search->last_type == k_class_silence || difference / ((last_pitch + search->pitch) * 0.5f) > 0.1f)
		last_pitch = search->pitch;
	for (i = 0; i < parts; i++)
	{
		word count = search->part_samples[i];

		end += count;
		share = (float)(end - count / 2) / search->frame_samples;
		search->part_pitches[i] = (word)((float)(1.0 - share) * search->pitch + share * last_pitch + 0.5f);
	}
}

// Remembers the pitch and the class of the frame just coded.
// @retail 0x34547d
void search_note_last_pitch(s_wmav_search *to, const s_wmav_search *from)
{
	to->last_type = from->type;
	TAKE_LAST_PITCH
}
