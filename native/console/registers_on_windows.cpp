// The part of registers.cpp that is a matter of Windows: a vectored exception handler learns of an access to a closed page, and of the end of a single
// instruction. Begin with begin_to_notice.
//
// The handler runs on the stack of whoever has touched the page, and may touch registers again. k_thread_stack in threads.cpp has room for that.
#include "program_on_windows.h"
#include "registers.h"
#include "windows_functions.h"

#ifdef __i386__
#define INSTRUCTION Eip                                // the register that says where the processor is
#else
#define INSTRUCTION Rip
#endif

// Has a closed page opened, and the processor stop after the instruction that touches it; then has the page closed again.
static LONG CALLBACK exception_comes(EXCEPTION_POINTERS *exception)
{
	const DWORD k_trace_flag = 0x100;                  // in the flags of the processor: it stops after each instruction
	const EXCEPTION_RECORD *record = exception->ExceptionRecord;
	CONTEXT *registers = exception->ContextRecord;

	if (record->ExceptionCode == EXCEPTION_ACCESS_VIOLATION)
	{
		// the first number is 1 for a write, the second one the address
		page_is_touched(record->ExceptionInformation[1], record->ExceptionInformation[0] == 1, (const byte *)registers->INSTRUCTION);
		registers->EFlags |= k_trace_flag;
		return EXCEPTION_CONTINUE_EXECUTION;
	}
	if (record->ExceptionCode == EXCEPTION_SINGLE_STEP)
	{
		registers->EFlags &= ~k_trace_flag;
		instruction_is_done();
		return EXCEPTION_CONTINUE_EXECUTION;
	}
	return EXCEPTION_CONTINUE_SEARCH;
}

void begin_to_notice()
{
	static bool g_is_told;
	if (!g_is_told)
		AddVectoredExceptionHandler(1, exception_comes);
	g_is_told = true;
}

void notice_on_stack(void *, dword) {}                 // it is always that of whoever has touched the page

// Windows gives out addresses in blocks of 64 KB, and two chips can have something in one of them. Whoever comes first reserves the whole block, and each takes
// its pages.
bool take_pages(size_t address, dword size)
{
	void *block = (void *)(address & ~(size_t)(k_block - 1)), *place = (void *)address;
	MEMORY_BASIC_INFORMATION found;

	free_low_addresses();
	VirtualAlloc(block, (address + size - (size_t)block + k_block - 1) & ~(size_t)(k_block - 1), MEM_RESERVE, PAGE_NOACCESS);
	return VirtualQuery(place, &found, sizeof(found)) != 0 && found.State == MEM_RESERVE && found.AllocationBase == block
		&& VirtualAlloc(place, size, MEM_COMMIT, PAGE_NOACCESS) == place;
}

bool reserve_registers(dword address, dword size) { return take_pages(address, size); }

void open_pages(size_t address, dword size, bool open)
{
	DWORD before;
	VirtualProtect((void *)address, size, open ? PAGE_READWRITE : PAGE_NOACCESS, &before);
}
