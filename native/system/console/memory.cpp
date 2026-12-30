// The memory of the console at its own addresses, on Linux and x86. Begin with map_memory.
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <ucontext.h>
#include <unistd.h>
#include "console.h"

enum { k_page = 4096, k_was_write = 2 };

// The library has touched an address where nothing is. Ends the program, with a line that says where.
static void touched(int, siginfo_t *info, void *context)
{
	greg_t *registers = ((ucontext_t *)context)->uc_mcontext.gregs;
	fprintf(stderr, "the library %s the address %08x, where nothing is, at %08x\n", registers[REG_ERR] & k_was_write ? "writes to" : "reads",
		(dword)info->si_addr, (dword)registers[REG_EIP]);
	_exit(3);
}

// Puts memory at an address: a part of the file, or with file = -1 memory of its own. Ends the program if something else is there.
static void map(dword address, dword size, int protection, int file, dword offset)
{
	int flags = MAP_FIXED_NOREPLACE | (file < 0 ? MAP_PRIVATE | MAP_ANONYMOUS : MAP_SHARED);
	if (mmap((void *)address, size, protection, flags, file, offset) != (void *)address)
	{
		fprintf(stderr, "the memory at %08x is not free\n", address);
		_exit(2);
	}
}

// Shares pages of this program with the test: writes what they hold to the file, and puts the file in their place. A page can also hold only variables that
// this program does not have, those of the game or of another library: then nothing is there yet, and the file gives it zeros.
static void share(dword address, dword end, int file, dword offset)
{
	bool good = true;
	for (dword page = address; page < end; page += k_page)
		good = good && (pwrite(file, (void *)page, k_page, offset + page - address) == k_page || errno == EFAULT);
	if (!good || mmap((void *)address, end - address, PROT_READ | PROT_WRITE, MAP_FIXED | MAP_SHARED, file, offset) != (void *)address)
	{
		fprintf(stderr, "the variables at %08x cannot be shared\n", address);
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

// Has Linux call `touched`, on a stack of its own.
static void watch_addresses()
{
	static char stack[0x10000];
	stack_t place = {};
	struct sigaction action = {};

	place.ss_sp = stack;
	place.ss_size = sizeof(stack);
	sigaltstack(&place, 0);
	action.sa_flags = SA_SIGINFO | SA_ONSTACK;
	action.sa_sigaction = touched;
	sigaction(SIGSEGV, &action, 0);
}

void map_memory(int file, int count, char **pages)
{
	static const struct { dword address, size; } k_regions[] = { { k_physical_address, k_physical_size }, { k_heap_address, k_heap_size },
		{ k_stacks_address, k_most_threads * k_stack_size }, { k_processor_address, k_processor_size }, { k_executable_address, k_executable_size } };
	dword offset = 0;
	for (const auto &region : k_regions)
	{
		map(region.address, region.size, PROT_READ | PROT_WRITE, file, offset);
		offset += region.size;
	}
	for (int i = 0; i < count; i++)
	{
		char *rest;
		dword address = strtoul(pages[i], &rest, 16), end = strtoul(rest + 1, 0, 16);
		share(address, end, file, offset);
		offset += end - address;
	}
	make_callbacks();
	watch_addresses();
}
