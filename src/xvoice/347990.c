// Low-rate speech codec: numbers of up to 8 bits in a circular bit stream.
// @flags /O2
#include "nelly_lib.h"

void BitPackCBuffer(s_bit_buffer *buffer, short value, int count)
{
	word *position = buffer->write;
	byte *at = buffer->data + *position;
	int size = buffer->size;
	byte *bit = buffer->write_bit;

	if (*bit == 0)
		*at = (byte)value;
	else
		*at |= (byte)value << *bit;
	*bit += count;
	if (*bit > 8)
	{
		at++;
		(*position)++;
		if (*position >= (word)size)
		{
			*position = 0;
			at = buffer->data;
		}
		*at = (byte)(value >> (count - *bit + 8));
		*bit -= 8;
	}
	else if (*bit == 8)
	{
		*bit = 0;
		(*position)++;
		if (*position >= (word)size)
			*position = 0;
	}
}

void BitUnpackCBuffer(s_bit_buffer *buffer, byte *value, int count)
{
	byte *data = buffer->data;
	int mask = (1 << count) - 1;
	word size = buffer->size;
	word *position = buffer->read;
	byte *bit = buffer->read_bit;
	byte *at = data + *position;
	int total = *bit + count;

	if (total & ~7)
	{
		int left = 8 - *bit;

		*value = *at >> *bit;
		at++;
		(*position)++;
		if (*position >= size)
		{
			*position = 0;
			at = buffer->data;
		}
		*value |= ((mask >> left) & *at) << left;
		*bit = total - 8;
	}
	else
	{
		*value = (*at >> *bit) & mask;
		if (total == 8)
		{
			*bit = 0;
			(*position)++;
			if (*position >= size)
				*position = 0;
		}
		else
			*bit = total;
	}
}
