// The C versions of the assembly in the audio decoder. The records have only what these functions use of s_codec and s_channel in
// include/wmadec_lib.h, under the same names.
#ifndef IN_C_WMADEC_DECODER_H
#define IN_C_WMADEC_DECODER_H

#include <stdint.h>

typedef struct s_channel
{
	const float *output_next;            // the next sample while the output is read upward, the place behind it while it is read downward
	const uint16_t *overlap;             // the end of the block before, the lower 16 of the 17 bits of each sample; the channels alternate
	const uint16_t *overlap_signs;       // the sign of each, a bit, 16 in a word, the first one highest
	const uint16_t *overlap_next;        // the place in `overlap` for the next sample
	int position;                        // of the next sample to hand out, from 0 to twice the block's size
} s_channel;

typedef struct s_codec
{
	int half_block;                      // positions: where the block's output is read downward instead of upward,
	int rise_end;                        // ... where it does not overlap the block before any more, never in front of half_block,
	int fall_begin;                      // ... and where the overlap with the next one begins, which is not handed out
	const float *rising_window;          // the window for the next sample that overlaps
	s_channel channels[2];
} s_codec;

// transform.c
void fourier_transform_sse(float *values, int bits);

// output_fast.c
int stereo_write_samples_16(s_codec *codec, int16_t *to, int16_t *count);

#endif
