// The part of registers.cpp that is a matter of Linux: signals tell of an access to a closed page, and of the end of a single instruction. Begin with
// begin_to_notice.
#ifdef __i386__
#include <signal.h>
#include <sys/mman.h>
#include <ucontext.h>
#include "registers.h"

enum { k_trace_flag = 0x100, k_was_write = 2 };        // in the flags of the processor: it stops after each instruction; in its error code

// An instruction is about to touch a closed page. Has the page opened, and the processor stop after this instruction.
static void touched(int, siginfo_t *info, void *context)
{
	greg_t *registers = ((ucontext_t *)context)->uc_mcontext.gregs;
	page_is_touched((dword)info->si_addr, (registers[REG_ERR] & k_was_write) != 0, (const byte *)registers[REG_EIP]);
	registers[REG_EFL] |= k_trace_flag;
}

// The processor has stopped after it, and shall not do so again.
static void instruction_done(int, siginfo_t *, void *context)
{
	((ucontext_t *)context)->uc_mcontext.gregs[REG_EFL] &= ~k_trace_flag;
	instruction_is_done();
}

// The stack for the two functions above, because the threads of a console have small ones.
static byte g_own_stack[0x100000];
static stack_t g_stack = { g_own_stack, 0, sizeof(g_own_stack) };

void notice_on_stack(void *stack, dword size)
{
	g_stack.ss_sp = stack;
	g_stack.ss_size = size;
}

// Has Linux call `touched` for an access to a closed page, and instruction_done after an instruction with the trace flag.
void begin_to_notice()
{
	sigaltstack(&g_stack, 0);
	struct sigaction action = {};
	action.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_NODEFER;      // the console may call the library meanwhile, which touches registers again
	action.sa_sigaction = touched;
	sigaction(SIGSEGV, &action, 0);
	action.sa_sigaction = instruction_done;
	sigaction(SIGTRAP, &action, 0);
}

bool reserve_registers(dword address, dword size)
{
	return mmap((void *)address, size, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) == (void *)address;
}

void open_pages(dword address, dword size, bool open) { mprotect((void *)address, size, open ? PROT_READ | PROT_WRITE : PROT_NONE); }
#endif
