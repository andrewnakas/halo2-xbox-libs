// The cipher of the effects images: begin with decrypt_image_part. Each byte is mixed with a secret key, with a start vector (bytes
// that differ from part to part, so that equal parts look different), and with a stream of random numbers that begins at the key.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"

#define k_key_rounds 80            // this many numbers of the key stream are made before one is the key

extern qword g_key_stream;         // the last number of the key stream

// Makes the next number of the key stream, a shift register of 64 bits, and copies its first `size` bytes to `out`, if that is
// not null. A seed other than 0 starts the stream over.
// @retail 0x383e79
void __stdcall key_stream_next(qword seed, void *out, dword size)
{
	if (!seed)
	{
		((dword *)&seed)[1] = ((dword *)&g_key_stream)[1];
		((dword *)&seed)[0] = ((dword *)&g_key_stream)[0];
	}
	// the bits move down by one place, and bits 0, 2, 3 and 63 together (exclusive or) make the new highest one
	g_key_stream = (((((seed << 2) ^ seed) << 1 ^ seed) << 60 ^ seed) & 0x8000000000000000) | seed >> 1;
	if (out)
		memcpy(out, &g_key_stream, size);
}

// Makes the key that all effects images are encrypted with, k_cipher_key_size bytes.
// @retail 0x383ef2
void __stdcall make_image_key(void *key)
{
	key_stream_next(0x7fa49bca49de12ba, 0, 0);
	for (long i = k_key_rounds; i != 0; i--)
		key_stream_next(0, key, k_cipher_key_size);
}

// Decrypts a part of an effects image of `size` bytes. The start vector comes from `vector`. With `vector_in_data` it comes from
// the first 8 bytes of the data, mixed with the key: `vector`, if it is not null, then receives it, and only the other bytes go to
// `out`. Returns 0, or -1 if the start vector has to come from `vector` and that is null.
// @retail 0x383f1f
long __stdcall decrypt_image_part(void *vector, byte *in, dword size, byte *out, long vector_in_data)
{
	byte key[k_cipher_key_size];
	byte state[k_cipher_vector_size];
	dword i;
	make_image_key(key);
	if (vector_in_data)
	{
		for (i = 0; i < k_cipher_vector_size; i++)
			state[i] = in[i] ^ key[i];
		if (vector)
			*(qword *)vector = *(qword *)state;
	}
	else
	{
		if (!vector)
			return -1;
		*(qword *)state = *(qword *)vector;
	}
	key_stream_next(*(qword *)key, 0, 0);
	if (vector_in_data)
	{
		in += k_cipher_vector_size;
		size -= k_cipher_vector_size;
	}
	for (i = 0; i < size; i++)
	{
		byte random;
		byte value = in[i] - state[i % k_cipher_vector_size] * key[i % k_cipher_key_size];
		byte key_byte = key[i % k_cipher_key_size];
		key_stream_next(0, &random, 1);
		out[i] = key_byte ^ random ^ value;
	}
	return 0;
}
