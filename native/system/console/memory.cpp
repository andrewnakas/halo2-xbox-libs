// The memory of the console in its place, and the registers of the chips, about which the test is asked. Begin with map_memory.
// How each access to a register is noticed stands in native/console/registers.cpp.
#include <stdio.h>
#include "console.h"
#include "registers.h"

// Tells the test of an access. Returns the answer.
static size_t tell(e_message kind, size_t address, dword size = 0, dword value = 0)
{
	s_message message = { kind, 0, { address, size, value } };
	return ask_test(&message);
}

dword register_read(dword address, dword size) { return tell(_message_read, address, size); }
void register_written(dword address, dword size, dword value) { tell(_message_write, address, size, value); }
void memory_looked_at(size_t address) { tell(_message_look, address); }

// Ends the program unless the memory at an address could be put there.
static void stop_unless(bool good, size_t address)
{
	if (!good)
		stop_with("this memory is not free:", address);
}

// ---- functions of the game that the library calls

#if __SIZEOF_POINTER__ == 4
// A function of the game is asked for by the library. `number` says which; the arguments are those of the library.
extern "C" __attribute__((used)) dword callback_called(dword number, dword a, dword b, dword c, dword d, dword e)
{
	return ask("callback", number, a, b, c, d, e);
}

// Each entry at k_callback_address brings its number in a register that no caller uses for something else, and comes here, where it becomes the first argument.
extern "C" void callback_entry() LINKED_AS(callback_entry);
#ifdef __arm__
// The number is in r12, the first four arguments are in r0 to r3, and the fifth is on the stack.
__asm__(".text\n.arm\n" SYMBOL(callback_entry) ":\n push {r3, lr}\n ldr lr, [sp, #8]\n push {r3, lr}\n mov r3, r2\n mov r2, r1\n mov r1, r0\n mov r0, r12\n"
	" bl " SYMBOL(callback_called) "\n add sp, sp, #12\n pop {pc}\n");

static void write_entry(dword *entry, dword number)
{
	entry[0] = 0xe3a0c000 | number;                              // mov r12, number
	entry[1] = 0xe51ff004;                                       // goes to the address that stands behind this instruction
	entry[2] = (dword)callback_entry;
}
#else
// The number is in eax; on the stack are the way back and the arguments. The 4 bytes more are there because Linux wants the stack at a multiple of 16 bytes at
// each call.
__asm__(".text\n" SYMBOL(callback_entry) ":\n sub $4, %esp\n push 24(%esp)\n push 24(%esp)\n push 24(%esp)\n push 24(%esp)\n push 24(%esp)\n"
	" push %eax\n call " SYMBOL(callback_called) "\n add $28, %esp\n ret\n");

static void write_entry(dword *place, dword number)
{
	byte *entry = (byte *)place;
	entry[0] = 0xb8;                                             // mov eax, number
	*(dword *)(entry + 1) = number;
	entry[5] = 0xe9;                                             // jmp callback_entry
	*(dword *)(entry + 6) = (dword)callback_entry - (dword)(entry + 10);
}
#endif

// Writes the entries of the game's functions, k_callback_count of them.
static void make_callbacks()
{
	stop_unless(make_code_page((void *)k_callback_address), k_callback_address);
	for (dword i = 0; i < k_callback_count; i++)
		write_entry((dword *)k_callback_address + i * 4, i);
	__builtin___clear_cache((char *)k_callback_address, (char *)k_callback_address + k_callback_count * 16);
}

size_t program_start() { return 0; }
#else
// One function of this program for each function of the game: only passes on its number and the arguments.
template <int number> size_t callback_entry(size_t a, size_t b, size_t c, size_t d, size_t e) { return ask("callback", number, a, b, c, d, e); }

typedef size_t (*t_callback)(size_t, size_t, size_t, size_t, size_t);
extern "C" { __attribute__((used)) t_callback g_callbacks[k_callback_count]; }     // for the test, which looks here for their addresses

template <int... numbers> static void list_callbacks(s_places<numbers...>)
{
	const t_callback entries[] = { callback_entry<numbers>... };
	memcpy(g_callbacks, entries, sizeof(entries));
}

static void make_callbacks() { list_callbacks(s_places_up_to<k_callback_count>::made()); }

void *callback_at(dword which) { return (void *)g_callbacks[which]; }

bool find_callback(const volatile void *function, dword *which)
{
	for (*which = 0; *which < k_callback_count; ++*which)
		if ((const volatile void *)g_callbacks[*which] == function)
			return true;
	return false;
}

extern "C" byte __executable_start;               // the linker says where the program begins
size_t program_start() { return (size_t)&__executable_start; }
#endif

void map_memory(int count, char **more)
{
	static const struct { dword address, size; } k_regions[] = { { k_physical_address, k_physical_size }, { k_heap_address, k_heap_size },
		{ k_stacks_address, k_most_threads * k_stack_size }, { k_processor_address, k_processor_size }, { k_executable_address, k_executable_size } };
	dword offset = 0;
	for (const auto &region : k_regions)
	{
		stop_unless(share_memory(memory_at(region.address), region.size, offset), region.address);
		offset += IN_THE_FILE(region.size);
	}
	notice_on_stack(memory_at(k_stacks_address + k_stack_of_chips * k_stack_size), k_stack_size);
	for (int i = 0; i < count; i++)
	{
		char kind[16];
		unsigned address, end;
		if (sscanf(more[i], "%15[a-z]:%x-%x", kind, &address, &end) != 3)
			stop_with("this argument has another form, number", i);
		dword size = end - address;
		if (strcmp(kind, "mirror") == 0)
			stop_unless(share_memory(memory_at(address), size, 0), address);
		else if (strcmp(kind, "registers") == 0)
			stop_unless(map_registers(address, size), address);
		else
		{
			if (strcmp(kind, "variables") == 0)
				share_variables((byte *)program_start() + address, size, offset);
			else
				stop_unless(share_memory(strcmp(kind, "records") == 0 ? memory_at(address) : (byte *)(size_t)address, size, offset), address);
			offset += IN_THE_FILE(size);
		}
	}
	make_callbacks();
}
