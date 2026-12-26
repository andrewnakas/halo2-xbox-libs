// Low-rate speech codec: circular buffer of samples.
// @flags /O2 /QIf
#include "nelly_lib.h"

void *memcpy(void *, const void *, unsigned int);

struct s_circular_buffer        // 0xc bytes
{
	int size;                    // 0x0
	int position;                // 0x4   next sample to write
	float *samples;              // 0x8
};

int InitSpCBM(int size, s_circular_buffer **out)
{
	int result = 0;
	s_circular_buffer *buffer = NCISysAlloc(sizeof(s_circular_buffer), 0x24);

	*out = buffer;
	if (buffer == 0)
		result = 1;
	else
	{
		buffer->size = size;
		buffer->position = 0;
		buffer->samples = NCISysAlloc(size * sizeof(float), 0x24);
		if (buffer->samples == 0)
		{
			NCISysFree(buffer, 0x24);
			buffer = 0;
			result = 1;
		}
	}
	*out = buffer;
	return result;
}

void FreeSpCBM(s_circular_buffer **buffer)
{
	if (*buffer != 0)
	{
		NCISysFree((*buffer)->samples, 0x24);
		NCISysFree(*buffer, 0x24);
	}
}

void PutFrameSpCBM(s_circular_buffer *buffer, int offset, int count, const float *samples)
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

void GetFrameSpCBM(s_circular_buffer *buffer, int offset, int count, float *samples)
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
