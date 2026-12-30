// The functions of the speech codec that several of its C sources call, by subject; what each does is above its definition. wmav_lib.h
// explains the words, and declares the functions for memory, for tables and for single numbers in a stream of bits.
//
// post_filter_block is not here: its callers give it one more argument, which it does not have, and declare it so.
#pragma once
#include "wmav_lib.h"

// what the encoder finds out about its input (speech_input_analysis.c)
void encoder_filter_input(s_wmav_encoder *encoder);
void encoder_blend_input_at_transitions(s_wmav_encoder *encoder);
void encoder_collect_filters(s_wmav_encoder *encoder, int superframe);
int encoder_analyze_parts(s_wmav_encoder *encoder);
HRESULT encoder_classify_frames(s_wmav_encoder *encoder, int superframe);

// the pitch and the class of a part (speech_pitch.c)
void pitch_track_energy_levels(s_wmav_pitch_analysis *analysis, float power);
void part_classify(s_wmav_pitch_analysis *analysis, s_wmav_part *sub);
float pitch_multiple_error(float a, float b);
void find_two_lowest(const float *values, int count, int *best, int *second);
int pitch_nearest_candidate(float pitch, s_wmav_part *part);
void pitch_analysis_free(s_wmav_pitch_analysis *analysis);
void part_analysis_init(s_wmav_part *part, s_wmav_pitch_analysis *analysis, dword samples_per_second, short min_lag, int step);
HRESULT pitch_analysis_init(s_wmav_pitch_analysis *analysis, dword samples_per_second, word samples, word parts, int mode,
	int filtered_count, dword step, short max_lag);
void part_analyze(s_wmav_pitch_analysis *analysis, const float *samples, s_wmav_part *part);
void pitch_prime_energy_levels(s_wmav_pitch_analysis *analysis, const float *samples, int parts);

// the rate control: how many bits a frame may have (speech_rate_control.c)
HRESULT rate_control_init(s_wmav_encoder *encoder);
void encoder_keep_last_superframe(s_wmav_encoder *encoder, int count);
HRESULT encoder_update_music_buffer_bytes(s_wmav_encoder *encoder, int superframe);
int encoder_cut_superframes(s_wmav_encoder *encoder);
HRESULT rate_control_plan_superframe(s_wmav_encoder *encoder, int superframe);

// which modes a frame is tried in, and which one wins (speech_modes.c)
HRESULT encoder_make_mode_codes(s_wmav_bits *table, const s_wmav_mode_bits *modes, dword samples_per_second);
word encoder_pick_mode(s_wmav_encoder *encoder, s_wmav_search **searches, s_wmav_mode_choice *choice);
int encoder_try_next_mode(s_wmav_encoder *encoder, word tried, s_wmav_search **searches, s_wmav_mode_choice *choice);
void encoder_list_modes(s_wmav_encoder *encoder, int superframe, short frame);

// the frames of a superframe (speech_encode_frames.c)
HRESULT encoder_prime_speech(s_wmav_encoder *encoder);
HRESULT encoder_encode_speech(s_wmav_encoder *encoder, int superframe);

// the state of the search for a frame's excitation (speech_search_state.c)
void search_memory_init(s_wmav_memory *memory, short order);
void search_hand_on(const s_wmav_search *from, s_wmav_search *to);
void search_save_memory(const s_wmav_search *from, s_wmav_memory *to);
void search_begin_frame(s_wmav_encoder *encoder, s_wmav_search *search, int superframe, int frame);
HRESULT search_begin_mode(const s_wmav_mode_choice *choice, const s_wmav_search *from, s_wmav_search **searches, short index);
void search_interpolate_pitch(s_wmav_search *search);

// one frame in one mode (speech_code_frame.c)
HRESULT search_code_frame(s_wmav_search *search);

// the weighting filter (speech_weighting.c)
int weighting_apply(float *out, const float *filter, const float *synthesis, const float *excitation, short count, int save, float *history,
	float weight_in, float weight_out, short order);
int weighting_undo(float *out, const float *in, const float *filter, const float *synthesis, short count, float weight_in,
	float weight_out, short order);
int weighting_impulse_response(float *out, const float *filter, const float *synthesis, short count, float weight_in, float weight_out, short order);
HRESULT search_make_residual(s_wmav_search *search);
HRESULT search_weight_target(s_wmav_search *search);

// bending the residual (speech_residual_shift.c)
void search_warp_residual(s_wmav_search *search);

// the steps of search_warp_residual (speech_residual_pieces.c)
void warp_energy_contour(const float *in, float *out, word count, const s_shift_limits *limits);
void warp_lag_contour(float *lags, float from, float to, word count, const s_shift_limits *limits);
void warp_update_shift(word type, float correlation, float *pitch, float *shift, short *direction, short *start, short min_lag, short max_lag,
	const s_shift_limits *limits);
void warp_make_target(float *out, const float *lags, const s_shift_limits *limits);
void warp_half_frame(float *out, float *shift, float correlation, const float *target, const float *residual, short part, short *start, float pitch,
	const float *energy, int bend, const s_shift_limits *limits);

// the epochs (speech_epochs.c)
void search_find_epoch(s_wmav_search *search);

// the adaptive code (speech_adaptive_code.c)
void excitation_at_lag(float *out, const float *excitation, float lag);
void adaptive_code_along_lags(float *excitation, short count, const float *lags);
void adaptive_code_decode(float *excitation, word count, float *output, float lag);
int lag_from_code(short code, const short *ranges, float *lag);
#define k_search_near_guess 1          // lag_search: only the lags around the first guess
HRESULT lag_search(const float *target, const float *excitation, const float *filter, short near_guess, word count, const float *limits, float *lag,
	short *index, float *out, word range);

// noise for silence and unvoiced speech (speech_noise_code.c)
short noise_position(word seed, word part, word count);
void noise_code_for_silence(word seed, short count, float *out, const float *target, float *gain, short part);
void noise_code_search(const float *target, const float *filter, short count, float *out, float *gain, short *index);

// pulses in windows around the epochs, for the encoder (speech_window_search.c)
HRESULT search_write_windows(s_wmav_search *search, short *starts, short *counts, short *in_second_half);
#define k_with_extra_pulse 1           // window_code_search and window_decode: a pulse outside of the windows, too
#define k_pitch_part_is_out 1          // window_code_search: the pitch part is not in the target anymore
void window_code_search(const float *plain, const float *unweighted, const float *target, const float *filter, short count, float *out,
	const short *starts, short pitch, short window, const short *counts, short part, float *gain, const float *pitch_code, float energy,
	float cross, int add_extra_pulse, short no_pitch, short *next, s_wmav_packet *packet, short epoch_in_second_half);

// the same pulses in the decoder (speech_window_decode.c)
void window_decode(short part, short has_window, short width, float *out, const short *codes, int has_extra, short start, short size, short pitch,
	short *next, short no_first_window);

// pulses on tracks: the search (speech_pulse_search.c)
HRESULT pulse_to_code(const short *positions, const short *signs, short track_size, short count, short *index);
HRESULT tracks_search(const float *target, const float *impulse, short count, float *code, float *gain, const short *const *tracks,
	const short *place_counts, short track_count, const short *pulse_counts, const short *keep_counts, s_pulses *candidates);

// and their code (speech_pulse_code.c)
// the highest code of one and of two pulses on a track of 16, 8 or 4 places: the places and a sign for one, both places and a sign for two
#define k_one_of_16 0x1f
#define k_two_of_16 0x1ff
#define k_one_of_8 0xf
#define k_two_of_8 0x7f
#define k_one_of_4 7
#define k_two_of_4 0x1f
int pulse_code_search(const float *target, const float *impulse, word pulse_count, short count, float *out, float *gain, s_wmav_packet *packet, short effort);
void pulses_decode(word pulses, word count, float *out, const short *codes);

// the gains (speech_gains.c)
void adaptive_gain(float energy, float cross, float *gain);
void gain_quantize_silence(float *gain, short *index);
void gain_quantize_unvoiced(float *gain, short *index);
void gain_quantize_pair(float energy, const float *pitch, const float *impulse, const float *target, const float *code, short count,
	float *pitch_gain, float *code_gain, short *index, float *match, float scale, float *factor);

// linear prediction (speech_prediction.c)
void autocorrelate_windowed(const float *samples, float *correlation, int lag_count, int sample_count, const float *lag_window,
	const float *window);
float levinson_durbin(const float *correlation, float *filter, float *reflection, float *previous, int order);

// filters (speech_filters.c)
void lattice_filter(const short *in, float *out, float *state, const float *poles, const float *zeros, int count, int order);
void high_pass_filter(const short *in, float *out, float *state, int count, dword samples_per_second);
void lpc_weight(float *out, const float *in, float weight, word order);
void synthesis_filter(float *to, const float *from, const float *filter, float *history, short count, short order, short load, short save);
int prediction_filter(float *to, const float *from, const float *filter, float *history, word count, word order);

// line spectral frequencies (speech_lsf.c)
void lsf_interpolate(float *out, const float *from, const float *to, float weight, word order);
void lsf_stabilize(float *lsf, dword samples_per_second, word count);
void lsf_to_lpc(const float *lsf, float *filter, int order);
int lpc_to_lsf(const float *filter, float *lsf, float *previous, int order);
HRESULT encoder_quantize_lsf(s_wmav_encoder *encoder);
HRESULT encoder_reset_last_lsf(s_wmav_encoder *encoder);

// writing them (speech_lsf_quantizer.c)
HRESULT lsf_quantize(short samples_per_second, short order, word *widths, short *indices, short frames, float **lsfs, float **out,
	float **lpcs, float **filters, float *previous);

// reading them (speech_lsf_reader.c)
HRESULT lsf_read_10(const byte *data, int *position, float *lsf);
HRESULT lsf_read_16(const byte *data, int *position, float *lsf);
HRESULT lsf_read_pair_10(const byte *data, int *position, const float *last_difference, const float *previous_difference, float *mixture,
	float *correction, short rate_index);
HRESULT lsf_read_pair_16(const byte *data, int *position, const float *last_difference, const float *previous_difference, float *mixture,
	float *correction, short rate_index);

// the decoder back in its start state but for last_lsf, for a jump in the stream (speech_decoder_setup.c)
HRESULT __stdcall speech_decoder_reset(s_wmav_decoder *decoder);

// the head of a packet, and what kind a superframe is (speech_decoder_packets.c)
void decoder_waiting_samples(s_wmav_decoder *decoder, dword *count);
void decoder_take_packet_time(s_wmav_decoder *decoder);
HRESULT decoder_read_mode_tree(s_wmav_decoder *decoder, s_wmav_format *format);
HRESULT stream_fetch_bits(s_wmav_stream *stream, dword *added);
HRESULT stream_skip_to(s_wmav_stream *stream, dword *used);
HRESULT decoder_begin_packet(s_wmav_decoder *decoder, byte *unused_data, dword unused_size, int new_packet, dword *used);
HRESULT decoder_read_superframe_kind(s_wmav_decoder *decoder, int *stop);

// a superframe of speech (speech_decode_superframe.c)
HRESULT decoder_collect_superframe(s_wmav_decoder *decoder, const byte *data, dword *position, int packet_bits, dword *samples);
HRESULT decoder_take_speech(s_wmav_decoder *decoder, dword samples, short *out, dword *bytes_written);

// a frame of speech (speech_decode_frame.c)
short decoder_mode_bits(s_wmav_decoder *decoder, short mode);
HRESULT decoder_read_lsf(s_wmav_decoder *decoder);
HRESULT decoder_decode_frame(s_wmav_decoder *decoder);

// where speech and music meet (speech_music_joints.c)
HRESULT decoder_note_music_tail(s_wmav_decoder *decoder, word end, word start);
void decoder_blend_music_into_speech(s_wmav_decoder *decoder);
void decoder_prime_speech(s_wmav_decoder *decoder);
void decoder_prime_post_filter(s_wmav_decoder *decoder);
HRESULT decoder_blend_speech_into_music(s_wmav_decoder *decoder, const short *in, short *out, word count);
HRESULT decoder_note_history(s_wmav_decoder *decoder, const short *samples, word count);

// bit streams (speech_bits.c)
word bits_for_count(dword value);
HRESULT bits_get_tree_code(const word *tree, short depth, short *out, const byte *data, int *position, int size);
HRESULT bits_get_numbers(const byte *data, int *position, int size, short *out, short low, short high, short count);
void packet_clear(s_wmav_packet *packet);
void packet_put_numbers(s_wmav_packet *packet, const short *values, short low, short high, short count);
int packet_join(const s_wmav_packet *first, const s_wmav_packet *next, s_wmav_packet *out);

// vectors (speech_vectors.c)
float float_dot_product(const float *a, const float *b, short count);
void speech_convolve(float *out, const float *a, const float *b, short count);
float float_sum(const float *values, word count);
float float_max_allow_empty(const float *values, short count, short *index);
float float_max(const float *values, short count, short *index);
void speech_muladd(const float *a, float factor, const float *b, float *out, word count);
void short_copy(const short *from, short *to, word count);
void mean_magnitude(const float *values, float *mean, word size);
float speech_dot_product(const float *a, const float *b, word count);
void float_add(const float *a, const float *b, float *out, short count);
void float_sub(const float *a, const float *b, float *out, short count);
void float_mul(const float *a, float factor, float *out, word count);
void float_clear(float *values, word count);
float float_magnitude(float value);
void convolve_sparse(float *out, const float *a, const float *b, short count);
void float_copy(const float *from, float *to, short count);
void short_fill(short *to, short value, word count);
void float_fill(float *to, float value, word count);
void samples_to_short(const float *from, short *to, int count);
void noise_next_seed(word *seed);
// What noise_next_seed does, for the decoder: sets the next seed of the noise.
static __inline void update_seed(word *seed) { *seed = (*seed + 1) % k_noise_seeds; }

// `mode` becomes the mode of the post filter that belongs to a code book, k_post_filter_...
#define POST_FILTER_MODE(mode, book) \
	switch (book) \
	{ \
	case k_code_silence: \
		mode = k_post_filter_silence; \
		break; \
	case k_code_noise: \
		mode = k_post_filter_noise; \
		break; \
	default: \
		mode = k_post_filter_pitch; \
		break; \
	}
float dot_product(const float *a, const float *b, short count);          // calls float_dot_product; src/libcmt/row_product.cpp

// Fourier transforms (speech_fourier.c)
HRESULT fourier_transform_real(float *data, word log_count);
HRESULT fourier_inverse_real(float *data, word log_count);

// the processor (speech_cpu.c)
int cpu_has_sse(void);

// functions of the C runtime under the codec's own names (speech_math.c)
double absolute(double value);
double cosine(double value);
double power(double value, double exponent);
double square_root(double value);
