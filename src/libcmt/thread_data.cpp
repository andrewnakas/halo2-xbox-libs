// What the library keeps for each thread (s_thread_data in crt_lib.h), and errno, which is part of it. Begin with _getptd.
// @flags /O1
#include "crt_lib.h"
#include <errno.h>

// @symbol __tls_array 0x4
// @symbol __tls_index 0x480100

struct s_notification { void *next, *previous; void (__stdcall *routine)(int starts); };
struct s_error_number { unsigned long os_error; int error; };
enum
{
	ERROR_NUMBERS = 0x2d,
	FIRST_ACCESS_ERROR = 19, LAST_ACCESS_ERROR = 36,    // errors of the system that all become EACCES
	FIRST_FORMAT_ERROR = 188, LAST_FORMAT_ERROR = 202,  // ... ENOEXEC
	DISPATCH_LEVEL = 2,           // interrupt level at which a thread cannot wait any more
	BUG_NOT_AT_THIS_LEVEL = 10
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
	extern const s_error_number g_error_numbers[ERROR_NUMBERS];
	extern void (__cdecl *g_thread_begins)();
	extern void (__cdecl *g_thread_ends)();
}

__declspec(thread) unsigned long thread_unknown[2];     // belongs to somebody else; it is here for the place of the next one
__declspec(thread) s_thread_data *thread_data;

// from the processor block behind fs
__forceinline unsigned char current_irql() { __asm movzx eax, byte ptr fs:[0x24] }
__forceinline char *current_thread() { __asm mov eax, fs:[0x28] }

// Where the pointer to the data of this thread stands. A thread without variables of its own (0x28 in the kernel's record)
// shares one place with all others of that kind.
__forceinline s_thread_data **thread_data_place()
{
	if (current_irql() >= DISPATCH_LEVEL)
		KeBugCheck(BUG_NOT_AT_THIS_LEVEL);
	if (*(void **)(current_thread() + 0x28) != 0)
		return &thread_data;
	return &g_early_thread_data;
}

// The values that are not 0 at the start of a thread.
__forceinline void begin_thread_data(s_thread_data *thread)
{
	thread->exception_actions = g_exception_actions;
	thread->random_seed = 1;
}

#pragma auto_inline(off)

// The data of the running thread, made when it is first asked for. Without memory the program ends.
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
			_amsg_exit(MESSAGE_NO_THREAD_DATA);
	}
	return thread;
}

// Frees the data of a thread with all that hangs on it.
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
		_lock(LOCK_CODE_PAGE);
		__try
		{
			multibyte_data = thread->multibyte_data;
			if (multibyte_data != 0 && --*multibyte_data == 0 && multibyte_data != g_multibyte_data)
				free(multibyte_data);
		}
		__finally
		{
			_unlock(LOCK_CODE_PAGE);
		}
		free(thread);
	}
}

// Frees the data of a thread, 0: of the running one, and forgets the running thread's data.
// @retail 0x3261c4
extern "C" void __cdecl _freeptd(s_thread_data *thread)
{
	s_thread_data **place = thread_data_place();
	if (thread == 0)
		thread = *place;
	_freefls(thread);
	*place = 0;
}

// Prepares the library for threads: the locks, the data of the first thread, the notification of others. Always returns 0. As
// in the original, the test of the new data is the wrong way round: if there is memory the first values are left out, so rand
// starts from 0 here, and without memory it writes to address 0.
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

// Called for every thread that begins or ends. An ending one loses its data.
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

// The address of this thread's errno.
// @retail 0x3250e5
extern "C" int *__cdecl _errno()
{
	return &_getptd()->error;
}

// The address of the last error of the system, as this thread's C library saw it.
// @retail 0x3250ee
extern "C" unsigned long *__cdecl __doserrno()
{
	return &_getptd()->os_error;
}

// Notes an error of the system and sets errno to what comes closest, EINVAL if nothing does.
// @retail 0x3250f7
extern "C" void __cdecl _dosmaperr(unsigned long os_error)
{
	unsigned int i;
	_getptd()->os_error = os_error;
	for (i = 0; i < ERROR_NUMBERS; i++)
	{
		if (os_error == g_error_numbers[i].os_error)
		{
			_getptd()->error = g_error_numbers[i].error;
			return;
		}
	}
	if (os_error >= FIRST_ACCESS_ERROR && os_error <= LAST_ACCESS_ERROR)
		_getptd()->error = EACCES;
	else if (os_error >= FIRST_FORMAT_ERROR && os_error <= LAST_FORMAT_ERROR)
		_getptd()->error = ENOEXEC;
	else
		_getptd()->error = EINVAL;
}
