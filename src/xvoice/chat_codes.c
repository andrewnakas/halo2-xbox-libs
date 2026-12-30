// Chat codec: the parameters of a frame become 17 numbers and these 64 bits, and back.
// @flags /O2
#include "chat_codec.h"

void *memcpy(void *, const void *, unsigned int);

// Turns the parameters of a frame into numbers. The parameters are then what the decoder will make of these, all but the
// gain. The encoder keeps voicing and pitch as sent, because the numbers of the next frame build on them.
// @retail 0x33c050
void frame_quantize(s_frame_codes *codes, s_encoder_state *encoder, s_frame_parameters *params)
{
	s_half_frame *half = &params->second;
	float pitch;

	codes->voicing = voicing_quantize(encoder->sent_voicing, params->first.voicing[0], half->voicing[0]);
	voicing_dequantize(codes->voicing, encoder->sent_voicing, params->first.voicing, half->voicing);
	codes->pitch = pitch_quantize(half->pitch);
	pitch = pitch_dequantize(codes->pitch);
	half->pitch = pitch;
	params->first.pitch = pitch_of_first_half(encoder->sent_pitch, pitch, encoder->sent_voicing, half->voicing[0]);
	codes->gain = frame_gain_quantize(params->gain);
	memcpy(params->exact_spectrum, params->spectrum, sizeof(params->exact_spectrum));
	spectrum_quantize(params->spectrum, codes->spectrum, k_chat_codec_order, half->voicing[0]);
	encoder->sent_voicing = half->voicing[0];
	encoder->sent_pitch = half->pitch;
}

// Turns the numbers of a frame back into parameters, with voicing and pitch of the frame before.
// @retail 0x33c100
void frame_dequantize(s_frame_codes *codes, s_decoder_state *decoder, s_frame_parameters *params)
{
	s_half_frame *half = &params->second;
	float voicing = decoder_get_last_voicing(decoder);
	float previous = decoder_get_last_pitch(decoder);
	float pitch;

	voicing_dequantize(codes->voicing, voicing, params->first.voicing, half->voicing);
	pitch = pitch_dequantize(codes->pitch);
	half->pitch = pitch;
	params->first.pitch = pitch_of_first_half(previous, pitch, voicing, half->voicing[0]);
	params->gain = frame_gain_dequantize(codes->gain);
	spectrum_dequantize(codes->spectrum, params->spectrum, k_chat_codec_order, half->voicing[0]);
}

// Writes the 17 numbers of a frame, 64 bits, to a ring of `size` bytes, and moves the position on. `check` becomes the last bit: the
// encoder gives 0, by which ring_find_frame_end knows the end of a frame.
// @retail 0x33bf70
void frame_codes_pack(s_frame_codes *codes, byte *data, word *position, byte *bit, int size, int check)
{
	s_bit_ring buffer;
	int i;

	buffer.size = size;
	buffer.write_byte = position;
	buffer.write_bit = bit;
	buffer.data = data;
	codes->spectrum[k_chat_codec_order] = 0;
	codes->check = (word)check;
	for (i = 0; i < k_frame_code_count; i++)
		code_bits_write(&buffer, (byte)((int *)codes)[i], g_frame_code_bits[i]);
}

// Reads the 17 numbers of a frame from a ring of `size` bytes and moves the position on. `check` gets the last one, a bit that
// nothing compares. For a frame that begins at a whole byte, as all of the voice engine do, ring_find_frame_end has looked at it before.
// @retail 0x33bfe0
void frame_codes_unpack(s_frame_codes *codes, byte *data, word *position, byte *bit, word size, word *check)
{
	s_bit_ring buffer;
	int i;
	byte value;

	buffer.size = size;
	buffer.read_byte = position;
	buffer.read_bit = bit;
	buffer.data = data;
	for (i = 0; i < k_frame_code_count; i++)
	{
		code_bits_read(&buffer, &value, g_frame_code_bits[i]);
		((int *)codes)[i] = value;
	}
	*check = (word)codes->check;
}
