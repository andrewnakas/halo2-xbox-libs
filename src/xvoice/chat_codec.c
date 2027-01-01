// Chat codec: where a frame is encoded and decoded, and what makes and frees a codec. Begin with chat_codec_encode and
// chat_codec_decode. The voice engine calls chat_codec_encode_16khz and chat_codec_decode here. Two more entries are in
// chat_codec_entries.cpp.
// @flags /O2
#include "chat_codec.h"

double ceil(double);    // src/libcmt/math.cpp
char *strcpy(char *, const char *);

// Frees what chat_codec_list_functions has made. The two that use it have it in their code.
static void free_functions(s_chat_codec_functions **functions)
{
	if (functions != 0)
		chat_codec_free(*functions, k_chat_memory_functions);
}

// Opens a decoder. With `want_parameters` it also gives out the parameters of each frame, see chat_codec_decode. Returns 0, or an error; what
// `*codec` is after an error depends on the step that failed, see chat_decoder_create.
// @retail 0x337590
int __stdcall chat_decoder_open(s_chat_codec **codec, dword want_parameters)
{
	return chat_decoder_create(codec, want_parameters);
}

// Frees an encoder and sets the pointer to null. Returns 0, or an error, see chat_encoder_delete.
// @retail 0x3375b0
int __stdcall chat_encoder_close(s_chat_codec **codec)
{
	return chat_encoder_delete(codec);
}

// Frees a decoder; the pointer to it stays as it is. Returns 0, or an error, see chat_decoder_delete.
// @retail 0x3375c0
int __stdcall chat_decoder_close(s_chat_codec **codec)
{
	return chat_decoder_delete(codec);
}

// Describes the codec: 8000 samples per second, frames of 160 samples, 3200 bits per second and 64 for a frame. Returns 0.
// @retail 0x3375d0
int chat_codec_get_info(s_chat_codec_info *info)
{
	info->field_0 = 4;
	strcpy(info->version, "SC.01.08.00");
	info->field_24 = k_chat_codec_field_4;
	info->field_28 = k_chat_codec_field_8;
	info->samples_per_second = k_chat_codec_rate;
	info->bits_per_sample = 16;
	info->samples_per_frame = k_chat_codec_frame;
	info->bits_per_second = 3200;
	info->bits_per_frame = k_chat_codec_frame_bits;
	info->field_40 = 64;
	info->field_44 = 64;
	info->delay_frames = (word)ceil((double)k_chat_codec_delay / k_chat_codec_frame);
	info->delay_rest = info->delay_frames * k_chat_codec_frame - k_chat_codec_delay;
	info->field_32 = 1;
	info->field_34 = 1;
	return 0;
}

// The body of the two functions that encode a frame; `halve` as in encoder_analyze_frame.
#define ENCODE_FRAME(halve) \
	s_frame_parameters params; \
	s_encoder_state *encoder; \
	int result; \
\
	CHECK_IO(io) \
	if (codec == 0 || codec->magic != k_chat_codec_magic) \
		return k_chat_codec_error_handle; \
	if (codec->type != k_chat_codec_encoder) \
		return k_chat_codec_error_not_encoder; \
	encoder = codec->state.encoder; \
	if (effect == 0) \
		encoder->uses_effect = 0; \
	else \
	{ \
		s_voice_effect local; \
\
		encoder->uses_effect = 1; \
		result = voice_effect_import(effect, &local); \
		if (result != 0) \
			return result; \
		voice_effect_copy(encoder->effect, &local); \
	} \
	{ \
		s_frame_codes codes; \
\
		encoder_analyze_frame(io->samples, codec->state.encoder, &params, halve); \
		frame_quantize(&codes, codec->state.encoder, &params); \
		frame_codes_pack(&codes, io->bits, &io->write_byte, &io->write_bit, io->size, k_frame_ends); \
	} \
	return 0;

// Encodes a frame of 160 samples to 8 bytes. `effect` changes the voice; null, or an effect of zeros only, leaves it as it is.
// Returns 0, or a k_chat_codec_error_... for a wrong argument or an effect with a wrong check sum; then no sample was read and
// nothing was written to the ring. Whether the decoder has read what is overwritten there is not checked.
// @retail 0x337670
int chat_codec_encode(s_chat_codec *codec, s_chat_codec_io *io, const s_voice_effect_block *effect)
{
	ENCODE_FRAME(0)
}

// Encodes a frame of 320 samples at 16000 per second to 8 bytes. Only every second sample is used, without a filter before,
// so what lies above 4000 Hz comes out again at a lower frequency. All else, effect and errors too, is as in chat_codec_encode.
// @retail 0x3377e0
int chat_codec_encode_16khz(s_chat_codec *codec, s_chat_codec_io *io, const s_voice_effect_block *effect)
{
	ENCODE_FRAME(1)
}

// Decodes 8 bytes to a frame of 160 samples. Their number goes to io->sample_count, but only to its lower half: the caller must
// have cleared it before. Returns 0, or a k_chat_codec_error_... for a wrong argument or if there is no whole frame.
//
// If the decoder was opened with `want_parameters`, `parameters` must have room for 25 floats, which is not checked: the gain, 12 filter
// coefficients and 12 reflection coefficients; else it is not used. As in the original the 12 filter coefficients begin with the first
// one, which is always 1, so that the last one is missing. The voice engine never asks for any of these values.
// @retail 0x337950
int chat_codec_decode(s_chat_codec *codec, s_chat_codec_io *io, float *parameters)
{
	s_frame_parameters params;
	s_frame_codes codes;
	float filter[k_chat_codec_order + 1];
	float reflections[k_chat_codec_order];
	word check;                 // nothing compares it
	word position;              // these two: where the frame ends in the ring, which is not used, then the place in decoder->packet
	byte bit;
	s_decoder_state *decoder;
	float *from;
	int result, i, needs_frame;

	// check the arguments
	if (codec == 0 || codec->magic != k_chat_codec_magic)
		return k_chat_codec_error_handle;
	if (codec->type != k_chat_codec_decoder)
		return k_chat_codec_error_not_decoder;
	decoder = codec->state.decoder;
	codec->io = io;
	// the parameters of the frame from its bits; for a lost frame there is nothing to read
	if (concealment_is_frame_good(decoder->concealment) != 0)
	{
		CHECK_IO(io)
		if (decoder_needs_frame(decoder))
		{
			result = chat_codec_seek(codec, io, 1, &position, &bit);
			if (result != 0)
				return result;
			code_bits_copy(io->bits, &io->read_byte, &io->read_bit, io->size, k_chat_codec_frame_bits, decoder->packet);
		}
		position = 0;
		bit = 0;
		frame_codes_unpack(&codes, decoder->packet, &position, &bit, k_chat_codec_frame_bytes, &check);
		frame_dequantize(&codes, decoder, &params);
	}
	else
	{
		if (io == 0)
			return k_chat_codec_error_pointer;
		if (io->samples == 0)
			return k_chat_codec_error_samples;
	}
	// a lost frame gets parameters from the ones before; then make the samples
	conceal_frame(decoder->concealment, &params);
	decoder_synthesize_frame(decoder, &params, io->samples, &io->sample_count, reflections, filter);
	needs_frame = decoder_needs_frame(decoder);
	concealment_note_frame(decoder->concealment, needs_frame);
	// the parameters for the caller
	if (decoder->gives_parameters != 0)
	{
		*parameters = params.gain;
		from = filter;
		for (i = 0; i < k_chat_codec_order; i++)
			parameters[i + 1] = *from++;
		parameters += k_chat_codec_order + 1;
		from = reflections;
		for (i = 0; i < k_chat_codec_order; i++)
			*parameters++ = *from++;
	}
	return 0;
}

// Frees an encoder and sets the pointer to null. Returns 0; k_chat_codec_error_pointer without a pointer,
// k_chat_codec_error_handle if it is no codec; for a decoder, oddly, k_chat_codec_error_not_decoder.
// @retail 0x337c20
int chat_encoder_delete(s_chat_codec **codec)
{
	s_chat_codec *block;

	if (codec == 0)
		return k_chat_codec_error_pointer;
	block = *codec;
	if (block == 0 || block->magic != k_chat_codec_magic)
		return k_chat_codec_error_handle;
	if (block->type != k_chat_codec_encoder)
		return k_chat_codec_error_not_decoder;
	block->magic = 0;
	encoder_state_free(&block->state.encoder);
	free_functions(&block->functions);
	chat_codec_free(block, k_chat_memory_codec);
	*codec = 0;
	return 0;
}

// Frees a decoder. Unlike chat_encoder_delete it leaves the pointer as it is; for an encoder it returns
// k_chat_codec_error_not_decoder. The other errors as there. A decoder without a state is not expected, see chat_decoder_create.
// @retail 0x337ca0
int chat_decoder_delete(s_chat_codec **codec)
{
	s_chat_codec *block;
	s_decoder_state *state;

	if (codec == 0)
		return k_chat_codec_error_pointer;
	block = *codec;
	if (block == 0 || block->magic != k_chat_codec_magic)
		return k_chat_codec_error_handle;
	if (block->type != k_chat_codec_decoder)
		return k_chat_codec_error_not_decoder;
	state = block->state.decoder;
	block->magic = 0;
	concealment_free(&state->concealment);
	chat_codec_free(state->packet, k_chat_memory_packet);
	decoder_state_free(&block->state.decoder);
	free_functions(&block->functions);
	chat_codec_free(block, k_chat_memory_codec);
	return 0;
}

// Makes an encoder. Returns 0; k_chat_codec_error_pointer for a null pointer; k_chat_codec_error_memory without memory, and
// also if processor_check refuses the processor: everything is freed then and *codec is null. Three allocations are not checked, see
// encoder_state_create. `mode` is only handed on, and not used.
// @retail 0x337d30
int chat_encoder_create(s_chat_codec **codec, dword mode)
{
	s_chat_codec *block;

	if (codec == 0)
		return k_chat_codec_error_pointer;
	*codec = 0;
	block = chat_codec_allocate(sizeof(s_chat_codec), k_chat_memory_codec);
	*codec = block;
	if (block == 0)
		return k_chat_codec_error_memory;
	block->type = k_chat_codec_encoder;
	block->magic = k_chat_codec_magic;
	block->field_4 = k_chat_codec_field_4;
	block->field_8 = k_chat_codec_field_8;
	if (encoder_state_create(&block->state.encoder, block->field_18, mode) != 0)
	{
		chat_encoder_delete(codec);
		return k_chat_codec_error_memory;
	}
	if (chat_codec_list_functions(&block->functions) != 0)
	{
		chat_encoder_delete(codec);
		return k_chat_codec_error_memory;
	}
	return 0;
}

// Makes a decoder. With `want_parameters` it gives out the parameters of each frame. Returns 0; k_chat_codec_error_pointer for a null
// pointer; k_chat_codec_error_memory without memory, and also if processor_check refuses the processor. As in the original what
// *codec is after such an error depends on the step: null if the first allocation failed; a decoder that was freed already if its
// state is not complete or `concealment` could not be made, so that c_chat_decoder::open, which closes it once more, reads freed
// memory; and one that must still be closed if one of the last two allocations failed. As in the original the program stops here
// if there is no memory for the state itself, because chat_decoder_delete reads through null.
// @retail 0x337dc0
int chat_decoder_create(s_chat_codec **codec, dword want_parameters)
{
	s_chat_codec *block;
	s_decoder_state *state;

	if (codec == 0)
		return k_chat_codec_error_pointer;
	block = chat_codec_allocate(sizeof(s_chat_codec), k_chat_memory_codec);
	*codec = block;
	if (block == 0)
		return k_chat_codec_error_memory;
	block->type = k_chat_codec_decoder;
	block->magic = k_chat_codec_magic;
	if (decoder_state_create(&block->state.decoder, block->field_18, want_parameters) != 0)
	{
		chat_decoder_delete(codec);
		return k_chat_codec_error_memory;
	}
	state = block->state.decoder;
	if (concealment_create(&state->concealment) != 0)
	{
		chat_decoder_delete(codec);
		return k_chat_codec_error_memory;
	}
	state->packet = chat_codec_allocate(k_chat_codec_frame_bytes + 1, k_chat_memory_packet); // code_bits_copy writes one more
	if (state->packet == 0)
		return k_chat_codec_error_memory;
	if (chat_codec_list_functions(&block->functions) != 0)
		return k_chat_codec_error_memory;
	return 0;
}

// Makes a table with the codec's entries. Nobody reads it. Returns 1 without memory, else 0.
// @retail 0x337e70
short chat_codec_list_functions(s_chat_codec_functions **functions)
{
	*functions = chat_codec_allocate(sizeof(s_chat_codec_functions), k_chat_memory_functions);
	if (*functions == 0)
		return 1;
	(*functions)->get_info = chat_codec_get_info;
	(*functions)->encode = chat_codec_encode;
	(*functions)->init_encode = chat_encoder_create;
	(*functions)->free_encode = chat_encoder_delete;
	(*functions)->decode = chat_codec_decode;
	(*functions)->init_decode = chat_decoder_create;
	(*functions)->free_decode = chat_decoder_delete;
	return 0;
}
