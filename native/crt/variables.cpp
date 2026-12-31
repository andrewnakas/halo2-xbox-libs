// The variables that these files of src/libcmt only declare: those that begin empty, those that point to a function, and the lists of functions that run at the
// start and at the end. The tables come from the executable, see from_executable.cpp.
#include "crt_lib.h"
#include "crt_files.h"
#include "start_lists.h"

extern "C"
{
	// ---- what begins empty

	// heap.cpp, files.cpp, file_handles.cpp, streams.cpp
	int g_heap_kind, g_malloc_calls_new_handler;
	int (__cdecl *g_new_handler)(size_t);
	int g_withheld_permissions, g_default_file_mode;
	s_file_handle *g_file_handles[64];
	unsigned int g_file_handle_count;
	FILE **g_streams;
	int g_stream_count, g_stream_changes, g_new_stream_flags;

	// thread_data.cpp and locks.cpp
	struct s_thread_notify { void *next, *previous; void (__stdcall *routine)(int starts); };      // the same as in thread_data.cpp, which has it for itself
	s_thread_data *g_early_thread_data;
	s_thread_notify g_thread_notification;
	int (__stdcall *g_create_lock)(void *critical_section, unsigned long spins);
	unsigned char g_static_locks[14][k_critical_section_size];         // for each lock that is made at the start

	// code_pages.cpp
	int g_code_page, g_code_page_is_multibyte, g_code_page_locale, g_locale_code_page_wanted, g_locale_code_page, g_code_page_initialization_tried;
	unsigned short g_code_page_case_info[12];
	unsigned char g_character_kinds[257], g_character_cases[256];
	s_multibyte_data *g_multibyte_data;

	// program_end.cpp
	exit_function *g_exit_functions, *g_exit_functions_end;
	char g_exit_returns;
	int g_program_ends;
	void (__cdecl *g_purecall_handler)(), (__cdecl *g_message_hook)();

	// ---- the first streams: stdin, stdout and stderr are ready for the file handles 0, 1 and 2

	FILE _iob[k_streams] = { { 0, 0, 0, _IOREAD, 0 }, { 0, 0, 0, _IOWRT, k_file_of_stdout }, { 0, 0, 0, _IOWRT, k_file_of_stderr } };

	// ---- functions

	void __cdecl exit_program_at_once();
	void (__cdecl *g_fatal_exit)(int code) = (void (__cdecl *)(int))exit_program_at_once;
	static void do_nothing() {}                                        // when a thread begins or ends, nothing is to be done
	void (__cdecl *g_thread_begins)() = do_nothing, (__cdecl *g_thread_ends)() = do_nothing;

	int __cdecl _ioinit(), _mtinit(), __initstdio(), __onexitinit(), __initmbctable();
	void __cdecl __endstdio();
}

ENDS_OF_LIST(exit_function, g_c_terminators, ".CRT$XP")
ENDS_OF_LIST(exit_function, g_last_terminators, ".CRT$XT")
// in the order in which they run
LINK_IN_RUNTIME_INITIALIZER(g_thread_data_link, _mtinit)
LINK_IN_RUNTIME_INITIALIZER(g_file_handles_link, _ioinit)
LINK_IN_C_INITIALIZER(g_exit_functions_link, __onexitinit)
LINK_IN_C_INITIALIZER(g_streams_link, __initstdio)
LINK_IN_C_INITIALIZER(g_code_pages_link, __initmbctable)
LINK_IN_C_TERMINATOR(g_streams_end_link, __endstdio)
