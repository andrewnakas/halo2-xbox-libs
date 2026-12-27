// Heap library: the usual source of memory: areas of the virtual memory of the machine. A heap calls it through its table of
// virtual functions, so a program can give it another source, as the game does.
// @flags /O2 /GX
#include "other_lib.h"

#define MEM_COMMIT 0x1000
#define MEM_RESERVE 0x2000
#define MEM_RELEASE 0x8000
#define PAGE_READWRITE 4

extern "C"
{
	void *__stdcall VirtualAlloc(void *address, dword size, dword type, dword protect);
	int __stdcall VirtualFree(void *address, dword size, dword type);
}

long g_heap_area_page_size;

// @symbol ??_7c_area_source@@6B@ 0x41661c

// Needs nothing.
// @symbol ??0c_area_source@@QAE@XZ 0x329d20
c_area_source::c_area_source()
{
}

// Gives an area back, all of it: neither the size nor `commit` is used. A failure is reported.
// @retail 0x329d30
void c_area_source::delete_area(void *address, long, bool)
{
	if (!VirtualFree(address, 0, MEM_RELEASE))
		report_failure("Delete fails in DeleteArea", true);
}

// The size of a page, 0x1000 bytes.
// @retail 0x329d60
long c_area_source::get_page_size()
{
	if (g_heap_area_page_size <= 0)
		g_heap_area_page_size = 0x1000;
	return g_heap_area_page_size;
}

// Gets an area of at least `size` bytes; alignment_mask is the alignment less 1. For more than a page it reserves too much,
// gives that back, and takes the aligned part of it; if another thread was faster there, it tries again. Returns 0 if there is
// no memory.
// @retail 0x329d80
void *c_area_source::new_area(long alignment_mask, long size, bool)
{
	if (alignment_mask > get_page_size())
	{
		void *address = VirtualAlloc(0, alignment_mask + size, MEM_RESERVE, PAGE_READWRITE);
		while (address != 0)
		{
			if (!VirtualFree(address, 0, MEM_RELEASE))
				break;
			void *result = VirtualAlloc((void *)(((long)address + alignment_mask) & ~alignment_mask), size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
			if (result != 0)
				return result;
			address = VirtualAlloc(0, alignment_mask + size, MEM_RESERVE, PAGE_READWRITE);
		}
		return 0;
	}
	return VirtualAlloc(0, size, MEM_COMMIT, PAGE_READWRITE);
}

// Nothing to do; areas that nobody gave back stay. The compiler makes the second symbol, which also frees the object.
// @symbol ??1c_area_source@@UAE@XZ 0x329e10
// @symbol ??_Gc_area_source@@UAEPAXI@Z 0x329e20
c_area_source::~c_area_source()
{
}
