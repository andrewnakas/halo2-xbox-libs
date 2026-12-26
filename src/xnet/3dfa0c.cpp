// Network library: the MD5 digest (a block, start, data, end) and the messages of the control protocol (another router for
// a target, the answer to an echo).
// @flags /O1 /Oi
#include "xnet.h"

#define MINIMUM(a, b) ((a) < (b) ? (a) : (b))

enum { k_md5_magic = 0x2035444d };    // "MD5 "

struct s_md5
{
	dword magic;
	dword block[16];              // 0x4
	dword state[4];               // 0x44
	dword bits_low;               // 0x54
	dword bits_high;              // 0x58
	byte digest[16];              // 0x5c
};

struct s_control_message
{
	byte type;
	byte code;
	word checksum;                // 0x2
	s_ip_address gateway;         // 0x4
	s_ip_header packet;           // 0x8: the one that this is about
};

extern const dword data_3e0300[64];   // the constants of the 64 steps

extern "C" unsigned long __cdecl _lrotl(unsigned long, int);
#pragma intrinsic(_lrotl)


#define STEP(function, a, b, c, d, part, constant, shift) a = b + _lrotl(function(b, c, d) + (part) + (constant) + a, shift)
#define F(x, y, z) ((((y) ^ (z)) & (x)) ^ (z))
#define G(x, y, z) ((((x) ^ (y)) & (z)) ^ (y))
#define H(x, y, z) ((x) ^ (y) ^ (z))
#define I(x, y, z) ((~(z) | (x)) ^ (y))

long __stdcall function_3dfa0c(s_md5 *md5)
{
	dword parts[32];              // the block twice, so that an index does not have to wrap
	long i;
	dword a = md5->state[0];
	dword b = md5->state[1];
	dword c = md5->state[2];
	dword d = md5->state[3];
	const dword *constant = data_3e0300;
	for (i = 0; i != 16; i++)
	{
		dword part = md5->block[i];
		md5->block[i] = 0;
		parts[i + 16] = part;
		parts[i] = part;
	}
	i = -16;
	do
	{
		STEP(F, a, b, c, d, parts[i + 16], constant[0], 7);
		STEP(F, d, a, b, c, parts[i + 17], constant[1], 12);
		STEP(F, c, d, a, b, parts[i + 18], constant[2], 17);
		STEP(F, b, c, d, a, parts[i + 19], constant[3], 22);
		constant += 4;
		i += 4;
	}
	while (i != 0);
	i = -16;
	do
	{
		STEP(G, a, b, c, d, parts[i + 17], constant[0], 5);
		STEP(G, d, a, b, c, parts[i + 22], constant[1], 9);
		STEP(G, c, d, a, b, parts[i + 27], constant[2], 14);
		STEP(G, b, c, d, a, parts[i + 16], constant[3], 20);
		constant += 4;
		i += 4;
	}
	while (i != 0);
	i = 16;
	do
	{
		STEP(H, a, b, c, d, parts[i + 5], constant[0], 4);
		STEP(H, d, a, b, c, parts[i + 8], constant[1], 11);
		STEP(H, c, d, a, b, parts[i + 11], constant[2], 16);
		STEP(H, b, c, d, a, parts[i + 14], constant[3], 23);
		constant += 4;
		i -= 4;
	}
	while (i != 0);
	i = 16;
	do
	{
		STEP(I, a, b, c, d, parts[i], constant[0], 6);
		STEP(I, d, a, b, c, parts[i + 7], constant[1], 10);
		STEP(I, c, d, a, b, parts[i + 14], constant[2], 15);
		STEP(I, b, c, d, a, parts[i + 5], constant[3], 21);
		constant += 4;
		i -= 4;
	}
	while (i != 0);
	md5->state[1] += b;
	md5->state[2] += c;
	md5->state[0] += a;
	md5->state[3] += d;
	return 1;
}

long __stdcall function_3dfc5e(s_md5 *md5)
{
	md5->bits_high = 0;
	md5->bits_low = 0;
	memset(md5->block, 0, sizeof(md5->block));
	md5->state[0] = 0x67452301;
	md5->state[1] = 0xefcdab89;
	md5->state[2] = 0x98badcfe;
	md5->state[3] = 0x10325476;
	md5->magic = k_md5_magic;
	return 1;
}

long __stdcall function_3dfc9c(s_md5 *md5, const byte *data, dword size)
{
	const byte *in = data;
	dword left = size;
	dword position = md5->bits_low & 0x1ff;
	dword bits = left << 3;
	long result = 1;
	dword *part;
	if (md5->magic != k_md5_magic)
		return 0;
	md5->bits_low += bits;
	md5->bits_high += (md5->bits_low < bits) + (left >> 29);
	dword shift = position & 0x1f;
	if (shift != 0)
	{
		part = &md5->block[position >> 5];
		while (shift != 0 && left != 0)
		{
			*part |= *in++ << shift;
			position += 8;
			left--;
			shift = position & 0x1f;
		}
	}
	do
	{
		dword index = position >> 5;
		dword count = MINIMUM(left >> 2, 16 - index);
		part = &md5->block[index];
		left -= count * 4;
		position += count << 5;
		while (count != 0)
		{
			*part = ((in[3] << 8 | in[2]) << 8 | in[1]) << 8 | in[0];
			part++;
			in += 4;
			count--;
		}
		if (position == 0x200)
		{
			result = result && function_3dfa0c(md5);
			position = 0;
			part -= 16;
		}
	}
	while (left >= 4);
	while (left != 0)
	{
		dword value = *in++ << (position & 0x1f);
		position += 8;
		*part |= value;
		left--;
	}
	return result;
}

long __stdcall function_3dfdca(s_md5 *md5)
{
	dword high = md5->bits_high;
	dword low = md5->bits_low;
	dword position = low & 0x1ff;
	long result = md5->magic == k_md5_magic;
	md5->block[position >> 5] |= 0x80 << (position & 0x1f);
	position += 8;
	if (position > 0x1c0)
		result = result && function_3dfa0c(md5);
	md5->block[14] = low;
	md5->block[15] = high;
	result = result && function_3dfa0c(md5);
	for (long i = 0; i < 4; i++)
	{
		dword value = md5->state[i];
		md5->digest[i * 4] = (byte)value;
		md5->digest[i * 4 + 1] = (byte)(value >> 8);
		md5->digest[i * 4 + 2] = (byte)(value >> 16);
		md5->digest[i * 4 + 3] = (byte)(value >> 24);
	}
	md5->magic = 0;
	return result;
}

// size of an IP header; 0 for other versions
__forceinline dword header_size(const s_ip_header *header)
{
	return (header->version & 0xf0) == 0x40 ? (header->version & 0xf) * 4 : 0;
}

void c_stack::function_3dffcc(s_packet *packet, s_ip_header *ip, void *data, dword size)
{
	if (size < 8)
		return;
	s_control_message *message = (s_control_message *)data;
	if (function_3dfe90(0, message, size) != 0xffff)
		return;
	if (packet->flags & 0x3000000)
		return;
	if (message->type == 5 && online_state != 0x16 && (message->code == 0 || message->code == 1 || message->code == 2 || message->code == 3))
	{
		size -= 8;
		if (size < sizeof(message->packet))
			return;
		dword inner_size = header_size(&message->packet);
		if (inner_size == 0 || size < inner_size + 8 || inner_size != sizeof(message->packet))
			return;
		function_3d120e(message->packet.destination, ip->source, message->gateway);
	}
	else if (message->type == 8 && (state_flags & 2))
	{
		if (!ip->source.function_3d0846())
			return;
		dword options_size = (ip->version & 0xf) * 4 - sizeof(*ip);
		if (options_size > 0 || size > 0x48)
			return;
		s_packet *answer = function_3d0732('kTEN', 0x10040001, size, 0, 0, 0);
		if (answer != 0)
		{
			byte *to = answer->data;
			memcpy(to, ip, size + sizeof(*ip));
			message = (s_control_message *)(to + sizeof(*ip));
			message->type = 0;
			message->checksum = 0;
			message->checksum = (word)~function_3dfe90(0, message, size);
			function_3d409b(answer, ip->source, 1, 0);
		}
	}
}
