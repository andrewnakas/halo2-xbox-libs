// The part of registers.cpp that is a matter of Linux: signals tell of an access to a closed page, and of the end of a single instruction. Begin with
// begin_to_notice.
#include "linux_functions.h"
#include "registers.h"

#if defined(__i386__) || defined(__x86_64__)
#ifdef __i386__
#define INSTRUCTION REG_EIP                            // the number of the register that says where the processor is
#else
#define INSTRUCTION REG_RIP
#endif
enum { k_trace_flag = 0x100, k_was_write = 2 };        // in the flags of the processor: it stops after each instruction; in its error code

// An instruction is about to touch a closed page. Has the page opened, and the processor stop after this instruction.
static void touched(int, siginfo_t *info, void *context)
{
	greg_t *registers = ((ucontext_t *)context)->uc_mcontext.gregs;
	page_is_touched((size_t)info->si_addr, (registers[REG_ERR] & k_was_write) != 0, (const byte *)registers[INSTRUCTION]);
	registers[REG_EFL] |= k_trace_flag;
}

// The processor has stopped after it, and shall not do so again.
static void instruction_done(int, siginfo_t *, void *context)
{
	((ucontext_t *)context)->uc_mcontext.gregs[REG_EFL] &= ~k_trace_flag;
	instruction_is_done();
}
#else
void touched(int, siginfo_t *info, void *context);              // registers_on_arm.cpp
void instruction_done(int, siginfo_t *, void *);
#endif

// The stack for the two functions above, because the threads of a console have small ones.
static byte g_own_stack[0x100000];
static stack_t g_stack = { g_own_stack, 0, sizeof(g_own_stack) };

void notice_on_stack(void *stack, dword size)
{
	g_stack.ss_sp = stack;
	g_stack.ss_size = size;
}

// Has Linux call `touched` for an access to a closed page, and `instruction_done` after an instruction with the trace flag, or at a breakpoint.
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

#ifdef k_sanitizer_options
extern "C" const char *__asan_default_options() { return k_sanitizer_options; }      // the address sanitizer asks for it when the program starts
#endif

bool reserve_registers(dword address, dword size)
{
	void *place = (void *)(size_t)address;
	return mmap(place, size, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | k_place_of_a_chip, -1, 0) == place;
}

void open_pages(size_t address, dword size, bool open) { mprotect((void *)address, size, open ? PROT_READ | PROT_WRITE : PROT_NONE); }
