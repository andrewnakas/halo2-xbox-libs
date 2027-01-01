// The tables of the C library's other half that come from the executable of the game: see native/values/values.h. src/libcmt says what each holds. The records are
// the same as in its files, which have them for themselves.
#include "values.h"

struct s_numbered_lock { void *lock; int kind; };
struct s_exception_action { unsigned long exception; int signal; void *handler; };
struct s_fatal_message { unsigned int number; const char *text; };

extern "C"
{
	// locks.cpp: which locks are made at the start
	WRITABLE(s_numbered_lock, g_locks, 36);
	RECORDS(g_locks, 36, 0x4625e0, "ad")

	// thread_data.cpp: the exceptions with their signals, for which nobody has a function at the start; and the errors of the system with their values of errno
	WRITABLE(s_exception_action, g_exception_actions, 10);
	RECORDS(g_exception_actions, 10, 0x462778, "dda")
	NUMBERS(uint32_t, g_error_numbers, 90, 0x462398)

	// program_end.cpp
	WRITABLE(s_fatal_message, g_fatal_messages, 19);
	RECORDS(g_fatal_messages, 19, 0x462800, "dt")

	// code_pages.cpp
	NUMBERS(uint8_t, g_kind_bits, 4, 0x462898)
	NUMBERS(uint8_t, g_code_pages, 300, 0x4628a0)
}
