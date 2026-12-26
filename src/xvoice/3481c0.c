// Low-rate speech codec: real Fourier transforms of 64 to 512 values and their tables.
// @flags /O2 /QIf
#include "nelly_lib.h"

int __stdcall ippsFFTFwd_RToCCS_32f(const float *in, float *out, const void *table, byte *work);
int __stdcall ippsFFTInv_CCSToR_32f(const float *in, float *out, const void *table, byte *work);
int __stdcall ippsCopy_16sc(const void *in, void *out, int count);
int __stdcall ippsFFTInitAlloc_R_32f(void **table, int order, int flag, int hint);
int __stdcall ippsFFTGetBufSize_R_32f(const void *table, int *size);
int __stdcall ippsFFTFree_R_32f(void *table);

extern void *data_4847e4;       // forward, and backward without a factor: 512, 256, 128 and 64 values
extern void *data_4847e8;
extern void *data_4847ec;
extern void *data_4847f0;
extern void *data_4847f4;       // backward
extern void *data_4847f8;
extern void *data_4847fc;
extern void *data_484800;
extern byte *data_484804;       // work space
extern int data_484808;         // users

void ippNellyRealFft(float *data, int order)
{
	float out[1026];

	if (order == 9)
	{
		ippsFFTFwd_RToCCS_32f(data, out, data_4847e4, data_484804);
		ippsCopy_16sc(out, data, 512 + 2);
	}
	else if (order == 8)
	{
		ippsFFTFwd_RToCCS_32f(data, out, data_4847e8, data_484804);
		ippsCopy_16sc(out, data, 256 + 2);
	}
	else if (order == 7)
	{
		ippsFFTFwd_RToCCS_32f(data, out, data_4847ec, data_484804);
		ippsCopy_16sc(out, data, 128 + 2);
	}
	else if (order == 6)
	{
		ippsFFTFwd_RToCCS_32f(data, out, data_4847f0, data_484804);
		ippsCopy_16sc(out, data, 64 + 2);
	}
}

void ippNellyRealInverseFft(float *data, int order, int flag)
{
	float out[1026];

	if (flag == 2)
	{
		if (order == 9)
		{
			ippsFFTInv_CCSToR_32f(data, out, data_4847e4, data_484804);
			ippsCopy_16sc(out, data, 512 + 2);
		}
		else if (order == 8)
		{
			ippsFFTInv_CCSToR_32f(data, out, data_4847e8, data_484804);
			ippsCopy_16sc(out, data, 256 + 2);
		}
		else if (order == 7)
		{
			ippsFFTInv_CCSToR_32f(data, out, data_4847ec, data_484804);
			ippsCopy_16sc(out, data, 128 + 2);
		}
		else if (order == 6)
		{
			ippsFFTInv_CCSToR_32f(data, out, data_4847f0, data_484804);
			ippsCopy_16sc(out, data, 64 + 2);
		}
	}
	else
	{
		if (order == 9)
		{
			ippsFFTInv_CCSToR_32f(data, out, data_4847f4, data_484804);
			ippsCopy_16sc(out, data, 512 + 2);
		}
		else if (order == 8)
		{
			ippsFFTInv_CCSToR_32f(data, out, data_4847f8, data_484804);
			ippsCopy_16sc(out, data, 256 + 2);
		}
		else if (order == 7)
		{
			ippsFFTInv_CCSToR_32f(data, out, data_4847fc, data_484804);
			ippsCopy_16sc(out, data, 128 + 2);
		}
		else if (order == 6)
		{
			ippsFFTInv_CCSToR_32f(data, out, data_484800, data_484804);
			ippsCopy_16sc(out, data, 64 + 2);
		}
	}
}

int ippNellyInitRealFft(void)
{
	int result, size, need;

	if (data_484808 < 0)
		data_484808 = 0;
	result = 0;
	if (data_484808 == 0 || data_4847e4 == 0 || data_4847e8 == 0 || data_4847ec == 0 || data_4847f0 == 0 || data_4847f4 == 0
		|| data_4847f8 == 0 || data_4847fc == 0 || data_484800 == 0)
	{
		result += ippsFFTInitAlloc_R_32f(&data_4847e4, 9, 2, 1);
		result += ippsFFTInitAlloc_R_32f(&data_4847e8, 8, 2, 1);
		result += ippsFFTInitAlloc_R_32f(&data_4847ec, 7, 2, 1);
		result += ippsFFTInitAlloc_R_32f(&data_4847f0, 6, 2, 1);
		result += ippsFFTInitAlloc_R_32f(&data_4847f4, 9, 8, 1);
		result += ippsFFTInitAlloc_R_32f(&data_4847f8, 8, 8, 1);
		result += ippsFFTInitAlloc_R_32f(&data_4847fc, 7, 8, 1);
		result += ippsFFTInitAlloc_R_32f(&data_484800, 6, 8, 1);
		size = 0;
		result += ippsFFTGetBufSize_R_32f(data_4847e4, &size);
		result += ippsFFTGetBufSize_R_32f(data_4847e8, &need);
		if (need > size)
			size = need;
		result += ippsFFTGetBufSize_R_32f(data_4847ec, &need);
		if (need > size)
			size = need;
		result += ippsFFTGetBufSize_R_32f(data_4847f0, &need);
		if (need > size)
			size = need;
		result += ippsFFTGetBufSize_R_32f(data_4847f4, &need);
		if (need > size)
			size = need;
		result += ippsFFTGetBufSize_R_32f(data_4847f8, &need);
		if (need > size)
			size = need;
		result += ippsFFTGetBufSize_R_32f(data_4847fc, &need);
		if (need > size)
			size = need;
		result += ippsFFTGetBufSize_R_32f(data_484800, &need);
		if (need > size)
			size = need;
		data_484804 = NCISysAlloc(size, 0x24);
		if (data_484804 == 0)
			result -= 9;
	}
	data_484808++;
	return result;
}

void ippNellyFreeRealFft(void)
{
	data_484808--;
	if (data_484808 < 0)
		data_484808 = 0;
	if (data_484808 == 0)
	{
		ippsFFTFree_R_32f(data_4847e4);
		ippsFFTFree_R_32f(data_4847e8);
		ippsFFTFree_R_32f(data_4847ec);
		ippsFFTFree_R_32f(data_4847f0);
		ippsFFTFree_R_32f(data_4847f4);
		ippsFFTFree_R_32f(data_4847f8);
		ippsFFTFree_R_32f(data_4847fc);
		ippsFFTFree_R_32f(data_484800);
		NCISysFree(data_484804, 0x24);
		data_4847e4 = 0;
		data_4847e8 = 0;
		data_4847ec = 0;
		data_4847f0 = 0;
		data_4847f4 = 0;
		data_4847f8 = 0;
		data_4847fc = 0;
		data_484800 = 0;
		data_484804 = 0;
	}
}
