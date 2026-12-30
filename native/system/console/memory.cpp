// The memory of the console at its own addresses, on Linux and x86, and the registers of the chips, about which the test is asked. Begin with map_memory.
// How each access to a register is noticed stands in native/console/registers.cpp.
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <unistd.h>
#include "console.h"
#include "registers.h"

// Tells the test of an access. Returns the answer.
static dword tell(e_message kind, dword address, dword size = 0, dword value = 0)
{
	s_message message = { kind, 0, { address, size, value } };
	return ask_test(&message);
}

dword register_read(dword address, dword size) { return tell(_message_read, address, size); }
void register_written(dword address, dword size, dword value) { tell(_message_write, address, size, value); }
void memory_looked_at(dword address) { tell(_message_look, address); }

static void stop_because_of(dword address)
{
	fprintf(stderr, "the memory at %08x is not free\n", (unsigned)address);
	_exit(2);
}

// Puts memory at an address: a part of the file, or with file = -1 memory of its own. Ends the program if something else is there.
static void map(dword address, dword size, int protection, int file, dword offset)
{
	int flags = MAP_FIXED_NOREPLACE | (file < 0 ? MAP_PRIVATE | MAP_ANONYMOUS : MAP_SHARED);
	if (mmap((void *)address, size, protection, flags, file, offset) != (void *)address)
		stop_because_of(address);
}

// Shares pages of this program with the test: writes what they hold to the file, and puts the file in their place. Where nothing is yet, as in the memory of a
// chip or in a page with variables of the game alone, the file gives zeros.
static void share(dword address, dword end, int file, dword offset)
{
	bool good = true;
	for (dword page = address; page < end; page += k_page)
		good = good && (pwrite(file, (void *)page, k_page, offset + page - address) == k_page || errno == EFAULT);
	if (!good || mmap((void *)address, end - address, PROT_READ | PROT_WRITE, MAP_FIXED | MAP_SHARED, file, offset) != (void *)address)
	{
		fprintf(stderr, "the memory at %08x cannot be shared\n", (unsigned)address);
		_exit(2);
	}
}

// A function of the game is asked for by the library. `number` says which; the arguments are those of the library.
extern "C" __attribute__((used)) dword callback_called(dword number, dword a, dword b, dword c, dword d, dword e)
{
	return ask("callback", number, a, b, c, d, e);
}

// Each entry at k_callback_address brings its number in eax and comes here. On the stack are the way back and the arguments. The 4 bytes more are there
// because Linux wants the stack at a multiple of 16 bytes at each call.
__asm__(".text\ncallback_entry:\n sub $4, %esp\n push 24(%esp)\n push 24(%esp)\n push 24(%esp)\n push 24(%esp)\n push 24(%esp)\n"
	" push %eax\n call callback_called\n add $28, %esp\n ret\n");
extern "C" void callback_entry();

// Writes the entries of the game's functions, k_callback_count of them.
static void make_callbacks()
{
	map(k_callback_address, k_page, PROT_READ | PROT_WRITE | PROT_EXEC, -1, 0);
	for (dword i = 0; i < k_callback_count; i++)
	{
		byte *entry = (byte *)k_callback_address + i * 16;
		entry[0] = 0xb8;                                          // mov eax, i
		*(dword *)(entry + 1) = i;
		entry[5] = 0xe9;                                          // jmp callback_entry
		*(dword *)(entry + 6) = (dword)callback_entry - (dword)(entry + 10);
	}
}

void map_memory(int file, int count, char **more)
{
	static const struct { dword address, size; } k_regions[] = { { k_physical_address, k_physical_size }, { k_heap_address, k_heap_size },
		{ k_stacks_address, k_most_threads * k_stack_size }, { k_processor_address, k_processor_size }, { k_executable_address, k_executable_size } };
	dword offset = 0;
	for (const auto &region : k_regions)
	{
		map(region.address, region.size, PROT_READ | PROT_WRITE, file, offset);
		offset += region.size;
	}
	notice_on_stack((void *)(k_stacks_address + k_stack_of_chips * k_stack_size), k_stack_size);
	for (int i = 0; i < count; i++)
	{
		char kind[16];
		unsigned address, end;
		if (sscanf(more[i], "%15[a-z]:%x-%x", kind, &address, &end) != 3)
			_exit(2);
		if (strcmp(kind, "mirror") == 0)
			map(address, end - address, PROT_READ | PROT_WRITE, file, 0);
		else if (strcmp(kind, "registers") == 0)
		{
			if (!map_registers(address, end - address))
				stop_because_of(address);
		}
		else
		{
			share(address, end, file, offset);
			offset += end - address;
		}
	}
	make_callbacks();
}
