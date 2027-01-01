// The kernel of native/pc under the runs that native/system has for the made-up one: test_pc_steps.py plays selected runs on both. Everything between the test and the
// library is what native/system has, but for the kernel, which here is no test but libpc.a. This file connects the two. Begin with own_variables below.
//
// Three things are not those of a PC, so that two runs are the same: the clock (clock_of_a_test.cpp); the memory for the chips, which lies where the console has
// it; and the log, whose lines go to the test. native/build.py says with `asked` which functions of libpc.a the linker replaces.
#include "console.h"              // native/system/console
#include "../parts.h"

extern "C"
{
	// ---- the start

	// The main function of native/system calls this one when it has put the memory in its places, and waits for the first order of the test next: here the
	// console is switched on. The test says in the environment which folder has the drives.
	s_own_variables __real__Z13own_variablesv();
	s_own_variables __wrap__Z13own_variablesv()
	{
		kernel_start_here(getenv("FOLDER_OF_THE_CONSOLE"), 0);
		return __real__Z13own_variablesv();
	}

	// ---- the log

	void __wrap__Z10kernel_logPKcz(const char *format, ...)
	{
		char text[256];
		va_list values;
		va_start(values, format);
		vsnprintf(text, sizeof(text), format, values);
		va_end(values);
		ask("kernel_log", (dword)text);
	}

	// ---- the game and other libraries, which the test answers for

	int title_main(int, char **, char **) { return ask("title_main", 0, 0, 0); }
	dword video_cable_kind() { return ask("video_cable_kind"); }
	dword PhyGetLinkState(BOOLEAN again) { return ask("PhyGetLinkState", again); }
	NTSTATUS PhyInitialize(BOOLEAN force, PVOID more) { return ask("PhyInitialize", force, (dword)more); }
	struct c_stack *g_network_stack;                    // the network library does not run

	// ---- what the test calls besides the library

	static dword rest_for(dword milliseconds)           // the first thread of the game does nothing for a while
	{
		LARGE_INTEGER time;
		time.QuadPart = -(int64)milliseconds * k_100ns_per_millisecond;
		return KeDelayExecutionThread(UserMode, FALSE, &time);
	}
	static dword write_memory(void *to, const void *from, dword size) { memcpy(to, from, size); return 0; }
	static dword set_memory_left(dword pages) { g_most_pages = g_allocations_left = pages; return 0; }
}

extern int64 g_time_of_a_look;    // clock_of_a_test.cpp
static dword set_time_of_a_look(dword milliseconds) { g_time_of_a_look = milliseconds * k_100ns_per_millisecond; return 0; }

extern "C" BOOL __stdcall XapiFormatFATVolumeEx(OBJECT_STRING *name, ULONG cluster_size);       // src/xapilib/disk.cpp
static const s_function k_functions[] = { FUNCTION(rest_for), FUNCTION(write_memory), FUNCTION(set_memory_left), FUNCTION(set_time_of_a_look),
	FUNCTION(KeQuerySystemTime),
	FUNCTION(NtSetSystemTime), FUNCTION(ExSaveNonVolatileSetting), FUNCTION(IoCreateSymbolicLink), FUNCTION(IoDeleteSymbolicLink),
	FUNCTION(NtOpenSymbolicLinkObject), FUNCTION(NtQuerySymbolicLinkObject), FUNCTION(NtOpenFile), FUNCTION(NtDeviceIoControlFile),
	FUNCTION(NtClose), FUNCTION(XeLoadSection), FUNCTION(RtlInitializeCriticalSection), FUNCTION(RtlEnterCriticalSection), FUNCTION(RtlLeaveCriticalSection),
	FUNCTION(HalRegisterShutdownNotification), FUNCTION(HalReturnToFirmware), FUNCTION(XapiFormatFATVolumeEx),
	FUNCTION(KeInitializeTimerEx), FUNCTION(KeInitializeDpc), FUNCTION(KeSetTimerEx), FUNCTION(KeWaitForSingleObject), FUNCTION(KeCancelTimer) };
KNOWN_FUNCTIONS(k_functions)

// ---- the devices: only memory for the chips, at the address that it has on the console

void devices_start()
{
	const dword k_pool = 0x1000000;
	byte *const all = (byte *)k_physical_address;
	const s_console_memory memory = { all, k_physical_size - k_pool, all + k_physical_size - k_pool, k_pool, pages_are_left };
	memory_start(&memory);
}

s_stretch memory_with_numbers() { return { (const byte *)k_physical_address, k_physical_size, k_physical_address }; }
dword physical_address(const void *address) { return (dword)address - k_physical_address; }
void devices_work() {}
int64 devices_next_time() { return k_no_time; }
dword devices_interrupt() { return 0; }
