// The time of the console, which is that of the PC, and what happens by itself while it goes on: the chips and the timers. Begin with kernel_idle.
//
// A real console breaks off whatever runs when a chip or a timer wants something. Here waits, date queries and some lock releases call do_due_work.
// It runs only at PASSIVE_LEVEL and never recursively. Only KeTickCount goes on without any call, because programs look at it in loops.
#include "parts.h"

static int64 g_start;                                   // system_time() when the console was switched on
bool g_does_due_work;
extern "C" { volatile DWORD KeTickCount; }              // milliseconds since the start; starts over after 49.7 days

// Each look at the time also brings KeTickCount up to date: so whoever goes on or is called because a time is over sees that by both. Two threads of the PC call
// this. The count advances modulo 2^32.
int64 kernel_time()
{
	const int64 time = system_time() - g_start;
	const dword now = (dword)(time / k_100ns_per_millisecond);
	dword old;

	do
		old = KeTickCount;
	while ((long)(now - old) > 0 && !__sync_bool_compare_and_swap(&KeTickCount, old, now));
	return time;
}

static void tick() { kernel_time(); }

void clock_start()
{
	g_start = system_time();
	g_date = system_date();
	system_call_each_millisecond(tick);
}

void do_due_work()
{
	if (g_does_due_work || g_interrupt_level != PASSIVE_LEVEL)
		return;
	g_does_due_work = true;
	devices_work();
	run_interrupts();
	run_timers();
	g_does_due_work = false;
}

void do_due_work_now_and_then()
{
	static dword last_tick;
	if (KeTickCount == last_tick)
		return;
	last_tick = KeTickCount;
	do_due_work();
}

void kernel_idle()
{
	int64 next = MIN(MIN(timers_next_time(), devices_next_time()), threads_next_time());

	if (next == k_no_time)
		stop_with("all threads wait for something that never comes", threads_count());
	// One look at the clock for the question and for the length of the pause: between two looks the time could pass `next`, and a negative delay
	// could turn into a long unsigned wait on Windows
	const int64 now = kernel_time();
	if (next > now)
		system_sleep(next - now);
	do_due_work();
}

// ---- the time, for the libraries

// Gives the date of the console: units of 100 ns since 1601.
extern "C" VOID NTAPI KeQuerySystemTime(PLARGE_INTEGER time)
{
	do_due_work();
	time->QuadPart = g_date + kernel_time();
}

// Sets the date of the console. That of the PC stays.
extern "C" NTSTATUS NTAPI NtSetSystemTime(PLARGE_INTEGER time, PLARGE_INTEGER old)
{
	if (old != 0)
		old->QuadPart = g_date + kernel_time();
	g_date = time->QuadPart - kernel_time();
	return STATUS_SUCCESS;
}

// A fast clock, and how often it counts in a second.
extern "C" ULONGLONG NTAPI KeQueryPerformanceCounter() { return kernel_time(); }
extern "C" ULONGLONG NTAPI KeQueryPerformanceFrequency() { return k_100ns_per_second; }

// The counter of the console's processor, for QueryPerformanceCounter: it counts 733,333,333 times in a second, 220 / 3 times in 100 ns.
extern "C" qword read_time_stamp() { return kernel_time() * 220 / 3; }

// Waits without letting anybody else run.
extern "C" VOID NTAPI KeStallExecutionProcessor(ULONG microseconds) { system_sleep(microseconds * (k_100ns_per_millisecond / 1000)); }
