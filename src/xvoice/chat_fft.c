// Chat codec: Fourier transforms of 64 to 512 real values, with the functions of ipps_lib.h, and what is done with their results. A codec
// calls fft_create_tables before and fft_free_tables after its work; all codecs share the tables.
// @flags /O2 /QIf
#include "chat_codec.h"

void *memset(void *, int, unsigned int);
void *memcpy(void *, const void *, unsigned int);

extern s_fft_spec *g_fft_512;          // forward, and inverse divided by the length
extern s_fft_spec *g_fft_256;
extern s_fft_spec *g_fft_128;
extern s_fft_spec *g_fft_64;
extern s_fft_spec *g_fft_512_plain;    // inverse without division
extern s_fft_spec *g_fft_256_plain;
extern s_fft_spec *g_fft_128_plain;
extern s_fft_spec *g_fft_64_plain;
extern byte *g_fft_work;               // work space for the longest
extern int g_fft_users;

#define k_fft_error_memory (-9)        // what the library's own functions return without memory
#define k_fft_hint 1                   // the last argument of ippsFFTInitAlloc_R_32f, which the library does not use

// Makes `size` as large as the work space that a transform needs.
#define NEED_WORK_OF(spec) \
	result += ippsFFTGetBufSize_R_32f(spec, &need); \
	if (need > size) \
		size = need;

// Transforms `data` of 2^`order` = `size` values with one of the tables, and copies the result back.
#define TRANSFORM(function, spec, size) \
	{ \
		function(data, out, spec, g_fft_work); \
		ippsCopy_16sc(out, data, size + 2); \
	}

// Transforms `data` with the table for `order`, 6 to 9; with another order nothing happens.
#define TRANSFORM_ORDER(function, order, spec_512, spec_256, spec_128, spec_64) \
	if (order == 9) \
		TRANSFORM(function, spec_512, 512) \
	else if (order == 8) \
		TRANSFORM(function, spec_256, 256) \
	else if (order == 7) \
		TRANSFORM(function, spec_128, 128) \
	else if (order == 6) \
		TRANSFORM(function, spec_64, 64)

#define k_work_values 1026             // more than needed: the longest transform here gives 514

// Transforms 2^`order` real values in place, `order` 6 to 9; with another order nothing happens. The result is one complex value
// more than half as many, so `data` must have room for two values more.
// @retail 0x3481c0
void fft_forward(float *data, int order)
{
	float out[k_work_values];

	TRANSFORM_ORDER(ippsFFTFwd_RToCCS_32f, order, g_fft_512, g_fft_256, g_fft_128, g_fft_64)
}

// Transforms a spectrum of fft_forward back into 2^`order` real values, in place. With k_fft_divide_inverse the result is
// divided by their number, with k_fft_no_division it is not. `data` must have room for two values more: they are copied back with the
// samples, but mean nothing.
// @retail 0x3482c0
void fft_inverse(float *data, int order, int division)
{
	float out[k_work_values];

	if (division == k_fft_divide_inverse)
	{
		TRANSFORM_ORDER(ippsFFTInv_CCSToR_32f, order, g_fft_512, g_fft_256, g_fft_128, g_fft_64)
	}
	else
	{
		TRANSFORM_ORDER(ippsFFTInv_CCSToR_32f, order, g_fft_512_plain, g_fft_256_plain, g_fft_128_plain, g_fft_64_plain)
	}
}

// Makes the tables of the transforms, once for all codecs, and counts their users. Returns 0, or not 0 if something failed;
// the caller is counted then, too, and must call fft_free_tables.
// @retail 0x3484d0
int fft_create_tables(void)
{
	int result, size, need;

	if (g_fft_users < 0)
		g_fft_users = 0;
	result = 0;
	if (g_fft_users == 0 || g_fft_512 == 0 || g_fft_256 == 0 || g_fft_128 == 0 || g_fft_64 == 0 || g_fft_512_plain == 0
		|| g_fft_256_plain == 0 || g_fft_128_plain == 0 || g_fft_64_plain == 0)
	{
		result += ippsFFTInitAlloc_R_32f(&g_fft_512, 9, k_fft_divide_inverse, k_fft_hint);
		result += ippsFFTInitAlloc_R_32f(&g_fft_256, 8, k_fft_divide_inverse, k_fft_hint);
		result += ippsFFTInitAlloc_R_32f(&g_fft_128, 7, k_fft_divide_inverse, k_fft_hint);
		result += ippsFFTInitAlloc_R_32f(&g_fft_64, 6, k_fft_divide_inverse, k_fft_hint);
		result += ippsFFTInitAlloc_R_32f(&g_fft_512_plain, 9, k_fft_no_division, k_fft_hint);
		result += ippsFFTInitAlloc_R_32f(&g_fft_256_plain, 8, k_fft_no_division, k_fft_hint);
		result += ippsFFTInitAlloc_R_32f(&g_fft_128_plain, 7, k_fft_no_division, k_fft_hint);
		result += ippsFFTInitAlloc_R_32f(&g_fft_64_plain, 6, k_fft_no_division, k_fft_hint);
		size = 0;
		result += ippsFFTGetBufSize_R_32f(g_fft_512, &size);
		NEED_WORK_OF(g_fft_256)
		NEED_WORK_OF(g_fft_128)
		NEED_WORK_OF(g_fft_64)
		NEED_WORK_OF(g_fft_512_plain)
		NEED_WORK_OF(g_fft_256_plain)
		NEED_WORK_OF(g_fft_128_plain)
		NEED_WORK_OF(g_fft_64_plain)
		g_fft_work = chat_codec_allocate(size, k_chat_memory_shared);
		if (g_fft_work == 0)
			result += k_fft_error_memory;
	}
	g_fft_users++;
	return result;
}

// Counts a user out, and frees the tables when it was the last one.
// @retail 0x348720
void fft_free_tables(void)
{
	g_fft_users--;
	if (g_fft_users < 0)
		g_fft_users = 0;
	if (g_fft_users == 0)
	{
		ippsFFTFree_R_32f(g_fft_512);
		ippsFFTFree_R_32f(g_fft_256);
		ippsFFTFree_R_32f(g_fft_128);
		ippsFFTFree_R_32f(g_fft_64);
		ippsFFTFree_R_32f(g_fft_512_plain);
		ippsFFTFree_R_32f(g_fft_256_plain);
		ippsFFTFree_R_32f(g_fft_128_plain);
		ippsFFTFree_R_32f(g_fft_64_plain);
		chat_codec_free(g_fft_work, k_chat_memory_shared);
		g_fft_512 = 0;
		g_fft_256 = 0;
		g_fft_128 = 0;
		g_fft_64 = 0;
		g_fft_512_plain = 0;
		g_fft_256_plain = 0;
		g_fft_128_plain = 0;
		g_fft_64_plain = 0;
		g_fft_work = 0;
	}
}

// Transforms `count` samples whose middle becomes time 0: the second half is at the beginning, the first one at the end,
// and between them all is 0. `out` gets the spectrum as pairs of real and imaginary part, and needs room for 2^`order` + 2
// values.
// @retail 0x3497e0
void fft_centered(const float *in, int count, float *out, int order)
{
	int half = count >> 1;
	int size = 1 << order;

	memcpy(out + size - half, in, half * sizeof(float));
	memcpy(out, in + half, (count - half) * sizeof(float));
	memset(out + (count - half), 0, (size - count) * sizeof(float));
	fft_forward(out, order);
}

// Splits pairs into two vectors: the first values of all pairs and the second ones.
// @retail 0x349970
void pairs_split(const float *in, float *first, float *second, int count)
{
	for (; count > 0; count--)
	{
		*first++ = *in++;
		*second++ = *in++;
	}
}

// Gives the energy at each frequency of a spectrum whose real and imaginary parts are two vectors.
// @retail 0x357060
void spectrum_energies(const float *real, const float *imaginary, int count, float *out)
{
	for (; count > 0; count--)
	{
		*out++ = *real * *real + *imaginary * *imaginary;
		real++;
		imaginary++;
	}
}

// Gives the energy at each frequency of a spectrum of complex values, as pairs.
// @retail 0x357120
void spectrum_energies_of_pairs(const float *in, int count, float *out)
{
	for (; count > 0; count--)
	{
		*out++ = in[0] * in[0] + in[1] * in[1];
		in += 2;
	}
}
