// Single calls to the two voice codecs. See tests/single_functions.py and tests/own_xvoice.py.
extern "C"
{
#include "chat_codec.h"
#undef MIN
#undef MAX
#include "wmav_lib.h"
#include "wmav_functions.h"
// of the library, but in no header
void lag_to_code(float lag, const float *limits, int *index);
int lag_search_range(const float *target, const float *excitation, const float *filter, int count, int low, int high, float *best_value, int *best_lag);
HRESULT speech_decoder_buffer_bits(dword samples_per_second, dword bytes_per_second, dword packet_size, word packets, word frames, word music_samples,
	int speech_only, dword *out);
void fourier_transform_complex(float *a, float *b, int log_count, int inverse);
HRESULT fourier_inverse_half_spectrum(float *data, word log_count, word inverse);
void gain_quantize(const float *levels, const float *limits, short count, float *value, short *index);
void lsf_weights(const float *lsf, const float *lpc, float *weights, word order);
float chebyshev_value(float x, const float *polynomial, int order);
float zero_crossing_rate(const float *samples, int count);
void pitch_low_pass(const float *samples, float *out, int size, int count, dword samples_per_second);
void spectrum_multiply(float *spectrum, const float *factor);
void pulse_from_code(short code, short track_size, short pulses, short *positions, short *signs);
void correlate_with_response(float *out, const float *target, const float *impulse, short count);
void convolve_start(float *to, const float *a, const float *b, short count);
void float_muladd(const float *a, float factor, const float *b, float *out, word count);
typedef int (*t_fft)(float *values, int bits);
HRESULT post_filter_block(const float *input, float *out, const float *filter, float *state, short lag, short count, short mode, word order,
	short history, short min_lag, short max_lag, word shape, int take_tilt_out, byte high_pass, t_fft forward, t_fft inverse, short *overlap_left,
	int enabled);
HRESULT speech_encoder_encode(void *handle, const void *samples_in, dword input_size, dword *used, int64 time, byte *packet, dword packet_size,
	dword *written, int *samples, int64 *packet_time, short *output, dword output_size, dword *output_written, void *reserved);
HRESULT speech_encoder_flush(void *handle, byte *packet, dword packet_size, dword *written, int *samples, int64 *packet_time, short *output,
	int output_size, dword *output_written, void *reserved);
HRESULT speech_decoder_decode(s_wmav_decoder *decoder, byte *data, dword size, dword *used, int new_packet, int64 time, dword *samples);
HRESULT speech_decoder_get_samples(s_wmav_decoder *decoder, dword *samples, short *out, dword size, dword *written, int64 *time);
HRESULT speech_decoder_begin_flush(s_wmav_decoder *decoder);
void window_search_extra_pulse(const float *target, const float *response, short count, float *code_vectors, short *index, float *gain, short pitch,
	const float *pitch_code, float energy, short part, const short *counts, short start, short window, const float *pitch_filtered,
	const float *target_filtered, float cross, short no_pitch, short *next, short *no_first_window);
void window_code_3_pulses(float *out, short *coded, const short *signs, short code, short count, const short *positions, short pitch);
void window_code_4_pulses(float *out, short *coded, const short *signs, short code, short count, const short *positions, short pitch);
void two_pulse_code(float *out, short code, short count);
void pulse_guess_signs(short *signs, const float *unweighted, const float *correlation, short count);
void epoch_quantize(short *epoch, short *index);
void window_search(const float *target, const float *unweighted, const float *target_for_signs, const float *filter, short count, float *codes, short *index,
	float *gains, short start, short window, const float *pitch_code, float energy, float cross, short pitch, short wrap_around, short no_pitch);
void two_pulse_search(const float *filter, short count, float *codes, short *index, float *gains, float energy, float cross,
	const float *with_pitch, const float *with_target, short no_pitch);
void epoch_follow(short epoch, const word *pitches, short *out, int after_voiced, short previous, word count);
void epoch_restart(const float *energies, short window, short epoch, const word *pitches, short *out, int after_voiced, short previous, word count);
void epoch_find_new(const float *energies, short first, const word *pitches, short *position, float *value, short last, short window, word count);
void epoch_find_next(const float *energies, short first, const word *pitches, short *position, float *value, short last, short window, word count);
void warp_check_pulse(short *has_pulse, const float *residual, short count, const float *energy, const s_shift_limits *limits);
void warp_interpolate(float *out, const float *in, float lag);
}
#define F(name) SINGLE(name)
#define SINGLE_FUNCTIONS \
	F(vector_dot_product), F(vector_scale), F(vector_compress), F(spectrum_compress), F(parabola_find_peak), F(log2_fast), F(exp2_fast), F(root4_fast), \
	F(table_find_nearest), F(table_get), F(pair_find_nearest), F(pair_get), F(pair_quantize), F(pair_dequantize), F(pitch_quantize), \
	F(pitch_dequantize), F(pitch_of_first_half), F(pitch_between), F(voicing_quantize), F(voicing_dequantize), F(frame_gain_quantize), \
	F(frame_gain_dequantize), F(spectrum_quantize), F(spectrum_dequantize), F(voicing_get_band), F(voicing_correct), F(voicing_of_pitch), \
	F(voicing_find), F(window_symmetric), F(window_cosine), F(window_hamming), F(window_length_for_pitch), F(peaks_pick), F(peaks_select), \
	F(peaks_add_differences), F(random_next), F(phases_randomize), F(phases_disperse), F(phases_add_excitation), F(harmonics_split), \
	F(harmonics_get_levels), F(unvoiced_get_level), F(overlap_add), F(cycle_resample), F(reflections_to_angles), F(reflections_from_angles), \
	F(filter_from_reflections), F(filter_from_correlation), F(filter_widen), F(filter_to_cepstrum), F(envelope_interpolate), F(envelope_from_peaks), \
	F(spectrum_warp), F(frequency_warp), F(envelope_to_filter), F(spectrum_to_envelope), F(envelope_sharpen), F(cepstrum_to_envelope), \
	F(spectrum_find_peaks), F(fft_forward), F(fft_centered), F(pitch_find), F(harmonics_overlap_add), F(harmonics_make_phases), F(harmonics_synthesize), \
	F(pairs_split), F(spectrum_energies), F(spectrum_energies_of_pairs), F(pitch_refine_in_time), F(pitch_refine_in_spectrum), F(pitch_search), \
	F(pitch_rate), F(pitch_rate_all), F(pitch_list_candidates), F(input_high_pass), F(output_give_held), F(voice_effect_set), F(voice_effect_copy), \
	F(voice_effect_export), F(voice_effect_import), F(ring_find_frame_end), F(absolute), F(power), F(square_root), F(bits_put), F(bits_move), \
	F(bits_get), F(bits_for_count), F(bits_get_numbers), F(excitation_at_lag), F(adaptive_code_along_lags), F(adaptive_code_decode), F(lag_from_code), \
	F(lag_to_code), F(lag_search_range), F(lag_search), F(lattice_filter), F(high_pass_filter), F(lpc_weight), F(synthesis_filter), \
	F(prediction_filter), F(post_filter_block), F(speech_find_rate), F(speech_find_post_filter), F(speech_find_mode_tree), F(speech_check_config), \
	F(speech_decoder_buffer_bits), F(speech_check_format), F(speech_encoder_encode), F(speech_encoder_flush), F(speech_decoder_decode), \
	F(speech_decoder_get_samples), F(speech_decoder_begin_flush), F(speech_decoder_reset), F(fourier_transform_complex), F(fourier_transform_real), \
	F(fourier_inverse_real), F(fourier_inverse_half_spectrum), F(adaptive_gain), F(gain_quantize), F(gain_quantize_silence), F(gain_quantize_unvoiced), \
	F(lsf_interpolate), F(lsf_stabilize), F(lsf_to_lpc), F(lsf_weights), F(lpc_to_lsf), F(chebyshev_value), F(noise_position), F(noise_next_seed), \
	F(noise_code_for_silence), F(noise_code_search), F(zero_crossing_rate), F(pitch_low_pass), F(pitch_multiple_error), F(find_two_lowest), \
	F(levinson_durbin), F(spectrum_multiply), F(pulses_decode), F(pulse_from_code), F(pulse_to_code), F(correlate_with_response), F(convolve_start), \
	F(speech_convolve), F(convolve_sparse), F(float_sum), F(float_max), F(float_max_allow_empty), F(float_dot_product), F(speech_dot_product), \
	F(float_magnitude), F(float_add), F(float_sub), F(float_mul), F(float_muladd), F(float_copy), F(float_clear), F(float_fill), F(short_copy), \
	F(short_fill), F(mean_magnitude), F(samples_to_short), F(part_classify), F(sample_ring_put), F(sample_ring_get), F(onset_find), F(creak_detect), \
	F(creak_note_frame), F(window_search_extra_pulse), F(window_code_3_pulses), F(window_code_4_pulses), F(two_pulse_code), F(pulse_guess_signs), \
	F(epoch_quantize), F(window_search), F(two_pulse_search), F(epoch_follow), F(epoch_restart), F(epoch_find_new), F(epoch_find_next), \
	F(warp_energy_contour), F(warp_lag_contour), F(warp_update_shift), F(warp_check_pulse), F(warp_interpolate), F(warp_make_target), \
	F(frame_codes_pack), F(frame_codes_unpack), F(encoder_make_mode_codes), F(lsf_read_16), F(quantize_one_spectrum)

// Pass one frame to the order-16 encoder. The caller gets the widths and indices before they go into a packet.
static HRESULT quantize_one_spectrum(float *lsf, word *widths, short *indices)
{
	float out[16], filter[16], lpc[16] = { 0 };
	float *quantized = out, *coefficients = filter, *input = lpc;

	return lsf_quantize(16000, 16, widths, indices, 1, &lsf, &quantized, &input, &coefficients, 0);
}
#include "single_calls.h"
