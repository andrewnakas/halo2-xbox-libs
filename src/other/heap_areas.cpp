// Heap library: the usual source of memory, areas of the virtual memory of the machine. A heap calls it through its table of
// virtual functions, so a program can give it another source, as the game does. Begin with new_area.
// @flags /O2 /GX
#include "other_lib.h"

#define MEM_COMMIT 0x1000
#define MEM_RESERVE 0x2000
#define MEM_RELEASE 0x8000
#define PAGE_READWRITE 4

extern "C"
{
	void *__stdcall VirtualAlloc(void *address, size_t size, dword type, dword protect);
	int __stdcall VirtualFree(void *address, size_t size, dword type);
}

long g_heap_area_page_size;            // 0 before the first call of get_page_size

// @symbol ??_7c_area_source@@6B@ 0x41661c

// Constructs the source. There is nothing to set up.
// @symbol ??0c_area_source@@QAE@XZ 0x329d20
c_area_source::c_area_source()
{
}

// Gives an area back, all of it: neither the size nor `for_page` is used. A failure is reported. As in the original ~c_front_end
// does not name the beginning of the area with its parts but a place 0x24 bytes behind it (`caches`, not thread_safe), so that a
// source has to round the address down; the one of the game does.
// @retail 0x329d30
void c_area_source::delete_area(void *address, long, bool)
{
	if (!VirtualFree(address, 0, MEM_RELEASE))
		report_failure("Delete fails in DeleteArea", true);
}

// Returns the size of a page, 0x1000 bytes.
// @retail 0x329d60
long c_area_source::get_page_size()
{
	if (g_heap_area_page_size <= 0)
		g_heap_area_page_size = k_kernel_page_size;
	return g_heap_area_page_size;
}

// Gets an area of at least `size` bytes whose address is a multiple of alignment_mask + 1, a power of two. If that is more than a page, it
// reserves an area that is long enough to have an aligned part, gives it back, and gets the aligned part alone. If that fails, for example
// because another thread has taken the place meanwhile, it begins again. Returns 0 if there is no memory, or in the second case if no
// addresses are free or the first area cannot be given back. As in the original it never returns if there are free addresses, but no memory
// for them: each round then reserves an area, gives it back, and cannot get the aligned part; the game's heap does not come here, because it
// has a source of its own.
// @retail 0x329d80
void *c_area_source::new_area(long alignment_mask, long size, bool)
{
	if (alignment_mask > get_page_size())
	{
		void *reserved = VirtualAlloc(0, alignment_mask + size, MEM_RESERVE, PAGE_READWRITE);
		while (reserved != 0)
		{
			if (!VirtualFree(reserved, 0, MEM_RELEASE))
				break;
			void *aligned = (void *)(((size_t)reserved + alignment_mask) & ~alignment_mask);
			void *result = VirtualAlloc(aligned, size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
			if (result != 0)
				return result;
			reserved = VirtualAlloc(0, alignment_mask + size, MEM_RESERVE, PAGE_READWRITE);
		}
		return 0;
	}
	return VirtualAlloc(0, size, MEM_COMMIT, PAGE_READWRITE);
}

// Has nothing to do; areas that were not given back stay. The compiler makes the second symbol, which also frees the object.
// @symbol ??1c_area_source@@UAE@XZ 0x329e10
// @symbol ??_Gc_area_source@@UAEPAXI@Z 0x329e20
c_area_source::~c_area_source()
{
}
