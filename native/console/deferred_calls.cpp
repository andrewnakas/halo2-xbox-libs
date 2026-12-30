// The interrupt level, the deferred calls and the timers of a made-up kernel. Begin with run_deferred_calls.
#include "kernel.h"

// ---- the interrupt level and the deferred calls

#ifndef k_around_the_original    // around the original they lie elsewhere, see kernel.h
byte g_interrupt_level;
dword g_in_deferred_call;
#endif
static LIST_ENTRY g_deferred_calls;

void run_deferred_calls()
{
	while (g_interrupt_level < DISPATCH_LEVEL && g_deferred_calls.Flink != &g_deferred_calls)
	{
		LIST_ENTRY *entry = g_deferred_calls.Flink;
		KDPC *call = CONTAINING_RECORD(entry, KDPC, DpcListEntry);
		RemoveEntryList(entry);
		call->Inserted = 0;
		g_interrupt_level = DISPATCH_LEVEL;
		g_in_deferred_call = 1;
		((PKDEFERRED_ROUTINE)call->DeferredRoutine)(call, call->DeferredContext, call->SystemArgument1, call->SystemArgument2);
		g_in_deferred_call = 0;
		if (g_interrupt_level != DISPATCH_LEVEL)
			stop_with("a deferred call has left another interrupt level", g_interrupt_level);
		g_interrupt_level = PASSIVE_LEVEL;
	}
}

// Raises the interrupt level and returns the old one.
extern "C" KIRQL FASTCALL KfRaiseIrql(KIRQL level)
{
	KIRQL old = g_interrupt_level;
	if (level < old)
		stop_with("KfRaiseIrql lowers the interrupt level to", level);
	g_interrupt_level = level;
	return old;
}

extern "C" KIRQL NTAPI KeRaiseIrqlToDpcLevel()
{
	return KfRaiseIrql(DISPATCH_LEVEL);
}

// Lowers the interrupt level. Below DISPATCH_LEVEL the deferred calls that have come meanwhile run at once.
extern "C" VOID FASTCALL KfLowerIrql(KIRQL level)
{
	if (level > g_interrupt_level)
		stop_with("KfLowerIrql raises the interrupt level to", level);
	g_interrupt_level = level;
	run_deferred_calls();
}

extern "C" VOID NTAPI KeInitializeDpc(KDPC *call, PKDEFERRED_ROUTINE routine, PVOID context)
{
	call->Inserted = 0;
	call->DeferredRoutine = (PVOID)routine;
	call->DeferredContext = context;
}

// Queues a deferred call. FALSE if it is in the queue already.
extern "C" BOOLEAN NTAPI KeInsertQueueDpc(PRKDPC call, PVOID first, PVOID second)
{
	if (call->Inserted)
		return FALSE;
	call->Inserted = 1;
	call->SystemArgument1 = first;
	call->SystemArgument2 = second;
	InsertTailList(&g_deferred_calls, &call->DpcListEntry);
	run_deferred_calls();
	return TRUE;
}

extern "C" BOOLEAN NTAPI KeRemoveQueueDpc(PRKDPC call)
{
	if (!call->Inserted)
		return FALSE;
	RemoveEntryList(&call->DpcListEntry);
	call->Inserted = 0;
	return TRUE;
}

// ---- timers

static LIST_ENTRY g_timers;       // the ones that run, in no order
int64 g_date;

extern "C" VOID NTAPI KeInitializeTimerEx(PKTIMER timer, TIMER_TYPE type)
{
	timer->Header.Type = (UCHAR)(TimerNotificationObject + type);    // for a kernel in which threads can wait for timers: native/pc
	timer->Header.Inserted = 0;
	timer->Header.SignalState = 0;
}

extern "C" BOOLEAN NTAPI KeCancelTimer(PKTIMER timer)
{
	if (!timer->Header.Inserted)
		return FALSE;
	RemoveEntryList(&timer->TimerListEntry);
	timer->Header.Inserted = 0;
	return TRUE;
}

// Turns a time as the callers of the kernel give it into one of our clock: below 0 it counts from now on, else it is a date.
int64 due_time(int64 time)
{
	return time < 0 ? kernel_time() - time : time - g_date;
}

// Starts a timer, which then queues its deferred call once, or again every `period` milliseconds. TRUE if it ran already.
extern "C" BOOLEAN NTAPI KeSetTimerEx(PKTIMER timer, LARGE_INTEGER due, LONG period, PKDPC call)
{
	BOOLEAN ran = KeCancelTimer(timer);
	timer->DueTime.QuadPart = due_time(due.QuadPart);
	timer->Period = period;
	timer->Dpc = call;
	timer->Header.Inserted = 1;
	timer->Header.SignalState = 0;
	InsertTailList(&g_timers, &timer->TimerListEntry);
	return ran;
}

extern "C" BOOLEAN NTAPI KeSetTimer(PKTIMER timer, LARGE_INTEGER due, PKDPC call)
{
	return KeSetTimerEx(timer, due, 0, call);
}

// The timer that is due first, 0 if none runs.
static KTIMER *first_timer()
{
	KTIMER *first = 0;
	for (LIST_ENTRY *entry = g_timers.Flink; entry != &g_timers; entry = entry->Flink)
	{
		KTIMER *timer = CONTAINING_RECORD(entry, KTIMER, TimerListEntry);
		if (first == 0 || (int64)timer->DueTime.QuadPart < (int64)first->DueTime.QuadPart)          // below 0 for a date before the start
			first = timer;
	}
	return first;
}

void run_timers()
{
	KTIMER *timer;
	while ((timer = first_timer()) != 0 && (int64)timer->DueTime.QuadPart <= kernel_time())
	{
		KeCancelTimer(timer);
		timer->Header.SignalState = 1;
		if (timer->Period != 0)
		{
			timer->DueTime.QuadPart += (int64)timer->Period * k_100ns_per_millisecond;
			timer->Header.Inserted = 1;
			InsertTailList(&g_timers, &timer->TimerListEntry);
		}
		if (timer->Dpc != 0)
			KeInsertQueueDpc(timer->Dpc, 0, 0);
	}
}

int64 timers_next_time()
{
	KTIMER *timer = first_timer();
	return timer != 0 ? timer->DueTime.QuadPart : k_no_time;
}

void deferred_calls_start()
{
	g_interrupt_level = PASSIVE_LEVEL;
	g_in_deferred_call = 0;
	InitializeListHead(&g_deferred_calls);
	InitializeListHead(&g_timers);
}
