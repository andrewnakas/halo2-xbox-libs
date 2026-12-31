// The variables that src/xapilib only declares: those that begin empty, those that point to others, and the numbers of UTF-8 and UTF-16. The names of drives and
// folders and the defaults of a heap come from the executable, see from_executable.cpp.
#include "xapi_lib.h"
#include "critical_sections.h"
#include "start_lists.h"

extern "C"
{
	// ---- what begins empty

	HANDLE g_process_heap;
	qword g_original_code_descriptor;
	DWORD g_thread_storage_size, g_heap_debug_flags;
	exception_filter g_unhandled_exception_filter;
	void *(__stdcall *g_online_signature_begin_call)(unsigned long);      // these three are functions of the online library, if it is there
	unsigned long (__stdcall *g_online_signature_add_call)(void *, const void *, unsigned long);
	unsigned long (__stdcall *g_online_signature_end_call)(void *, void *);
	KFLOATING_SAVE g_saved_floating_point_state;
	KDPC g_power_down_dpc;                         // XapiInitAutoPowerDown makes these two
	KTIMER g_power_down_timer;
	BOOL g_power_down_wanted, g_power_down_setting_failed;

	// ---- what is ready from the start: the routines that a new thread calls, with their lock; and whether the disk is at rest

	RTL_CRITICAL_SECTION g_thread_notify_lock = FREE_CRITICAL_SECTION(g_thread_notify_lock);
	LIST_ENTRY g_thread_notify_list = { &g_thread_notify_list, &g_thread_notify_list };
	KEVENT g_disk_idle_event =
	{
		{ NotificationEvent, 0, sizeof(KEVENT) / sizeof(LONG), 0, 0, { &g_disk_idle_event.Header.WaitListHead, &g_disk_idle_event.Header.WaitListHead } }
	};

	// ---- the entries of the cache table that were chosen for the drives Z: and N:

	DWORD g_utility_drive_entry = 0xffffffff, g_secondary_drive_entry = 0xffffffff;          // k_no_entry in utility_drive.cpp

	// ---- public numbers: UTF-8 as in RFC 2279, with characters of up to six bytes, and UTF-16 as in RFC 2781

#define EIGHT(n) n, n, n, n, n, n, n, n
#define BYTES_32(n) EIGHT(n), EIGHT(n), EIGHT(n), EIGHT(n)
	extern const signed char g_utf8_following_bytes[256] =
	{
		BYTES_32(0), BYTES_32(0), BYTES_32(0), BYTES_32(0),      // one byte alone
		BYTES_32(0), BYTES_32(0),                                // no first byte
		BYTES_32(1),                                             // from c0 on
		EIGHT(2), EIGHT(2), EIGHT(3), 4, 4, 4, 4, 5, 5, 5, 5,    // from e0, f0, f8 and fc on; fe and ff begin no character, and count as fc
	};

	// What the marks add up to when the bytes are put together six bits at a time: that of the first byte, and 80 for each byte after it
#define AND_ONE_MORE(marks) (((marks) << 6) + 0x80)
	extern const DWORD g_utf8_offsets[6] =
	{
		0,
		AND_ONE_MORE(0xc0u),
		AND_ONE_MORE(AND_ONE_MORE(0xe0u)),
		AND_ONE_MORE(AND_ONE_MORE(AND_ONE_MORE(0xf0u))),
		AND_ONE_MORE(AND_ONE_MORE(AND_ONE_MORE(AND_ONE_MORE(0xf8u)))),
		AND_ONE_MORE(AND_ONE_MORE(AND_ONE_MORE(AND_ONE_MORE(AND_ONE_MORE(0xfcu))))),
	};
	extern const DWORD g_unicode_replacement = 0xfffd;
	extern const DWORD g_utf16_last_single = 0xffff;
	extern const DWORD g_utf16_last = 0x10ffff;
	extern const int g_utf16_half_shift = 10;
	extern const DWORD g_utf16_pair_base = 0x10000;
	extern const DWORD g_utf16_half_mask = 0x3ff;
	extern const DWORD g_utf16_first_half = 0xd800;
	extern const DWORD g_utf16_second_half = 0xdc00;
}

// ---- the lists of functions for the start, and for starting another title

ENDS_OF_LIST(initializer, g_runtime_initializers, ".CRT$RI")
ENDS_OF_LIST(initializer, g_c_initializers, ".CRT$XI")
ENDS_OF_LIST(initializer, g_cpp_initializers, ".CRT$XC")
ENDS_OF_LIST(launch_hook, g_launch_hooks, "LAUNCH$")
