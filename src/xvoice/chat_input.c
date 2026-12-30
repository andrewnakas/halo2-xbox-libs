// Chat codec: the samples on their way into the encoder: a high pass takes the constant part out, then a ring keeps the last ones.
// @flags /O2 /QIf
#include "chat_codec.h"

void *memcpy(void *, const void *, unsigned int);

// A step of input_high_pass, for `sample`.
#define HIGH_PASS_STEP() \
	last_output = sample - last_input + last_output * factor; \
	last_input = sample; \
	*output++ = last_output;

// Takes the constant part out of the samples: each output is the change of the input plus `factor` times the last output.
// `count` is the number of samples that come out; with `halve` only every second one of twice as many is used.
// @retail 0x349310
void input_high_pass(const short *input, float *output, int count, s_high_pass *state, int halve)
{
	float factor = state->factor;
	float last_input = state->input;
	float last_output = state->output;
	float sample;

	if ((last_output > 0.0f ? last_output : -last_output) < 1e-05f)    // so that silence ends in 0, not in ever smaller numbers
		last_output = 0.0f;
	if (halve)
	{
		for (; count > 0; count--)
		{
			sample = (float)((*input << 1) >> 1);   // as in the original the shifts change nothing: they double the sample and halve it again
			input += 2;
			HIGH_PASS_STEP()
		}
	}
	else
	{
		for (; count > 0; count--)
		{
			sample = (float)*input++;
			HIGH_PASS_STEP()
		}
	}
	state->input = last_input;
	state->output = last_output;
}

// Makes the state of input_high_pass. `factor` is how much of the last output comes back: just below 1 only the lowest
// frequencies are lost. Returns 1 without memory, else 0.
// @retail 0x3495b0
short input_high_pass_create(s_high_pass **state, float factor)
{
	short result = 0;

	*state = chat_codec_allocate(sizeof(s_high_pass), k_chat_memory_shared);
	if (*state == 0)
		result = 1;
	else
	{
		(*state)->input = 0.0f;
		(*state)->output = 0.0f;
		(*state)->factor = factor;
	}
	return result;
}

// Frees the state of input_high_pass and sets the pointer to null.
// @retail 0x3495f0
void input_high_pass_free(s_high_pass **state)
{
	chat_codec_free(*state, k_chat_memory_shared);
	*state = 0;
}

// Makes a ring for `size` samples. Returns 1 without memory, and *out is null then; else 0.
// @retail 0x349610
int sample_ring_create(int size, s_sample_ring **out)
{
	int result = 0;
	s_sample_ring *buffer = chat_codec_allocate(sizeof(s_sample_ring), k_chat_memory_shared);

	*out = buffer;
	if (buffer == 0)
		result = 1;
	else
	{
		buffer->size = size;
		buffer->position = 0;
		buffer->samples = chat_codec_allocate(size * sizeof(float), k_chat_memory_shared);
		if (buffer->samples == 0)
		{
			chat_codec_free(buffer, k_chat_memory_shared);
			buffer = 0;
			result = 1;
		}
	}
	*out = buffer;
	return result;
}

// Frees a ring of samples. The pointer stays as it is.
// @retail 0x349680
void sample_ring_free(s_sample_ring **buffer)
{
	if (*buffer != 0)
	{
		chat_codec_free((*buffer)->samples, k_chat_memory_shared);
		chat_codec_free(*buffer, k_chat_memory_shared);
	}
}

// Puts `count` samples into the ring, beginning `offset` places after the one that is written next, and moves that place on
// by `count`, which may not be more than the ring has.
// @retail 0x3496b0
void sample_ring_put(s_sample_ring *buffer, int offset, int count, const float *samples)
{
	int size = buffer->size;
	int position = buffer->position;
	float *data = buffer->samples;
	int at = (offset % size + position + size) % size;
	int room = size - at;

	if (room >= count)
		memcpy(data + at, samples, count * sizeof(float));
	else
	{
		memcpy(data + at, samples, room * sizeof(float));
		memcpy(data, samples + room, (count - room) * sizeof(float));
	}
	buffer->position = (count % size + position + size) % size;
}

// Copies `count` samples whose middle lies `offset` before the newest one (for an even count: `offset` before the place that
// is written next).
// @retail 0x349750
void sample_ring_get(s_sample_ring *buffer, int offset, int count, float *samples)
{
	int size = buffer->size;
	float *data = buffer->samples;
	int at = (-(offset + ((count + 1) >> 1)) % size + buffer->position + size) % size;
	int room = size - at;

	if (room >= count)
		memcpy(samples, data + at, count * sizeof(float));
	else
	{
		memcpy(samples, data + at, room * sizeof(float));
		memcpy(samples + room, data, (count - room) * sizeof(float));
	}
}
