// The variables that these files of src/xapilib only declare, for whoever uses the library outside of the console. Their values in the original are in the
// executable. Here are those that begin empty, the numbers of UTF-8 and UTF-16, and for the heap and the memory of the chips a choice of ours.
#include "xapi_lib.h"

extern "C"
{
	// ---- what begins empty

	exception_filter g_unhandled_exception_filter;
	DWORD g_heap_debug_flags;
	HANDLE g_process_heap;                         // your program makes it with HeapCreate
	void *(__stdcall *g_online_signature_begin_call)(unsigned long);      // these three are functions of the online library, if it is there
	unsigned long (__stdcall *g_online_signature_add_call)(void *, const void *, unsigned long);
	unsigned long (__stdcall *g_online_signature_end_call)(void *, void *);
	KFLOATING_SAVE g_saved_floating_point_state;
	qword g_original_code_descriptor;              // no code of a kernel is kept from running here, see rest.cpp

	KDPC g_power_down_dpc;                         // XapiInitAutoPowerDown makes these two
	KTIMER g_power_down_timer;
	BOOL g_power_down_wanted, g_power_down_setting_failed;
	KEVENT g_disk_idle_event;                      // your program makes it with KeInitializeEvent, if it has XapiShutdownNotification called

	// your program makes the lock with RtlInitializeCriticalSection before its first thread; the list has nothing in it but itself
	RTL_CRITICAL_SECTION g_thread_notify_lock;
	LIST_ENTRY g_thread_notify_list = { &g_thread_notify_list, &g_thread_notify_list };

	// today's compilers give each thread its variables by themselves
	extern const s_tls_directory g_tls_directory = { 0 };
	DWORD g_thread_storage_size;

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

	// ---- a choice of ours. The test gives the original the same numbers: OUR_CHOICE in native/xapilib/tests/base_console.py

	SIZE_T g_heap_segment_reserve = 0x40000;
	SIZE_T g_heap_segment_commit = 0x4000;
	SIZE_T g_heap_decommit_total_threshold = 0x8000;
	SIZE_T g_heap_decommit_block_threshold = 0x3000;
	DWORD g_physical_protections[4] = { PAGE_READONLY, PAGE_READWRITE, PAGE_READWRITE, PAGE_READWRITE };      // no write combining for the chips
}
