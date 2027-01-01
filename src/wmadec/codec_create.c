// Makes and frees the state of the decoder, and gives each channel its part of the memory. Begin with codec_create. codec_allocate, which
// takes most of the memory, is in codec_setup.c, because codec_set_up must see it.
// @flags /O1 /Oi /Ob1
#include "wmadec_lib.h"

// Frees memory and forgets it. Null is allowed.
#define RELEASE(memory) \
	if ((memory) != 0) \
		decoder_free_memory(memory); \
	(memory) = 0

// Frees memory of decoder_allocate_aligned; `memory` may be null.
// @retail 0x38b167
void __stdcall decoder_free_aligned(void *memory)
{
	byte *bytes = (byte *)memory;

	if (bytes != 0)
		free(bytes - bytes[-1]);
}

// Returns 0. What the number would mean is not known; decoder_set_up would hand it to a caller that asks for it, but its only one does not.
// @retail 0x38b17f
dword decoder_return_zero(void)
{
	return 0;
}

// Does nothing. It is called when a decoder is made, set up and freed (`event` is an e_notice).
// @retail 0x38b182
void __stdcall decoder_notice(dword event, dword unused, dword unused_2)
{
}

// Allocates `size` bytes. Returns null if there is no memory.
// @retail 0x38b185
void *__stdcall decoder_allocate_memory(dword size)
{
	return malloc(size);
}

// Releases an ordinary decoder allocation, accepting null and leaving aligned blocks to decoder_free_aligned.
// @retail 0x38b192
void __stdcall decoder_free_memory(void *memory)
{
	free(memory);
}

// Allocates `size` bytes at a multiple of `alignment`, which must be a power of two up to 128. The byte in front of the result says how
// far it was moved, for decoder_free_aligned. Returns null if there is no memory.
// @retail 0x38c594
void *__stdcall decoder_allocate_aligned(dword size, dword alignment)
{
	byte *memory = (byte *)decoder_allocate_memory(size + alignment);
	byte *aligned;
	long n;

	if (memory == 0)
		return 0;
	GET_LOG(n, alignment);
	aligned = (byte *)((size_t)(memory + alignment) & (~(size_t)0 << n));
	aligned[-1] = (byte)(aligned - memory);
	return aligned;
}

// Begins the random numbers anew.
__forceinline void noise_start(s_noise *noise)
{
	noise->last = 0;
	noise->seed = 0;
}

// Allocates the state of a codec and gives most of its fields their first values, nearly all of them 0. The others, such as sample_size
// and the functions for the output, have none before codec_set_up. Returns null if there is no memory. codec_free frees it.
// @retail 0x38b19f
s_codec *codec_create(void)
{
	s_codec *codec = (s_codec *)malloc(sizeof(s_codec));

	if (codec == 0)
		return 0;
	// Start with no superframe in progress and no partly decoded value.
	memset(&codec->gain_factor, 0, sizeof(codec->gain_factor));
	codec->superframe_number = 0;
	codec->carry_bits = 0;
	codec->header_bits = 0;
	codec->header_dwords = 0;
	codec->header_bits_rest = 0;
	codec->superframe_bits = 0;
	codec->run = 0;
	codec->level = 0;
	codec->is_negative = 0;
	codec->last_index = 0;
	codec->band_end = 0;
	codec->has_noise = 0;
	codec->bits_per_sample = 0.0f;
	codec->bits_per_line = 0.0f;
	codec->level_bits = 9;
	codec->level_mask = 0x1ff;
	codec->version = 0;
	codec->status = k_codec_clear;
	codec->single_block_drop = 0;
	codec->drops_next_block = 0;
	codec->sample_rate = 0;
	codec->channel_count = 0;
	codec->block_samples = 0;
	codec->has_superframe_headers = 0;
	codec->has_block_sizes = 0;
	// With variable block sizes, the first header must describe both neighbors as well as this block.
	codec->block_index = 0;
	codec->reads_three_sizes = 1;
	codec->exponents_size = 0;
	codec->max_blocks = 1;
	codec->smallest_double = 0;
	codec->smallest_block = 0;
	codec->smallest_half = 0;
	codec->size_count = 0;
	codec->size_index = 0;
	codec->double_block = 0;
	codec->block_size = 0;
	codec->half_block = 0;
	memset(&codec->last_frame, 0, sizeof(s_blocks));
	memset(&codec->this_frame, 0, sizeof(s_blocks));
	memset(&codec->next_frame, 0, sizeof(s_blocks));
	codec->frame_bits = 0;
	codec->double_frame = 0;
	codec->frame_samples = 0;
	codec->half_frame = 0;
	// Leave the range of coded lines empty until the frame size is known.
	codec->first_line = 0;
	codec->last_line = 0;
	codec->frame_first_line = 0;
	codec->frame_last_line = 0;
	codec->has_exponents = 0;
	codec->is_sum_difference = 0;
	codec->tree_index = 0;
	codec->noise_level = k_noise_share_filters;
	codec->gain = 0x40;
	codec->unused_348 = 0.5f;
	codec->scale = 0.0f;
	codec->band_count = 0;
	codec->band_edges = 0;
	// Clear the oscillators and table pointers for the fades between blocks.
	codec->rising.sine = 0.0f;
	codec->rising.cosine = 0.0f;
	codec->rising.old_sine = 0.0f;
	codec->unused_noise_setting = 1;
	codec->rising.old_cosine = 0.0f;
	codec->windows[_window_2048] = 0;
	codec->windows[_window_1024] = 0;
	codec->rising.step = 0.0f;
	codec->windows[_window_512] = 0;
	codec->windows[_window_256] = 0;
	codec->windows[_window_128] = 0;
	codec->falling.sine = 0.0f;
	codec->windows[_window_64] = 0;
	codec->rising_window = 0;
	codec->falling_window = 0;
	codec->falling.cosine = 0.0f;
	codec->previous_size = 0;
	codec->size = 0;
	codec->next_size = 0;
	codec->falling.old_sine = 0.0f;
	codec->rise_begin = 0;
	codec->rise_end = 0;
	codec->fall_begin = 0;
	codec->falling.old_cosine = 0.0f;
	codec->fall_end = 0;
	// Leave the shared buffers empty until codec_allocate knows the channel and band counts.
	codec->unused_allocation = 0;
	codec->channels = 0;
	codec->falling.step = 0.0f;
	codec->spectra = 0;
	codec->all_exponents = 0;
	codec->band_counts = 0;
	codec->noise_frequency = 0.0f;
	codec->all_band_edges = 0;
	codec->overlap_memory = 0;
	codec->samples_to_drop = 0;
	codec->noise_band = 0;
	codec->noise_line = 0;
	codec->noise_bands = 0;
	codec->all_noise_flags = 0;
	codec->all_band_levels = 0;
	codec->all_band_gains = 0;
	codec->all_unused_band_values = 0;
	codec->unused_3e0 = 0;
	codec->all_weights = 0;
	codec->frame_count = 0;
	codec->unused_404 = 0;
	codec->dequantize = channel_make_spectrum;
	codec->unused_3f0 = 0;
	codec->read_pair = 0;
	noise_start(&codec->noise);
	return codec;
}

// Frees the state of a codec and all its memory. `codec` must not be null.
// @retail 0x38b43f
void __stdcall codec_free(s_codec *codec)
{
	RELEASE(codec->channels);
	RELEASE(codec->overlap_memory);
	decoder_free_aligned(codec->spectra);
	RELEASE(codec->all_weights);
	codec->unused_3e0 = 0;
	RELEASE(codec->band_counts);
	RELEASE(codec->all_band_edges);
	RELEASE(codec->all_exponents);
	RELEASE(codec->noise_bands);
	RELEASE(codec->all_noise_flags);
	RELEASE(codec->all_band_levels);
	RELEASE(codec->all_band_gains);
	RELEASE(codec->all_unused_band_values);
	RELEASE(codec->unused_allocation);
	decoder_free_memory(codec);
}

// Gives each channel its parts of the memory that codec_allocate has allocated for all channels, and its other fields their first values.
// Without noise there is no memory for noise_flags, band_levels, band_gains and unused_band_values, but in the second channel these are not
// null: only s_codec::has_noise says whether they can be used.
// @retail 0x38a2d3
void __stdcall codec_set_up_channels(s_codec *codec)
{
	s_channel *channel;
	word frame = (word)codec->frame_samples;
	short *signs = codec->overlap_memory + frame * codec->channel_count;       // after the overlap of all channels
	short i;

	for (i = 0; i < codec->channel_count; i++)
	{
		channel = &codec->channels[i];
		channel->values = 0;
		channel->exponents = codec->all_exponents + codec->band_count * i;
		channel->codes = 0;
		channel->runs = 0;
		channel->levels = 0;
		channel->value_count = codec->last_line - codec->first_line;
		channel->is_coded = 0;
		channel->has_values = 0;
		channel->spectrum = codec->spectra + codec->block_samples * i;
		channel->largest_exponent = 0;
		channel->position = codec->block_size;
		channel->output_next = channel->spectrum + codec->block_samples / 2;
		channel->overlap = codec->overlap_memory + i;
		channel->overlap_signs = signs + (frame >> 4) * i;                     // 16 signs in a word
		channel->overlap_next = channel->overlap;
		// zeros as integers, only for the compiler
		*(dword *)&channel->fade.sine = 0;
		*(dword *)&channel->fade.cosine = 0;
		*(dword *)&channel->fade.old_sine = 0;
		*(dword *)&channel->fade.old_cosine = 0;
		*(dword *)&channel->fade.step = 0;
		channel->output = channel->spectrum;
		channel->divisor = 0.0f;
		if (codec->has_exponents == 0)
		{
			channel->weights = codec->all_weights + codec->block_samples * i;
			channel->weights_2 = codec->all_weights + codec->block_samples * i;
		}
		else
		{
			channel->weights = (float *)codec->channels[i].exponents;
			channel->weights_2 = (float *)codec->channels[i].exponents;
		}
		channel->noise_flags = 0;
		channel->band_levels = 0;
		channel->band_gains = 0;
		channel->unused_band_values = 0;
		codec->channels[i].noise_flags = codec->all_noise_flags + codec->band_count * i;
		codec->channels[i].band_levels = codec->all_band_levels + codec->band_count * i;
		codec->channels[i].band_gains = codec->all_band_gains + codec->band_count * i;
		codec->channels[i].unused_band_values = codec->all_unused_band_values + codec->band_count * i;
	}
}
