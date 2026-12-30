// Chat codec: numbers of up to 8 bits in a ring of bytes.
// @flags /O2 /QIf
#include "chat_codec.h"

// Goes on to the next byte of the ring, behind the last one to the first.
#define NEXT_BYTE \
	at++; \
	(*position)++; \
	if (*position >= size) \
	{ \
		*position = 0; \
		at = buffer->data; \
	}

// Writes a value of `count` bits, at most 8, to a ring; the lowest bit first. The value must not have other bits: they are
// not cut off. The first value in a byte sets the rest of that byte to 0.
// @retail 0x347990
void code_bits_write(s_bit_ring *buffer, int value, int count)
{
	byte *data = buffer->data;
	word *position = buffer->write_byte;
	word size = buffer->size;
	byte *bit = buffer->write_bit;
	byte *at = data + *position;

	if (*bit == 0)
		*at = (byte)value;
	else
		*at |= (byte)value << *bit;
	*bit += count;
	if (*bit > 8)
	{
		NEXT_BYTE
		*at = (byte)((short)value >> (count - *bit + 8));
		*bit -= 8;
	}
	else if (*bit == 8)
	{
		*bit = 0;
		(*position)++;
		if (*position >= size)
			*position = 0;
	}
}

// Reads `count` bits, at most 8, from a ring. With 0 bits `value` becomes 0. If the last of them is the last one of a byte, the
// next byte is looked at, too, but nothing of it is used.
// @retail 0x347a30
void code_bits_read(s_bit_ring *buffer, byte *value, int count)
{
	byte *data = buffer->data;
	int mask = (1 << count) - 1;
	word size = buffer->size;
	word *position = buffer->read_byte;
	byte *bit = buffer->read_bit;
	byte *at = data + *position;
	int total = *bit + count;

	if (total & ~7)
	{
		int left = 8 - *bit;

		*value = *at >> *bit;
		NEXT_BYTE
		*value |= ((mask >> left) & *at) << left;
		total -= 8;
	}
	else
	{
		*value = (*at >> *bit) & mask;
		if (total == 8)            // never: `total` is less than 8 here, but the original has the test
		{
			total = 0;
			(*position)++;
			if (*position >= size)
				*position = 0;
		}
	}
	*bit = total;
}
