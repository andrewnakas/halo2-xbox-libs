// SCMR3200 speech codec: memory, and the quantizer of the gain.
// @flags /O2
#include "nelly_lib.h"

void *__cdecl memset(void *, int, unsigned int);
void *__stdcall function_012280(dword size, dword tag);
void __stdcall function_0122c0(void *pointer, dword tag);
int ScalarQuant(float value, const float *table, int count);
float ScalarLUT(const float *table, int count, int index);
extern const float data_4188b8[64];

void *NCISysAlloc(dword size, dword tag)
{
	void *result = function_012280(size, tag | 0x21890000);

	if (result != 0)
		memset(result, 0, size);
	return result;
}

void NCISysFree(void *pointer, dword tag)
{
	if (pointer != 0)
		function_0122c0(pointer, tag ? tag | 0x21890000 : 0x21892000);
}

int QuanGainSC3(float gain)
{
	return ScalarQuant(gain, data_4188b8, 64);
}

float UnQuanGainSC3(int index)
{
	return ScalarLUT(data_4188b8, 64, index);
}
