// What the library keeps for each thread (s_thread_data in crt_lib.h), and errno, which is part of it. Begin with _getptd.
// @flags /O1
#include "crt_lib.h"
#include <errno.h>
#include "layout_checks.h"

// @symbol __tls_array 0x4
// @symbol __tls_index 0x480100

struct s_thread_notify { void *next, *previous; void (__stdcall *routine)(int starts); };      // an entry in the list of src/xapilib/threads.cpp
CHECK_SIZE(s_thread_notify, 0xc);
struct s_error_number { unsigned long os_error; int error; };
CHECK_SIZE(s_error_number, 0x8);
struct s_exception_action { unsigned long exception; int signal; void *handler; };     // `handler`: 0 for the usual action of the signal
CHECK_SIZE(s_exception_action, 0xc);
enum
{
	k_error_numbers = 45,         // entries of g_error_numbers
	k_first_access_error = 19, k_last_access_error = 36,    // errors that become EACCES unless listed in g_error_numbers
	k_first_format_error = 188, k_last_format_error = 202,  // ... ENOEXEC
	DISPATCH_LEVEL = 2,           // interrupt level at which a thread cannot wait anymore
	k_bug_not_at_this_level = 10  // the kernel stops the console with this number (IRQL_NOT_LESS_OR_EQUAL)
};

struct s_kernel_thread            // the front of the kernel's record of a thread, KTHREAD of xboxkrnl.h, which does not go together with crt_lib.h
{
	struct { unsigned long kind, state; void *waiting[2]; } object;      // what others wait for
	void *mutexes[2];             // 0x10: a list of those that it owns
	unsigned long time;           // 0x18
	void *stack[3];               // 0x1c
	void *variables;              // 0x28: a pointer with the thread's own variables after it, or 0
};
CHECK_SIZE(s_kernel_thread, 0x2c);

extern "C"
{
	__declspec(dllimport) void __stdcall KeBugCheck(unsigned long);
	void __stdcall XRegisterThreadNotifyRoutine(s_thread_notify *, int add);
	void __stdcall _mtxthreadnotification(int starts);
	extern s_thread_data *g_early_thread_data;
	extern s_exception_action g_exception_actions[];                // the exceptions of the system, and the signals that they become
	extern s_multibyte_data *g_multibyte_data;
	extern s_thread_notify g_thread_notification;
	extern const s_error_number g_error_numbers[k_error_numbers];   // the errors of the system, and the values of errno for them
	extern void (__cdecl *g_thread_begins)();
	extern void (__cdecl *g_thread_ends)();
}

__declspec(thread) s_thread_data *thread_data;         // each thread has its own

// The segment register fs points to a record of the kernel for the running processor: at 0x24 is the interrupt level, at 0x28 the
// record of the running thread.
__forceinline unsigned char current_irql() { __asm movzx eax, byte ptr fs:[0x24] }
__forceinline s_kernel_thread *current_thread() { __asm mov eax, fs:[0x28] }

// Returns the place where the pointer to this thread's data is. All threads without variables of their own share one place.
// At the interrupt level DISPATCH_LEVEL or above it stops the console.
__forceinline s_thread_data **thread_data_place()
{
	if (current_irql() >= DISPATCH_LEVEL)
		KeBugCheck(k_bug_not_at_this_level);
	if (current_thread()->variables != 0)
		return &thread_data;
	return &g_early_thread_data;
}

// Sets the members that do not begin with 0.
__forceinline void begin_thread_data(s_thread_data *thread)
{
	thread->exception_actions = g_exception_actions;
	thread->random_seed = 1;
}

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

// Frees the data of a thread, with its buffers and its own copy of g_exception_actions, if it has one; null is allowed. The tables of the
// code page are shared: they are freed only by the last thread that uses them, and not if they are the current ones.
// @retail 0x3260fb
extern "C" void __stdcall _freefls(void *data)
{
	s_thread_data *thread = (s_thread_data *)data;
	s_multibyte_data *multibyte_data;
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
			if (multibyte_data != 0 && --multibyte_data->users == 0 && multibyte_data != g_multibyte_data)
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

// Prepares the library for threads: makes the locks and the data of the first thread, and asks to be told when a thread begins or ends.
// Returns 0, also if the locks cannot be made. As in the original the test of the new data is the wrong way round: with memory
// begin_thread_data is left out, so that rand starts from the seed 0 and not 1 in the first thread; without memory it is called and
// writes through a null pointer.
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

// Calls g_thread_begins or g_thread_ends when a thread begins (`starts` is 1) or ends (0), and frees the data of an ending thread. The
// system calls this in each thread, but not at the beginning of the first one: that one runs already when _mtinit asks for these calls.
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
