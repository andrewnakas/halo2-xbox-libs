// Notices each access of a library to the registers of a chip and each look at watched memory, on an ARM under Linux: what registers.cpp does on an x86. Begin
// with map_registers.
//
// Nobody may touch these pages. When the library does it all the same, Linux calls `touched`. For a register that does in place of the processor what the
// instruction would do: it loads a number from the console, or tells the console what is stored, and the library goes on behind the instruction. Watched memory
// is real memory: there it opens the page and puts a breakpoint behind the instruction, and `instruction_done` closes the page again.
#if defined(__aarch64__) || defined(__arm__)
#include <stdio.h>
#include "linux_functions.h"
#include "registers.h"

enum { k_most_places = 4 };
struct s_place { size_t address; dword size; };
static s_place g_registers[k_most_places], g_watched[k_most_places];

// Whether an address lies in one of these places.
static bool is_in(const s_place (&places)[k_most_places], size_t address)
{
	for (const s_place &place : places)
		if (address - place.address < place.size)
			return true;
	return false;
}

// The place that begins at this address; 0 finds one that is free.
static s_place *find_place(s_place (&places)[k_most_places], size_t address)
{
	for (s_place &place : places)
		if (place.address == address)
			return &place;
	fprintf(stderr, "too much is watched\n");
	_Exit(2);
}

// What an instruction does: whether it loads or stores one number without a sign, how many bytes that has, whether it reads memory, and which register of the
// processor it loads or stores. new_base: the register that gets the address besides, or k_no_register; step_after: how much further on, as `*next++ = 0`
// needs it. The bits are those of the public description of the processor.
const dword k_no_register = 0xffffffff;
#ifdef __aarch64__
enum { k_zero_register = 31 };                         // reads as 0, and what is loaded into it is lost
static dword size_of_access(dword code) { return 1 << (code >> 30); }
static bool moves_on(dword code) { return (code & 0x3fa00400) == 0x38000400; }
static bool is_plain_access(dword code) { return ((code & 0x3f800000) == 0x39000000 || (code & 0x3f800400) == 0x38000000 || moves_on(code)) && code >> 30 < 3; }
static bool is_load(dword code) { return code >> 22 & 1 || (code & 0x3e800000) == 0x38800000; }      // the second form gives the number a sign
static dword register_of(dword code) { return code & 31; }
static dword new_base(dword code) { return moves_on(code) ? code >> 5 & 31 : k_no_register; }
static int step_after(dword code) { return (code & 0xc00) == 0x400 ? (int)(code << 11) >> 23 : 0; }     // nine bits with a sign
#define REGISTERS(context) (context)->uc_mcontext.regs
#define PLACE(context) (context)->uc_mcontext.pc
const dword k_breakpoint = 0xd4200000;
#else
enum { k_zero_register = 16 };                         // there is none
static dword size_of_access(dword code) { return code >> 22 & 1 ? 1 : sizeof(dword); }
static bool moves_after(dword code) { return (code & 0x0f200000) == 0x04000000; }
static bool is_plain_access(dword code)
{
	return ((code & 0x0d000000) == 0x05000000 && (code & 0x02000010) != 0x02000010 || moves_after(code)) && (code >> 12 & 15) != 15;
}
static bool is_load(dword code) { return code >> 20 & 1; }
static dword register_of(dword code) { return code >> 12 & 15; }
static dword new_base(dword code) { return code >> 21 & 1 || moves_after(code) ? code >> 16 & 15 : k_no_register; }
static int step_after(dword code) { return !moves_after(code) ? 0 : code >> 23 & 1 ? code & 0xfff : -(int)(code & 0xfff); }
#define REGISTERS(context) (&(context)->uc_mcontext.arm_r0)
#define PLACE(context) (context)->uc_mcontext.arm_pc
const dword k_breakpoint = 0xe1200070;
#endif

void open_pages(size_t address, dword size, bool open) { mprotect((void *)address, size, open ? PROT_READ | PROT_WRITE : PROT_NONE); }

static size_t page_of(size_t address) { return address & ~(size_t)(k_page - 1); }

// Whether a page is closed because a part of it is watched.
bool page_is_watched(size_t address)
{
	for (const s_place &watched : g_watched)
		if (watched.size != 0 && page_of(address) >= page_of(watched.address) && page_of(address) <= page_of(watched.address + watched.size - 1))
			return true;
	return false;
}

// What `touched` leaves for `instruction_done`: the page that is open, the instruction behind this one, and what stood there in place of the breakpoint.
static struct { size_t page; dword *behind, instruction; } g_open;

// Writes an instruction into the program.
static void put_instruction(dword *place, dword instruction)
{
	mprotect((void *)page_of((size_t)place), k_page, PROT_READ | PROT_WRITE | PROT_EXEC);
	*place = instruction;
	__builtin___clear_cache((char *)place, (char *)(place + 1));
	mprotect((void *)page_of((size_t)place), k_page, PROT_READ | PROT_EXEC);
}

static void touched(int, siginfo_t *info, void *signal_context)
{
	ucontext_t *context = (ucontext_t *)signal_context;
	size_t address = (size_t)info->si_addr;
	dword *instruction = (dword *)PLACE(context), code = *instruction, number = register_of(code), size = size_of_access(code);

	if (is_in(g_registers, address) && is_plain_access(code))
	{
		if (is_load(code))
		{
			dword value = register_read((dword)address, size);
			if (number != k_zero_register)
				REGISTERS(context)[number] = value;
		}
		else
		{
			dword value = number != k_zero_register ? (dword)REGISTERS(context)[number] : 0;
			register_written((dword)address, size, size == sizeof(dword) ? value : value & ((1 << 8 * size) - 1));
		}
		if (new_base(code) != k_no_register)
			REGISTERS(context)[new_base(code)] = address + step_after(code);
		PLACE(context) += sizeof(code);
	}
	else if (page_is_watched(address))
	{
		if (is_load(code) && is_in(g_watched, address))
			memory_looked_at(address);
		g_open.page = page_of(address);
		g_open.behind = instruction + 1;               // no instruction that reads or writes this memory goes on elsewhere
		g_open.instruction = instruction[1];
		open_pages(g_open.page, k_page, true);
		put_instruction(g_open.behind, k_breakpoint);
	}
	else
	{
		fprintf(stderr, "the library touches the address %p, where nothing is, with the instruction %08x\n", info->si_addr, (unsigned int)code);
		_Exit(3);
	}
}

static void instruction_done(int, siginfo_t *, void *)
{
	put_instruction(g_open.behind, g_open.instruction);
	open_pages(g_open.page, k_page, false);
}

// The stack for the two functions above, because the threads of a console have small ones.
static byte g_own_stack[0x100000];
static stack_t g_stack = { g_own_stack, 0, sizeof(g_own_stack) };

void notice_on_stack(void *stack, dword size)
{
	g_stack.ss_sp = stack;
	g_stack.ss_size = size;
}

// Has Linux call `touched` for an access to a closed page, and `instruction_done` at a breakpoint.
void begin_to_notice()
{
	struct sigaction action = {};

	sigaltstack(&g_stack, 0);
	action.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_NODEFER;      // the console may call the library meanwhile, which touches registers again
	action.sa_sigaction = touched;
	sigaction(SIGSEGV, &action, 0);
	action.sa_sigaction = instruction_done;
	sigaction(SIGTRAP, &action, 0);
}

#ifdef __aarch64__
// These three stand in place of those of the C library, which copy and clear with instructions for whole blocks. The emulator qemu ends the program when one of
// these touches a closed page. A real processor would tell of it as of any other access.
#undef memcpy
#undef memmove
#undef memset
extern "C" void *memmove(void *to, const void *from, size_t size)
{
	volatile byte *target = (volatile byte *)to;
	const volatile byte *source = (const volatile byte *)from;

	if ((size_t)target - (size_t)source >= size)       // from the front, unless that would write over what is still to be read
	{
		for (; size >= 8; size -= 8, target += 8, source += 8)
			*(volatile qword *)target = *(const volatile qword *)source;
		while (size-- != 0)
			*target++ = *source++;
	}
	else
		while (size-- != 0)
			target[size] = source[size];
	return to;
}

extern "C" void *memcpy(void *to, const void *from, size_t size) { return memmove(to, from, size); }

extern "C" void *memset(void *to, int value, size_t size)
{
	volatile byte *target = (volatile byte *)to;

	for (; size >= 8; size -= 8, target += 8)
		*(volatile qword *)target = (byte)value * 0x0101010101010101;
	while (size-- != 0)
		*target++ = (byte)value;
	return to;
}
#endif

bool map_registers(dword address, dword size)
{
	void *place = (void *)(size_t)address;
	s_place *registers = find_place(g_registers, 0);

	begin_to_notice();
	registers->address = address;
	registers->size = size;
	return mmap(place, size, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) == place;
}

void watch_memory(size_t address, dword size, bool on)
{
	s_place *watched = find_place(g_watched, on ? 0 : address);

	begin_to_notice();
	watched->address = on ? address : 0;
	watched->size = on ? size : 0;
	open_pages(page_of(address), (dword)(page_of(address + size + k_page - 1) - page_of(address)), !on);
}
#endif
