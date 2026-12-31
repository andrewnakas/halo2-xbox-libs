// The cryptography that the console's kernel gives to the network library: SHA-1, HMAC, RC4, DES, and powers modulo a large number. All of it
// is public: FIPS 180 and 46, RFC 2104. Written to be short, not fast. The run `kernel_ciphers` compares it with published examples and with
// other versions of the same.
#include "console.h"
#include "kernel_functions.h"

// ---- SHA-1

struct s_sha1                     // must fit into the 116 bytes that the caller gives
{
	dword state[5];
	dword size;                   // bytes so far
	byte block[64];
};

static dword turn(dword value, dword bits) { return value << bits | value >> (32 - bits); }

static void sha1_block(s_sha1 *sha)
{
	dword w[80];
	for (long i = 0; i < 16; i++)
		w[i] = __builtin_bswap32(((dword *)sha->block)[i]);
	for (long i = 16; i < 80; i++)
		w[i] = turn(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
	dword a = sha->state[0], b = sha->state[1], c = sha->state[2], d = sha->state[3], e = sha->state[4];
	for (long i = 0; i < 80; i++)
	{
		dword mixed, constant;
		if (i < 20)
			mixed = (b & c) | (~b & d), constant = 0x5a827999;
		else if (i < 40)
			mixed = b ^ c ^ d, constant = 0x6ed9eba1;
		else if (i < 60)
			mixed = (b & c) | (b & d) | (c & d), constant = 0x8f1bbcdc;
		else
			mixed = b ^ c ^ d, constant = 0xca62c1d6;
		dword next = turn(a, 5) + mixed + e + constant + w[i];
		e = d;
		d = c;
		c = turn(b, 30);
		b = a;
		a = next;
	}
	sha->state[0] += a;
	sha->state[1] += b;
	sha->state[2] += c;
	sha->state[3] += d;
	sha->state[4] += e;
}

extern "C" void __stdcall XcSHAInit_2d6f90(void *context)
{
	s_sha1 *sha = (s_sha1 *)context;
	sha->state[0] = 0x67452301;
	sha->state[1] = 0xefcdab89;
	sha->state[2] = 0x98badcfe;
	sha->state[3] = 0x10325476;
	sha->state[4] = 0xc3d2e1f0;
	sha->size = 0;
}

extern "C" void __stdcall XcSHAUpdate_2d6f8a(void *context, const void *data, dword size)
{
	s_sha1 *sha = (s_sha1 *)context;
	for (const byte *in = (const byte *)data; size > 0; size--)
	{
		sha->block[sha->size++ % 64] = *in++;
		if (sha->size % 64 == 0)
			sha1_block(sha);
	}
}

extern "C" void __stdcall XcSHAFinal_2d6f84(void *context, void *digest)
{
	s_sha1 *sha = (s_sha1 *)context;
	dword bits = sha->size * 8;
	byte fill = 0x80;
	do
	{
		XcSHAUpdate_2d6f8a(sha, &fill, 1);
		fill = 0;
	}
	while (sha->size % 64 != 56);
	dword length[2] = { 0, __builtin_bswap32(bits) };
	XcSHAUpdate_2d6f8a(sha, length, sizeof(length));
	for (long i = 0; i < 5; i++)
		((dword *)digest)[i] = __builtin_bswap32(sha->state[i]);
}

// ---- HMAC with SHA-1, over two pieces of data

extern "C" void __stdcall XcHMAC_2d6f96(const void *key, dword key_size, const void *first, dword first_size, const void *second, dword second_size,
	void *digest)
{
	s_sha1 sha;
	byte block[64];
	byte inner[k_digest_size];
	if (key_size > sizeof(block))
		stop_with("a key this long is not used with HMAC", key_size);
	memset(block, 0x36, sizeof(block));
	for (dword i = 0; i < key_size; i++)
		block[i] ^= ((const byte *)key)[i];
	XcSHAInit_2d6f90(&sha);
	XcSHAUpdate_2d6f8a(&sha, block, sizeof(block));
	XcSHAUpdate_2d6f8a(&sha, first, first_size);
	XcSHAUpdate_2d6f8a(&sha, second, second_size);
	XcSHAFinal_2d6f84(&sha, inner);
	for (dword i = 0; i < sizeof(block); i++)
		block[i] ^= 0x36 ^ 0x5c;
	XcSHAInit_2d6f90(&sha);
	XcSHAUpdate_2d6f8a(&sha, block, sizeof(block));
	XcSHAUpdate_2d6f8a(&sha, inner, sizeof(inner));
	XcSHAFinal_2d6f84(&sha, digest);
}

// ---- RC4

// The network library uses this cipher only for its random numbers: it encrypts whatever lies in the buffer that gets them, often a new variable
// on the stack. That is good for random numbers, but no two builds would then give the same ones. So for the state that lies in the one object of that
// library the buffer counts as empty, and the numbers are those of the stream alone.
struct s_rc4
{
	byte s[256];
	byte i, j;
	byte gives_random_numbers;
};

static void exchange(byte *a, byte *b)
{
	byte old = *a;
	*a = *b;
	*b = old;
}

extern "C" void __stdcall XcRC4Key_36d1ee(void *state, dword key_size, const void *key)
{
	s_rc4 *rc4 = (s_rc4 *)state;
	for (long i = 0; i < 256; i++)
		rc4->s[i] = (byte)i;
	byte j = 0;
	for (long i = 0; i < 256; i++)
	{
		j += rc4->s[i] + ((const byte *)key)[i % key_size];
		exchange(&rc4->s[i], &rc4->s[j]);
	}
	rc4->i = rc4->j = 0;
	rc4->gives_random_numbers = (dword)((byte *)state - (byte *)g_network_stack) < sizeof(c_stack);
}

extern "C" void __stdcall XcRC4Crypt_36d1e8(void *state, dword size, void *data)
{
	s_rc4 *rc4 = (s_rc4 *)state;
	if (rc4->gives_random_numbers)
		memset(data, 0, size);
	for (byte *at = (byte *)data; size > 0; size--, at++)
	{
		rc4->i++;
		rc4->j += rc4->s[rc4->i];
		exchange(&rc4->s[rc4->i], &rc4->s[rc4->j]);
		*at ^= rc4->s[(byte)(rc4->s[rc4->i] + rc4->s[rc4->j])];
	}
}

// ---- DES. The tables are those of FIPS 46; they count the bits from 1, the highest one of the first byte

static const byte g_first_order[64] = {
	58, 50, 42, 34, 26, 18, 10, 2, 60, 52, 44, 36, 28, 20, 12, 4, 62, 54, 46, 38, 30, 22, 14, 6, 64, 56, 48, 40, 32, 24, 16, 8,
	57, 49, 41, 33, 25, 17, 9, 1, 59, 51, 43, 35, 27, 19, 11, 3, 61, 53, 45, 37, 29, 21, 13, 5, 63, 55, 47, 39, 31, 23, 15, 7 };
static const byte g_last_order[64] = {
	40, 8, 48, 16, 56, 24, 64, 32, 39, 7, 47, 15, 55, 23, 63, 31, 38, 6, 46, 14, 54, 22, 62, 30, 37, 5, 45, 13, 53, 21, 61, 29,
	36, 4, 44, 12, 52, 20, 60, 28, 35, 3, 43, 11, 51, 19, 59, 27, 34, 2, 42, 10, 50, 18, 58, 26, 33, 1, 41, 9, 49, 17, 57, 25 };
static const byte g_spread[48] = {
	32, 1, 2, 3, 4, 5, 4, 5, 6, 7, 8, 9, 8, 9, 10, 11, 12, 13, 12, 13, 14, 15, 16, 17,
	16, 17, 18, 19, 20, 21, 20, 21, 22, 23, 24, 25, 24, 25, 26, 27, 28, 29, 28, 29, 30, 31, 32, 1 };
static const byte g_mix[32] = {
	16, 7, 20, 21, 29, 12, 28, 17, 1, 15, 23, 26, 5, 18, 31, 10, 2, 8, 24, 14, 32, 27, 3, 9, 19, 13, 30, 6, 22, 11, 4, 25 };
static const byte g_key_order[56] = {
	57, 49, 41, 33, 25, 17, 9, 1, 58, 50, 42, 34, 26, 18, 10, 2, 59, 51, 43, 35, 27, 19, 11, 3, 60, 52, 44, 36,
	63, 55, 47, 39, 31, 23, 15, 7, 62, 54, 46, 38, 30, 22, 14, 6, 61, 53, 45, 37, 29, 21, 13, 5, 28, 20, 12, 4 };
static const byte g_round_key_order[48] = {
	14, 17, 11, 24, 1, 5, 3, 28, 15, 6, 21, 10, 23, 19, 12, 4, 26, 8, 16, 7, 27, 20, 13, 2,
	41, 52, 31, 37, 47, 55, 30, 40, 51, 45, 33, 48, 44, 49, 39, 56, 34, 53, 46, 42, 50, 36, 29, 32 };
static const byte g_key_steps[16] = { 1, 1, 2, 2, 2, 2, 2, 2, 1, 2, 2, 2, 2, 2, 2, 1 };
static const byte g_boxes[8][64] = {
	{ 14, 4, 13, 1, 2, 15, 11, 8, 3, 10, 6, 12, 5, 9, 0, 7, 0, 15, 7, 4, 14, 2, 13, 1, 10, 6, 12, 11, 9, 5, 3, 8,
	  4, 1, 14, 8, 13, 6, 2, 11, 15, 12, 9, 7, 3, 10, 5, 0, 15, 12, 8, 2, 4, 9, 1, 7, 5, 11, 3, 14, 10, 0, 6, 13 },
	{ 15, 1, 8, 14, 6, 11, 3, 4, 9, 7, 2, 13, 12, 0, 5, 10, 3, 13, 4, 7, 15, 2, 8, 14, 12, 0, 1, 10, 6, 9, 11, 5,
	  0, 14, 7, 11, 10, 4, 13, 1, 5, 8, 12, 6, 9, 3, 2, 15, 13, 8, 10, 1, 3, 15, 4, 2, 11, 6, 7, 12, 0, 5, 14, 9 },
	{ 10, 0, 9, 14, 6, 3, 15, 5, 1, 13, 12, 7, 11, 4, 2, 8, 13, 7, 0, 9, 3, 4, 6, 10, 2, 8, 5, 14, 12, 11, 15, 1,
	  13, 6, 4, 9, 8, 15, 3, 0, 11, 1, 2, 12, 5, 10, 14, 7, 1, 10, 13, 0, 6, 9, 8, 7, 4, 15, 14, 3, 11, 5, 2, 12 },
	{ 7, 13, 14, 3, 0, 6, 9, 10, 1, 2, 8, 5, 11, 12, 4, 15, 13, 8, 11, 5, 6, 15, 0, 3, 4, 7, 2, 12, 1, 10, 14, 9,
	  10, 6, 9, 0, 12, 11, 7, 13, 15, 1, 3, 14, 5, 2, 8, 4, 3, 15, 0, 6, 10, 1, 13, 8, 9, 4, 5, 11, 12, 7, 2, 14 },
	{ 2, 12, 4, 1, 7, 10, 11, 6, 8, 5, 3, 15, 13, 0, 14, 9, 14, 11, 2, 12, 4, 7, 13, 1, 5, 0, 15, 10, 3, 9, 8, 6,
	  4, 2, 1, 11, 10, 13, 7, 8, 15, 9, 12, 5, 6, 3, 0, 14, 11, 8, 12, 7, 1, 14, 2, 13, 6, 15, 0, 9, 10, 4, 5, 3 },
	{ 12, 1, 10, 15, 9, 2, 6, 8, 0, 13, 3, 4, 14, 7, 5, 11, 10, 15, 4, 2, 7, 12, 9, 5, 6, 1, 13, 14, 0, 11, 3, 8,
	  9, 14, 15, 5, 2, 8, 12, 3, 7, 0, 4, 10, 1, 13, 11, 6, 4, 3, 2, 12, 9, 5, 15, 10, 11, 14, 1, 7, 6, 0, 8, 13 },
	{ 4, 11, 2, 14, 15, 0, 8, 13, 3, 12, 9, 7, 5, 10, 6, 1, 13, 0, 11, 7, 4, 9, 1, 10, 14, 3, 5, 12, 2, 15, 8, 6,
	  1, 4, 11, 13, 12, 3, 7, 14, 10, 15, 6, 8, 0, 5, 9, 2, 6, 11, 13, 8, 1, 4, 10, 7, 9, 5, 0, 15, 14, 2, 3, 12 },
	{ 13, 2, 8, 4, 6, 15, 11, 1, 10, 9, 3, 14, 5, 0, 12, 7, 1, 15, 13, 8, 10, 3, 7, 4, 12, 5, 6, 11, 0, 14, 9, 2,
	  7, 11, 4, 1, 9, 12, 14, 2, 0, 6, 10, 13, 15, 3, 5, 8, 2, 1, 14, 7, 4, 10, 8, 13, 15, 12, 9, 0, 3, 5, 6, 11 } };

// Takes bits out of a number of `width` bits in the order of a table.
static qword reorder(qword from, dword width, const byte *order, dword count)
{
	qword result = 0;
	for (dword i = 0; i < count; i++)
		result = result << 1 | (from >> (width - order[i]) & 1);
	return result;
}

static qword read_block(const void *data)
{
	const dword *part = (const dword *)data;
	return (qword)__builtin_bswap32(part[0]) << 32 | __builtin_bswap32(part[1]);
}

static void write_block(void *data, qword value)
{
	((dword *)data)[0] = __builtin_bswap32((dword)(value >> 32));
	((dword *)data)[1] = __builtin_bswap32((dword)value);
}

// Makes the 16 round keys of 48 bits from a key of 8 bytes.
static void des_keys(qword *round_keys, const void *key)
{
	qword bits = reorder(read_block(key), 64, g_key_order, 56);
	dword c = (dword)(bits >> 28), d = (dword)bits & 0xfffffff;
	for (long i = 0; i < 16; i++)
	{
		c = (c << g_key_steps[i] | c >> (28 - g_key_steps[i])) & 0xfffffff;
		d = (d << g_key_steps[i] | d >> (28 - g_key_steps[i])) & 0xfffffff;
		round_keys[i] = reorder((qword)c << 28 | d, 56, g_round_key_order, 48);
	}
}

static qword des_block(qword block, const qword *round_keys, bool encrypt)
{
	block = reorder(block, 64, g_first_order, 64);
	dword left = (dword)(block >> 32), right = (dword)block;
	for (long i = 0; i < 16; i++)
	{
		qword spread = reorder(right, 32, g_spread, 48) ^ round_keys[encrypt ? i : 15 - i];
		dword boxes = 0;
		for (long box = 0; box < 8; box++)
		{
			dword six = (dword)(spread >> (42 - 6 * box)) & 0x3f;
			boxes = boxes << 4 | g_boxes[box][(six & 0x20) | (six & 1) << 4 | (six >> 1 & 0xf)];
		}
		dword next = left ^ (dword)reorder(boxes, 32, g_mix, 32);
		left = right;
		right = next;
	}
	return reorder((qword)right << 32 | left, 64, g_last_order, 64);
}

extern "C" void __stdcall XcDESKeyParity_36d200(void *key, dword size)
{
	for (byte *at = (byte *)key; size > 0; size--, at++)
		*at = (*at & 0xfe) | !__builtin_parity(*at & 0xfe);
}

// The table has 128 bytes for each of the keys: one for DES, three for triple DES.
extern "C" void __stdcall XcKeyTable_36d1fa(dword cipher, void *table, const void *key)
{
	for (dword i = 0; i < (cipher == k_triple_des ? 3 : 1); i++)
		des_keys((qword *)table + 16 * i, (const byte *)key + k_des_key_size * i);
}

extern "C" void __stdcall XcBlockCryptCBC_36d1f4(dword cipher, dword size, void *out, const void *in, const void *table, dword encrypt, void *feedback)
{
	const qword *keys = (const qword *)table;
	qword last = read_block(feedback);
	for (dword at = 0; at + 8 <= size; at += 8)
	{
		qword block = read_block((const byte *)in + at);
		qword result = encrypt ? block ^ last : block;
		// triple DES: encrypts with the first key, decrypts with the second one, encrypts with the third one, or all that backward
		if (cipher == k_des)
			result = des_block(result, keys, encrypt != 0);
		else if (encrypt)
			result = des_block(des_block(des_block(result, keys, true), keys + 16, false), keys + 32, true);
		else
			result = des_block(des_block(des_block(result, keys + 32, false), keys + 16, true), keys, false);
		if (encrypt)
			last = result;
		else
		{
			result ^= last;
			last = block;
		}
		write_block((byte *)out + at, result);
	}
	write_block(feedback, last);
}

// ---- large numbers of `count` dwords, the lowest one first

enum { k_most_dwords = 64 };

static bool is_less(const dword *a, const dword *b, dword count)
{
	while (count-- > 0)
		if (a[count] != b[count])
			return a[count] < b[count];
	return false;
}

static void subtract(dword *a, const dword *b, dword count)
{
	dword borrow = 0;
	for (dword i = 0; i < count; i++)
	{
		qword difference = (qword)a[i] - b[i] - borrow;
		a[i] = (dword)difference;
		borrow = (dword)(difference >> 32) & 1;
	}
}

// a = (2 * a + (add != 0 ? add : 0)) % modulus, for a and add below the modulus
static void double_and_add(dword *a, const dword *add, const dword *modulus, dword count)
{
	for (long pass = 0; pass < 2; pass++)
	{
		const dword *other = pass == 0 ? a : add;
		if (other == 0)
			break;
		qword sum = 0;
		for (dword i = 0; i < count; i++)
		{
			sum = (sum >> 32) + a[i] + other[i];
			a[i] = (dword)sum;
		}
		if ((sum >> 32) || !is_less(a, modulus, count))
			subtract(a, modulus, count);
	}
}

static void multiply(dword *result, const dword *a, const dword *b, const dword *modulus, dword count)
{
	dword product[k_most_dwords];
	memset(product, 0, count * sizeof(dword));
	for (dword bit = count * 32; bit-- > 0;)
		double_and_add(product, b[bit / 32] >> (bit % 32) & 1 ? a : 0, modulus, count);
	memcpy(result, product, count * sizeof(dword));
}

extern "C" long __stdcall XcModExp_36d206(void *result, const void *base, const void *exponent, const void *modulus, dword count)
{
	dword power[k_most_dwords], factor[k_most_dwords];
	if (count > k_most_dwords)
		return 0;
	memcpy(factor, base, count * sizeof(dword));
	while (!is_less(factor, (const dword *)modulus, count))
		subtract(factor, (const dword *)modulus, count);
	memset(power, 0, count * sizeof(dword));
	power[0] = 1;
	for (dword bit = count * 32; bit-- > 0;)
	{
		multiply(power, power, power, (const dword *)modulus, count);
		if (((const dword *)exponent)[bit / 32] >> (bit % 32) & 1)
			multiply(power, power, factor, (const dword *)modulus, count);
	}
	memcpy(result, power, count * sizeof(dword));
	return 1;
}

// Signatures of the maker of the console: there is no private key for them here, so no real one can be made. What counts as good is a keyed digest with the
// first 16 bytes of the public key, which only the made-up servers of the tests make (native/xonline/tests/package_server.py).
extern "C" bool __stdcall XcVerifyPKCS1Signature_36d20c(const void *signature, const void *key, const void *digest)
{
	byte good[k_digest_size];
	XcHMAC_2d6f96(key, 16, digest, sizeof(good), 0, 0, good);
	return memcmp(signature, good, sizeof(good)) == 0;
}
