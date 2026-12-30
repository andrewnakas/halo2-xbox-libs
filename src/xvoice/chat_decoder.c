// Chat codec: makes the samples of a frame from its parameters (decoder_synthesize_frame), and finds the frames in the caller's ring
// (chat_codec_seek).
// @flags /O2
#include "chat_codec.h"

#define k_frame_continues 0x80         // the highest bit of the byte before a place where a frame may end: it does not

void *memcpy(void *, const void *, unsigned int);

// what ring_find_frame_end returns without a result
#define k_frame_not_there 0xffff
#define k_frame_lost 0xfffe

// Makes the state of a decoder. Returns 1 without memory, k_chat_codec_error_processor if processor_check fails; the caller must
// free what was made. `codec_field_18` is kept, but nothing reads it.
// @retail 0x33cde0
word decoder_state_create(s_decoder_state **out, int codec_field_18, int want_parameters)
{
	s_decoder_state *decoder = chat_codec_allocate(sizeof(s_decoder_state), k_chat_memory_decoder);

	*out = decoder;
	if (decoder == 0)
		return 1;
	decoder->codec_field_18 = codec_field_18;
	if (want_parameters)
		decoder->gives_parameters = 1;
	decoder->overlap = chat_codec_allocate(k_chat_codec_block * sizeof(float), k_chat_memory_overlap);
	if (decoder->overlap == 0)
		return 1;
	decoder->output = chat_codec_allocate(k_chat_codec_frame * sizeof(float), k_chat_memory_output);
	if (decoder->output == 0)
		return 1;
	if (harmonic_phases_create(&decoder->phases))
		return 1;
	decoder->next_time_scale = 1.0f;
	decoder->time_scale = 1.0f;
	decoder->needs_frame = 1;
	decoder->position = (float)k_chat_codec_block;
	decoder->last_block_counts[0] = 1;
	decoder->last_block_counts[1] = 1;
	decoder->seed = 1;
	decoder->last_levels = chat_codec_allocate(k_chat_codec_levels * sizeof(float), k_chat_memory_last_frame);
	if (decoder->last_levels == 0)
		return 1;
	decoder->last_phases = chat_codec_allocate(k_chat_codec_levels * sizeof(float), k_chat_memory_last_frame);
	if (decoder->last_phases == 0)
		return 1;
	decoder->last_first_pitch = k_initial_pitch;
	decoder->last_half.pitch = k_initial_pitch;
	if (processor_check())
		return k_chat_codec_error_processor;
	if (fft_create_tables())
		return 1;
	return 0;
}

// Frees the state of a decoder. Returns 0. It always counts one user of the transforms' tables out, see encoder_state_free.
// @retail 0x33cef0
word decoder_state_free(s_decoder_state **out)
{
	s_decoder_state *decoder = *out;

	if (decoder != 0)
	{
		chat_codec_free(decoder->overlap, k_chat_memory_overlap);
		chat_codec_free(decoder->output, k_chat_memory_output);
		harmonic_phases_free(&decoder->phases);
		chat_codec_free(decoder->last_levels, k_chat_memory_last_frame);
		chat_codec_free(decoder->last_phases, k_chat_memory_last_frame);
		chat_codec_free(decoder, k_chat_memory_decoder);
	}
	fft_free_tables();
	return 0;
}

// Prepares the state for a new frame of parameters, if the last one is used up. restarts_phases is set if that was requested, or
// after the last of the marked frames; nothing ever requests or marks anything, so it never is.
// @retail 0x33cf60
static void decoder_begin_frame(s_decoder_state *decoder)
{
	if (decoder->needs_frame)
	{
		decoder->time_scale = decoder->next_time_scale;
		decoder->last_restart_requested = decoder->restart_requested;
		if (decoder->restart_requested == 0 && (decoder->marked_frames == 0 || decoder->next_frame_marked != 0))
			decoder->restarts_phases = 0;
		else
			decoder->restarts_phases = 1;
		if (decoder->next_frame_marked != 0)
			decoder->marked_frames++;
		else
			decoder->marked_frames = 0;
		decoder->restart_requested = 0;
		decoder->next_frame_marked = 0;
		decoder->needs_frame = 0;
	}
}

// Saves the parameters of the completed frame for the next one. The decoder interpolates from its levels and phases.
// It also saves the pitch of the first half, but nothing reads that value.
// @retail 0x33cfb0
static void decoder_keep_frame(s_decoder_state *decoder, const s_frame_parameters *params, const float *levels, const float *phases)
{
	int i;

	if (decoder->needs_frame)
	{
		for (i = 0; i < 2; i++)
			decoder->last_block_counts[i] = decoder->block_counts[i];
		for (i = 0; i < 2; i++)
			decoder->block_counts[i] = 0;
		memcpy(decoder->last_levels, levels, k_chat_codec_levels * sizeof(float));
		memcpy(decoder->last_phases, phases, k_chat_codec_levels * sizeof(float));
		memcpy(&decoder->last_half, &params->second, sizeof(decoder->last_half));
		decoder->last_first_pitch = params->first.pitch;
	}
}

// Makes the samples for the parameters of a frame. `written` gets their number, 160, but only in its lower half: the caller must have
// cleared the upper one. `reflections` gets 12 reflection coefficients and `filter` 13 coefficients of the prediction filter, the first
// one 1.
// @retail 0x33d010
void decoder_synthesize_frame(s_decoder_state *decoder, s_frame_parameters *params, short *out, dword *written, float *reflections,
	float *filter)
{
	float levels[k_chat_codec_levels];
	float phases[k_chat_codec_levels];
	float *output;
	int count = 0;

	decoder_begin_frame(decoder);
	output_give_held(decoder->output, decoder->held, out);
	output = decoder->output;
	spectrum_to_envelope(params->spectrum, params->gain, levels, phases, reflections, filter);
	decoder_synthesize_halves(decoder, params, output, levels, phases, &count);
	output_give_new(decoder->output, &decoder->held, count, out, (short *)written);
	decoder_keep_frame(decoder, params, levels, phases);
}

// Copies `count` bits from a ring to whole bytes. Writes one byte more than count / 8: with the bits that are left, or 0.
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

// Finds the end of the next `count` frames in the caller's ring and puts it into `position`, always a whole byte: `bit` becomes 0, and
// io->read_bit and io->write_bit are not looked at. The ring's own position stays. Returns 0, or an error: k_chat_codec_error_no_frame if
// the ring does not hold as many, k_chat_codec_error_lost if no end was found, others for a wrong argument.
// @retail 0x33d150
dword chat_codec_seek(s_chat_codec *codec, s_chat_codec_io *io, word count, word *position, byte *bit)
{
	int *steps = 0;
	word found;

	CHECK_IO(io)
	if (codec != 0 && codec->magic == k_chat_codec_magic)
	{
		if (codec->setup != 0 && codec->setup->steps != 0)
			steps = codec->setup->steps;
		found = ring_find_frame_end(io->bits, io->read_byte, io->write_byte, io->size, count, steps);
		if (found == k_frame_not_there)
			return k_chat_codec_error_no_frame;
		if (found == k_frame_lost)
			return k_chat_codec_error_lost;
		*position = found;
		*bit = 0;
		return 0;
	}
	return k_chat_codec_error_handle;
}

// Returns 1 if the parameters of the last frame are used up, else 0.
// @retail 0x33d240
byte decoder_needs_frame(s_decoder_state *decoder)
{
	return (byte)decoder->needs_frame;
}

// Returns the voicing at the end of the last frame.
// @retail 0x33d250
float decoder_get_last_voicing(s_decoder_state *decoder)
{
	return decoder->last_half.voicing[0];
}

// Returns the pitch at the end of the last frame, in samples.
// @retail 0x33d260
float decoder_get_last_pitch(s_decoder_state *decoder)
{
	return decoder->last_half.pitch;
}

// Goes on by `count` frames in a ring of `size` bytes, from `read`, and returns the new position. A frame ends after a byte whose
// highest bit is 0. For each frame the function goes on by the first of `steps`, in bytes; if no frame ends there, by the next
// one from that place, and so on up to the 0 at the end of the list; without `steps` it takes g_frame_steps. Returns
// k_frame_not_there if the ring does not hold as many frames up to `write`, k_frame_lost if none of the steps came to an end of a
// frame. As in the original a `count` above 1 can lead into old frames: if the new ones stop at `write` and the end of the ring
// is no more than a frame away, the function goes on around that end; but the decoder only asks for one frame.
// @retail 0x33d270
word ring_find_frame_end(byte *data, int read, int write, int size, int count, int *steps)
{
	int write_is_ahead;             // `read` need not go around the end of the ring anymore to come to `write`
	int *step;
	int continues;                  // the frame does not end here
	int rest;

	if (read == write)
		return k_frame_not_there;
	write_is_ahead = write > read;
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
					return k_frame_not_there;
				read = *step - rest;
				write_is_ahead = 1;
			}
			else
				read += *step;
			step++;
			if (write_is_ahead && read > write)
				return k_frame_not_there;
			if (read != 0)
				continues = data[read - 1] & k_frame_continues;
			else
				continues = data[size - 1] & k_frame_continues;
			if (*step == 0 && continues)
				return k_frame_lost;
			if (write == read)
			{
				if (continues)
					return k_frame_not_there;
				break;
			}
		} while (continues);
	}
	return read;
}
