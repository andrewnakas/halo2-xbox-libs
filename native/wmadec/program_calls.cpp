// The functions of the music decoder that the test calls one by one: SINGLE and RECORDS in tests/test_wmadec.py have their arguments.
#include <stdint.h>
#include "wmadec_lib.h"
// of the library, but in no header; there the time is a record of its two halves
extern "C" dword __stdcall asf_time_to_ms(uint64_t time);
#define SINGLE_FUNCTIONS \
	SINGLE(decoder_gain_factor), SINGLE(decoder_read_own_data), SINGLE(decoder_frame_samples), SINGLE(fourier_transform), \
	SINGLE(fourier_transform_sse), SINGLE(filter_from_polynomials), SINGLE(polynomial_multiply_odd), SINGLE(polynomial_multiply_even), \
	SINGLE(asf_time_to_ms), SINGLE(asf_close), SINGLE(asf_get_info), SINGLE(asf_seek), SINGLE(asf_decode_block), SINGLE(asf_take_samples), \
	SINGLE(asf_feed_decoder), SINGLE(asf_get_texts), SINGLE(asf_copy_from_header), SINGLE(asf_read_header), SINGLE(asf_read_packet_header), \
	SINGLE(asf_read_payload_header), SINGLE(decoder_close), SINGLE(decoder_reset), SINGLE(decoder_begin_superframe), SINGLE(decoder_decode_block), \
	SINGLE(decoder_take_samples), SINGLE(channel_noise_levels), SINGLE(channel_band_factor)
#include "single_calls.h"
