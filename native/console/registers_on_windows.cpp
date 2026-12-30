// The part of registers.cpp that is a matter of Windows: a vectored exception handler learns of an access to a closed page, and of the end of a single
// instruction. Begin with begin_to_notice.
//
// The handler runs on the stack of whoever has touched the page, and may touch registers again. k_thread_stack in threads.cpp has room for that.
#include "registers.h"
#include "windows_functions.h"

// Has a closed page opened, and the processor stop after the instruction that touches it; then has the page closed again.
static LONG CALLBACK exception_comes(EXCEPTION_POINTERS *exception)
{
	const DWORD k_trace_flag = 0x100;                  // in the flags of the processor: it stops after each instruction
	const EXCEPTION_RECORD *record = exception->ExceptionRecord;
	CONTEXT *registers = exception->ContextRecord;

	if (record->ExceptionCode == EXCEPTION_ACCESS_VIOLATION)
	{
		// the first number is 1 for a write, the second one the address
		page_is_touched(record->ExceptionInformation[1], record->ExceptionInformation[0] == 1, (const byte *)registers->Eip);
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

bool reserve_registers(dword address, dword size)
{
	return VirtualAlloc((void *)address, size, MEM_RESERVE | MEM_COMMIT, PAGE_NOACCESS) == (void *)address;
}

void open_pages(size_t address, dword size, bool open)
{
	DWORD before;
	VirtualProtect((void *)address, size, open ? PAGE_READWRITE : PAGE_NOACCESS, &before);
}
