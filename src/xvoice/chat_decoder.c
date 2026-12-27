// Chat codec: makes the samples of a frame from its parameters (decoder_synthesize_frame), and finds the frames in the caller's ring
// (chat_codec_seek).
// @flags /O2
#include "chat_codec.h"

void *memcpy(void *, const void *, unsigned int);

// what ring_find_frame_end returns without a result
#define FRAME_NOT_THERE 0xffff
#define FRAME_LOST 0xfffe

// Makes the state of a decoder. 1 without memory, CHAT_CODEC_ERROR_TABLES without SSE; the caller must free what was made.
// @retail 0x33cde0
word decoder_state_create(s_decoder_state **out, int mode, int want_parameters)
{
	s_decoder_state *decoder = chat_codec_allocate(sizeof(s_decoder_state), CHAT_MEMORY_DECODER);

	*out = decoder;
	if (decoder == 0)
		return 1;
	decoder->field_50 = mode;
	if (want_parameters)
		decoder->gives_parameters = 1;
	decoder->overlap = chat_codec_allocate(CHAT_CODEC_BLOCK * sizeof(float), CHAT_MEMORY_OVERLAP);
	if (decoder->overlap == 0)
		return 1;
	decoder->output = chat_codec_allocate(CHAT_CODEC_FRAME * sizeof(float), CHAT_MEMORY_OUTPUT);
	if (decoder->output == 0)
		return 1;
	if (harmonic_phases_create(&decoder->phases))
		return 1;
	decoder->next_time_scale = 1.0f;
	decoder->time_scale = 1.0f;
	decoder->needs_frame = 1;
	decoder->position = 80.0f;
	decoder->last_block_counts[0] = 1;
	decoder->last_block_counts[1] = 1;
	decoder->seed = 1;
	decoder->last_levels = chat_codec_allocate(CHAT_CODEC_LEVELS * sizeof(float), CHAT_MEMORY_LAST_FRAME);
	if (decoder->last_levels == 0)
		return 1;
	decoder->last_phases = chat_codec_allocate(CHAT_CODEC_LEVELS * sizeof(float), CHAT_MEMORY_LAST_FRAME);
	if (decoder->last_phases == 0)
		return 1;
	decoder->last_first_pitch = 100.0f;
	decoder->last_half[0] = 100.0f;
	if (processor_check())
		return CHAT_CODEC_ERROR_TABLES;
	if (fft_create_tables())
		return 1;
	return 0;
}

// Frees it. Returns 0.
// @retail 0x33cef0
word decoder_state_free(s_decoder_state **out)
{
	s_decoder_state *decoder = *out;

	if (decoder != 0)
	{
		chat_codec_free(decoder->overlap, CHAT_MEMORY_OVERLAP);
		chat_codec_free(decoder->output, CHAT_MEMORY_OUTPUT);
		harmonic_phases_free(&decoder->phases);
		chat_codec_free(decoder->last_levels, CHAT_MEMORY_LAST_FRAME);
		chat_codec_free(decoder->last_phases, CHAT_MEMORY_LAST_FRAME);
		chat_codec_free(decoder, CHAT_MEMORY_DECODER);
	}
	fft_free_tables();
	return 0;
}

// Prepares the state for a new frame of parameters.
// @retail 0x33cf60
static void decoder_begin_frame(s_decoder_state *decoder)
{
	if (decoder->needs_frame)
	{
		decoder->time_scale = decoder->next_time_scale;
		decoder->field_70 = decoder->field_6c;
		if (decoder->field_6c == 0 && (decoder->field_78 == 0 || decoder->field_74 != 0))
			decoder->restarts_phases = 0;
		else
			decoder->restarts_phases = 1;
		if (decoder->field_74 != 0)
			decoder->field_78++;
		else
			decoder->field_78 = 0;
		decoder->field_6c = 0;
		decoder->field_74 = 0;
		decoder->needs_frame = 0;
	}
}

// Keeps the parameters of a frame that is used up, for the way to the next one.
// @retail 0x33cfb0
static void decoder_keep_frame(s_decoder_state *decoder, const s_frame_parameters *params, const float *magnitude, const float *phase)
{
	int i;

	if (decoder->needs_frame)
	{
		for (i = 0; i < 2; i++)
			decoder->last_block_counts[i] = decoder->block_counts[i];
		for (i = 0; i < 2; i++)
			decoder->block_counts[i] = 0;
		memcpy(decoder->last_levels, magnitude, CHAT_CODEC_LEVELS * sizeof(float));
		memcpy(decoder->last_phases, phase, CHAT_CODEC_LEVELS * sizeof(float));
		memcpy(decoder->last_half, &params->pitch, sizeof(decoder->last_half));
		decoder->last_first_pitch = params->first_pitch;
	}
}

// Makes the samples for the parameters of a frame. `written` gets their number, 160; `reflections` gets 12 reflection coefficients and
// `filter` 13 coefficients of the prediction filter, the first one 1.
// @retail 0x33d010
void decoder_synthesize_frame(s_decoder_state *decoder, s_frame_parameters *params, short *out, dword *written, float *reflections,
	float *filter)
{
	float magnitude[65];
	float phase[65];
	float *output;
	int count = 0;

	decoder_begin_frame(decoder);
	output_give_held(decoder->output, decoder->held, out);
	output = decoder->output;
	spectrum_to_envelope(params->spectrum, params->gain, magnitude, phase, reflections, filter);
	decoder_synthesize_halves(decoder, params, output, magnitude, phase, &count);
	output_give_new(decoder->output, &decoder->held, count, out, (short *)written);
	decoder_keep_frame(decoder, params, magnitude, phase);
}

// Copies `count` bits from a ring to whole bytes.
// @retail 0x33d0e0
void code_bits_copy(byte *data, word *position, byte *bit, int size, dword count, byte *out)
{
	s_bit_ring bits;

	bits.size = size;
	bits.read_byte = position;
	bits.read_bit = bit;
	bits.data = data;
	while (count >= 8)
	{
		code_bits_read(&bits, out, 8);
		out++;
		count -= 8;
	}
	code_bits_read(&bits, out, (short)count);
}

// Finds the end of the next `count` frames in the caller's ring. A CHAT_CODEC_ERROR_... for a wrong argument,
// CHAT_CODEC_ERROR_NO_FRAME if the ring does not hold as many, CHAT_CODEC_ERROR_LOST if no end was found.
// @retail 0x33d150
dword chat_codec_seek(s_chat_codec *codec, s_chat_codec_io *io, word count, word *position, byte *bit)
{
	int *steps = 0;
	word found;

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
	if (codec != 0 && codec->magic == CHAT_CODEC_MAGIC)
	{
		if (codec->setup != 0 && codec->setup->steps != 0)
			steps = codec->setup->steps;
		found = ring_find_frame_end(io->bits, io->read_byte, io->write_byte, io->size, count, steps);
		if (found == FRAME_NOT_THERE)
			return CHAT_CODEC_ERROR_NO_FRAME;
		if (found == FRAME_LOST)
			return CHAT_CODEC_ERROR_LOST;
		*position = found;
		*bit = 0;
		return 0;
	}
	return CHAT_CODEC_ERROR_HANDLE;
}

// Whether the parameters of the last frame are used up.
// @retail 0x33d240
byte decoder_needs_frame(s_decoder_state *decoder)
{
	return (byte)decoder->needs_frame;
}

// The voicing at the end of the last frame.
// @retail 0x33d250
float decoder_get_last_voicing(s_decoder_state *decoder)
{
	return decoder->last_half[1];
}

// The pitch at the end of the last frame.
// @retail 0x33d260
float decoder_get_last_pitch(s_decoder_state *decoder)
{
	return decoder->last_half[0];
}

// Goes on by `count` frames in a ring and returns the new position. A frame ends where the highest bit of a byte is 0; `steps`
// are the distances to try, 0 at the end. FRAME_NOT_THERE if the ring does not hold as many, FRAME_LOST if no distance fits.
// @retail 0x33d270
word ring_find_frame_end(byte *data, int read, int write, int size, int count, int *steps)
{
	int passed;
	int *step;
	int last;
	int rest;

	if (read == write)
		return FRAME_NOT_THERE;
	passed = write > read;
	if (steps == 0)
		steps = g_frame_steps;
	while (count > 0)
	{
		count--;
		step = steps;
		do
		{
			rest = size - read;
			if (rest <= *step)
			{
				if (write > read)
					return FRAME_NOT_THERE;
				read = *step - rest;
				passed = 1;
			}
			else
				read += *step;
			step++;
			if (passed && read > write)
				return FRAME_NOT_THERE;
			if (read != 0)
				last = data[read - 1] & 0x80;
			else
				last = data[size - 1] & 0x80;
			if (*step == 0 && last)
				return FRAME_LOST;
			if (write == read)
			{
				if (last)
					return FRAME_NOT_THERE;
				break;
			}
		} while (last);
	}
	return read;
}
