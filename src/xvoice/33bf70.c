// Low-rate speech codec: writing the numbers of a frame into the bit stream and reading them back.
// @flags /O2
#include "nelly_lib.h"

void BitPackCBuffer(s_bit_buffer *buffer, int value, int count);
int BitUnpackCBuffer(s_bit_buffer *buffer, byte *value, int count);

extern const short data_4185f8[17];      // how many bits each number has

void NellyPackSC3(s_nelly_codes *codes, byte *data, word *position, byte *bits, word size, word check)
{
	s_bit_buffer buffer;
	int i;

	buffer.size = size;
	buffer.write = position;
	buffer.write_bit = bits;
	buffer.data = data;
	codes->field_c[12] = 0;
	codes->check = check;
	for (i = 0; i < 17; i++)
		BitPackCBuffer(&buffer, (byte)((int *)codes)[i], data_4185f8[i]);
}

void NellyUnPackSC3(s_nelly_codes *codes, byte *data, word *position, byte *bits, word size, word *check)
{
	s_bit_buffer buffer;
	int i;
	byte value;

	buffer.size = size;
	buffer.read = position;
	buffer.read_bit = bits;
	buffer.data = data;
	for (i = 0; i < 17; i++)
	{
		BitUnpackCBuffer(&buffer, &value, data_4185f8[i]);
		((int *)codes)[i] = value;
	}
	*check = (word)codes->check;
}
