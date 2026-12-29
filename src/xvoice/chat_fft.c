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

// Makes `size` as large as the work space that a transform needs.
#define NEED_WORK_OF(spec) \
	result += ippsFFTGetBufSize_R_32f(spec, &need); \
	if (need > size) \
		size = need;

// Transforms 2^`order` real values in place, `order` 6 to 9. The result is one complex value more than half as many, so
// `data` must have room for two values more.
// @retail 0x3481c0
void fft_forward(float *data, int order)
{
	float out[1026];

	if (order == 9)
	{
		ippsFFTFwd_RToCCS_32f(data, out, g_fft_512, g_fft_work);
		ippsCopy_16sc(out, data, 512 + 2);
	}
	else if (order == 8)
	{
		ippsFFTFwd_RToCCS_32f(data, out, g_fft_256, g_fft_work);
		ippsCopy_16sc(out, data, 256 + 2);
	}
	else if (order == 7)
	{
		ippsFFTFwd_RToCCS_32f(data, out, g_fft_128, g_fft_work);
		ippsCopy_16sc(out, data, 128 + 2);
	}
	else if (order == 6)
	{
		ippsFFTFwd_RToCCS_32f(data, out, g_fft_64, g_fft_work);
		ippsCopy_16sc(out, data, 64 + 2);
	}
}

// Transforms a spectrum of fft_forward back into 2^`order` real values, in place. With k_fft_divide_inverse the result is
// divided by their number, with k_fft_no_division it is not. `data` must have room for two values more.
// @retail 0x3482c0
void fft_inverse(float *data, int order, int flag)
{
	float out[1026];

	if (flag == k_fft_divide_inverse)
	{
		if (order == 9)
		{
			ippsFFTInv_CCSToR_32f(data, out, g_fft_512, g_fft_work);
			ippsCopy_16sc(out, data, 512 + 2);
		}
		else if (order == 8)
		{
			ippsFFTInv_CCSToR_32f(data, out, g_fft_256, g_fft_work);
			ippsCopy_16sc(out, data, 256 + 2);
		}
		else if (order == 7)
		{
			ippsFFTInv_CCSToR_32f(data, out, g_fft_128, g_fft_work);
			ippsCopy_16sc(out, data, 128 + 2);
		}
		else if (order == 6)
		{
			ippsFFTInv_CCSToR_32f(data, out, g_fft_64, g_fft_work);
			ippsCopy_16sc(out, data, 64 + 2);
		}
	}
	else
	{
		if (order == 9)
		{
			ippsFFTInv_CCSToR_32f(data, out, g_fft_512_plain, g_fft_work);
			ippsCopy_16sc(out, data, 512 + 2);
		}
		else if (order == 8)
		{
			ippsFFTInv_CCSToR_32f(data, out, g_fft_256_plain, g_fft_work);
			ippsCopy_16sc(out, data, 256 + 2);
		}
		else if (order == 7)
		{
			ippsFFTInv_CCSToR_32f(data, out, g_fft_128_plain, g_fft_work);
			ippsCopy_16sc(out, data, 128 + 2);
		}
		else if (order == 6)
		{
			ippsFFTInv_CCSToR_32f(data, out, g_fft_64_plain, g_fft_work);
			ippsCopy_16sc(out, data, 64 + 2);
		}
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
		result += ippsFFTInitAlloc_R_32f(&g_fft_512, 9, k_fft_divide_inverse, 1);
		result += ippsFFTInitAlloc_R_32f(&g_fft_256, 8, k_fft_divide_inverse, 1);
		result += ippsFFTInitAlloc_R_32f(&g_fft_128, 7, k_fft_divide_inverse, 1);
		result += ippsFFTInitAlloc_R_32f(&g_fft_64, 6, k_fft_divide_inverse, 1);
		result += ippsFFTInitAlloc_R_32f(&g_fft_512_plain, 9, k_fft_no_division, 1);
		result += ippsFFTInitAlloc_R_32f(&g_fft_256_plain, 8, k_fft_no_division, 1);
		result += ippsFFTInitAlloc_R_32f(&g_fft_128_plain, 7, k_fft_no_division, 1);
		result += ippsFFTInitAlloc_R_32f(&g_fft_64_plain, 6, k_fft_no_division, 1);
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

// Transforms `count` samples whose middle becomes time 0: the second half stands at the beginning, the first one at the end,
// and between them all is 0. `out` needs room for 2^`order` + 2 values.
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
void pairs_split(const float *in, float *a, float *b, int count)
{
	for (; count > 0; count--)
	{
		*a++ = *in++;
		*b++ = *in++;
	}
}

// Gives the energy at each frequency of a spectrum whose real and imaginary parts are two vectors.
// @retail 0x357060
void spectrum_energies(const float *re, const float *im, int count, float *out)
{
	for (; count > 0; count--)
	{
		*out++ = *re * *re + *im * *im;
		re++;
		im++;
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
