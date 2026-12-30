// The clock of a made-up console, and what happens while it goes on. Nothing here looks at a real clock, and no code takes any time: the time only goes
// on when the test or the program says so, when all threads wait, or when somebody waits by looking at the clock again and again. So each run is the same
// every time. Begin with kernel_run.
#include "kernel.h"

const dword k_looks_of_waiting = 100;             // who looks at the clock so often at the same moment must be waiting for it

static int64 g_time;                              // since the start, in units of 100 ns
static dword g_first_tick;
static dword g_looks;                             // at the clock, since it went on
static LIST_ENTRY g_shutdown;                     // the functions to call when the console shuts down
extern "C" volatile DWORD KeTickCount = 0;        // milliseconds

static void set_time(int64 time)
{
	if (time > g_time)
		g_looks = 0;
	g_time = time;
	KeTickCount = g_first_tick + (dword)(time / k_100ns_per_millisecond);
}

int64 kernel_time() { return g_time; }

int64 kernel_next_time()
{
	return MIN(MIN(timers_next_time(), devices_next_time()), threads_next_time());
}

// What is due at this moment. The chips come first, then their interrupts, then the timers.
static void work_of_the_moment()
{
	devices_work();
	run_interrupts();
	run_timers();
}

// Goes from one moment at which something is due to the next one, up to `until`. In each of them the threads that wait no more run last.
void kernel_run(int64 until)
{
	for (;;)
	{
		work_of_the_moment();
		while (run_threads())
			work_of_the_moment();
		int64 next = kernel_next_time();
		if (next > until)
			break;
		if (next > g_time)
			set_time(next);
	}
	if (until > g_time)
		set_time(until);
	devices_work();
}

// Lets the chips, their interrupts and the timers go on, but no other thread.
static void pass_time_alone(dword units)
{
	int64 until = g_time + units;
	for (;;)
	{
		work_of_the_moment();
		int64 next = MIN(timers_next_time(), devices_next_time());
		if (next > until || g_time >= until)
			break;
		set_time(MAX(next, g_time + 1));
	}
	if (until > g_time)
		set_time(until);
	work_of_the_moment();
}

// A thread sleeps so long, and the others go on. Without threads, or where nobody may sleep, only the chips and the timers do.
void kernel_pass_time(dword units)
{
	LARGE_INTEGER time;
	time.QuadPart = -(int64)units;
	if (in_thread() && g_interrupt_level == PASSIVE_LEVEL)
		KeWaitForMultipleObjects(0, 0, WaitAny, UserRequest, UserMode, 0, &time, 0);
	else
		pass_time_alone(units);
}

// Waits without letting other threads run. Libraries do so for a chip.
extern "C" VOID NTAPI KeStallExecutionProcessor(ULONG microseconds)
{
	pass_time_alone(microseconds * 10);
}

// Has to be called by each function with which a program can wait without telling the kernel: by asking for the time, or whether something is over. On
// the console the time goes on meanwhile. Here so many milliseconds go by after a hundred such questions at the same moment.
void look_at_clock(dword milliseconds)
{
	if (++g_looks >= k_looks_of_waiting)
	{
		g_looks = 0;
		kernel_pass_time(milliseconds * k_100ns_per_millisecond);
	}
}

extern "C" VOID NTAPI KeQuerySystemTime(PLARGE_INTEGER time)
{
	look_at_clock(1);
	time->QuadPart = g_date + g_time;
}

// Sets the date. It changes nothing for timers that count from now on, and the libraries have no others.
extern "C" NTSTATUS NTAPI NtSetSystemTime(PLARGE_INTEGER time, PLARGE_INTEGER)
{
	g_date = time->QuadPart - g_time;
	return STATUS_SUCCESS;
}

// The performance counter: it counts the same units of 100 ns.
extern "C" ULONGLONG NTAPI KeQueryPerformanceCounter() { return g_time; }
extern "C" ULONGLONG NTAPI KeQueryPerformanceFrequency() { return 1000 * k_100ns_per_millisecond; }

// ---- the start and the end

void kernel_start(const s_console_memory *memory, int64 date, dword first_tick)
{
	g_date = date;
	g_first_tick = first_tick;
	set_time(0);
	InitializeListHead(&g_shutdown);
	deferred_calls_start();
	interrupts_start();
	threads_start();
	memory_start(memory);
}

extern "C" VOID NTAPI HalRegisterShutdownNotification(PHAL_SHUTDOWN_REGISTRATION registration, BOOLEAN add)
{
	LIST_ENTRY *entry = &registration->ListEntry;

	if (add)
		InsertTailList(&g_shutdown, entry)
	else
		RemoveEntryList(entry)
}

void kernel_shut_down()
{
	while (g_shutdown.Flink != &g_shutdown)
	{
		LIST_ENTRY *entry = g_shutdown.Flink;
		PHAL_SHUTDOWN_REGISTRATION registration = CONTAINING_RECORD(entry, HAL_SHUTDOWN_REGISTRATION, ListEntry);

		RemoveEntryList(entry);
		InitializeListHead(entry);                // the library takes it out once more
		registration->NotificationRoutine(registration);
	}
}
