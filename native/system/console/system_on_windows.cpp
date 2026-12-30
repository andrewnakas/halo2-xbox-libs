// What this console asks of Windows: memory at certain addresses, shared with the test, and more than one thread inside of one. Begin with
// open_shared_memory. Addresses above 2 gigabytes are only there for a program that asks for them (--large-address-aware in native/build.py), on a Windows
// with 64 bits.
#include <stdio.h>
#include "console.h"
#include "registers.h"
#include "windows_functions.h"

void free_addresses(char **) {}                // the addresses that the console needs are free from the start

extern "C" { extern IMAGE_DOS_HEADER __ImageBase; }        // from the linker
size_t first_address() { return (size_t)&__ImageBase; }

// ---- memory

static HANDLE g_shared;                        // the file with the memory of the console

void open_shared_memory(const char *path)
{
	HANDLE file = CreateFileA(path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, 0, OPEN_EXISTING, 0, 0);
	g_shared = CreateFileMappingA(file, 0, PAGE_READWRITE, 0, 0, 0);
	if (g_shared == 0)
		stop_with("the shared file cannot be opened: error", GetLastError());
}

static void *share(void *place, dword size, dword offset) { return MapViewOfFileEx(g_shared, FILE_MAP_ALL_ACCESS, 0, offset, size, place); }

// Windows cannot put a file in place of pages of a running program. So the variables stay where they are, and a copy of them is in the file: it is made anew
// before each message to the test, and read back after each message from it. The same goes for memory of a chip that does not begin at a multiple of 64 KB,
// because there Windows shows no file.
enum { k_most_pieces = 64 };
static struct { byte *place; dword size; void *copy; } g_variables[k_most_pieces];
static dword g_variables_count;

void share_variables(byte *place, dword size, dword offset)
{
	if (g_variables_count == k_most_pieces)
		stop_with("too many pieces of memory with variables:", k_most_pieces);
	g_variables[g_variables_count].place = place;
	g_variables[g_variables_count].size = size;
	g_variables[g_variables_count++].copy = share(0, size, offset);
	open_pages((size_t)place, size, true);     // pages with constants, too, because the test writes what is compared
}

bool share_memory(void *place, dword size, dword offset)
{
	if ((size_t)place % k_block == 0)
		return share(place, size, offset) == place;
	if (!take_pages((size_t)place, size))
		return false;
	share_variables((byte *)place, size, offset);
	memcpy(place, g_variables[g_variables_count - 1].copy, size);          // the test can have put something there already
	return true;
}

// Copies all pages with variables in one direction. A page that is closed because it is watched is opened for that.
static void copy_variables(bool to_file)
{
	for (dword i = 0; i < g_variables_count; i++)
		for (dword at = 0; at < g_variables[i].size; at += k_page)
		{
			byte *page = g_variables[i].place + at;
			byte *copy = (byte *)g_variables[i].copy + at;
			bool is_closed = page_is_watched((size_t)page);

			if (is_closed)
				open_pages((size_t)page, k_page, true);
			if (to_file)
				memcpy(copy, page, k_page);
			else
				memcpy(page, copy, k_page);
			if (is_closed)
				open_pages((size_t)page, k_page, false);
		}
}

void variables_to_file() { copy_variables(true); }
void variables_from_file() { copy_variables(false); }

bool make_code_page(void *place) { return VirtualAlloc(place, k_page, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE) == place; }

// ---- threads

// A thread of the console is a fiber: Windows changes from one to another when it is told to. Each has a stack from Windows, and leaves it at once for the
// one that the console gives it.
static struct { void *fiber, *stack_end; void (*begin)(); } g_fibers[k_most_threads];

static void CALLBACK begin_on_stack(void *thread)
{
	const auto &own = g_fibers[(size_t)thread];
#ifdef __i386__
	__asm__ __volatile__("mov %0, %%esp\n call *%1" : : "r"(own.stack_end), "r"(own.begin));
#else
	__asm__ __volatile__("mov %0, %%rsp\n sub $32, %%rsp\n call *%1" : : "r"(own.stack_end), "r"(own.begin));      // 32 bytes belong to each function called
#endif
}

void make_context(dword thread, void *stack, dword size, void (*begin)())
{
	g_fibers[thread].stack_end = (byte *)stack + size;
	g_fibers[thread].begin = begin;
	g_fibers[thread].fiber = CreateFiber(0, begin_on_stack, (void *)(size_t)thread);
}

void change_context(dword from, dword to)
{
	if (g_fibers[from].fiber == 0)             // this program itself, before it changes for the first time
		g_fibers[from].fiber = ConvertThreadToFiber(0);
	SwitchToFiber(g_fibers[to].fiber);
}

extern "C" { extern const IMAGE_TLS_DIRECTORY _tls_used; extern ULONG _tls_index; }        // from the C library: where the first values are, and the number

// The variables of which a thread has its own: Windows keeps the address in the record of the thread, at 2c, with 64 bits at 58, in a table for all parts of
// the program.
s_own_variables own_variables()
{
	byte **blocks;
#ifdef __i386__
	__asm__("movl %%fs:0x2c, %0" : "=r"(blocks));
#else
	__asm__("movq %%gs:0x58, %0" : "=r"(blocks));
#endif
	s_own_variables own = { blocks[_tls_index], (dword)(_tls_used.EndAddressOfRawData - _tls_used.StartAddressOfRawData) + _tls_used.SizeOfZeroFill };
	return own;
}
