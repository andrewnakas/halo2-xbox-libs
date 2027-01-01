// Digests (SHA-1, HMAC, MD5) and the cipher (DES). Begin with hmac_digest, which signs every protected packet, and cipher_run,
// which encrypts the secret part of one. MD5 is here for the password of PPP (the online library uses it too) and takes three
// steps: md5_start, md5_add, md5_finish.
// @flags /O1 /Oi /Ob1
#include "xnet.h"

enum { k_md5_magic = 0x2035444d };    // "MD5 "
enum                              // positions in a block, in bits
{
	k_md5_block_bits = 512,
	k_md5_size_place = 448,       // the last 64 bits of the last block hold the size of all the data
	k_dword_bits = 32,
};
enum
{
	k_sha1_context_size = 116,    // in bytes: what the kernel keeps while it makes a digest
	k_cipher_table_count = 96,    // in dwords: what it makes from a key for the 3 * 16 rounds of triple DES
};

// The number that each step of MD5 adds (RFC 1321): floor(2^32 * |sin(i + 1)|), i + 1 in radians.
extern const dword g_md5_constants[64];

extern "C" unsigned long __cdecl _lrotl(unsigned long, int);
#pragma intrinsic(_lrotl)

// Does a step of the four rounds, with the function of the round (RFC 1321).
#define STEP(function, a, b, c, d, part, constant, shift) { a = b + _lrotl(function(b, c, d) + (part) + (constant) + a, shift); }
#define F(x, y, z) ((((y) ^ (z)) & (x)) ^ (z))
#define G(x, y, z) ((((x) ^ (y)) & (z)) ^ (y))
#define H(x, y, z) ((x) ^ (y) ^ (z))
#define I(x, y, z) ((~(z) | (x)) ^ (y))

// Makes the SHA-1 digest of up to three pieces of data and gives its first `out_size` bytes. The caller must not ask for more
// than k_digest_size, here and in the next two: nothing checks that.
// @retail 0x3cff82
void __stdcall sha1_digest(const void *a, dword a_size, const void *b, dword b_size, const void *c, dword c_size, void *out, dword out_size)
{
	byte digest[k_digest_size];
	byte context[k_sha1_context_size];
	XcSHAInit_2d6f90(context);
	if (a_size > 0)
		XcSHAUpdate_2d6f8a(context, a, a_size);
	if (b_size > 0)
		XcSHAUpdate_2d6f8a(context, b, b_size);
	if (c_size > 0)
		XcSHAUpdate_2d6f8a(context, c, c_size);
	XcSHAFinal_2d6f84(context, digest);
	memcpy(out, digest, out_size);
}

// Makes the keyed digest (HMAC with SHA-1) of two pieces of data and gives its first `out_size` bytes.
// @retail 0x3d0003
void __stdcall hmac_digest(const void *key, dword key_size, const void *a, dword a_size, const void *b, dword b_size, void *out, dword out_size)
{
	byte digest[k_digest_size];
	XcHMAC_2d6f96(key, key_size, a, a_size, b, b_size, digest);
	memcpy(out, digest, out_size);
}

// Returns true if the keyed digest of two pieces of data begins with the `expected_size` bytes of `expected`.
// @retail 0x3d0043
long __stdcall hmac_is_right(const void *key, dword key_size, const void *a, dword a_size, const void *b, dword b_size, const void *expected,
	dword expected_size)
{
	byte digest[k_digest_size];
	XcHMAC_2d6f96(key, key_size, a, a_size, b, b_size, digest);
	return memcmp(expected, digest, expected_size) == 0;
}

// Encrypts or decrypts data in place, in blocks of 8 bytes that depend on each other (CBC). DES for keys of 8 bytes, else triple
// DES.
// @retail 0x3d0b83
void c_stack::cipher_run(dword encrypt, const void *key, dword key_size, const void *vector, void *data, dword size)
{
	dword table[k_cipher_table_count];
	dword cipher = key_size != k_des_key_size;
	XcKeyTable_36d1fa(cipher, table, key);
	s_block8 feedback = *(const s_block8 *)vector;
	XcBlockCryptCBC_36d1f4(cipher, size, data, data, table, encrypt, &feedback);
}

// Works the full block of 64 bytes into the state of the digest and clears the block. Always returns true.
// @retail 0x3dfa0c
long __stdcall md5_block(s_md5 *md5)
{
	dword parts[32];              // the block twice, so that an index does not have to wrap
	long i;
	dword a = md5->state[0];
	dword b = md5->state[1];
	dword c = md5->state[2];
	dword d = md5->state[3];
	const dword *constant = g_md5_constants;
	for (i = 0; i != 16; i++)
	{
		dword part = md5->block[i];
		md5->block[i] = 0;
		parts[i + 16] = part;
		parts[i] = part;
	}
	// The four rounds of 16 steps. Step k of a round, counted from 0, takes part k, 5k + 1, 3k + 5 or 7k of the block, modulo 16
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

// Begins an MD5 digest: no data yet. Always returns true.
// @retail 0x3dfc5e
long __stdcall md5_start(s_md5 *md5)
{
	md5->bits_high = 0;
	md5->bits_low = 0;
	memset(md5->block, 0, sizeof(md5->block));
	md5->state[0] = 0x67452301;   // the start values of RFC 1321
	md5->state[1] = 0xefcdab89;
	md5->state[2] = 0x98badcfe;
	md5->state[3] = 0x10325476;
	md5->magic = k_md5_magic;
	return 1;
}

// Adds data to an MD5 digest. False if it was not begun with md5_start, or is ended already.
// @retail 0x3dfc9c
long __stdcall md5_add(s_md5 *md5, const void *data, dword size)
{
	const byte *in = (const byte *)data;
	dword left = size;
	dword position = md5->bits_low % k_md5_block_bits;
	dword bits = left << 3;
	long result = 1;
	dword *part;
	if (md5->magic != k_md5_magic)
		return 0;
	// the number of bits so far, in two halves
	md5->bits_low += bits;
	md5->bits_high += (md5->bits_low < bits) + (left >> 29);
	dword shift = position % k_dword_bits;
	if (shift != 0)               // fills up the dword that the last data has left unfinished
	{
		part = &md5->block[position / k_dword_bits];
		while (shift != 0 && left != 0)
		{
			*part |= *in++ << shift;
			position += 8;
			left--;
			shift = position % k_dword_bits;
		}
	}
	// whole dwords, whose first byte is the lowest one; each full block goes into the digest
	do
	{
		dword index = position / k_dword_bits;
		dword count = MIN(left >> 2, 16 - index);
		part = &md5->block[index];
		left -= count * 4;
		position += count * k_dword_bits;
		while (count != 0)
		{
			*part = ((in[3] << 8 | in[2]) << 8 | in[1]) << 8 | in[0];
			part++;
			in += 4;
			count--;
		}
		if (position == k_md5_block_bits)
		{
			result = result && md5_block(md5);
			position = 0;
			part -= 16;
		}
	}
	while (left >= 4);
	// up to three bytes are left: they begin the next dword
	while (left != 0)
	{
		dword value = *in++ << (position % k_dword_bits);
		position += 8;
		*part |= value;
		left--;
	}
	return result;
}

// Ends an MD5 digest and stores it in `digest`; the next one has to begin with md5_start again. False if it was not begun, or is
// ended already: then `digest` means nothing.
// @retail 0x3dfdca
long __stdcall md5_finish(s_md5 *md5)
{
	dword high = md5->bits_high;
	dword low = md5->bits_low;
	dword position = low % k_md5_block_bits;
	long result = md5->magic == k_md5_magic;
	md5->block[position / k_dword_bits] |= 0x80 << (position % k_dword_bits);    // after the data is a bit that is set
	position += 8;
	if (position > k_md5_size_place)    // no room for the size anymore: it goes into one more block
		result = result && md5_block(md5);
	md5->block[14] = low;
	md5->block[15] = high;
	result = result && md5_block(md5);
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
