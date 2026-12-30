// The kernel of the test's console: a clock that only the test moves on, deferred calls in a queue, timers, events, threads that take turns,
// and memory that is counted and guarded. Each function does what the one of the console's kernel with the same public name does, as far as
// the network library uses it, and stops the console if the library breaks a rule. Begin with kernel_run.
#include "console.h"

// ---- the clock

static int64 g_time;              // since the start, in units of 100 ns
static int64 g_date;              // KeQuerySystemTime at the start
static dword g_first_tick;
extern "C" volatile DWORD KeTickCount = 0;    // milliseconds

static void set_time(int64 time)
{
	g_time = time;
	KeTickCount = g_first_tick + (dword)(time / k_100ns_per_millisecond);
}

int64 kernel_time() { return g_time; }

extern "C" VOID NTAPI KeQuerySystemTime(PLARGE_INTEGER time)
{
	time->QuadPart = g_date + g_time;
}

// Sets the date. It changes nothing for timers that count from now on, and the library has no others.
extern "C" NTSTATUS NTAPI NtSetSystemTime(PLARGE_INTEGER time, PLARGE_INTEGER)
{
	g_date = time->QuadPart - g_time;
	return STATUS_SUCCESS;
}

// The performance counter: it counts the same units of 100 ns.
extern "C" ULONGLONG NTAPI KeQueryPerformanceCounter()
{
	return g_time;
}

extern "C" ULONGLONG NTAPI KeQueryPerformanceFrequency()
{
	return 1000 * k_100ns_per_millisecond;
}

// Waits without letting anything else run. The library does so only for the network chip. No code takes any time here, but the clock has to go on
// for that.
extern "C" VOID NTAPI KeStallExecutionProcessor(ULONG microseconds)
{
	set_time(g_time + microseconds * 10);
	chip_works();
}

// ---- the interrupt level and the deferred calls

byte g_interrupt_level;
static LIST_ENTRY g_deferred_calls;

static void run_deferred_calls()
{
	while (g_interrupt_level < DISPATCH_LEVEL && g_deferred_calls.Flink != &g_deferred_calls)
	{
		LIST_ENTRY *entry = g_deferred_calls.Flink;
		KDPC *call = AROUND(KDPC, DpcListEntry, entry);
		LINK_REMOVE(entry);
		call->Inserted = 0;
		g_interrupt_level = DISPATCH_LEVEL;
		((PKDEFERRED_ROUTINE)call->DeferredRoutine)(call, call->DeferredContext, call->SystemArgument1, call->SystemArgument2);
		if (g_interrupt_level != DISPATCH_LEVEL)
			stop_with("a deferred call has left another interrupt level", g_interrupt_level);
		g_interrupt_level = PASSIVE_LEVEL;
	}
}

extern "C" KIRQL NTAPI KeRaiseIrqlToDpcLevel()
{
	KIRQL old = g_interrupt_level;
	g_interrupt_level = DISPATCH_LEVEL;
	return old;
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
	LINK_INSERT_LAST(&g_deferred_calls, &call->DpcListEntry);
	run_deferred_calls();
	return TRUE;
}

extern "C" BOOLEAN NTAPI KeRemoveQueueDpc(PRKDPC call)
{
	if (!call->Inserted)
		return FALSE;
	LINK_REMOVE(&call->DpcListEntry);
	call->Inserted = 0;
	return TRUE;
}

// ---- timers

static LIST_ENTRY g_timers;       // the ones that run, in no order

extern "C" VOID NTAPI KeInitializeTimerEx(PKTIMER timer, TIMER_TYPE)
{
	timer->Header.Inserted = 0;
	timer->Header.SignalState = 0;
}

extern "C" BOOLEAN NTAPI KeCancelTimer(PKTIMER timer)
{
	if (!timer->Header.Inserted)
		return FALSE;
	LINK_REMOVE(&timer->TimerListEntry);
	timer->Header.Inserted = 0;
	return TRUE;
}

// Turns a time as the callers of the kernel give it into one of our clock: below 0 it counts from now on, else it is a date.
static int64 due_time(int64 time)
{
	return time < 0 ? g_time - time : time - g_date;
}

// Starts a timer, which then queues its deferred call once, or again every `period` milliseconds. TRUE if it ran already.
extern "C" BOOLEAN NTAPI KeSetTimerEx(PKTIMER timer, LARGE_INTEGER due, LONG period, PKDPC call)
{
	BOOLEAN ran = KeCancelTimer(timer);
	timer->DueTime.QuadPart = due_time(due.QuadPart);
	timer->Period = period;
	timer->Dpc = call;
	timer->Header.Inserted = 1;
	LINK_INSERT_LAST(&g_timers, &timer->TimerListEntry);
	return ran;
}

// Returns the timer that is due first, 0 if none runs.
static KTIMER *first_timer()
{
	KTIMER *first = 0;
	for (LIST_ENTRY *entry = g_timers.Flink; entry != &g_timers; entry = entry->Flink)
	{
		KTIMER *timer = AROUND(KTIMER, TimerListEntry, entry);
		if (first == 0 || timer->DueTime.QuadPart < first->DueTime.QuadPart)
			first = timer;
	}
	return first;
}

static void run_timers()
{
	KTIMER *timer;
	while ((timer = first_timer()) != 0 && (int64)timer->DueTime.QuadPart <= g_time)
	{
		KeCancelTimer(timer);
		if (timer->Period != 0)
		{
			timer->DueTime.QuadPart += (int64)timer->Period * k_100ns_per_millisecond;
			timer->Header.Inserted = 1;
			LINK_INSERT_LAST(&g_timers, &timer->TimerListEntry);
		}
		if (timer->Dpc != 0)
			KeInsertQueueDpc(timer->Dpc, 0, 0);
	}
}

// ---- threads. They take turns: one runs until it waits, then the next one that need not wait anymore

enum { k_thread_count = 4, k_thread_stack = 0x10000, k_most_objects = 65 };

struct s_thread
{
	void *stack;                  // the stack pointer while it does not run
	void (*function)(void *);     // 0 = there is no thread here
	void *parameter;
	long waits;
	KEVENT *objects[k_most_objects];    // what it waits for
	dword object_count;
	int64 due;                    // when it stops waiting, k_no_time = never
	NTSTATUS result;              // of the wait: the number of the object, or STATUS_TIMEOUT
	dword last_error;
	byte room[k_thread_stack] __attribute__((aligned(16)));
};
static s_thread g_threads[k_thread_count];
static s_thread *g_thread;        // the one that runs, 0 for the kernel itself
static void *g_kernel_stack;
static dword g_kernel_last_error; // for calls outside of a thread, which nobody asks for

// Stores the registers that a function has to keep and the stack pointer, and goes on where another stack was stored.
extern "C" void switch_stack(void **from, void *to) __asm__("switch_stack");
__asm__(
	".globl switch_stack\n"
	"switch_stack:\n"
	"	push %ebp\n"
	"	push %ebx\n"
	"	push %esi\n"
	"	push %edi\n"
	"	mov 20(%esp), %eax\n"
	"	mov 24(%esp), %ecx\n"
	"	mov %esp, (%eax)\n"
	"	mov %ecx, %esp\n"
	"	pop %edi\n"
	"	pop %esi\n"
	"	pop %ebx\n"
	"	pop %ebp\n"
	"	ret\n");

static void run_new_thread()
{
	g_thread->function(g_thread->parameter);
	g_thread->function = 0;
	switch_stack(&g_thread->stack, g_kernel_stack);
}

void kernel_start_thread(void (*function)(void *), void *parameter)
{
	for (s_thread *thread = g_threads; thread < g_threads + k_thread_count; thread++)
		if (thread->function == 0)
		{
			thread->function = function;
			thread->parameter = parameter;
			thread->waits = 0;
			void **top = (void **)(thread->room + k_thread_stack - 40);    // so that the function finds the stack as after a call
			top[0] = top[1] = top[2] = top[3] = 0;    // the registers
			top[4] = (void *)run_new_thread;
			top[5] = 0;
			thread->stack = top;
			return;
		}
	stop_with("too many threads", k_thread_count);
}

// Lets each thread run that has nothing to wait for. Returns true if there was one.
static bool run_threads()
{
	bool ran = false;
	for (s_thread *thread = g_threads; thread < g_threads + k_thread_count; thread++)
	{
		if (thread->function == 0)
			continue;
		if (thread->waits && thread->due <= g_time)
		{
			thread->waits = 0;
			thread->result = STATUS_TIMEOUT;
		}
		if (thread->waits)
			continue;
		g_thread = thread;
		switch_stack(&g_kernel_stack, thread->stack);
		g_thread = 0;
		if (g_interrupt_level != PASSIVE_LEVEL)
			stop_with("a thread waits or ends at the interrupt level", g_interrupt_level);
		ran = true;
	}
	return ran;
}

dword *last_error()
{
	return g_thread != 0 ? &g_thread->last_error : &g_kernel_last_error;
}

// ---- events

extern "C" { OBJECT_TYPE ExEventObjectType; }

struct s_event                    // behind a handle
{
	KEVENT event;
	long references;              // the handle is one of them
};

extern "C" LONG NTAPI KeSetEvent(PRKEVENT event, KPRIORITY, BOOLEAN)
{
	LONG old = event->Header.SignalState;
	event->Header.SignalState = 1;
	for (s_thread *thread = g_threads; thread < g_threads + k_thread_count; thread++)
	{
		if (thread->function == 0 || !thread->waits)
			continue;
		for (dword i = 0; i < thread->object_count; i++)
			if (thread->objects[i] == event && event->Header.SignalState)
			{
				thread->waits = 0;
				thread->result = i;
				if (event->Header.Type == SynchronizationEvent)
					event->Header.SignalState = 0;
				break;
			}
	}
	return old;
}

// Waits until one of several events is set, or until the time has run out; without a time as long as it takes.
extern "C" NTSTATUS NTAPI KeWaitForMultipleObjects(ULONG count, PVOID objects[], WAIT_TYPE type, KWAIT_REASON, KPROCESSOR_MODE, BOOLEAN,
	PLARGE_INTEGER timeout, PKWAIT_BLOCK)
{
	if (g_interrupt_level != PASSIVE_LEVEL || g_thread == 0)
		stop_with("somebody waits who must not, at the interrupt level", g_interrupt_level);
	if (count > k_most_objects || type != WaitAny)
		stop_with("a wait that this kernel does not know, for so many objects", count);
	for (dword i = 0; i < count; i++)
	{
		KEVENT *event = (KEVENT *)objects[i];
		if (event->Header.SignalState)
		{
			if (event->Header.Type == SynchronizationEvent)
				event->Header.SignalState = 0;
			return i;
		}
		g_thread->objects[i] = event;
	}
	g_thread->object_count = count;
	g_thread->due = timeout != 0 ? due_time(timeout->QuadPart) : k_no_time;
	g_thread->waits = 1;
	switch_stack(&g_thread->stack, g_kernel_stack);
	return g_thread->result;
}

extern "C" NTSTATUS NTAPI KeWaitForSingleObject(PVOID object, KWAIT_REASON reason, KPROCESSOR_MODE mode, BOOLEAN alertable, PLARGE_INTEGER timeout)
{
	return KeWaitForMultipleObjects(1, &object, WaitAny, reason, mode, alertable, timeout, 0);
}

// Waits a number of milliseconds; with 0 it only lets the others run.
extern "C" void __stdcall Sleep(unsigned long milliseconds)
{
	LARGE_INTEGER time;
	time.QuadPart = MILLISECONDS_FROM_NOW((int64)milliseconds);
	KeWaitForMultipleObjects(0, 0, WaitAny, UserRequest, UserMode, 0, &time, 0);
}

// The same for a handle; 0xffffffff milliseconds stand for no limit.
extern "C" unsigned long __stdcall WaitForSingleObject(void *handle, unsigned long milliseconds)
{
	LARGE_INTEGER time;
	time.QuadPart = MILLISECONDS_FROM_NOW((int64)milliseconds);
	return KeWaitForSingleObject(handle, UserRequest, UserMode, 0, milliseconds != 0xffffffff ? &time : 0);
}

HANDLE kernel_make_event(EVENT_TYPE type)
{
	s_event *made = (s_event *)ExAllocatePoolWithTag(sizeof(s_event), 'tnvE');
	made->event.Header.Type = (UCHAR)type;
	made->event.Header.SignalState = 0;
	made->references = 1;
	return (HANDLE)made;
}

extern "C" NTSTATUS NTAPI ObReferenceObjectByHandle(HANDLE handle, POBJECT_TYPE type, PVOID *object)
{
	if (type != &ExEventObjectType)
		stop_with("a handle for something that is no event", 0);
	((s_event *)handle)->references++;
	*object = handle;
	return STATUS_SUCCESS;
}

extern "C" VOID FASTCALL ObfDereferenceObject(PVOID object)
{
	s_event *event = (s_event *)object;
	if (event->references <= 0)
		stop_with("one reference to an event too many was given back", 0);
	if (--event->references == 0)
		ExFreePool(event);
}

// ---- memory. All of it is one array, cut into blocks in a row. Each block has a head in front of it and a guard behind it

enum { k_pool_size = 0x100000, k_guard_size = 16, k_guard_byte = 0xfd, k_new_byte = 0xcd, k_free_byte = 0xdd };

struct s_pool_block
{
	dword size;                   // of all of it, with this head and the guard; 0 = the end of the row
	dword asked;                  // of what the caller has asked for
	dword tag;
	dword used;
};
// It begins at the start of a page, because the driver of the chip takes two blocks for a packet that crosses into another page: so the same
// packets do in every build.
static byte g_pool[k_pool_size] __attribute__((aligned(PAGE_SIZE)));

static s_pool_block *next_block(s_pool_block *block) { return (s_pool_block *)((byte *)block + block->size); }

static void start_memory()
{
	s_pool_block *first = (s_pool_block *)g_pool;
	first->size = k_pool_size - sizeof(s_pool_block);
	first->used = 0;
	next_block(first)->size = 0;
}

static void test_guard(const s_pool_block *block)
{
	const byte *guard = (const byte *)(block + 1) + block->asked;
	for (long i = 0; i < k_guard_size; i++)
		if (guard[i] != k_guard_byte)
			stop_with("somebody has written behind the end of the block with the tag", block->tag);
}

// Gives a block of memory, full of the byte cd, or 0 if there is no room. `tag`: a name for the memory, four letters.
extern "C" PVOID NTAPI ExAllocatePoolWithTag(SIZE_T asked, ULONG tag)
{
	dword size = (asked + sizeof(s_pool_block) + k_guard_size + 15) & ~15;
	for (s_pool_block *block = (s_pool_block *)g_pool; block->size != 0; block = next_block(block))
	{
		// joins what is free from here on
		while (!block->used && next_block(block)->size != 0 && !next_block(block)->used)
			block->size += next_block(block)->size;
		if (block->used || block->size < size)
			continue;
		if (block->size > size)
		{
			s_pool_block *rest = (s_pool_block *)((byte *)block + size);
			rest->size = block->size - size;
			rest->used = 0;
			block->size = size;
		}
		block->asked = asked;
		block->tag = tag;
		block->used = 1;
		memset(block + 1, k_new_byte, asked);
		memset((byte *)(block + 1) + asked, k_guard_byte, k_guard_size);
		return block + 1;
	}
	return 0;
}

extern "C" VOID NTAPI ExFreePool(PVOID memory)
{
	for (s_pool_block *block = (s_pool_block *)g_pool; block->size != 0; block = next_block(block))
		if (block + 1 == memory && block->used)
		{
			test_guard(block);
			memset(block + 1, k_free_byte, block->asked);
			block->used = 0;
			return;
		}
	stop_with("this is no block of memory that could be freed", (dword)memory);
}

void kernel_count_memory(dword *blocks, dword *bytes)
{
	*blocks = *bytes = 0;
	for (s_pool_block *block = (s_pool_block *)g_pool; block->size != 0; block = next_block(block))
		if (block->used)
		{
			test_guard(block);
			++*blocks;
			*bytes += block->asked;
		}
}

void kernel_name_blocks()
{
	for (s_pool_block *block = (s_pool_block *)g_pool; block->size != 0; block = next_block(block))
		if (block->used)
		{
			char name[5] = { (char)block->tag, (char)(block->tag >> 8), (char)(block->tag >> 16), (char)(block->tag >> 24), 0 };
			note("still in use: %u bytes, %s", block->asked, name);
		}
}

// Memory of a program, from the same place.
extern "C" void *__stdcall LocalAlloc(unsigned int flags, unsigned long size)
{
	void *memory = ExAllocatePoolWithTag(size, 'lcoL');
	if (memory != 0 && (flags & LMEM_ZEROINIT))
		memset(memory, 0, size);
	return memory;
}

extern "C" void *__stdcall LocalFree(void *memory)
{
	ExFreePool(memory);
	return 0;
}

// ---- all together

void kernel_start(const s_console_setup *setup)
{
	g_first_tick = setup->first_tick;
	g_date = setup->date;
	set_time(0);
	LINK_INITIALIZE(&g_deferred_calls);
	LINK_INITIALIZE(&g_timers);
	start_memory();
}

int64 kernel_next_time()
{
	KTIMER *timer = first_timer();
	int64 next = timer != 0 ? timer->DueTime.QuadPart : k_no_time;
	if (chip_next_time() < next)
		next = chip_next_time();
	for (s_thread *thread = g_threads; thread < g_threads + k_thread_count; thread++)
		if (thread->function != 0 && (thread->waits ? thread->due : g_time) < next)
			next = thread->waits ? thread->due : g_time;
	return next;
}

// Goes from one moment at which something is due to the next one, up to `until`. In each of them the chip comes first, then the timers with the
// deferred calls that they queue, then the threads that wait no more.
void kernel_run(int64 until)
{
	for (;;)
	{
		chip_works();
		run_timers();
		while (run_threads())
			chip_works();
		int64 next = kernel_next_time();
		if (next > until)
			break;
		if (next > g_time)
			set_time(next);
	}
	if (until > g_time)
		set_time(until);
}
