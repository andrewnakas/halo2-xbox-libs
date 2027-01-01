// The decoder: superframes, frames and blocks. The parser of the file calls the first functions, decoder_..., in this order:
// decoder_open; for each superframe decoder_begin_superframe, then decoder_decode_block and decoder_take_samples until a block is the
// last one; at the end decoder_close. To understand the decoding begin with superframe_decode_block and block_decode.
// @flags /O1 /Oi /Ob1
#include "wmadec_lib.h"

// Makes a decoder for a format; decoder_close frees it. `read` with `context` will bring the data. Rates are per second, sizes in bytes. What
// must_be_zero is for is not known. Returns 0, E_OUTOFMEMORY, k_decoder_unsupported, or E_FAIL for all other errors, also for a lack of
// memory further down. After an error `out` stays as it is. As in the original what was allocated until then is not given back, so that each
// try to open a stream whose format is not supported costs memory for good.
// @retail 0x38a0c5
long __stdcall decoder_open(s_decoder_handle **out, void *context, data_callback read, word version, word superframe_samples,
	word sample_rate, word channels, word byte_rate, word superframe_size, word options, dword must_be_zero)
{
	long result;
	s_decoder_handle *handle = (s_decoder_handle *)malloc(sizeof(s_decoder_handle));

	if (handle == 0)
		return E_OUTOFMEMORY;
	handle->decoder = decoder_allocate(0, 0);
	if (handle->decoder == 0)
		return E_OUTOFMEMORY;
	result = decoder_set_up(handle->decoder, version, superframe_samples, sample_rate, channels, byte_rate, superframe_size,
		options, must_be_zero, read, context, 0);
	if (result == k_decoder_unsupported)
		return k_decoder_unsupported;
	if (result < 0)
		return E_FAIL;
	*out = handle;
	return 0;
}

// Closes a decoder and sets `*out` to null, which it may be already. Returns 0.
// @retail 0x38a13f
long __stdcall decoder_close(s_decoder_handle **out)
{
	s_decoder_handle *handle = *out;

	if (handle != 0)
	{
		if (handle->decoder != 0)
		{
			decoder_free(handle->decoder);
			handle->decoder = 0;
		}
		free(handle);
		*out = 0;
	}
	return 0;
}

// Forgets the data that was not decoded yet, for use after a seek or an error (superframe_reset). Returns 0, or E_INVALIDARG without a
// decoder.
// @retail 0x38a16b
long __stdcall decoder_reset(s_decoder_handle *handle)
{
	if (handle == 0 || handle->decoder == 0)
		return E_INVALIDARG;
	return superframe_reset(handle->decoder);
}

// Reads the header of the next superframe (superframe_begin). Returns 0, E_INVALIDARG without a decoder, k_decoder_no_data if the data
// has run out, where the call can be repeated, or another negative number for an error.
// @retail 0x38a189
long __stdcall decoder_begin_superframe(s_decoder_handle *handle)
{
	if (handle == 0 || handle->decoder == 0)
		return E_INVALIDARG;
	return superframe_begin(handle->decoder);
}

// Decodes the next block of the superframe (superframe_decode_block); the number of samples is not told. All samples of the block before
// must have been taken. Returns k_superframe_done if it was the last one or if the superframe has no frame, another number that is not
// negative if there are more, k_decoder_no_data if the data has run out, where the call can be repeated, k_decoder_bad_data or another
// negative number for an error, and E_INVALIDARG without a decoder.
// @retail 0x38a1a7
long __stdcall decoder_decode_block(s_decoder_handle *handle)
{
	word count;

	if (handle == 0 || handle->decoder == 0)
		return E_INVALIDARG;
	return superframe_decode_block(handle->decoder, &count);
}

// Hands out samples of the block (superframe_take_samples): up to `count` for each channel, as many as fit into `size` bytes. `count`
// gets their number. Returns 0, or E_INVALIDARG without a decoder.
// @retail 0x38a1cc
long __stdcall decoder_take_samples(s_decoder_handle *handle, word *count, short *to, dword size)
{
	if (handle == 0 || handle->decoder == 0)
		return E_INVALIDARG;
	return superframe_take_samples(handle->decoder, count, to, size);
}

// Frees the codec and decoder after calling a notification hook that does nothing.
// @retail 0x38a1f6
void __stdcall decoder_free(s_decoder *decoder)
{
	decoder_notice(_notice_freed, 0, 0);
	codec_free(decoder->codec);
	decoder->codec = 0;
	decoder_free_memory(decoder);
}

// Allocates a decoder ready to start a new superframe, returning null if allocation fails.
// @retail 0x38a21a
s_decoder *__stdcall decoder_allocate(dword unused, dword unused_2)
{
	s_decoder *decoder;

	decoder_notice(_notice_made, unused, unused_2);
	decoder = (s_decoder *)decoder_allocate_memory(sizeof(s_decoder));
	if (decoder == 0)
		return 0;
	decoder->codec = 0;
	decoder->is_superframe_lost = 0;
	decoder->frames_left = 0;
	decoder->data = 0;
	decoder->data_size = 0;
	decoder->state = _superframe_begins;
	decoder->block_state = _block_header;
	decoder->header_state = _header_sizes;
	decoder->pair_state = k_pair_code;
	decoder->channel = 0;
	decoder->index = 0;
	decoder->is_at_end = 0;
	decoder->is_frame_done = 1;
	memset(&decoder->bits, 0, sizeof(decoder->bits));
	decoder->unused_168 = 0;
	decoder->unused_16c = 0;
	decoder->unused_170 = 0;
	decoder->unused_174 = 0;
	decoder->unused_178 = 0;
	decoder->unused_17c = 0;
	decoder->unused_180 = 0;
	decoder->unused_184 = 0;
	decoder->unused_188 = 0;
	decoder->unused_18c = 0;
	decoder->unused_190 = 0;
	decoder->unused_194 = 0;
	decoder->decode_block = 0;
	decoder->read_values = 0;
	return decoder;
}

// Forgets the data that was not decoded yet, for use after a seek or an error. The next superframe may have any number. Returns 0, also
// without a decoder.
// @retail 0x38a4af
long __stdcall superframe_reset(s_decoder *decoder)
{
	s_codec *codec;

	if (decoder != 0)
	{
		codec = decoder->codec;
		bits_forget(&decoder->bits);
		decoder->bits.header = 0;
		if (codec->status == 5)                          // nothing here sets it
			codec->status = k_codec_running;
		codec->superframe_number = k_no_superframe;
	}
	return 0;
}

// Reads the header of the next superframe. If its number does not follow the last one a superframe was lost: then this skips the bits that
// finish the last frame of that one and clears the overlap, and as many samples as the next block has will not be heard. The same happens
// after superframe_reset, and at the beginning of a stream, where codec_drop_first_samples decides how many are not heard. Streams without
// headers have no numbers, so there a loss is not noticed. Returns 0, k_decoder_no_data if the data has run out, where the call can be
// repeated, or if the stream has ended, another error of bits_fetch, or E_FAIL if is_at_end is still set after the number changes in a stream
// without headers. As in the original a second superframe is lost if the data runs out while this skips the bits after a loss: the header
// is used up already, so the repeated call goes on to the superframe after this one, and does not notice that one is missing, because the
// two numbers follow each other.
// @retail 0x38a4e3
long __stdcall superframe_begin(s_decoder *decoder)
{
	s_codec *codec;
	dword size;                              // for bits_fetch, which needs a place for a number that is not used; then bytes of the overlap
	dword number, header;
	long skip = 0, result;
	long channels, samples, signs_size;
	short i;

	decoder->state = _superframe_begins;
	decoder->is_superframe_lost = 0;
	decoder->frames_left = 1;
	if (decoder->codec->has_superframe_headers)
	{
		// while the last frame was read the reader may have come to the new superframe already; if not, fetch it
		while (decoder->bits.header == 0)
		{
			bits_forget(&decoder->bits);
			result = bits_fetch(&decoder->bits, &size);
			if (result < 0)
				return result;
			if (decoder->is_at_end)
				return k_decoder_no_data;
		}
		number = decoder->bits.header >> 28;      // Allow the sequence number to wrap when checking for a gap.
		if (number - decoder->codec->superframe_number != 1 && number - decoder->codec->superframe_number + 16 != 1)
			decoder->is_superframe_lost = 1;
		else
			decoder->is_superframe_lost = 0;
		decoder->codec->superframe_number = number;
		// from the top: the number (4 bits), the frames (4 bits), and how many bits finish the last frame of the superframe before
		// (carry_bits and 3 more)
		header = decoder->bits.header;
		decoder->frames_left = (word)((header >> 24) & 0xf);
		skip = (header << 8) >> (29 - decoder->codec->carry_bits);
		if (skip == 0)
			bits_rewind(&decoder->bits);
		decoder->bits.header = 0;
	}
	else
	{
		// without headers `header` is a number that bits_fetch counts up for each superframe
		if (decoder->codec->superframe_number < 0)
			decoder->codec->superframe_number = decoder->bits.header;
		if (decoder->bits.header - decoder->codec->superframe_number != 0)
			bits_rewind(&decoder->bits);
		while (decoder->bits.header == decoder->codec->superframe_number)      // Skip to a new number or the end of input.
		{
			bits_forget(&decoder->bits);
			result = bits_fetch(&decoder->bits, &size);
			if (result < 0)
				return result;
			if (decoder->is_at_end)
				return k_decoder_no_data;
		}
		decoder->codec->superframe_number = decoder->bits.header;
		if (decoder->is_at_end)
			return E_FAIL;
	}
	// a superframe is missing: passes over the end of its last frame, and nothing is left of the samples before
	if (decoder->is_superframe_lost)
	{
		codec = decoder->codec;
		channels = codec->channel_count;
		samples = channels * codec->frame_samples;
		size = samples * k_bytes_per_sample;
		signs_size = samples / 8 + channels * k_bytes_per_sample;     // as codec_allocate calculates it
		while (skip > 24)                                // bits_skip can do 25 at once
		{
			result = bits_skip(&decoder->bits, 24);
			if (result < 0)
				return result;
			skip -= 24;
		}
		result = bits_skip(&decoder->bits, skip);
		if (result < 0)
			return result;
		for (i = 0; i < codec->channel_count; i++)      // Keep samples on opposite sides of the gap from mixing.
			codec->channels[i].position = (short)codec->fall_begin;      // as if all samples had been taken
		if (codec->overlap_memory != 0)
			memset(codec->overlap_memory, 0, signs_size + size);
		codec->drops_next_block = 1;
		codec->single_block_drop = 1;
	}
	return 0;
}

// Decodes the next block and makes its samples ready; `count` gets their number for each channel. Returns k_superframe_done after the last
// block of the superframe, and also, with a count of 0, if it has no frame. Any other number that is not negative is success too (see
// bits_fetch). Returns k_decoder_no_data if the data has run out, where the next call goes on at the same place (block_read_header and
// channel_read_pair say when that fails), k_decoder_bad_data for an error in the stream or if the samples of the block before have not all
// been taken, or another error of the functions that it calls.
// @retail 0x38a6bd
long __stdcall superframe_decode_block(s_decoder *decoder, word *count)
{
	s_codec *codec = decoder->codec;
	long result = 0;
	dword bits_counted = 0;
	dword left;
	short i;

	*count = 0;
	if (decoder->is_at_end)
	{
		result = bits_fetch(&decoder->bits, &left);
		if (result < 0)
			goto done;
	}
	for (;;)
	{
		// The state says where a call begins. A case goes on into the next one; only _frame_begins goes once more through the switch.
		switch (decoder->state)
		{
		case _superframe_begins:
			decoder->codec->reads_three_sizes = 1;
			decoder->state = _frame_begins;
		case _frame_begins:
			decoder->codec->frame_count++;
			decoder->codec->block_index = 0;
			decoder->is_frame_done = 0;
			decoder->state = _block_begins;
			if (decoder->frames_left == 0)      // Stop at the frame boundary if the next block belongs to another superframe.
			{
				result = k_superframe_done;
				goto done;
			}
			break;
		case _block_begins:
			if (decoder->is_frame_done == 0)
			{
				// the end of the block before is kept for the overlap, because the new block will be decoded over it
				for (i = 0; i < codec->channel_count; i++)
				{
					s_channel *channel = &codec->channels[i];
					if (channel->position != codec->fall_begin && channel->position < codec->fall_end)
					{
						result = k_decoder_bad_data;
						goto done;
					}
					channel_save_overlap(codec, channel, 0);
					codec->channels[i].position = k_block_done;
				}
				decoder->state = _block_decodes;
				decoder->block_state = _block_header;
				decoder->header_state = _header_sizes;
				decoder->channel = 0;
				decoder->index = 0;
			}
			else
				decoder->state = _block_finished;
		case _block_decodes:      // Resume a partial block without saving the overlap twice.
			result = decoder->decode_block(decoder, &bits_counted);
			if (result < 0)
				goto done;
			if (decoder->block_state == _block_spectrum)
				decoder->state = _block_finishes;
		case _block_finishes:
			block_finish(codec, count);
			decoder->codec->block_index++;
		case _block_finished:      // At the frame boundary, pass the block sizes on to the next frame.
			if (decoder->is_frame_done != 0)
			{
				if (codec->has_superframe_headers)
				{
					memcpy(&codec->last_frame, &codec->this_frame, sizeof(s_blocks));
					memcpy(&codec->this_frame, &codec->next_frame, sizeof(s_blocks));
				}
				decoder->frames_left--;
				decoder->state = _frame_begins;
				if (decoder->frames_left <= 0)
					result = k_superframe_done;
				goto done;
			}
			decoder->state = _block_begins;
			goto done;
		}
	}
done:      // Return after one block, at the superframe boundary or on error.
	return result;
}

// Hands out up to `count` samples of the block for each channel, as many as fit into `size` bytes, with the channels alternating (see
// codec_take_samples). `count` gets their number, which is 0 while a block is only decoded in part. Returns 0.
// @retail 0x38a855
long __stdcall superframe_take_samples(s_decoder *decoder, word *count, short *to, dword size)
{
	long result = 0;

	if (decoder->state == _frame_begins || decoder->state == _block_begins)
		result = codec_take_samples(decoder->codec, count, to, size);
	else
		*count = 0;
	return result;
}

// Two steps that both ways of decoding a block have, on their variables.
//
// Turns the first `lines` lines of two channels that are half the sum and half the difference of left and right into left and right.
#define RESTORE_STEREO(lines) \
	if (codec->channel_count == 2 && codec->is_sum_difference == 1 && (codec->channels[0].is_coded || codec->channels[1].is_coded)) \
	{ \
		left = codec->channels[0].spectrum; \
		right = codec->channels[1].spectrum; \
		for (n = (lines); n > 0; n--) \
		{ \
			half_sum = *left; \
			half_difference = *right; \
			*left++ = half_sum + half_difference; \
			*right++ = half_sum - half_difference; \
		} \
		codec->channels[0].is_coded = 1; \
		codec->channels[1].is_coded = 1; \
	}

// Turns the spectrum of each coded channel into samples, and sets the window of every channel back to the beginning.
#define TRANSFORM_CHANNELS \
	if (codec->version == 1) \
		scale = codec->scale; \
	else \
		scale = 2.0f / codec->block_samples; \
	for (i = 0; i < codec->channel_count; i++) \
	{ \
		channel = &codec->channels[i]; \
		if (channel->is_coded) \
			codec->transform(codec, channel->output, scale, 0); \
		channel->fade.sine = codec->rising.sine; \
		channel->fade.cosine = codec->rising.cosine; \
		channel->fade.old_sine = codec->rising.old_sine; \
		channel->fade.old_cosine = codec->rising.old_cosine; \
		channel->fade.step = codec->rising.step; \
	}

// Decodes a block in three steps: it reads the header, reads the values, and turns them into the spectrum and this into samples. If the
// data runs out in one of the first two it returns k_decoder_no_data, and the next call goes on there. Returns a number that is not
// negative for success, else an error. For all streams but those of block_decode_directly.
// @retail 0x38a886
long __stdcall block_decode(s_decoder *decoder, dword *bits_counted)
{
	long result = 0;
	s_codec *codec = decoder->codec;
	s_channel *channel;
	float *left, *right;
	float half_sum, half_difference, scale;
	long i, n;

	// each case falls through to the next one
	switch (decoder->block_state)
	{
	case _block_header:
		result = block_read_header(decoder, bits_counted);
		if (result < 0)
			break;
		if (decoder->header_state != _header_done)
			break;
		decoder->block_state = _block_values;
		decoder->codec->value_position = 0;
		decoder->channel = 0;
		decoder->pair_state = k_pair_code;
	case _block_values:
		result = decoder->read_values(decoder, codec->channels, bits_counted);
		if (result < 0)
			break;
		decoder->block_state = _block_spectrum;
	case _block_spectrum:
		// codec_drop_first_samples wants to know whether a stream begins with nothing but zeros
		if (codec->status == k_codec_first_block)
		{
			for (i = 0; i < codec->channel_count; i++)
			{
				channel = &codec->channels[i];
				if (channel->is_coded)
					channel_look_for_values(channel->values, channel->value_count, channel, codec->status);
			}
		}
		// the values become the spectrum
		codec->gain_factor = decoder_gain_factor(codec->gain);
		for (i = 0; i < codec->channel_count; i++)
		{
			if (codec->channels[i].is_coded == 0)
				memset(codec->channels[i].output, 0, codec->block_samples * sizeof(float));
			else
			{
				result = codec->dequantize(codec, &codec->channels[i], codec->channels[i].weights);
				if (result < 0)
					goto done;
			}
		}
		RESTORE_STEREO(codec->block_samples)
		if (codec->has_noise == 0)                       // the lines from last_line on have no values
		{
			n = (codec->block_samples - codec->last_line) * sizeof(float);
			for (i = 0; i < codec->channel_count; i++)
				memset(codec->channels[i].spectrum + codec->last_line, 0, n);
		}
		TRANSFORM_CHANNELS
		break;
	}
done:
	return result;
}

// Decodes a block of a stream with exponents and without noise, in the same steps and with the same results as block_decode. But each
// value goes into the spectrum as soon as it is read, so there is no list of them.
// @retail 0x38abac
long __stdcall block_decode_directly(s_decoder *decoder, dword *bits_counted)
{
	long result = 0;
	s_codec *codec = decoder->codec;
	s_channel *channel;
	float *left, *right;
	float half_sum, half_difference, scale;
	long i, n;
	short k;

	// each case falls through to the next one
	switch (decoder->block_state)
	{
	case _block_header:
		result = block_read_header(decoder, bits_counted);
		if (result < 0)
			break;
		codec->gain_factor = decoder_gain_factor(codec->gain);
		if (decoder->header_state != _header_done)
			break;
		for (k = 0; k < codec->channel_count; k++)
			memset(codec->channels[k].spectrum, 0, codec->last_line * sizeof(float));
		decoder->block_state = _block_values;
		decoder->codec->value_position = (short)codec->first_line - 1;
		decoder->channel = 0;
		decoder->pair_state = k_pair_code;
	case _block_values:
		while (decoder->channel < codec->channel_count)
		{
			channel = &codec->channels[decoder->channel];
			if (channel->is_coded)
			{
				result = channel_read_spectrum(decoder->codec, decoder, channel, bits_counted);
				if (result < 0)
					return result;
			}
			if (codec->version == 1)                         // there the values of each channel end with a whole byte
			{
				*bits_counted += decoder->bits.bits_left & 7;
				decoder->bits.bits_left -= decoder->bits.bits_left & 7;
			}
			decoder->codec->value_position = (short)codec->first_line - 1;
			decoder->channel++;
		}
		decoder->block_state = _block_spectrum;
	case _block_spectrum:
		for (i = 0; i < codec->channel_count; i++)
		{
			channel = &codec->channels[i];
			if (channel->is_coded)
			{
				channel->has_values = 0;                         // see block_decode
				if (codec->status == k_codec_first_block)
					channel_look_for_lines(channel->spectrum, codec->block_samples, channel, codec->status);
			}
			else
			{
				memset(channel->output, 0, codec->block_samples * sizeof(float));
				channel->has_values = 0;
			}
		}
		RESTORE_STEREO(codec->last_line)
		TRANSFORM_CHANNELS
		break;
	}
	return result;
}

// The data_callback if the caller gives none: hands out the data that the decoder itself holds, once. It does not fill `copy`, but
// bits_fetch reads only that; so it could not work, and nothing here uses it. Returns k_data_new_superframe, or E_INVALIDARG if one of
// the first three parameters is null.
// @retail 0x38ae2a
long __stdcall decoder_read_own_data(byte **data, dword *size, void *context, byte *copy)
{
	s_decoder *decoder = (s_decoder *)context;

	if (decoder == 0 || data == 0 || size == 0)
	{
		if (data != 0)
			*data = 0;
		if (size != 0)
			*size = 0;
		return E_INVALIDARG;
	}
	if (decoder->data != 0)
	{
		*data = (byte *)decoder->data;
		*size = decoder->data_size;
		decoder->data = 0;
		decoder->data_size = 0;
	}
	return k_data_new_superframe;
}

// The bytes that the stream has for a number of samples of all channels: the bits, rounded to the nearest number, and these rounded up to
// bytes.
#define FRAME_BYTES(samples) ((((samples) * bit_rate + sample_rate / 2) / sample_rate + 7) / 8)

// Returns the number of samples in a frame: 512 for up to 16,000 samples a second, 1,024 or 2,048 above. If a frame of that length would
// have no byte the number is doubled until it has one. Returns 0 for a version above 2, for more than 48,000 samples a second and
// without a bit rate. `channels` is not used.
// @retail 0x38b086
long __stdcall decoder_frame_samples(long sample_rate, dword bit_rate, long channels, long version)
{
	long samples;
	dword size;

	if (bit_rate == 0 || version > 2)
		return 0;
	// the executable has a test for each usual sample rate, though some of them do the same
	if (sample_rate <= 8000)
		samples = 0x200;
	else if (sample_rate <= 11025)
		samples = 0x200;
	else if (sample_rate <= 16000)
		samples = 0x200;
	else if (sample_rate <= 22050)
		samples = 0x400;
	else if (sample_rate <= 32000)
		samples = version == 1 ? 0x400 : 0x800;
	else if (sample_rate <= 44100)
		samples = 0x800;
	else if (sample_rate <= 48000)
		samples = 0x800;
	else
		return 0;
	size = FRAME_BYTES(samples);
	if (size == 0 && samples * bit_rate == 0)
	{
		bit_rate = sample_rate;
		size = FRAME_BYTES(samples);
	}
	if (size <= 1)
	{
		while (size == 0)
		{
			samples *= 2;
			size = FRAME_BYTES(samples);
		}
	}
	return samples;
}

// Prepares a decoder for a stream: the codec with its memory, the reader of bits, the code tree of the first channel, and the choice of
// functions that decode. Leaves a decoder that is prepared already and has not finished a block as it is, and returns 0. superframe_samples
// is not used; `out`, which may be null, gets 0 only when all of this is done. Returns 0, k_decoder_unsupported for more than two channels
// or if the low 16 bits of `must_be_zero` are nonzero, or E_OUTOFMEMORY. As in the original decoder_set_up passes the result of
// decoder_frame_samples straight to codec_set_up. The caller must supply a format that gives a valid frame size.
// The frame size counts samples in one channel.
// @retail 0x38ae77
long __stdcall decoder_set_up(s_decoder *decoder, dword version, dword superframe_samples, dword sample_rate, word channels,
	dword byte_rate, dword superframe_size, word options, dword must_be_zero, data_callback read, void *context, dword *out)
{
	long result = 0;
	s_codec *codec = decoder->codec;
	long samples;
	long *frame = &samples;

	if (codec == 0)
	{
		codec = codec_create();
		if (codec != 0)
			decoder->codec = codec;
		else
		{
			result = E_OUTOFMEMORY;
			goto done;
		}
	}
	codec->read_pair = channel_read_pair;
	if (codec->status == k_codec_first_block)                  // is set up already
		goto done;
	// Find the frame length in samples before allocating space for its channels.
	*frame = decoder_frame_samples(sample_rate, byte_rate * 8, channels, version);
	result = codec_set_up(codec, version, samples, sample_rate, channels, byte_rate, superframe_size, options,
		(word)must_be_zero);
	if (result < 0)
		goto done;
	codec_set_up_channels(codec);
	// the reader of values, and that of bits with what brings its data
	if (channels == 1)
		decoder->read_values = channel_read_values;
	else
		decoder->read_values = block_read_values;
	bits_initialize(&decoder->bits, codec->has_superframe_headers);
	decoder->bits.decoder = decoder;
	if (read == 0)
	{
		read = decoder_read_own_data;
		context = decoder;
	}
	decoder->bits.read = read;
	decoder->bits.context = context;
	if (codec->has_superframe_headers)
		decoder->bits.get_bits = bits_peek;
	else
		decoder->bits.get_bits = bits_peek_some;
	// the code tree of the first channel; the second one gets its tree with each block (channel_choose_tree)
	if (codec->tree_index == k_tree_high)
		SET_CODE_TREE(&codec->channels[0], g_, high)
	else if (codec->tree_index == k_tree_low)
		SET_CODE_TREE(&codec->channels[0], g_, low)
	else if (codec->tree_index == k_tree_middle)
		SET_CODE_TREE(&codec->channels[0], g_, middle)
	else                                                       // never: codec_set_up has chosen one of the three
	{
		result = E_INVALIDARG;
		goto done;
	}
	// until a superframe says something else a frame is one block, and so are its neighbors
	codec->last_frame.count = 1;
	codec->last_frame.sizes[0] = codec->frame_samples;
	codec->last_frame.starts[0] = 0;
	codec->last_frame.unused_84 = -1;
	codec->last_frame.unused_88 = -1;
	memcpy(&codec->this_frame, &codec->last_frame, sizeof(s_blocks));
	memcpy(&codec->next_frame, &codec->last_frame, sizeof(s_blocks));
	codec->status = k_codec_first_block;
	codec->superframe_number = k_no_superframe;
	// With exponents and no noise, the decoder can write spectrum lines as it reads the values.
	if (codec->has_exponents != 0 && codec->has_noise == 0)
		decoder->decode_block = block_decode_directly;
	else
		decoder->decode_block = block_decode;
	if (out != 0)
		*out = decoder_return_zero();
	decoder_notice(_notice_set_up, 0, 0);
done:
	// An existing setup and any error skip the setup notice.
	return result;
}
