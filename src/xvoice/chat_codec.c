// Chat codec: where a frame is encoded and decoded, and what makes and frees a codec. The calls from outside come through the entries in
// chat_codec_entries.cpp and at the beginning of this file.
// @flags /O2
#include "chat_codec.h"

double ceil(double);
char *strcpy(char *, const char *);

// Frees what chat_codec_list_functions has made. The two that use it have it in their code.
static void free_functions(s_chat_codec_functions **functions)
{
	if (functions != 0)
		chat_codec_free(*functions, CHAT_MEMORY_FUNCTIONS);
}

// Opens a decoder, see chat_decoder_create. With `mode` it also gives out the parameters of each frame, see chat_codec_decode.
// @retail 0x337590
int __stdcall chat_decoder_open(s_chat_codec **codec, dword mode)
{
	return chat_decoder_create(codec, mode);
}

// Closes an encoder, see chat_encoder_delete.
// @retail 0x3375b0
int __stdcall chat_encoder_close(s_chat_codec **codec)
{
	return chat_encoder_delete(codec);
}

// Closes a decoder, see chat_decoder_delete.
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
	info->field_24 = 0x3000003;
	info->field_28 = 0x3010003;
	info->samples_per_second = 8000;
	info->bits_per_sample = 16;
	info->samples_per_frame = CHAT_CODEC_FRAME;
	info->bits_per_second = 3200;
	info->bits_per_frame = CHAT_CODEC_FRAME_BITS;
	info->field_40 = 64;
	info->field_44 = 64;
	info->delay_frames = (word)ceil((double)CHAT_CODEC_DELAY / CHAT_CODEC_FRAME);
	info->delay_rest = info->delay_frames * CHAT_CODEC_FRAME - CHAT_CODEC_DELAY;
	info->field_32 = 1;
	info->field_34 = 1;
	return 0;
}

// Encodes a frame of 160 samples to 8 bytes. `effect` changes the voice; null leaves it as it is. A CHAT_CODEC_ERROR_... for a
// wrong argument, else 0.
// @retail 0x337670
int chat_codec_encode(s_chat_codec *codec, s_chat_codec_io *io, const s_voice_effect_block *effect)
{
	s_frame_parameters params;
	s_encoder_state *encoder;
	int result;

	if (io == 0)
		return CHAT_CODEC_ERROR_POINTER;
	if (io->bits == 0)
		return CHAT_CODEC_ERROR_BITS;
	if (io->samples == 0)
		return CHAT_CODEC_ERROR_SAMPLES;
	if (io->read_byte >= io->size)
		return CHAT_CODEC_ERROR_READ_BYTE;
	if (io->write_byte >= io->size)
		return CHAT_CODEC_ERROR_WRITE_BYTE;
	if (io->read_bit > 7)
		return CHAT_CODEC_ERROR_READ_BIT;
	if (io->write_bit > 7)
		return CHAT_CODEC_ERROR_WRITE_BIT;
	if (codec == 0 || codec->magic != CHAT_CODEC_MAGIC)
		return CHAT_CODEC_ERROR_HANDLE;
	if (codec->type != CHAT_CODEC_ENCODER)
		return CHAT_CODEC_ERROR_NOT_ENCODER;
	encoder = codec->state.encoder;
	if (effect == 0)
		encoder->uses_effect = 0;
	else
	{
		s_voice_effect local;

		encoder->uses_effect = 1;
		result = voice_effect_import(effect, &local);
		if (result != 0)
			return result;
		voice_effect_copy(encoder->effect, &local);
	}
	{
		s_frame_codes codes;

		encoder_analyze_frame(io->samples, codec->state.encoder, &params, 0);
		frame_quantize(&codes, codec->state.encoder, &params);
		frame_codes_pack(&codes, io->bits, &io->write_byte, &io->write_bit, io->size, 0);
	}
	return 0;
}

// The same for a frame of 320 samples at 16000 per second. Only every second sample is used, without a filter, so what lies
// above 4000 Hz is heard as noise.
// @retail 0x3377e0
int chat_codec_encode_16khz(s_chat_codec *codec, s_chat_codec_io *io, const s_voice_effect_block *effect)
{
	s_frame_parameters params;
	s_encoder_state *encoder;
	int result;

	if (io == 0)
		return CHAT_CODEC_ERROR_POINTER;
	if (io->bits == 0)
		return CHAT_CODEC_ERROR_BITS;
	if (io->samples == 0)
		return CHAT_CODEC_ERROR_SAMPLES;
	if (io->read_byte >= io->size)
		return CHAT_CODEC_ERROR_READ_BYTE;
	if (io->write_byte >= io->size)
		return CHAT_CODEC_ERROR_WRITE_BYTE;
	if (io->read_bit > 7)
		return CHAT_CODEC_ERROR_READ_BIT;
	if (io->write_bit > 7)
		return CHAT_CODEC_ERROR_WRITE_BIT;
	if (codec == 0 || codec->magic != CHAT_CODEC_MAGIC)
		return CHAT_CODEC_ERROR_HANDLE;
	if (codec->type != CHAT_CODEC_ENCODER)
		return CHAT_CODEC_ERROR_NOT_ENCODER;
	encoder = codec->state.encoder;
	if (effect == 0)
		encoder->uses_effect = 0;
	else
	{
		s_voice_effect local;

		encoder->uses_effect = 1;
		result = voice_effect_import(effect, &local);
		if (result != 0)
			return result;
		voice_effect_copy(encoder->effect, &local);
	}
	{
		s_frame_codes codes;

		encoder_analyze_frame(io->samples, codec->state.encoder, &params, 1);
		frame_quantize(&codes, codec->state.encoder, &params);
		frame_codes_pack(&codes, io->bits, &io->write_byte, &io->write_bit, io->size, 0);
	}
	return 0;
}

// Decodes 8 bytes to a frame of 160 samples. If the decoder was opened for it, `parameters` gets the gain, 12 filter
// coefficients and 12 reflection coefficients. A CHAT_CODEC_ERROR_... for a wrong argument or if there is no whole frame, else
// 0.
// @retail 0x337950
int chat_codec_decode(s_chat_codec *codec, s_chat_codec_io *io, float *parameters)
{
	s_frame_parameters params;
	s_frame_codes codes;
	float filter[CHAT_CODEC_ORDER + 1];
	float reflections[CHAT_CODEC_ORDER];
	word check;
	word position;
	byte bits;
	s_decoder_state *decoder;
	float *from;
	int result, i;

	if (codec == 0 || codec->magic != CHAT_CODEC_MAGIC)
		return CHAT_CODEC_ERROR_HANDLE;
	if (codec->type != CHAT_CODEC_DECODER)
		return CHAT_CODEC_ERROR_NOT_DECODER;
	decoder = codec->state.decoder;
	codec->io = io;
	if (concealment_is_frame_good(decoder->fade) != 0)
	{
		if (io == 0)
			return CHAT_CODEC_ERROR_POINTER;
		if (io->bits == 0)
			return CHAT_CODEC_ERROR_BITS;
		if (io->samples == 0)
			return CHAT_CODEC_ERROR_SAMPLES;
		if (io->read_byte >= io->size)
			return CHAT_CODEC_ERROR_READ_BYTE;
		if (io->write_byte >= io->size)
			return CHAT_CODEC_ERROR_WRITE_BYTE;
		if (io->read_bit > 7)
			return CHAT_CODEC_ERROR_READ_BIT;
		if (io->write_bit > 7)
			return CHAT_CODEC_ERROR_WRITE_BIT;
		if (decoder_needs_frame(decoder))
		{
			result = chat_codec_seek(codec, io, 1, &position, &bits);
			if (result != 0)
				return result;
			code_bits_copy(io->bits, &io->read_byte, &io->read_bit, io->size, CHAT_CODEC_FRAME_BITS, decoder->packet);
		}
		position = 0;
		bits = 0;
		frame_codes_unpack(&codes, decoder->packet, &position, &bits, 8, &check);
		frame_dequantize(&codes, decoder, &params);
	}
	else
	{
		if (io == 0)
			return CHAT_CODEC_ERROR_POINTER;
		if (io->samples == 0)
			return CHAT_CODEC_ERROR_SAMPLES;
	}
	conceal_frame(decoder->fade, &params);
	decoder_synthesize_frame(decoder, &params, io->samples, &io->sample_count, reflections, filter);
	i = decoder_needs_frame(decoder);
	concealment_note_frame(decoder->fade, i);
	if (decoder->gives_parameters != 0)
	{
		*parameters = params.gain;
		from = filter;
		for (i = 0; i < CHAT_CODEC_ORDER; i++)
			parameters[i + 1] = *from++;
		parameters += CHAT_CODEC_ORDER + 1;
		from = reflections;
		for (i = 0; i < CHAT_CODEC_ORDER; i++)
			*parameters++ = *from++;
	}
	return 0;
}

// Frees an encoder and sets the pointer to null. CHAT_CODEC_ERROR_HANDLE if it is none; for a decoder, oddly,
// CHAT_CODEC_ERROR_NOT_DECODER.
// @retail 0x337c20
int chat_encoder_delete(s_chat_codec **codec)
{
	s_chat_codec *block;

	if (codec == 0)
		return CHAT_CODEC_ERROR_POINTER;
	block = *codec;
	if (block == 0 || block->magic != CHAT_CODEC_MAGIC)
		return CHAT_CODEC_ERROR_HANDLE;
	if (block->type != CHAT_CODEC_ENCODER)
		return CHAT_CODEC_ERROR_NOT_DECODER;
	block->magic = 0;
	encoder_state_free(&block->state.encoder);
	free_functions(&block->functions);
	chat_codec_free(block, CHAT_MEMORY_CODEC);
	*codec = 0;
	return 0;
}

// Frees a decoder. Unlike the other one it leaves the pointer as it is. Errors as there.
// @retail 0x337ca0
int chat_decoder_delete(s_chat_codec **codec)
{
	s_chat_codec *block;
	s_decoder_state *state;

	if (codec == 0)
		return CHAT_CODEC_ERROR_POINTER;
	block = *codec;
	if (block == 0 || block->magic != CHAT_CODEC_MAGIC)
		return CHAT_CODEC_ERROR_HANDLE;
	if (block->type != CHAT_CODEC_DECODER)
		return CHAT_CODEC_ERROR_NOT_DECODER;
	state = block->state.decoder;
	block->magic = 0;
	concealment_free(&state->fade);
	chat_codec_free(state->packet, CHAT_MEMORY_PACKET);
	decoder_state_free(&block->state.decoder);
	free_functions(&block->functions);
	chat_codec_free(block, CHAT_MEMORY_CODEC);
	return 0;
}

// Makes an encoder. CHAT_CODEC_ERROR_MEMORY; nothing is left then. `mode` is only handed on.
// @retail 0x337d30
int chat_encoder_create(s_chat_codec **codec, dword mode)
{
	s_chat_codec *block;

	if (codec == 0)
		return CHAT_CODEC_ERROR_POINTER;
	*codec = 0;
	block = chat_codec_allocate(sizeof(s_chat_codec), CHAT_MEMORY_CODEC);
	*codec = block;
	if (block == 0)
		return CHAT_CODEC_ERROR_MEMORY;
	block->type = CHAT_CODEC_ENCODER;
	block->magic = CHAT_CODEC_MAGIC;
	block->field_4 = 0x3000003;
	block->field_8 = 0x3010003;
	if (encoder_state_create(&block->state.encoder, block->field_18, mode) != 0)
	{
		chat_encoder_delete(codec);
		return CHAT_CODEC_ERROR_MEMORY;
	}
	if (chat_codec_list_functions(&block->functions) != 0)
	{
		chat_encoder_delete(codec);
		return CHAT_CODEC_ERROR_MEMORY;
	}
	return 0;
}

// Makes a decoder. CHAT_CODEC_ERROR_MEMORY; as in the original the decoder is not freed if the last two allocations fail.
// @retail 0x337dc0
int chat_decoder_create(s_chat_codec **codec, dword mode)
{
	s_chat_codec *block;
	s_decoder_state *state;

	if (codec == 0)
		return CHAT_CODEC_ERROR_POINTER;
	block = chat_codec_allocate(sizeof(s_chat_codec), CHAT_MEMORY_CODEC);
	*codec = block;
	if (block == 0)
		return CHAT_CODEC_ERROR_MEMORY;
	block->type = CHAT_CODEC_DECODER;
	block->magic = CHAT_CODEC_MAGIC;
	if (decoder_state_create(&block->state.decoder, block->field_18, mode) != 0)
	{
		chat_decoder_delete(codec);
		return CHAT_CODEC_ERROR_MEMORY;
	}
	state = block->state.decoder;
	if (concealment_create(&state->fade) != 0)
	{
		chat_decoder_delete(codec);
		return CHAT_CODEC_ERROR_MEMORY;
	}
	state->packet = chat_codec_allocate(9, CHAT_MEMORY_PACKET);
	if (state->packet == 0)
		return CHAT_CODEC_ERROR_MEMORY;
	if (chat_codec_list_functions(&block->functions) != 0)
		return CHAT_CODEC_ERROR_MEMORY;
	return 0;
}

// Makes the table with the codec's entries. Nobody reads it. 1 without memory, else 0.
// @retail 0x337e70
short chat_codec_list_functions(s_chat_codec_functions **functions)
{
	*functions = chat_codec_allocate(sizeof(s_chat_codec_functions), CHAT_MEMORY_FUNCTIONS);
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
