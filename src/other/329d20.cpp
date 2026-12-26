// Heap library: the default source of memory areas, the virtual memory of the machine.
// @flags /O2 /GX
#include "other_lib.h"

extern "C"
{
	void *__stdcall VirtualAlloc(void *address, dword size, dword type, dword protect);
	int __stdcall VirtualFree(void *address, dword size, dword type);
}

long data_480ef0;                       // the page size, once somebody asked for it

c_area_source::c_area_source()
{
}

void c_area_source::delete_area_329d30(void *address, long, bool)
{
	if (!VirtualFree(address, 0, 0x8000))
		report_failure_32ae60("Delete fails in DeleteArea", true);
}

long c_area_source::get_page_size_329d60()
{
	if (data_480ef0 <= 0)
		data_480ef0 = 0x1000;
	return data_480ef0;
}

// an area aligned beyond a page: reserve more than needed, give it back, take the aligned part of it
void *c_area_source::new_area_329d80(long alignment_mask, long size, bool)
{
	if (alignment_mask > get_page_size_329d60())
	{
		void *address = VirtualAlloc(0, alignment_mask + size, 0x2000, 4);
		while (address != 0)
		{
			if (!VirtualFree(address, 0, 0x8000))
				break;
			void *result = VirtualAlloc((void *)(((long)address + alignment_mask) & ~alignment_mask), size, 0x3000, 4);
			if (result != 0)
				return result;
			address = VirtualAlloc(0, alignment_mask + size, 0x2000, 4);
		}
		return 0;
	}
	return VirtualAlloc(0, size, 0x1000, 4);
}

c_area_source::~c_area_source()
{
}
