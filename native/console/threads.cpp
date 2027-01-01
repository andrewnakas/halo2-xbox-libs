// The threads of a made-up console, and what they wait for: events, locks, the time. The threads take turns: one runs until it waits, then the next one that
// need not wait anymore. A program can also run without a thread, as the one for the sound library does; then it must not wait here. Begin with
// run_threads.
#include "kernel.h"
#include "layout_checks.h"

enum { k_thread_count = 4, k_thread_stack = 0x10000, k_most_objects = 64 /* as many as Windows NT allows */ };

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
};
static s_thread g_threads[k_thread_count];
CONSOLE_MEMORY(g_stacks, _far_stacks, k_thread_count * k_thread_stack);
static s_thread *g_thread;        // the one that runs, 0 for the kernel itself
static void *g_kernel_stack;
static dword g_other_last_error;  // that of a program without a thread

// Stores the registers that a function has to keep and the stack pointer, and goes on where another stack was stored. For each processor two numbers
// describe the stack of a new thread: how many words it has at its end, and which of them switch_stack takes for the place where the thread goes on. In front
// of that are the registers. With so many words the function finds the stack as after a call.
//
// sysv_abi: with 64 bits this function is called in the way of Linux on Windows, too. So the assembly finds its arguments in the same registers, and whoever
// calls it stores those that only Windows wants to be kept.
extern "C" __attribute__((sysv_abi)) void switch_stack(void **from, void *to) __asm__("switch_stack");
#if defined(__i386__)
enum { k_first_words = 10, k_start_word = 4 };
__asm__(
	".text\n"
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
#elif defined(__x86_64__)
enum { k_first_words = 12, k_start_word = 6 };
__asm__(
	".text\n"
	".globl switch_stack\n"
	"switch_stack:\n"
	"	push %rbp\n"
	"	push %rbx\n"
	"	push %r12\n"
	"	push %r13\n"
	"	push %r14\n"
	"	push %r15\n"
	"	mov %rsp, (%rdi)\n"
	"	mov %rsi, %rsp\n"
	"	pop %r15\n"
	"	pop %r14\n"
	"	pop %r13\n"
	"	pop %r12\n"
	"	pop %rbx\n"
	"	pop %rbp\n"
	"	ret\n");
#elif defined(__aarch64__)
enum { k_first_words = 20, k_start_word = 11 };
__asm__(
	".text\n"
	".globl switch_stack\n"
	"switch_stack:\n"
	"	sub sp, sp, #160\n"
	"	stp x19, x20, [sp]\n"
	"	stp x21, x22, [sp, #16]\n"
	"	stp x23, x24, [sp, #32]\n"
	"	stp x25, x26, [sp, #48]\n"
	"	stp x27, x28, [sp, #64]\n"
	"	stp x29, x30, [sp, #80]\n"         // x30 has the place where the function goes on
	"	stp d8, d9, [sp, #96]\n"
	"	stp d10, d11, [sp, #112]\n"
	"	stp d12, d13, [sp, #128]\n"
	"	stp d14, d15, [sp, #144]\n"
	"	mov x2, sp\n"
	"	str x2, [x0]\n"
	"	mov sp, x1\n"
	"	ldp x19, x20, [sp]\n"
	"	ldp x21, x22, [sp, #16]\n"
	"	ldp x23, x24, [sp, #32]\n"
	"	ldp x25, x26, [sp, #48]\n"
	"	ldp x27, x28, [sp, #64]\n"
	"	ldp x29, x30, [sp, #80]\n"
	"	ldp d8, d9, [sp, #96]\n"
	"	ldp d10, d11, [sp, #112]\n"
	"	ldp d12, d13, [sp, #128]\n"
	"	ldp d14, d15, [sp, #144]\n"
	"	add sp, sp, #160\n"
	"	ret\n");
#elif defined(__arm__)
enum { k_first_words = 25, k_start_word = 24 };
__asm__(
	".text\n"
	".arm\n"
	".globl switch_stack\n"
	"switch_stack:\n"
	"	push {r4-r11, lr}\n"               // lr has the place where the function goes on
	"	vpush {d8-d15}\n"
	"	str sp, [r0]\n"
	"	mov sp, r1\n"
	"	vpop {d8-d15}\n"
	"	pop {r4-r11, pc}\n");
#endif

// On Windows with 64 bits a function may write into the four words above the place where it goes back to: so a new stack has to have these, too.
CHECK_LAYOUT(sizeof(void *) == 4 || k_first_words - k_start_word - 1 >= 1 + 4);

// Where a new thread begins: runs its function, and gives its place back.
static void run_new_thread()
{
	g_thread->function(g_thread->parameter);
	g_thread->function = 0;
	switch_stack(&g_thread->stack, g_kernel_stack);
}

// Prepares a stack, whose end is a multiple of 16, for switch_stack: that then begins with `start`. Returns the stack pointer.
static void *new_stack(byte *end, void (*start)())
{
	void **top = (void **)end - k_first_words;
	memset(top, 0, k_first_words * sizeof(top[0]));
	top[k_start_word] = (void *)start;
	return top;
}

void kernel_start_thread(void (*function)(void *), void *parameter)
{
	for (s_thread *thread = g_threads; thread < g_threads + k_thread_count; thread++)
		if (thread->function == 0)
		{
			thread->function = function;
			thread->parameter = parameter;
			thread->waits = 0;
			thread->stack = new_stack(g_stacks + (thread - g_threads + 1) * k_thread_stack, run_new_thread);
			return;
		}
	stop_with("too many threads", k_thread_count);
}

// Lets each thread run that has nothing to wait for. Returns true if there was one.
bool run_threads()
{
	bool ran = false;
	for (s_thread *thread = g_threads; thread < g_threads + k_thread_count; thread++)
	{
		if (thread->function == 0)
			continue;
		if (thread->waits && thread->due <= kernel_time())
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

bool in_thread() { return g_thread != 0; }

int64 threads_next_time()
{
	int64 next = k_no_time;
	for (s_thread *thread = g_threads; thread < g_threads + k_thread_count; thread++)
	{
		int64 due = thread->waits ? thread->due : kernel_time();
		if (thread->function != 0 && due < next)
			next = due;
	}
	return next;
}

void threads_start()
{
	memset(g_threads, 0, sizeof(g_threads));
	g_thread = 0;
	g_locks_held = 0;
}

// ---- the last error, which each thread has for itself

static dword *last_error() { return g_thread != 0 ? &g_thread->last_error : &g_other_last_error; }

extern "C" void __stdcall SetLastError(unsigned long error) { *last_error() = error; }
extern "C" unsigned long __stdcall GetLastError() { return *last_error(); }

// ---- events

extern "C" { OBJECT_TYPE ExEventObjectType; }

struct s_event                    // behind a handle
{
	KEVENT event;
	long references;              // the handle is one of them
	dword signals;                // how often NtSetEvent has set it
};

// Sets an event, and lets the threads go on that wait for it: all of them, or of a SynchronizationEvent the first one, for which it is cleared again.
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

// A number of milliseconds as the kernel takes it: a time below 0 counts from now on.
static int64 from_now(dword milliseconds) { return -(int64)milliseconds * k_100ns_per_millisecond; }

// Waits a number of milliseconds; with 0 it only lets the others run.
extern "C" void __stdcall Sleep(unsigned long milliseconds)
{
	LARGE_INTEGER time;
	time.QuadPart = from_now(milliseconds);
	KeWaitForMultipleObjects(0, 0, WaitAny, UserRequest, UserMode, 0, &time, 0);
}

// The same for a handle; 0xffffffff milliseconds stand for no limit.
extern "C" unsigned long __stdcall WaitForSingleObject(void *handle, unsigned long milliseconds)
{
	LARGE_INTEGER time;
	time.QuadPart = from_now(milliseconds);
	return KeWaitForSingleObject(handle, UserRequest, UserMode, 0, milliseconds != 0xffffffff ? &time : 0);
}

HANDLE kernel_make_event(EVENT_TYPE type)
{
	s_event *made = (s_event *)ExAllocatePoolWithTag(sizeof(s_event), 'tnvE');
	made->event.Header.Type = (UCHAR)type;
	made->event.Header.SignalState = 0;
	made->references = 1;
	made->signals = 0;
	return (HANDLE)made;
}

dword kernel_count_signals(HANDLE event) { return ((s_event *)event)->signals; }

extern "C" NTSTATUS NTAPI NtSetEvent(HANDLE handle, PLONG)
{
	((s_event *)handle)->signals++;
	KeSetEvent(&((s_event *)handle)->event, 0, 0);
	return STATUS_SUCCESS;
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

// ---- locks. The thread that has one may take it again. Its owner is the number of the thread, 1 for a program without one

dword g_locks_held;

static HANDLE this_thread() { return (HANDLE)(g_thread != 0 ? g_thread - g_threads + 2 : 1); }

extern "C" VOID NTAPI RtlInitializeCriticalSection(PRTL_CRITICAL_SECTION lock)
{
	lock->LockCount = -1;
	lock->RecursionCount = 0;
	lock->OwningThread = 0;
}

extern "C" VOID NTAPI RtlEnterCriticalSection(PRTL_CRITICAL_SECTION lock)
{
	while (lock->RecursionCount != 0 && lock->OwningThread != this_thread())
		kernel_pass_time(k_100ns_per_millisecond);
	lock->LockCount++;
	if (lock->RecursionCount++ == 0)
	{
		lock->OwningThread = this_thread();
		g_locks_held++;
	}
}

// A public function of the sound library ends with this. A program can wait with such calls alone, as sound_output_turn_on in src/bink does until a sound
// has stopped, so they count as looks at the clock.
extern "C" VOID NTAPI RtlLeaveCriticalSection(PRTL_CRITICAL_SECTION lock)
{
	if (lock->RecursionCount == 0 || lock->OwningThread != this_thread())
		stop_with("a lock is given back by somebody who does not have it", 0);
	lock->LockCount--;
	if (--lock->RecursionCount != 0)
		return;
	lock->OwningThread = 0;
	if (--g_locks_held == 0 && g_interrupt_level == PASSIVE_LEVEL)
		look_at_clock(10);
}

// A deferred call here does not run in the middle of a calculation, so there is nothing to keep.
extern "C" NTSTATUS NTAPI KeSaveFloatingPointState(PKFLOATING_SAVE) { return STATUS_SUCCESS; }
extern "C" NTSTATUS NTAPI KeRestoreFloatingPointState(PKFLOATING_SAVE) { return STATUS_SUCCESS; }
