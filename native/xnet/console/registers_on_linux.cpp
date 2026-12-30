// Notices each access of the library to the registers of the network chip, on Linux and x86. The page at their address cannot be touched. When the
// library does it all the same, Linux calls register_touched: that puts the value of the register there, opens the page for this one instruction and
// has the processor stop after it (its trace flag). Then instruction_done takes what was written, and closes the page again. In the emulator
// original_console.py does this.
#ifndef _WIN32
#include <signal.h>
#include <sys/mman.h>
#include <ucontext.h>

extern "C" unsigned int g_chip_registers[];                                              // made_up_chip.cpp
extern "C" void chip_register_written(unsigned long offset, unsigned long value);

static char *const k_registers = (char *)0xfef00000;
enum { k_page = 4096, k_trace_flag = 0x100, k_was_write = 2 };
static unsigned long g_touched;
static bool g_written;

static void register_touched(int, siginfo_t *info, void *context)
{
	greg_t *registers = ((ucontext_t *)context)->uc_mcontext.gregs;
	unsigned long offset = (char *)info->si_addr - k_registers;
	if (offset >= k_page)
	{
		signal(SIGSEGV, SIG_DFL);     // a real fault: happens again, and ends the program
		return;
	}
	g_touched = offset;
	g_written = (registers[REG_ERR] & k_was_write) != 0;
	mprotect(k_registers, k_page, PROT_READ | PROT_WRITE);
	*(volatile unsigned int *)(k_registers + offset) = g_chip_registers[offset / 4];
	registers[REG_EFL] |= k_trace_flag;
}

static void instruction_done(int, siginfo_t *, void *context)
{
	unsigned int value = *(volatile unsigned int *)(k_registers + g_touched);
	mprotect(k_registers, k_page, PROT_NONE);
	((ucontext_t *)context)->uc_mcontext.gregs[REG_EFL] &= ~k_trace_flag;
	if (g_written)
		chip_register_written(g_touched, value);
}

// Puts the registers at their address. Returns false if something else is there.
bool watch_registers()
{
	static char stack[0x10000];       // the threads of the console have small ones
	stack_t place = { stack, 0, sizeof(stack) };
	struct sigaction action = {};
	sigaltstack(&place, 0);
	action.sa_flags = SA_SIGINFO | SA_ONSTACK;
	action.sa_sigaction = register_touched;
	sigaction(SIGSEGV, &action, 0);
	action.sa_sigaction = instruction_done;
	sigaction(SIGTRAP, &action, 0);
	return mmap(k_registers, k_page, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) == k_registers;
}
#else
bool watch_registers() { return true; }
#endif
