// Physical addresses of memory, page by page: begin with physical_run. These functions are in a file of their own because the
// compiler must not see them when it compiles their callers in the other files.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"

// Returns the physical address of a piece of memory of `size` bytes. `offset` gets where in its page it begins, and `contiguous`
// how many of its bytes lie one after the other in the physical memory; both may be null.
// @retail 0x384588
dword __stdcall physical_run(void *address, dword size, dword *offset, dword *contiguous)
{
	dword physical = MmGetPhysicalAddress(address);
	dword in_page = ADDRESS_BITS(address, k_page_mask);
	if (offset)
		*offset = in_page;
	if (contiguous)
	{
		dword n = PAGE_SIZE - in_page;
		while (n < size && physical + n == MmGetPhysicalAddress((byte *)address + n))
			n += PAGE_SIZE;
		if (n >= size)
			n = size;
		*contiguous = n;
	}
	return physical;
}

// Returns the physical address of a piece of memory and takes its first page off: `address` moves to the next page, or to the end
// if that comes first, and `size` becomes smaller by as many bytes. `used`, which may be null, gets their number.
// @retail 0x3845ff
dword __stdcall physical_next_page(void **address, dword *size, dword *used)
{
	dword offset;
	dword physical = physical_run(*address, *size, &offset, 0);
	dword n = PAGE_SIZE - offset;
	if (n >= *size)
		n = *size;
	*(byte **)address += n;
	*size -= n;
	if (used)
		*used = n;
	return physical;
}
