// The sound library: physical addresses of memory, page by page. Another source file in retail: its callers do not look inside.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"

// physical address, offset in the page, and how much follows without a gap
dword __stdcall function_384588(void *address, dword size, dword *offset, dword *contiguous)
{
	dword physical = MmGetPhysicalAddress(address);
	dword in_page = (dword)address & 0xfff;
	if (offset)
		*offset = in_page;
	if (contiguous)
	{
		dword n = 0x1000 - in_page;
		while (n < size && physical + n == MmGetPhysicalAddress((byte *)address + n))
			n += 0x1000;
		if (n >= size)
			n = size;
		*contiguous = n;
	}
	return physical;
}

// takes the next page of a piece of memory
dword __stdcall function_3845ff(void **address, dword *size, dword *used)
{
	dword offset;
	dword physical = function_384588(*address, *size, &offset, 0);
	dword n = 0x1000 - offset;
	if (n >= *size)
		n = *size;
	*(byte **)address += n;
	*size -= n;
	if (used)
		*used = n;
	return physical;
}
