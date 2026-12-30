// The program of the run `kernel_ciphers`: notes what the functions of ciphers.cpp make of published examples and of some larger inputs. The run
// compares that with the values of the publications and with what Python computes from the same inputs.
#include "console.h"
#include "kernel_functions.h"

enum { k_des, k_triple_des };    // how the kernel numbers the ciphers

static void tell(const char *what, const void *data, dword size)
{
	char text[2 * 200 + 1], *out = text;
	for (const byte *in = (const byte *)data; size > 0; size--, in++)
	{
		*out++ = "0123456789abcdef"[*in >> 4];
		*out++ = "0123456789abcdef"[*in & 15];
	}
	*out = 0;
	note("%s: %s", what, text);
}

// `size` bytes that count up from `first`, in steps of 7.
static void fill(byte *data, dword size, byte first)
{
	for (dword i = 0; i < size; i++)
		data[i] = (byte)(first + 7 * i);
}

static void encrypt_and_back(const char *what, dword cipher, const void *key, const void *data, dword size)
{
	dword table[3 * 32];
	byte vector[8] = { 0 }, secret[200], back[200];
	XcKeyTable_36d1fa(cipher, table, key);
	XcBlockCryptCBC_36d1f4(cipher, size, secret, data, table, 1, vector);
	tell(what, secret, size);
	memset(vector, 0, sizeof(vector));
	XcBlockCryptCBC_36d1f4(cipher, size, back, secret, table, 0, vector);
	note("and back: %s", memcmp(back, data, size) == 0 ? "the same" : "something else");
}

void cipher_examples()
{
	byte context[0x110], digest[20], data[200], key[24];
	XcSHAInit_2d6f90(context);
	XcSHAUpdate_2d6f8a(context, "abc", 3);
	XcSHAFinal_2d6f84(context, digest);
	tell("SHA-1 of abc", digest, sizeof(digest));
	// in pieces of 1, 2, 3 ... bytes, which end at every place of a block
	fill(data, sizeof(data), 1);
	XcSHAInit_2d6f90(context);
	for (dword at = 0, size = 1; at < sizeof(data); at += size++)
		XcSHAUpdate_2d6f8a(context, data + at, MIN(size, sizeof(data) - at));
	XcSHAFinal_2d6f84(context, digest);
	tell("SHA-1 of 200 bytes", digest, sizeof(digest));

	XcHMAC_2d6f96("Jefe", 4, "what do ya want ", 16, "for nothing?", 12, digest);
	tell("HMAC", digest, sizeof(digest));

	char text[] = "Plaintext";
	XcRC4Key_36d1ee(context, 3, "Key");
	XcRC4Crypt_36d1e8(context, 9, text);
	tell("RC4", text, 9);

	static const byte k_example_key[8] = { 0x13, 0x34, 0x57, 0x79, 0x9b, 0xbc, 0xdf, 0xf1 };
	static const byte k_example_block[8] = { 0x01, 0x23, 0x45, 0x67, 0x89, 0xab, 0xcd, 0xef };
	encrypt_and_back("DES", k_des, k_example_key, k_example_block, sizeof(k_example_block));
	fill(key, sizeof(key), 3);
	XcDESKeyParity_36d200(key, sizeof(key));
	tell("key with odd parity", key, sizeof(key));
	encrypt_and_back("triple DES of 200 bytes", k_triple_des, key, data, sizeof(data));

	// 96 bytes, as in the key exchange of the library
	byte base[96], exponent[96], modulus[96], power[96];
	fill(base, sizeof(base), 5);
	fill(exponent, sizeof(exponent), 9);
	fill(modulus, sizeof(modulus), 0x8b);
	modulus[95] |= 0x80;
	XcModExp_36d206(power, base, exponent, modulus, sizeof(power) / sizeof(dword));
	tell("power", power, sizeof(power));
}
