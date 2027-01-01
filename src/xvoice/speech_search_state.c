// The state of the search for a frame's excitation: how it begins for a frame (search_begin_frame) and for each mode that is
// tried (search_begin_mode), and how the winner's state goes on to the next frame (search_hand_on) and to the next superframe
// (search_save_memory, s_wmav_memory). search_load_mode takes the settings of a mode from the table g_encoder_modes.
// @flags /O1 /Oi
// @symbol _do_nothing 0x3361a4
#include "wmav_functions.h"

void *memcpy(void *, const void *, unsigned int);
#pragma intrinsic(memcpy)

void srand(unsigned int);    // src/libcmt/random_numbers.cpp
void do_nothing(void);    // an empty function; the linker folded all of them into one
void search_note_last_pitch(s_wmav_search *to, const s_wmav_search *from);
void search_load_mode(s_wmav_search *search, short mode);

// Keeps the pitch at the end of a frame for the next one: 0 if it has none, else that of the last part or of the frame.
#define TAKE_LAST_PITCH \
	if (from->pitch_coding == k_pitch_none) \
		to->last_pitch = 0.0f; \
	else if (from->pitch_coding == k_pitch_part) \
		to->last_pitch = from->part_pitches_from_1[from->parts]; \
	else \
		to->last_pitch = from->pitch;

extern const s_wmav_speech_mode g_encoder_modes[];

// Clears the excitation and filter histories, spaces the initial line spectral frequencies evenly and resets the random seed.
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

// Copies a search up to the end of its old excitation; what is after it is made for each mode. Returns k_wmav_fail if
// one of the two is null.
// @retail 0x340efa
HRESULT search_copy(const s_wmav_search *from, s_wmav_search *to)
{
	if (from == 0 || to == 0)
		return k_wmav_fail;
	if (to != from)
		memcpy(to, from, from->history_samples * sizeof(float) + offsetof(s_wmav_search, excitation));
	return k_wmav_ok;
}

// Two steps of search_hand_on and search_save_memory. The excitation and where its next pulse may be:
#define HAND_ON_EXCITATION \
	to->seed = from->seed; \
	float_copy(from->excitation, to->excitation, (word)from->history_samples); \
	float_copy(from->weighting_histories, to->weighting_histories, 3 * k_most_order); \
	to->next_epoch = from->next_epoch;
// The shift of the residual, and the end of the input:
#define HAND_ON_SHIFT \
	to->shift_start = from->shift_start; \
	to->shift = from->shift; \
	to->shift_direction = from->shift_direction; \
	float_copy(from->residual_overrun, to->residual_overrun, sizeof(to->residual_overrun) / sizeof(float)); \
	float_copy(from->input_history, to->input_history, from->order);

// Carries the winning mode's pitch, excitation, residual and filter histories into the next frame of the superframe.
// @retail 0x340f34
void search_hand_on(const s_wmav_search *from, s_wmav_search *to)
{
	HAND_ON_EXCITATION
	search_note_last_pitch(to, from);
	float_copy(from->residual, to->last_residual, k_most_frame_samples);
	HAND_ON_SHIFT
	float_copy(from->zeros_history, to->zeros_history, from->order);
	float_copy(from->poles_history, to->poles_history, from->order);
	float_copy(from->gain_factors, to->gain_factors, k_gain_factors);
	to->post_filter_mode = from->post_filter_mode;
}

// Saves pitch, excitation, filter histories and both sets of line spectral frequencies for the next superframe.
// @retail 0x341050
void search_save_memory(const s_wmav_search *from, s_wmav_memory *to)
{
	HAND_ON_EXCITATION
	to->last_type = from->type;
	TAKE_LAST_PITCH
	HAND_ON_SHIFT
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
	packet_clear(&search->packet);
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

// Prepares searches[index] for the mode at that place of the list: a copy of the frame's search (`from`) with the values of the mode and an
// empty packet. Returns k_wmav_fail if `from` or searches[index] is null.
// @retail 0x3418ec
HRESULT search_begin_mode(const s_wmav_mode_choice *choice, const s_wmav_search *from, s_wmav_search **searches, short index)
{
	if (search_copy(from, searches[index]))
		return k_wmav_fail;
	searches[index]->packet.read = 0;
	searches[index]->packet.bits = 0;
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
	search->unused_value = g_encoder_modes[mode].unused_value;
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
// After a frame without pitch, or if the pitch jumps by more than a tenth, the frame's own pitch is used everywhere. The line
// runs the wrong way, see decoder_interpolate_pitch, which does the same.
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

// Saves the frame class and final pitch for the next frame, using the last part for per-part coding and zero for no pitch.
// @retail 0x34547d
void search_note_last_pitch(s_wmav_search *to, const s_wmav_search *from)
{
	to->last_type = from->type;
	TAKE_LAST_PITCH
}
