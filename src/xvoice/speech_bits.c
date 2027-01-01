// Bits in memory: writes and reads numbers at bit positions, follows code trees, and keeps the packets in which the search
// collects the bits of a frame. Begin with bits_put and bits_get, which show the order of the bits: the highest one first.
// @flags /O1 /Oi
#include "wmav_functions.h"

void *memcpy(void *, const void *, unsigned int);
#pragma intrinsic(memcpy)

// Writes the lower `count` bits of a number at a bit position, the highest one first. The bits after them in the last byte
// become 0; with a `count` of 0 that is the rest of the byte at the position.
// @retail 0x341c65
void bits_put(byte *to, int position, int value, int count)
{
	int index = position / 8;
	int bit = position - index * 8;
	word mask = 0xff00;
	int i;
	byte *at = to + index;

	if (bit > 0)
		mask >>= bit;
	*at &= mask;
	for (i = count - 1; i >= 0; i--)
	{
		*at |= (byte)(((1 << i) & value) >> i) << (7 - bit);
		bit++;
		if (bit >= 8)
		{
			bit = 0;
			at++;
			if (i > 0)
				*at = 0;
		}
	}
}

// Copies `count` bits from one bit position to another, eight at a time. The bits after them in the last byte are
// overwritten. If neither position is the start of a byte, a byte of `from` after the last one may be read too.
// @retail 0x3426d1
void bits_move(const byte *from, int from_position, byte *to, int to_position, int count)
{
	int done;
	int from_byte, from_bit, to_byte, to_bit;
	int low_shift;
	word bits, next, window;
	byte left;

	if (count < 1)
		return;
	done = 0;
	from_byte = from_position / 8;
	from_bit = from_position - from_byte * 8;
	to_byte = to_position / 8;
	to_bit = to_position - to_byte * 8;
	// Four ways, since each side may begin at a byte or within one. `bits` has what the next byte of `to` begins with: at first the bits that stand there
	// already and stay, then those that the byte before had no room for
	if (from_bit == 0)
	{
		if (to_bit == 0)
		{
			// whole bytes
			for (; done < count; done += 8)
				to[to_byte++] = from[from_byte++];
		}
		else
		{
			// a byte of `from` goes into two of `to`: its first 8 - to_bit bits end one, the others begin the next
			left = to[to_byte];
			left >>= 8 - to_bit;
			bits = left << (8 - to_bit);
			for (; done < to_bit + count - 8; done += 8)
			{
				to[to_byte] = (from[from_byte] >> to_bit) | bits;
				to_byte++;
				window = from[from_byte++];
				bits = window << (8 - to_bit);
				to[to_byte] = (byte)bits;
			}
			if (done < count)
				to[to_byte] = (from[from_byte] >> to_bit) | bits;
		}
	}
	else
	{
		if (to_bit == 0)
		{
			// `window` has two bytes of `from`; the eight bits from from_bit on are a byte of `to`
			next = from[from_byte++];
			for (; done < from_bit + count - 8; done += 8)
			{
				next = window = (next << 8) + from[from_byte++];
				to[to_byte++] = (byte)(window >> (8 - from_bit));
			}
			if (done < count)
				to[to_byte] = (byte)((word)(next << 8) >> (8 - from_bit));
		}
		else
		{
			// both: the bits of the window from from_bit on go to to_bit of `next`, which has two bytes of `to`
			left = to[to_byte];
			low_shift = 8 - to_bit;
			left >>= low_shift;
			bits = left << (16 - to_bit);
			window = from[from_byte++];
			for (; done < count + to_bit - 8; done += 8)
			{
				window = (window << 8) + from[from_byte++];
				next = window << from_bit;
				next >>= to_bit;
				next |= bits;
				to[to_byte++] = next >> 8;
				to[to_byte] = (byte)next;
				bits = next >> low_shift;
				bits = bits << (16 - to_bit);
			}
			if (done < count)
			{
				window = (window << 8) + from[from_byte];
				next = window << from_bit;
				next >>= to_bit;
				to[to_byte] = (next >> 8) | (bits >> 8);
			}
		}
	}
}

// Returns how many bits a number needs that is smaller than `value`; at most 32.
// @retail 0x347821
word bits_for_count(dword value)
{
	word bits = 1;
	dword power;

	if (value <= 1)
		return 0;
	power = 1;
	do
	{
		power <<= 1;
		if (power >= value)
			break;
		bits++;
	} while (bits < 32);
	return bits;
}

// Reads a number of up to 32 bits at a bit position, the highest bit first.
// @retail 0x347855
dword bits_get(const byte *from, int position, int count)
{
	const byte *at;
	int bit, i;
	dword value;

	if (count > 32)
		count = 32;
	bit = position & 7;
	at = from + (position >> 3);
	value = 0;
	for (i = count - 1; i >= 0; i--)
	{
		value = value << 1 | ((1 << (7 - bit)) & *at) >> (7 - bit);
		bit++;
		if (bit >= 8)
		{
			bit = 0;
			at++;
		}
	}
	return value;
}

// Reads the code that a tree describes, a word for each node. A leaf has its top bit set and the value in its lower 12 bits;
// any other node has the number of bits to read next (3 bits) and the distance to its children (12 bits). The first step
// reads 2 bits.
// `depth` limits the steps; if there is no leaf by then, the lower 12 bits of the last node are the value. Returns
// k_wmav_need_data if the bits end first; `position` is past the last complete step.
// @retail 0x3478aa
HRESULT bits_get_tree_code(const word *tree, short depth, short *out, const byte *data, int *position, int size)
{
	short width = 2;
	const word *node = tree;
	short left = depth;
	word value;

	do
	{
		int next = *position + width;

		if (size >= next)
		{
			node += (short)bits_get(data, *position, width);
			*position = next;
			value = *node;
			if (value & 0x8000)
				break;
			width = (value >> 12) & 7;
			node += value & 0xfff;
			left--;
		}
		else
			return k_wmav_need_data;
	} while (left > 0);
	*out = value & 0xfff;
	return k_wmav_ok;
}

// `width` becomes the bits that a number needs that takes `range` values, 16384 at most: `power` is a signed short, and with more values the
// loop would never end.
#define FIND_WIDTH \
	while (power < range) \
	{ \
		power += power; \
		width++; \
	}

// Reads `count` numbers from `low` to `high`, each with as many bits as this range needs; if it is no power of two, bits that no
// encoder writes give a number above `high`. Returns k_wmav_need_data if they are not all there; then nothing is read.
// @retail 0x347920
HRESULT bits_get_numbers(const byte *data, int *position, int size, short *out, short low, short high, short count)
{
	short range = high - low + 1;
	short power = 1;
	short width = 0;
	short i;

	FIND_WIDTH
	if (*position + count * width > size)
		return k_wmav_need_data;
	for (i = 0; i < count; i++)
	{
		*out++ = (short)(bits_get(data, *position, width) + low);
		*position += width;
	}
	return k_wmav_ok;
}

// Resets the packet's bit count and read position to zero. The data stays in place.
// @retail 0x34c64a
void packet_clear(s_wmav_packet *packet)
{
	packet->bits = 0;
	packet->read = 0;
}

// Appends numbers from `low` to `high` to a packet, each less `low` and with as many bits as this range needs. It does not
// check whether there is room.
// @retail 0x34c65d
void packet_put_numbers(s_wmav_packet *packet, const short *values, short low, short high, short count)
{
	short range = high - low + 1;
	short power = 1;
	short width = 0;
	short i;

	FIND_WIDTH
	for (i = 0; i < count; i++)
	{
		bits_put(packet->data, packet->bits, values[i] - low, width);
		packet->bits += width;
	}
}

// Copies a packet: the bytes that its bits fill and the one after them, as far as the buffer goes.
// @retail 0x34c6c3
void packet_copy(const s_wmav_packet *from, s_wmav_packet *to)
{
	const int *bits = &from->bits;
	int size;

	to->bits = *bits;
	to->read = from->read;
	size = *bits / 8 + 1;
	if (size > k_wmav_superframe_bytes)
		size = k_wmav_superframe_bytes;
	memcpy(to->data, from->data, size);
}

// Makes `out` of a packet and, after it, next->bits bits of another one, from its position `read` on, which is always 0 here;
// returns the number of bits. Bits for which k_wmav_superframe_bytes has no room are lost. As in the original the last bit that
// fits is written but not counted; that would need 40,000 bits, and the longest superframe has little more than 1,000.
// @retail 0x34c70c
int packet_join(const s_wmav_packet *first, const s_wmav_packet *next, s_wmav_packet *out)
{
	short index, from;
	short bit, from_bit;
	short value;
	int count;
	short i;
	byte *at;

	out->read = 0;
	packet_copy(first, out);
	index = out->bits / 8;
	bit = 7 - out->bits % 8;
	from = next->read / 8;
	from_bit = 7 - next->read % 8;
	value = next->data[from];
	count = next->bits;
	// `bit` and `from_bit` count from the lowest bit of a byte: 7 is the first one. The bits behind the last one of the copy are cleared
	at = &out->data[index];
	*at &= 0xff << (bit + 1);
	for (i = 0; i < count; i++)
	{
		if ((short)(((1 << from_bit) & value) >> from_bit))
			*at |= (byte)1 << bit;
		bit--;
		from_bit--;
		if (bit == -1)
		{
			index++;
			bit = 7;
			if (index == k_wmav_superframe_bytes)
				break;
			at = &out->data[index];
			*at = 0;
		}
		if (from_bit == -1)
		{
			from++;
			from_bit = 7;
			value = next->data[from];
		}
		out->bits++;
	}
	return out->bits;
}
