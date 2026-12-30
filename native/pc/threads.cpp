// The threads of the console, whose turn it is, and what they wait for. Begin with give_turn.
//
// Of the threads that can go on the most important one has the turn, and of equally important ones that which has waited longest. Who has the turn keeps it
// until it waits, ends or lets others go first, or until a more important one can go on; after that one it is the first of its equals again. Interrupts and
// deferred calls run on the thread that has the turn.
#pragma push_macro("long")        // the header of the system needs that of the compiler: see native/port.h
#undef long
#include <setjmp.h>
#pragma pop_macro("long")
#include "parts.h"
#include "console_records.h"
#include "rounding.h"

enum
{
	k_least_stack = 0x100000,     // bytes. The functions of the PC need more than the 64 KB that a program of the console has
	k_first_number = 0x10,        // of threads, for GetCurrentThreadId
	k_least_important = -129,     // below any priority, which is a number of 8 bits
};
const NTSTATUS k_goes_on_waiting = -1;                  // no status of the kernel

struct s_thread
{
	ETHREAD record;               // what the libraries see. It begins with the object that others wait for
	LIST_ENTRY turns;             // its place in g_turns
	s_signal *signal;             // it has the turn
	s_system_thread *system_thread;
	jmp_buf end;                  // where PsTerminateSystemThread goes back to
	PKSYSTEM_ROUTINE routine;     // it begins with routine(start, context), or if that is 0 with start(context)
	PKSTART_ROUTINE start;
	PVOID context;
	bool lets_others_go;          // all others that can go on have the turn before it, this once
	// while it waits
	bool waits, waits_for_all;
	DISPATCHER_HEADER *objects[k_most_waited_for];
	dword object_count;
	int64 due;                    // when it goes on in any case
	NTSTATUS result;
};

ETHREAD *g_running_thread;
s_processor g_processor;          // what the libraries read of the processor's record: the running thread, a debug monitor (there is none), the network driver
static s_thread *g_thread;        // the one that has the turn
static s_thread *g_ended;         // one that has ended, until its thread of the PC is gone
static LIST_ENTRY g_turns = { &g_turns, &g_turns };     // all threads that have not ended, in the order in which equally important ones go on
static dword g_last_number;

static s_thread *thread_at(LIST_ENTRY *entry) { return CONTAINING_RECORD(entry, s_thread, turns); }

dword threads_count()
{
	dword count = 0;
	for (LIST_ENTRY *entry = g_turns.Flink; entry != &g_turns; entry = entry->Flink)
		count++;
	return count;
}

// ---- whose turn it is

static bool is_signaled(const DISPATCHER_HEADER *object, const s_thread *thread)
{
	return object->SignalState > 0 || object->Type == MutantObject && ((const s_mutex *)object)->owner == thread;
}

// The thread has waited for this object and goes on. Some kinds let only one thread go on.
static void take(DISPATCHER_HEADER *object, s_thread *thread)
{
	if (object->Type == EventSynchronizationObject || object->Type == TimerSynchronizationObject)
		object->SignalState = 0;
	else if (object->Type == SemaphoreObject || object->Type == MutantObject)
		object->SignalState--;
	if (object->Type == MutantObject)
		((s_mutex *)object)->owner = thread;
}

// The place of the object that ends the wait of a thread, 0 if it has all that it waits for, STATUS_TIMEOUT, or k_goes_on_waiting.
static NTSTATUS outcome(const s_thread *thread)
{
	dword signaled = 0;

	for (dword i = 0; i < thread->object_count; i++)
		if (is_signaled(thread->objects[i], thread))
		{
			if (!thread->waits_for_all)
				return i;
			signaled++;
		}
	if (signaled != 0 && signaled == thread->object_count)
		return 0;
	return thread->due <= kernel_time() ? STATUS_TIMEOUT : k_goes_on_waiting;
}

static void end_wait(s_thread *thread)
{
	thread->result = outcome(thread);
	thread->waits = false;
	clock_tick();                                       // who has waited for a time sees by the clock that it is over
	if (thread->result == STATUS_TIMEOUT)
		return;
	for (dword i = 0; i < thread->object_count; i++)
		if (thread->waits_for_all || (NTSTATUS)i == thread->result)
			take(thread->objects[i], thread);
}

static long importance_of(const s_thread *thread) { return thread->lets_others_go ? k_least_important : thread->record.Tcb.BasePriority; }

// The most important thread that can go on, or 0 if none can. `except` does not count.
static s_thread *next_thread(const s_thread *except = 0)
{
	s_thread *best = 0;
	for (LIST_ENTRY *entry = g_turns.Flink; entry != &g_turns; entry = entry->Flink)
	{
		s_thread *thread = thread_at(entry);
		if (thread != except && thread->record.Tcb.SuspendCount == 0 && (!thread->waits || outcome(thread) != k_goes_on_waiting)
			&& (best == 0 || importance_of(thread) > importance_of(best)))
			best = thread;
	}
	return best;
}

int64 threads_next_time()
{
	int64 next = k_no_time;
	for (LIST_ENTRY *entry = g_turns.Flink; entry != &g_turns; entry = entry->Flink)
		if (thread_at(entry)->waits)
			next = MIN(next, thread_at(entry)->due);
	return next;
}

// Sleeps until the thread has the turn. The one that had it before may have ended with that: then its thread of the PC is about to end, too.
static void wait_for_turn(s_thread *thread)
{
	system_signal_wait(thread->signal);
	if (g_ended != 0)
	{
		system_thread_join(g_ended->system_thread);
		object_release(g_ended);
		g_ended = 0;
	}
}

// From now on the thread is the one that has waited least.
static void go_to_the_end(s_thread *thread)
{
	RemoveEntryList(&thread->turns)
	InsertTailList(&g_turns, &thread->turns)
}

static void set_running(s_thread *thread)
{
	g_thread = thread;
	g_running_thread = &thread->record;
	g_processor.thread = &thread->record.Tcb;
}

// The most important thread that can go on has the turn now. Comes back when the running thread has it again, which can be at once, or at once if it has ended.
static void give_turn()
{
	s_thread *before = g_thread, *next;
	const bool has_ended = before == g_ended;

	while ((next = next_thread()) == 0)
		kernel_idle();
	if (next->waits)
	{
		end_wait(next);
		go_to_the_end(next);
	}
	if (next == before)
		return;
	set_running(next);
	system_signal_send(next->signal);
	// The next thread runs from here on: only what this one has for itself may still be touched
	if (!has_ended)
		wait_for_turn(before);
}

// In an interrupt or a deferred call nobody else can have the turn. A change there shows when the thread below goes on.
void more_important_first()
{
	const s_thread *next = g_interrupt_level == PASSIVE_LEVEL && !g_does_due_work ? next_thread(g_thread) : 0;
	if (next == 0 || importance_of(next) <= importance_of(g_thread))
		return;
	// the running thread has not waited: so it goes on before all others that are as important
	RemoveEntryList(&g_thread->turns)
	InsertHeadList(&g_turns, &g_thread->turns)
	give_turn();
}

// Lets another thread go on, also a less important one. Returns STATUS_NO_YIELD_PERFORMED if none can.
extern "C" NTSTATUS NTAPI NtYieldExecution()
{
	do_due_work();
	if (next_thread(g_thread) == 0)
		return STATUS_NO_YIELD_PERFORMED;
	g_thread->lets_others_go = true;
	go_to_the_end(g_thread);
	give_turn();
	g_thread->lets_others_go = false;
	return STATUS_SUCCESS;
}

// ---- waiting

NTSTATUS wait_for(dword count, void *const *objects, bool all, const LARGE_INTEGER *limit)
{
	if (g_interrupt_level != PASSIVE_LEVEL || g_does_due_work)
		stop_with("a thread waits at an interrupt level where it must not", g_interrupt_level);
	if (count > k_most_waited_for)
		return STATUS_INVALID_PARAMETER;
	do_due_work();
	for (dword i = 0; i < count; i++)
		g_thread->objects[i] = (DISPATCHER_HEADER *)objects[i];
	g_thread->object_count = count;
	g_thread->waits_for_all = all;
	g_thread->due = limit != 0 ? due_time(limit->QuadPart) : k_no_time;
	g_thread->waits = true;
	give_turn();
	return g_thread->result;
}

// Waits as wait_for does. The interrupt level and the ways in which Windows can break off a wait do not count here.
extern "C" NTSTATUS NTAPI KeWaitForMultipleObjects(ULONG count, PVOID objects[], WAIT_TYPE type, KWAIT_REASON, KPROCESSOR_MODE, BOOLEAN,
	PLARGE_INTEGER limit, PKWAIT_BLOCK)
{
	return wait_for(count, objects, type == WaitAll, limit);
}

extern "C" NTSTATUS NTAPI KeWaitForSingleObject(PVOID object, KWAIT_REASON, KPROCESSOR_MODE, BOOLEAN, PLARGE_INTEGER limit)
{
	return wait_for(1, &object, false, limit);
}

// The thread sleeps, up to a date or, below 0, for so long.
extern "C" NTSTATUS NTAPI KeDelayExecutionThread(KPROCESSOR_MODE, BOOLEAN, PLARGE_INTEGER time)
{
	wait_for(0, 0, false, time);
	return STATUS_SUCCESS;
}

// Signals an event. Who waits for it goes on: all threads, or one, as the kind of the event says. Returns the state before.
extern "C" LONG NTAPI KeSetEvent(PRKEVENT event, KPRIORITY, BOOLEAN)
{
	LONG old = event->Header.SignalState;
	event->Header.SignalState = 1;
	more_important_first();
	return old;
}

// ---- critical sections: locks that a thread may take several times. Who has to wait for one waits for the event in it

// Makes a lock that nobody has.
extern "C" VOID NTAPI RtlInitializeCriticalSection(PRTL_CRITICAL_SECTION section)
{
	memset(section, 0, sizeof(*section));
	section->Synchronization.Event.Type = EventSynchronizationObject;
	section->Synchronization.Event.Size = sizeof(KEVENT) / sizeof(LONG);
	InitializeListHead(&section->Synchronization.Event.WaitListHead);
	section->LockCount = -1;
}

// Takes the lock. Waits as long as another thread has it.
extern "C" VOID NTAPI RtlEnterCriticalSection(PRTL_CRITICAL_SECTION section)
{
	section->LockCount++;                               // threads that have it or want it, less one, and how often the owner has it more than once
	if (section->OwningThread != g_thread)
	{
		if (section->LockCount != 0)
			KeWaitForSingleObject(&section->Synchronization, Executive, KernelMode, FALSE, 0);
		section->OwningThread = g_thread;
	}
	section->RecursionCount++;
}

// Gives the lock back, once. After the last time one of those that wait for it goes on.
extern "C" VOID NTAPI RtlLeaveCriticalSection(PRTL_CRITICAL_SECTION section)
{
	section->LockCount--;
	if (--section->RecursionCount == 0)
	{
		section->OwningThread = 0;
		if (section->LockCount >= 0)
			KeSetEvent((PRKEVENT)&section->Synchronization, 0, FALSE);
	}
	// a program can wait with such calls alone: it takes a lock again and again, and looks whether what that guards has changed
	do_due_work_now_and_then();
}

// ---- threads

extern "C" { OBJECT_TYPE PsThreadObjectType; }

static void thread_end(void *object)
{
	s_thread *thread = (s_thread *)object;
	system_signal_free(thread->signal);
	free(thread->record.Tcb.TlsData);
}

// What a thread of the PC does that is one of the console.
static void run_thread(void *running)
{
	s_thread *thread = (s_thread *)running;

	wait_for_turn(thread);
	round_as_the_console();
	if (setjmp(thread->end) == 0)
	{
		if (thread->routine != 0)
			thread->routine(thread->start, thread->context);
		else
			thread->start(thread->context);
		PsTerminateSystemThread(0);
	}
	RemoveEntryList(&thread->turns)
	g_ended = thread;
	give_turn();
}

// Makes the record of a thread, which has the last turn from now on. Its variables lie in storage_size bytes; the base library sets them.
static s_thread *make_record(dword storage_size)
{
	s_thread *thread = (s_thread *)object_make(_kind_thread, ThreadObject, 0, sizeof(s_thread), thread_end);
	thread->signal = system_signal_make();
	thread->record.Tcb.TlsData = calloc(1, storage_size + sizeof(void *));
	thread->record.UniqueThread = (HANDLE)(size_t)(k_first_number + 4 * g_last_number++);
	InsertTailList(&g_turns, &thread->turns)
	return thread;
}

void threads_start()
{
	set_running(make_record(0));
	round_as_the_console();
}

// Starts a thread, which waits for NtResumeThread first if it is `suspended`. `number`, which may be 0, gets the one of GetCurrentThreadId.
extern "C" NTSTATUS NTAPI PsCreateSystemThreadEx(PHANDLE handle, SIZE_T, SIZE_T stack_size, SIZE_T storage_size, PHANDLE number, PKSTART_ROUTINE start,
	PVOID context, BOOLEAN suspended, BOOLEAN, PKSYSTEM_ROUTINE routine)
{
	if (pages_left() < stack_size / PAGE_SIZE + 1)      // the stack is the PC's, but without room for it there is no thread on the console
		return STATUS_NO_MEMORY;
	s_thread *thread = make_record(storage_size);
	thread->routine = routine;
	thread->start = start;
	thread->context = context;
	thread->record.Tcb.SuspendCount = suspended ? 1 : 0;
	object_hold(thread);                                // by its handle, and by itself until it ends
	NTSTATUS status = give_handle(thread, handle);
	if (NT_SUCCESS(status) && (thread->system_thread = system_thread_start(run_thread, thread, MAX(stack_size, k_least_stack))) == 0)
	{
		NtClose(*handle);
		status = STATUS_NO_MEMORY;
	}
	if (!NT_SUCCESS(status))
	{
		RemoveEntryList(&thread->turns)
		object_release(thread);
		return status;
	}
	if (number != 0)
		*(dword *)number = LOWER_HALF(thread->record.UniqueThread);        // the base library has room for 32 bits there, however long a handle is
	more_important_first();
	return STATUS_SUCCESS;
}

// Ends the running thread. Who waits for it goes on, and mutexes that it has are free. The first thread of the PC stays, because the program would end with it:
// it never gets the turn again.
extern "C" VOID NTAPI PsTerminateSystemThread(NTSTATUS exit_status)
{
	g_thread->record.ExitStatus = exit_status;
	g_thread->record.Tcb.HasTerminated = TRUE;
	g_thread->record.Tcb.Header.SignalState = 1;
	mutexes_abandon(g_thread);
	if (g_thread->system_thread != 0)
		longjmp(g_thread->end, 1);
	g_thread->record.Tcb.SuspendCount = 1;
	give_turn();
}

// Takes back one suspension; without any the thread can go on. `count` gets how many there were.
extern "C" NTSTATUS NTAPI NtResumeThread(HANDLE handle, PULONG count)
{
	s_thread *thread = (s_thread *)object_behind(handle, _kind_thread);
	if (thread == 0)
		return STATUS_INVALID_HANDLE;
	if (count != 0)
		*count = thread->record.Tcb.SuspendCount;
	if (thread->record.Tcb.SuspendCount > 0)
		thread->record.Tcb.SuspendCount--;
	more_important_first();
	return STATUS_SUCCESS;
}

// Makes a thread more or less important, and returns how important it was. SetThreadPriority goes from -2 to 2, and with -16 and 16 to below and above all these.
extern "C" LONG NTAPI KeSetBasePriorityThread(PKTHREAD thread, LONG priority)
{
	LONG old = thread->BasePriority;
	thread->BasePriority = (SCHAR)priority;
	more_important_first();
	return old;
}

// Each thread of the PC has floating point registers of its own, but a deferred call runs in the middle of one. That happens only where the thread has called
// the kernel, and there it keeps nothing in them.
extern "C" NTSTATUS NTAPI KeSaveFloatingPointState(PKFLOATING_SAVE) { return STATUS_SUCCESS; }
extern "C" NTSTATUS NTAPI KeRestoreFloatingPointState(PKFLOATING_SAVE) { return STATUS_SUCCESS; }
