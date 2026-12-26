// Speech codec "wmav": inverse transform of half a spectrum of 128 values.
// @flags /O1 /Oi
#include "wmav_lib.h"

#define COUNT 128

void *memcpy(void *, const void *, unsigned int);
void cFFT(float *a, float *b, int log_count, int inverse);

HRESULT WMAVoiceCcFFT(float *data, word log_count, word inverse)
{
	float im[COUNT];
	float re[COUNT];
	int i, j;

	if (inverse != 1)
		return WMAV_BAD_ARGUMENT;
	if (1 << log_count != COUNT)
		return WMAV_BAD_ARGUMENT;
	re[0] = data[0];
	im[0] = data[1];
	for (i = 2, j = 1; i < COUNT; i += 2, j++)
	{
		re[j] = data[i];
		im[j] = data[i + 1];
		re[COUNT - j] = data[i];
		im[COUNT - j] = -data[i + 1];
	}
	re[COUNT / 2] = data[COUNT];
	im[COUNT / 2] = data[COUNT + 1];
	cFFT(re, im, log_count, 1);
	memcpy(data, re, COUNT * sizeof(float));
	return WMAV_OK;
}

HRESULT wmsCcsFft(float *data, word log_count)
{
	return WMAVoiceCcFFT(data, log_count, 1);
}
