// Speech codec "wmav": memory.
// @flags /O1 /Oi
#include "xl.h"

extern "C"
{
	void *memset(void *, int, unsigned int);
	void *__stdcall function_012280(unsigned int size, dword tag);
	void __stdcall function_0122c0(void *block, dword tag);
}

void *__stdcall XVoiceSysAlloc(unsigned int size, unsigned long tag)
{
	void *result = function_012280(size, tag | 0x21890000);

	if (result != 0)
		memset(result, 0, size);
	return result;
}

void __stdcall XVoiceSysFree(void *block, unsigned long tag)
{
	if (block != 0)
		function_0122c0(block, tag ? tag | 0x21890000 : 0x21892000);
}

extern "C" void *function_33e14b(unsigned int size)
{
	return XVoiceSysAlloc(size, 0x24);
}

extern "C" void function_33e157(void *block)
{
	XVoiceSysFree(block, 0x24);
}
