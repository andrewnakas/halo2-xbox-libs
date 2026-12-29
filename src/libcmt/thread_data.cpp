// What the library keeps for each thread (s_thread_data in crt_lib.h), and errno, which is part of it. Begin with _getptd.
// @flags /O1
#include "crt_lib.h"
#include <errno.h>
#include "layout_checks.h"

// @symbol __tls_array 0x4
// @symbol __tls_index 0x480100

struct s_notification { void *next, *previous; void (__stdcall *routine)(int starts); };      // an entry in the list of src/xapilib/threads.cpp
CHECK_SIZE(s_notification, 0xc);
struct s_error_number { unsigned long os_error; int error; };
CHECK_SIZE(s_error_number, 0x8);
enum
{
	k_error_numbers = 45,         // entries of g_error_numbers
	k_first_access_error = 19, k_last_access_error = 36,    // errors of the system that all become EACCES
	k_first_format_error = 188, k_last_format_error = 202,  // ... ENOEXEC
	DISPATCH_LEVEL = 2,           // interrupt level at which a thread cannot wait any more
	k_bug_not_at_this_level = 10, // the kernel stops the console with this number (IRQL_NOT_LESS_OR_EQUAL)
	k_thread_variables = 0x28     // offset in the kernel's record of a thread: the address of the thread's own variables, or 0
};

extern "C"
{
	__declspec(dllimport) void __stdcall KeBugCheck(unsigned long);
	void __stdcall XRegisterThreadNotifyRoutine(s_notification *, int add);
	void __stdcall _mtxthreadnotification(int starts);
	extern s_thread_data *g_early_thread_data;
	extern unsigned char g_exception_actions[];
	extern int *g_multibyte_data;
	extern s_notification g_thread_notification;
	extern const s_error_number g_error_numbers[k_error_numbers];
	extern void (__cdecl *g_thread_begins)();
	extern void (__cdecl *g_thread_ends)();
}

// The variables that each thread has for itself. The first two belong to src/xapilib/errors.cpp. They stand here because the place of
// thread_data is behind them; the linker joins the two pairs.
__declspec(thread) unsigned long thread_index_first;
__declspec(thread) unsigned long thread_last_error;
__declspec(thread) s_thread_data *thread_data;

// The processor block, the kernel's record of the running processor, starts at fs:[0]: at 0x24 the interrupt level, at 0x28 the record
// of the running thread.
__forceinline unsigned char current_irql() { __asm movzx eax, byte ptr fs:[0x24] }
__forceinline char *current_thread() { __asm mov eax, fs:[0x28] }

// Returns the place where the pointer to this thread's data stands. All threads without variables of their own share one place.
// At the interrupt level DISPATCH_LEVEL or above it stops the console.
__forceinline s_thread_data **thread_data_place()
{
	if (current_irql() >= DISPATCH_LEVEL)
		KeBugCheck(k_bug_not_at_this_level);
	if (*(void **)(current_thread() + k_thread_variables) != 0)
		return &thread_data;
	return &g_early_thread_data;
}

// Sets the members that do not begin with 0.
__forceinline void begin_thread_data(s_thread_data *thread)
{
	thread->exception_actions = g_exception_actions;
	thread->random_seed = 1;
}

#pragma auto_inline(off)

// Returns the data of the running thread, and makes it when it is first asked for. Without memory the program ends.
// @retail 0x326079
extern "C" s_thread_data *__cdecl _getptd()
{
	s_thread_data **place = thread_data_place();
	s_thread_data *thread = *place;
	if (thread == 0)
	{
		if ((thread = (s_thread_data *)calloc(1, sizeof(s_thread_data))) != 0)
		{
			*place = thread;
			begin_thread_data(thread);
			thread->id = GetCurrentThreadId();
			thread->handle = -1;
		}
		else
			_amsg_exit(k_message_no_thread_data);
	}
	return thread;
}

// Frees the data of a thread with all that hangs on it; null is allowed.
// @retail 0x3260fb
extern "C" void __stdcall _freefls(void *data)
{
	s_thread_data *thread = (s_thread_data *)data;
	int *multibyte_data;
	if (thread != 0)
	{
		if (thread->buffer_24)
			free(thread->buffer_24);
		if (thread->buffer_2c)
			free(thread->buffer_2c);
		if (thread->buffer_34)
			free(thread->buffer_34);
		if (thread->buffer_3c)
			free(thread->buffer_3c);
		if (thread->buffer_44)
			free(thread->buffer_44);
		if (thread->buffer_48)
			free(thread->buffer_48);
		if (thread->exception_actions != g_exception_actions)
			free(thread->exception_actions);
		_lock(k_lock_code_page);
		__try
		{
			multibyte_data = thread->multibyte_data;
			if (multibyte_data != 0 && --*multibyte_data == 0 && multibyte_data != g_multibyte_data)
				free(multibyte_data);
		}
		__finally
		{
			_unlock(k_lock_code_page);
		}
		free(thread);
	}
}

// Frees the data of a thread, or with null that of the running thread. In both cases the running thread has no data afterward.
// @retail 0x3261c4
extern "C" void __cdecl _freeptd(s_thread_data *thread)
{
	s_thread_data **place = thread_data_place();
	if (thread == 0)
		thread = *place;
	_freefls(thread);
	*place = 0;
}

// Prepares the library for threads: makes the locks and the data of the first thread, and asks to be told when a thread begins or
// ends. Always returns 0, on failure too. As in the original, the test of the new data is the wrong way round: with memory
// begin_thread_data is left out, so the random numbers of the first thread start from 0, and without memory it writes through a
// null pointer.
// @retail 0x326216
extern "C" int __cdecl _mtinit()
{
	s_thread_data *thread;
	if (!_mtinitlocks())
	{
		_mtdeletelocks();
		return 0;
	}
	thread = (s_thread_data *)calloc(1, sizeof(s_thread_data));
	thread_data = thread;
	if (thread == 0)
		begin_thread_data(thread);
	thread->id = GetCurrentThreadId();
	thread->handle = -1;
	g_thread_notification.routine = _mtxthreadnotification;
	XRegisterThreadNotifyRoutine(&g_thread_notification, 1);
	return 0;
}

// Is called in each thread when it begins (`starts` is 1) and when it ends (0), and passes that on to g_thread_begins and
// g_thread_ends. An ending thread loses its data. For the first thread there is no call at the beginning: it runs already when _mtinit
// asks for these calls.
// @retail 0x32895c
extern "C" void __stdcall _mtxthreadnotification(int starts)
{
	if (starts)
	{
		if (g_thread_begins != 0)
			g_thread_begins();
	}
	else
	{
		if (g_thread_ends != 0)
			g_thread_ends();
		_freeptd(0);
	}
}

// ---- errno

// Returns the address of this thread's errno.
// @retail 0x3250e5
extern "C" int *__cdecl _errno()
{
	return &_getptd()->error;
}

// Returns the address of the last error of the system that the library has noted for this thread.
// @retail 0x3250ee
extern "C" unsigned long *__cdecl __doserrno()
{
	return &_getptd()->os_error;
}

// Notes an error of the system for this thread and sets errno to the value that comes closest: the one in g_error_numbers, else
// EACCES or ENOEXEC for two ranges of errors, else EINVAL.
// @retail 0x3250f7
extern "C" void __cdecl _dosmaperr(unsigned long os_error)
{
	unsigned int i;
	_getptd()->os_error = os_error;
	for (i = 0; i < k_error_numbers; i++)
	{
		if (os_error == g_error_numbers[i].os_error)
		{
			_getptd()->error = g_error_numbers[i].error;
			return;
		}
	}
	if (os_error >= k_first_access_error && os_error <= k_last_access_error)
		_getptd()->error = EACCES;
	else if (os_error >= k_first_format_error && os_error <= k_last_format_error)
		_getptd()->error = ENOEXEC;
	else
		_getptd()->error = EINVAL;
}
