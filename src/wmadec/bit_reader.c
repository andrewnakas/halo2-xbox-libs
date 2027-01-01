// Reads bits, and looks up codes in the code trees. Begin with bits_read; bits_fetch brings new data. A function of type long returns a
// negative number for an error, and 0 or k_data_new_superframe for success: the latter comes from bits_fetch and means nothing to the
// callers. Bits are counted from the highest one of each byte; `bits` in s_bit_reader is a store of up to 32 of them.
// @flags /O1 /Oi /Ob1
#include "wmadec_lib.h"

extern const dword g_low_bits[33];            // [n]: a mask of the lowest n bits

// Returns the number of bits in a superframe's header, 0 for streams without headers.
static __forceinline byte header_bits(s_codec *codec)
{
	if (codec->has_superframe_headers)
		return (byte)(codec->carry_bits + k_fixed_header_bits);
	return 0;
}

#define k_superframe_counter 0x3ff              // the numbers of superframes in streams without headers: after this one comes 0
#define k_peeked_bits  23                       // that tree_read_code looks at: the longest code, 22, and a bit after it for a sign
#define k_tree_value   0x8000                   // this entry of the tree is a value
#define k_value_after  0x3fc                    // from this number on the value itself is 1 to 4 places after the entry

// The four bytes at `p` as a number, the first one highest.
#define READ_DWORD(p) ((((((p)[0] << 8 | (p)[1]) << 8) | (p)[2]) << 8) | (p)[3])

// Moves whole bytes from `data` to `bits`, as many as fit; there are 25 bits then at least, or no bytes left.
#define FILL_BITS(bits) \
	while (bits->bits_left <= 24 && bits->size > 0) \
	{ \
		bits->bits <<= 8; \
		bits->bits |= *bits->data++; \
		bits->bits_left += 8; \
		bits->size--; \
	}

// The next `count` bits, which must be in `bits`, at the upper end of a dword.
#define NEXT_BITS(bits, count) (bits->bits >> (byte)((byte)bits->bits_left - (byte)count) << (32 - count))

// Fetches more data if all bytes are in `bits` already and there may be room for more. Leaves the function if that fails.
#define FETCH_IF_EMPTY \
	if (bits->bits_left <= 24 && bits->size <= 0) \
	{ \
		result = bits_fetch(bits, &left); \
		if (result < 0) \
			return result; \
	}

// Clears the reader of bits. The caller then sets `read`, `context`, `decoder` and `get_bits`.
// @retail 0x38ce1a
void __stdcall bits_initialize(s_bit_reader *bits, dword has_headers)
{
	bits->read = 0;
	bits->context = 0;
	bits->decoder = 0;
	bits->header = 0;
	bits->superframe = 0;
	bits->superframe_size = 0;
	bits->data = 0;
	bits->size = 0;
	bits->bits = 0;
	bits->bits_left = 0;
	bits->number = 15;                    // 0 follows on it
	bits->has_headers = has_headers;
	bits->is_first = 1;
}

// Forgets the data that is not read yet; the header of the superframe stays. The next superframe may have any number.
// @retail 0x38ce55
void __stdcall bits_forget(s_bit_reader *bits)
{
	bits->bits = 0;
	bits->bits_left = 0;
	bits->size = 0;
	bits->is_first = 1;
}

// Fetches the next piece of data with `read`, reads the header if a superframe begins with it, and fills `bits`. All that was in `data` is
// lost, so it must be used up. `left` gets the number of bytes that are left in `data` then. If there is no more data that is no error: the
// result is 0, but is_at_end is set and `left` is 0.
// Returns k_decoder_superframe_lost if the number of the superframe does not follow the last one. What comes next is the first bit after
// the header anyway, but `left` is 0, whatever `data` still has. Other errors are those of `read`; `left` stays as it is then.
// @retail 0x38ce6e
long __stdcall bits_fetch(s_bit_reader *bits, dword *left)
{
	long result;
	long skip = 0;
	long is_new, previous, distance;
	byte n, value;

	result = bits->read(&bits->data, (dword *)&bits->size, bits->context, bits->buffer);
	if (result < 0)
		goto done;
	bits->data = bits->buffer;            // `read` has copied the data there
	is_new = result == k_data_new_superframe;
	// there is nothing
	if (bits->size == 0)
	{
		bits->decoder->is_at_end = 1;
		*left = 0;
		result = 0;
		goto done;
	}
	bits->decoder->is_at_end = 0;
	// a superframe begins: note where, for bits_rewind
	if (is_new)
	{
		bits->superframe = bits->data;
		bits->superframe_size = bits->size;
	}
	// its header, or a count in place of it
	if (bits->has_headers == 0)
	{
		if (is_new)
			bits->header = (bits->header + 1) & k_superframe_counter;
	}
	else if (is_new)
	{
		n = header_bits(bits->decoder->codec);
		skip = n % 8;                     // if the header ends inside a byte, the first bits of that must be left out below
		bits->header = 0;
		bits->header = READ_DWORD(bits->data);
		bits->data += n >> 3;
		bits->size -= n >> 3;
		previous = bits->number;
		bits->number = bits->header >> 28;
		if (bits->is_first == 0)      // A gap in the sequence leaves the first data bits ready for recovery.
		{
			distance = bits->number - previous;
			if (distance != 1 && distance + 16 != 1)   // 0 follows on 15
			{
				*left = 0;
				bits->data = bits->superframe + 4;
				bits->size = bits->superframe_size - 4;
				bits->bits = bits->header;
				bits->bits_left = 32 - n;     // the header has at most 32 bits
				result = k_decoder_superframe_lost;
				goto done;
			}
		}
		else
			bits->is_first = 0;
	}
	// fill `bits`
	while (bits->size > 0 && bits->bits_left <= 24)      // Take whole bytes after any partial byte left by the header.
	{
		value = *bits->data++;
		bits->size--;
		bits->bits = (bits->bits << (8 - skip)) | ((byte)(value << skip) >> skip);
		bits->bits_left += 8 - skip;
		skip = 0;
	}
	*left = bits->size;
done:      // Read errors, empty input and a sequence gap skip the usual count of bytes left.
	return result;
}

// Goes back to the beginning of the superframe, after its header. That works only as long as its first piece is still in `buffer`; the
// next piece overwrites it.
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

// Puts the next `count` bits, up to 25, at the upper end of `value` without taking them. If there are fewer, as at the end of the stream,
// zeros take the place of the others. If there are none at all `value` gets old bits, because a shift by 32 does nothing on this
// processor. Returns an error only if bits_fetch does. For streams without superframe headers.
// @retail 0x38d059
long __stdcall bits_peek_some(s_bit_reader *bits, dword count, dword *value)
{
	long result = 0;
	dword left;

	FILL_BITS(bits)
	FETCH_IF_EMPTY
	if (bits->bits_left < count)
		count = bits->bits_left;
	*value = NEXT_BITS(bits, count);
	return result;
}

// Puts the next `count` bits, up to 25, at the upper end of `value` without taking them. Returns k_decoder_no_data if there are fewer, or
// an error of bits_fetch. For streams whose superframes have headers.
// @retail 0x38d0da
long __stdcall bits_peek(s_bit_reader *bits, dword count, dword *value)
{
	long result = 0;
	dword left;

	FILL_BITS(bits)
	FETCH_IF_EMPTY
	if (bits->bits_left < count)
		return k_decoder_no_data;
	*value = NEXT_BITS(bits, count);
	return result;
}

// Makes sure that `count` bits are there, without taking them; fetches more data once if they are not. Returns k_decoder_no_data if they
// are still not there, or an error of bits_fetch. This says nothing about more than `count` bits: the gain in block_read_header, for example,
// can be longer than what is asked for.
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

// Skips `count` bits, up to 25. Returns k_decoder_no_data if there are fewer, and skips none then, or an error of bits_fetch.
// @retail 0x38d1cd
long __stdcall bits_skip(s_bit_reader *bits, dword count)
{
	long result = 0;
	dword left;

	FILL_BITS(bits)
	FETCH_IF_EMPTY
	if (count <= bits->bits_left)
		bits->bits_left -= count;
	else
		result = k_decoder_no_data;
	return result;
}

// Finishes a value for bits_read, its only caller, when fewer than four bytes are left in `data`. `high` is what has been read of the value
// so far, and `count` bits are missing; bits_read has made sure that they are there. Moves all bytes to `bits` and fetches more data.
// `value` gets the value even if that fails, but as in the original its last bits are wrong after k_decoder_superframe_lost, because they
// come from the new superframe. The result is that of bits_fetch.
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
	result = bits_fetch(bits, &left);                    // adds the first new bytes to `bits` too
	if (result >= 0 && left != 0)
	{
		// never runs: at most 24 bits are missing, and bits_fetch puts at least 25 into `bits` if it leaves some in `data`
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

// Reads the next `count` bits, up to 32, as a number. Returns k_decoder_no_data if there are fewer, or an error of bits_fetch; `value` is
// 0 in the first case, and no bits are taken then.
// @retail 0x38d2e5
long __stdcall bits_read(s_bit_reader *bits, dword count, dword *value)
{
	long result;
	byte *data;
	dword left, part, rest, all;

	FETCH_IF_EMPTY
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
	// `bits` does not have enough: take what it has, and the rest out of the next four bytes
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

// One step through the tree: the next `n` bits choose one of the entries at `branch`. If it is a value the search ends, else it leads to
// the next branch.
#define FOLLOW_BRANCH(n) \
	branch += left >> (32 - (n)); \
	entry = *branch; \
	if (entry & k_tree_value) \
		goto found; \
	left <<= (n); \
	branch += entry;

// Looks up the next code without taking it. `length` gets its number of bits, which the caller has to skip, `value` its value, and `rest`,
// which may be null, the bits after it, at the upper end. Returns an error of get_bits: that is k_decoder_no_data if there are fewer than
// 23 bits in a stream with superframe headers, even if the code is shorter. Without headers zeros take the place of missing bits, but if
// there are none at all it looks up old ones (bits_peek_some).
//
// An entry of the tree either tells how far it is to the next branch, or, with its highest bit set, holds a value (10 bits) and the length
// of its code (5 bits). A value of 0x3fc or more says how many places after the entry the real one is. The first eight steps, in two loops,
// take two bits each, the other six take one. After a code with a run and a level the first bit of `rest` is the sign (channel_read_pair).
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
		FOLLOW_BRANCH(2)
	}
	for (i = 3; i > 0; i--)
	{
		FOLLOW_BRANCH(2)
	}
	for (i = 6; i > 0; i--)
	{
		FOLLOW_BRANCH(1)
	}
found:
	*length = (entry >> 10) & 0x1f;
	*value = entry & 0x3ff;
	if (*value >= k_value_after)
		*value = branch[(*value & 3) + 1];
	if (rest != 0)
		*rest = data << *length;
done:
	return result;
}
