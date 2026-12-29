// Threads. Begin with CreateThread, then XapiThreadStartup, where each thread begins and ends. At the end stand two functions
// that save and restore the floating point registers.
// @flags /O1 /Oi
#include "xapi_lib.h"

extern "C"
{
	void *__cdecl _exception_info(void);

	extern DWORD g_thread_storage_size;                       // bytes for the variables of a thread, with 4 for the pointer in front
	extern RTL_CRITICAL_SECTION g_thread_notify_lock;         // guards g_thread_notify_list
	extern LIST_ENTRY g_thread_notify_list;                   // the routines that are called when a thread begins or ends
	extern const s_tls_directory g_tls_directory;             // the first values of the variables that each thread has for itself
	extern KFLOATING_SAVE g_saved_floating_point_state;       // what floating_point_save saved
}

#define THREAD_PRIORITY_TIME_CRITICAL 15
#define THREAD_PRIORITY_IDLE -15

#define CREATE_SUSPENDED 4

// Calls all registered routines, because a thread begins (`create` is TRUE) or ends.
// @retail 0x2d1f7e
void WINAPI XapiCallThreadNotifyRoutines(BOOL create)
{
	RtlEnterCriticalSection(&g_thread_notify_lock);
	LIST_ENTRY *entry = g_thread_notify_list.Flink;
	while (entry != &g_thread_notify_list)
	{
		s_thread_notify *notify = (s_thread_notify *)entry;
		entry = entry->Flink;
		notify->routine(create);
	}
	RtlLeaveCriticalSection(&g_thread_notify_lock);
}

// Sets the priority of a thread relative to that of the title. 15 and -15 become 16 and -16, which for the kernel are the highest
// and the lowest of all. Returns FALSE on failure.
// @retail 0x2d1fb6
BOOL WINAPI SetThreadPriority(HANDLE thread, int priority)
{
	PKTHREAD object;
	NTSTATUS status = ObReferenceObjectByHandle(thread, &PsThreadObjectType, (PVOID *)&object);
	if (NT_SUCCESS(status))
	{
		if (priority == THREAD_PRIORITY_TIME_CRITICAL)
			priority = THREAD_PRIORITY_TIME_CRITICAL + 1;
		else if (priority == THREAD_PRIORITY_IDLE)
			priority = THREAD_PRIORITY_IDLE - 1;
		KeSetBasePriorityThread(object, priority);
		ObfDereferenceObject(object);
		return TRUE;
	}
	XapiSetLastNTError(status);
	return FALSE;
}

// Takes back one suspension of a thread, which runs again when none is left. Returns how often the thread was suspended before,
// or -1 on failure.
// @retail 0x2d2008
DWORD WINAPI ResumeThread(HANDLE thread)
{
	DWORD count;
	NTSTATUS status = NtResumeThread(thread, &count);
	if (!NT_SUCCESS(status))
	{
		XapiSetLastNTError(status);
		return 0xffffffff;
	}
	return count;
}

// Lets another thread run. Returns FALSE if none was ready.
// @retail 0x2d2084
BOOL WINAPI SwitchToThread(void)
{
	return NtYieldExecution() != STATUS_NO_YIELD_PERFORMED;
}

// Registers a routine that is called when a thread begins or ends, or with `add` FALSE takes it out of the list. The record
// belongs to the caller and must stay as long as it is registered.
// @retail 0x2d20a9
void WINAPI XRegisterThreadNotifyRoutine(s_thread_notify *notify, BOOL add)
{
	RtlEnterCriticalSection(&g_thread_notify_lock);
	if (add)
		InsertTailList(&g_thread_notify_list, &notify->entry)
	else
		RemoveEntryList(&notify->entry)
	RtlLeaveCriticalSection(&g_thread_notify_lock);
}

// Runs a thread from its beginning to its end: sets the thread's variables to their first values, tells the registered routines,
// calls `start` and ends the thread with its result. The kernel calls this first in every thread that CreateThread starts.
// @retail 0x2d212e
void WINAPI XapiThreadStartup(thread_start start, void *parameter)
{
	DWORD result;
	__try
	{
		PKTHREAD thread = &current_thread()->Tcb;
		BYTE *storage = (BYTE *)thread->TlsData + sizeof(void *);   // a pointer to the variables stands in front of them
		((void **)storage)[-1] = storage;
		DWORD size = g_tls_directory.data_end - g_tls_directory.data_start;
		memcpy(storage, g_tls_directory.data_start, size);
		if (g_tls_directory.zero_size != 0)
			memset(storage + size, 0, g_tls_directory.zero_size);
		XapiCallThreadNotifyRoutines(TRUE);
		result = start(parameter);
		XapiCallThreadNotifyRoutines(FALSE);
	}
	__except (UnhandledExceptionFilter(_exception_info()))      // never 1, so nothing is handled here
	{
	}
	PsTerminateSystemThread(result);
}

// Starts a thread, which waits for ResumeThread if `flags` has CREATE_SUSPENDED. `stack_size` is in bytes, and 0 means the size
// that the title's executable names. `security` is ignored and `id` may be 0. Returns the handle, or 0 on failure. As in the
// original, a failure leaves the result undefined if the interrupt level is DISPATCH_LEVEL or higher or if the calling thread has
// no variables of its own.
// @retail 0x2d21c6
HANDLE WINAPI CreateThread(void *security, DWORD stack_size, thread_start start, void *parameter, DWORD flags, DWORD *id)
{
	HANDLE thread;
	if (stack_size == 0)
		stack_size = EXECUTABLE->stack_size;
	NTSTATUS status = PsCreateSystemThreadEx(&thread, 0, stack_size, g_thread_storage_size, (PHANDLE)id, (PKSTART_ROUTINE)start, parameter,
		(BOOLEAN)((flags & CREATE_SUSPENDED) != 0), FALSE, (PKSYSTEM_ROUTINE)XapiThreadStartup);
	if (!NT_SUCCESS(status) && current_irql() < DISPATCH_LEVEL && current_thread()->Tcb.TlsData != 0)
	{
		XapiSetLastNTError(status);
		return 0;
	}
	return thread;                           // undefined after a failure in one of the two cases
}

// Returns the number of the running thread.
// @retail 0x2d2234
DWORD WINAPI GetCurrentThreadId(void)
{
	return (DWORD)current_thread()->UniqueThread;
}

// Saves the floating point registers, for code that interrupts a thread and uses them itself. There is one record for the whole
// library, so a second save before floating_point_restore overwrites the first.
// @retail 0x330382
extern "C" void WINAPI floating_point_save(void)
{
	KeSaveFloatingPointState(&g_saved_floating_point_state);
}

// Restores the floating point registers that floating_point_save has saved.
// @retail 0x33038e
extern "C" void WINAPI floating_point_restore(void)
{
	KeRestoreFloatingPointState(&g_saved_floating_point_state);
}
