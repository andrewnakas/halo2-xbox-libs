// Reads bits and codes. Begin with bits_read; bits_fetch brings new data. All functions with a result return a negative number
// for an error, and 0 or k_data_new_superframe for success: the latter comes from bits_fetch and means nothing to their
// callers.
// @flags /O1 /Oi /Ob1
#include "wmadec_lib.h"

extern const dword g_low_bits[33];            // the lowest n bits

// The bits of a superframe's head, 0 for streams without heads.
static __forceinline byte header_bits(s_codec *codec)
{
	if (codec->has_superframe_heads)
		return (byte)(codec->carry_bits + k_fixed_head_bits);
	return 0;
}

#define k_peeked_bits  23                       // what tree_read_code looks at
#define k_tree_value   0x8000                   // this entry of the tree is a value
#define k_value_behind 0x3fc                    // the value stands behind the entry, 1 to 4 places on

// The next four bytes, the highest first.
#define READ_DWORD(p) ((((((p)[0] << 8 | (p)[1]) << 8) | (p)[2]) << 8) | (p)[3])

// Moves whole bytes from `data` to `bits`, as many as fit.
#define FILL_BITS(bits) \
	while (bits->bits_left <= 24 && bits->size > 0) \
	{ \
		bits->bits <<= 8; \
		bits->bits |= *bits->data++; \
		bits->bits_left += 8; \
		bits->size--; \
	}

// Clears the reader of bits. The caller sets the function that brings the data.
// @retail 0x38ce1a
void __stdcall bits_initialize(s_bit_reader *bits, dword has_heads)
{
	bits->read = 0;
	bits->context = 0;
	bits->decoder = 0;
	bits->head = 0;
	bits->superframe = 0;
	bits->superframe_size = 0;
	bits->data = 0;
	bits->size = 0;
	bits->bits = 0;
	bits->bits_left = 0;
	bits->number = 15;                    // 0 follows
	bits->has_heads = has_heads;
	bits->is_first = 1;
}

// Forgets all bits that are not read yet. The next superframe may have any number.
// @retail 0x38ce55
void __stdcall bits_forget(s_bit_reader *bits)
{
	bits->bits = 0;
	bits->bits_left = 0;
	bits->size = 0;
	bits->is_first = 1;
}

// Asks the reader for more data, reads the head of a new superframe and fills `bits`; `left` gets the bytes that are left then.
// No more data is no error: is_at_end is set. k_decoder_superframe_lost if the number does not follow the last one; the bits then
// stand behind the head of the new superframe.
// @retail 0x38ce6e
long __stdcall bits_fetch(s_bit_reader *bits, dword *left)
{
	long result;
	long skip = 0;
	long is_new, number;
	byte n, value;

	result = bits->read(&bits->data, (dword *)&bits->size, bits->context, bits->buffer);
	if (result < 0)
		goto done;
	bits->data = bits->buffer;            // `read` has copied the data there
	is_new = result == k_data_new_superframe;
	if (bits->size == 0)
	{
		bits->decoder->is_at_end = 1;
		*left = 0;
		result = 0;
		goto done;
	}
	bits->decoder->is_at_end = 0;
	if (is_new)
	{
		bits->superframe = bits->data;
		bits->superframe_size = bits->size;
	}
	if (bits->has_heads == 0)
	{
		if (is_new)
			bits->head = (bits->head + 1) & 0x3ff;
	}
	else if (is_new)
	{
		n = header_bits(bits->decoder->codec);
		skip = n % 8;                     // the first byte behind the head begins with bits of the head
		bits->head = 0;
		bits->head = READ_DWORD(bits->data);
		bits->data += n >> 3;
		bits->size -= n >> 3;
		number = bits->number;
		bits->number = bits->head >> 28;
		if (bits->is_first == 0)
		{
			number = bits->number - number;
			if (number != 1 && number + 16 != 1)       // behind 15 comes 0
			{
				*left = 0;
				bits->data = bits->superframe + 4;
				bits->size = bits->superframe_size - 4;
				bits->bits = bits->head;
				bits->bits_left = 32 - n;     // the head has at most 32 bits
				result = k_decoder_superframe_lost;
				goto done;
			}
		}
		else
			bits->is_first = 0;
	}
	while (bits->size > 0 && bits->bits_left <= 24)
	{
		value = *bits->data++;
		bits->size--;
		bits->bits = (bits->bits << (8 - skip)) | ((byte)(value << skip) >> skip);
		bits->bits_left += 8 - skip;
		skip = 0;
	}
	*left = bits->size;
done:
	return result;
}

// Goes back to the beginning of the superframe, behind its head. That only works as long as its first piece is still in `buffer`,
// where the next one overwrites it.
// @retail 0x38cffa
void __stdcall bits_rewind(s_bit_reader *bits)
{
	byte n = header_bits(bits->decoder->codec);
	long skip = n % 8;
	byte value;

	bits->data = bits->superframe + (n >> 3);
	bits->size = bits->superframe_size - (n >> 3);
	value = *bits->data++;
	bits->size--;
	bits->bits = (byte)(value << skip) >> skip;
	bits->bits_left = 8 - skip;
}

// Gives the next `count` bits, up to 25, at the upper end of `value`, without taking them. If there are fewer, as at the end of
// the stream, zeros follow them. If there are none at all `value` gets old bits: a shift by 32 does nothing on this processor.
// @retail 0x38d059
long __stdcall bits_peek_some(s_bit_reader *bits, dword count, dword *value)
{
	long result = 0;
	dword left;

	FILL_BITS(bits)
	if (bits->bits_left <= 24 && bits->size <= 0)
	{
		result = bits_fetch(bits, &left);
		if (result < 0)
			return result;
	}
	if (bits->bits_left < count)
		count = bits->bits_left;
	*value = bits->bits >> (byte)((byte)bits->bits_left - (byte)count) << (32 - count);
	return result;
}

// The same for streams whose superframes have heads: k_decoder_no_data if there are not so many bits.
// @retail 0x38d0da
long __stdcall bits_peek(s_bit_reader *bits, dword count, dword *value)
{
	long result = 0;
	dword left;

	FILL_BITS(bits)
	if (bits->bits_left <= 24 && bits->size <= 0)
	{
		result = bits_fetch(bits, &left);
		if (result < 0)
			return result;
	}
	if (bits->bits_left < count)
		return k_decoder_no_data;
	*value = bits->bits >> (byte)((byte)bits->bits_left - (byte)count) << (32 - count);
	return result;
}

// Makes sure that `count` bits are there, without taking them: k_decoder_no_data if not, after it has asked for more once. So a
// part of a block is only begun when all of it is there.
// @retail 0x38d15e
long __stdcall bits_need(s_bit_reader *bits, dword count)
{
	long result = 0;
	dword left;

	if (count > bits->bits_left + bits->size * 8)
	{
		FILL_BITS(bits)
		result = bits_fetch(bits, &left);
		if (result < 0)
			return result;
	}
	if (count > bits->bits_left + bits->size * 8)
		return k_decoder_no_data;
	return result;
}

// Skips up to 25 bits. k_decoder_no_data if there are not so many.
// @retail 0x38d1cd
long __stdcall bits_skip(s_bit_reader *bits, dword count)
{
	long result = 0;
	dword left;

	FILL_BITS(bits)
	if (bits->bits_left <= 24 && bits->size <= 0)
	{
		result = bits_fetch(bits, &left);
		if (result < 0)
			return result;
	}
	if (count <= bits->bits_left)
		bits->bits_left -= count;
	else
		result = k_decoder_no_data;
	return result;
}

// Finishes a value whose first bits, `high`, are read already, while the last bytes of the data come up; `count` bits are
// missing. Called by bits_read only.
// @retail 0x38d23f
long __stdcall bits_read_last(s_bit_reader *bits, dword high, dword count, dword *value)
{
	long result;
	dword left;

	bits->bits = 0;
	bits->bits_left = 0;
	while (bits->size > 0)
	{
		bits->bits <<= 8;
		bits->bits |= *bits->data++;
		bits->size--;
		bits->bits_left += 8;
	}
	result = bits_fetch(bits, &left);                    // moves whole bytes to `bits` too
	if (result >= 0 && left != 0)
	{
		while (bits->bits_left < count)
		{
			bits->bits <<= 8;
			bits->bits |= *bits->data++;
			bits->size--;
			bits->bits_left += 8;
		}
	}
	high <<= count;
	high |= (bits->bits >> (bits->bits_left - count)) & g_low_bits[count];
	bits->bits_left -= count;
	*value = high;
	return result;
}

// Reads a value of up to 32 bits. k_decoder_no_data if there are not so many; nothing is taken then.
// @retail 0x38d2e5
long __stdcall bits_read(s_bit_reader *bits, dword count, dword *value)
{
	long result;
	byte *data;
	dword left, part, rest, all;

	if (bits->bits_left <= 24 && bits->size <= 0)
	{
		result = bits_fetch(bits, &left);
		if (result < 0)
			return result;
	}
	if ((dword)(bits->size << 3) < count && bits->bits_left + bits->size * 8 < count)
	{
		*value = 0;
		return k_decoder_no_data;
	}
	if (count <= bits->bits_left)
	{
		bits->bits_left -= count;
		*value = (bits->bits >> bits->bits_left) & g_low_bits[count];
		return 0;
	}
	part = g_low_bits[bits->bits_left] & bits->bits;
	rest = count - bits->bits_left;
	if (bits->size >= 4)
	{
		data = bits->data;
		all = READ_DWORD(data);
		bits->bits = all;
		bits->size -= 4;
		bits->data = data + 4;
		bits->bits_left = 32 - rest;
		*value = (all >> (32 - rest)) | (part << rest);
		result = 0;
	}
	else
		result = bits_read_last(bits, part, rest, value);
	return result;
}

// Looks up the next code. `length` gets its number of bits, which the caller has to skip, `value` its value, and `rest` (may be
// null) the bits behind it. k_decoder_no_data if there are too few bits. An entry of the tree is either the way to the next
// branch, or, with the highest bit set, a value and the length of its code; a value of 0x3fc or more says how far behind the
// entry the real one stands. The first eight steps take two bits each, the others one.
// @retail 0x392447
long __stdcall tree_read_code(const word *tree, s_bit_reader *bits, dword *length, dword *value, dword *rest)
{
	dword data, left, entry;
	const word *branch = tree;
	long result, i;

	result = bits->get_bits(bits, k_peeked_bits, &data);
	if (result < 0)
		goto done;
	left = data;
	for (i = 5; i > 0; i--)
	{
		branch += left >> 30;
		entry = *branch;
		if (entry & k_tree_value)
			goto found;
		left <<= 2;
		branch += entry;
	}
	for (i = 3; i > 0; i--)
	{
		branch += left >> 30;
		entry = *branch;
		if (entry & k_tree_value)
			goto found;
		left <<= 2;
		branch += entry;
	}
	for (i = 6; i > 0; i--)
	{
		branch += left >> 31;
		entry = *branch;
		if (entry & k_tree_value)
			goto found;
		left <<= 1;
		branch += entry;
	}
found:
	*length = (entry >> 10) & 0x1f;
	*value = entry & 0x3ff;
	if (*value >= k_value_behind)
		*value = branch[(*value & 3) + 1];
	if (rest != 0)
		*rest = data << *length;
done:
	return result;
}
