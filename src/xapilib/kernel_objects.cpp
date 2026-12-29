// Handles, events, semaphores and mutexes, waiting and sleeping. Begin with CreateEventA and WaitForSingleObjectEx. The kernel
// does the work; most functions here only turn its status into TRUE or FALSE and the last error (win32_result).
// @flags /O1 /Oi
#include "xapi_lib.h"

#define k_units_per_millisecond 10000          // of the kernel's time, 100 ns
#define MAXIMUM_WAIT_OBJECTS 64

// Closes a handle. Returns FALSE on failure, with the reason as the last error.
// @retail 0x2d1f3a
BOOL WINAPI CloseHandle(HANDLE object)
{
	return win32_result(NtClose(object));
}

// Makes a second handle for the same object. The parameters for processes, access rights and inheritance are ignored: there is
// only one process. Returns FALSE on failure.
// @retail 0x2d1f58
BOOL WINAPI DuplicateHandle(HANDLE, HANDLE source, HANDLE, HANDLE *target, DWORD access, BOOL inherit, DWORD options)
{
	return win32_result(NtDuplicateObject(source, target, options));
}

// Fills in the attributes of an object with a name and returns them. With them the kernel opens the object that has this name
// already, if there is one, instead of making it.
// @retail 0x2d6114
extern "C" OBJECT_ATTRIBUTES *WINAPI XapiFormatObjectAttributes(OBJECT_ATTRIBUTES *attributes, OBJECT_STRING *name, const char *text)
{
	RtlInitAnsiString(name, text);
	InitializeObjectAttributes(attributes, name, OBJ_OPENIF, ObWin32NamedObjectsDirectory(), 0);
	return attributes;
}

// Returns what the kernel wants for an object that may have a name: its attributes, as above, or 0 if there is no `text`.
__forceinline OBJECT_ATTRIBUTES *attributes_if_named(OBJECT_ATTRIBUTES *attributes, OBJECT_STRING *name, const char *text)
{
	return text != 0 ? XapiFormatObjectAttributes(attributes, name, text) : 0;
}

// Turns milliseconds into what the kernel wants: units of 100 ns, negative because they count from now. Returns `timeout`, or 0
// for INFINITE, which for the kernel means forever.
// @retail 0x2d613c
extern "C" LARGE_INTEGER *WINAPI XapiFormatTimeOut(LARGE_INTEGER *timeout, DWORD milliseconds)
{
	if (milliseconds == INFINITE)
		return 0;
	timeout->QuadPart = (unsigned __int64)milliseconds * k_units_per_millisecond;
	timeout->QuadPart = -timeout->QuadPart;
	return timeout;
}

// Sets the last error and returns the handle, or 0 if `status` is a failure: the common end of the three functions that make an
// object with a name. The error is ERROR_ALREADY_EXISTS if the object was there already, and 0 if it is new. The handle comes by
// reference only for the compiler.
__forceinline HANDLE finish_create(NTSTATUS status, const HANDLE &handle)
{
	if (NT_SUCCESS(status))
	{
		if (status == STATUS_OBJECT_NAME_EXISTS)
			SetLastError(ERROR_ALREADY_EXISTS);
		else
			SetLastError(0);
		return handle;
	}
	XapiSetLastNTError(status);
	return 0;
}

// Makes an event, or opens the one with this name. A `manual` event stays set until it is reset, any other one lets one thread go
// on and is reset. The last error is ERROR_ALREADY_EXISTS if the event was there, 0 if it is new. Returns 0 on failure.
// @retail 0x2d616a
extern "C" HANDLE WINAPI CreateEventA(void *security, BOOL manual, BOOL set, const char *name)
{
	OBJECT_ATTRIBUTES attributes;
	OBJECT_STRING string;
	HANDLE handle;
	OBJECT_ATTRIBUTES *with_name;
	NTSTATUS status;

	with_name = attributes_if_named(&attributes, &string, name);
	status = NtCreateEvent(&handle, with_name, manual ? NotificationEvent : SynchronizationEvent, (BOOLEAN)set);
	return finish_create(status, handle);
}

// Sets an event, so that threads that wait for it go on. Returns FALSE on failure, with the reason as the last error.
// @retail 0x2d61cb
extern "C" BOOL WINAPI SetEvent(HANDLE event)
{
	return win32_result(NtSetEvent(event, 0));
}

// Makes a semaphore, or opens the one with this name. `count` is its first value, `maximum` the highest that it may reach. The
// last error is ERROR_ALREADY_EXISTS if the semaphore was there, 0 if it is new. Returns 0 on failure.
// @retail 0x2d61eb
extern "C" HANDLE WINAPI CreateSemaphoreA(void *security, LONG count, LONG maximum, const char *name)
{
	OBJECT_ATTRIBUTES attributes;
	OBJECT_STRING string;
	HANDLE handle;
	OBJECT_ATTRIBUTES *with_name;
	NTSTATUS status;

	with_name = attributes_if_named(&attributes, &string, name);
	status = NtCreateSemaphore(&handle, with_name, count, maximum);
	return finish_create(status, handle);
}

// Adds `count` to the value of a semaphore; `previous` gets the old value and may be 0. Returns FALSE on failure.
// @retail 0x2d6246
extern "C" BOOL WINAPI ReleaseSemaphore(HANDLE semaphore, LONG count, LONG *previous)
{
	return win32_result(NtReleaseSemaphore(semaphore, count, previous));
}

// Makes a mutex, or opens the one with this name. If it is new and `owned` is set, it belongs to this thread at once. The last
// error is ERROR_ALREADY_EXISTS if the mutex was there, 0 if it is new. Returns 0 on failure.
// @retail 0x2d626c
extern "C" HANDLE WINAPI CreateMutexA(void *security, BOOL owned, const char *name)
{
	OBJECT_ATTRIBUTES attributes;
	OBJECT_STRING string;
	HANDLE handle;
	OBJECT_ATTRIBUTES *with_name;
	NTSTATUS status;

	with_name = attributes_if_named(&attributes, &string, name);
	status = NtCreateMutant(&handle, with_name, (BOOLEAN)owned);
	return finish_create(status, handle);
}

// Gives a mutex back. Returns FALSE on failure, for example if another thread owns it.
// @retail 0x2d62c4
extern "C" BOOL WINAPI ReleaseMutex(HANDLE mutex)
{
	return win32_result(NtReleaseMutant(mutex, 0));
}

// Waits for an object, at most for a number of milliseconds. Returns WAIT_FAILED on failure, else the kernel's status: 0 if the object
// was signaled, STATUS_TIMEOUT, STATUS_ABANDONED if the thread that owned a mutex has ended, or STATUS_USER_APC if an asynchronous
// call ended the wait. Only an `alertable` wait can end that way. Each time that such a wait is alerted (STATUS_ALERTED), it starts
// over with the whole time, so it can last longer than `milliseconds`.
// @retail 0x2d62e4
extern "C" DWORD WINAPI WaitForSingleObjectEx(HANDLE object, DWORD milliseconds, BOOL alertable)
{
	LARGE_INTEGER time;
	LARGE_INTEGER *timeout;
	NTSTATUS status;

	timeout = XapiFormatTimeOut(&time, milliseconds);
	do
	{
		status = NtWaitForSingleObjectEx(object, UserMode, (BOOLEAN)alertable, timeout);
		if (!NT_SUCCESS(status))
		{
			XapiSetLastNTError(status);
			status = WAIT_FAILED;
			break;
		}
	} while (alertable && status == STATUS_ALERTED);
	return status;
}

// Waits for one of at most 64 objects, or with `all` for all of them. Returns WAIT_FAILED on failure, else the kernel's status:
// the index of the object, STATUS_ABANDONED + the index for a mutex whose owner has ended, or what WaitForSingleObjectEx returns
// for the other cases. An `alertable` wait can last longer in the same way.
// @retail 0x2d6328
extern "C" DWORD WINAPI WaitForMultipleObjectsEx(DWORD count, const HANDLE *objects, BOOL all, DWORD milliseconds, BOOL alertable)
{
	HANDLE handles[MAXIMUM_WAIT_OBJECTS];
	LARGE_INTEGER time;
	LARGE_INTEGER *timeout;
	WAIT_TYPE type;
	NTSTATUS status;

	if (count > MAXIMUM_WAIT_OBJECTS)
	{
		XapiSetLastNTError(STATUS_INVALID_PARAMETER);
		return WAIT_FAILED;
	}
	memcpy(handles, objects, count * sizeof(HANDLE));
	timeout = XapiFormatTimeOut(&time, milliseconds);
	type = all ? WaitAll : WaitAny;
	do
	{
		status = NtWaitForMultipleObjectsEx((CCHAR)count, handles, type, UserMode, (BOOLEAN)alertable, timeout);
		if (!NT_SUCCESS(status))
		{
			XapiSetLastNTError(status);
			status = WAIT_FAILED;
			break;
		}
	} while (alertable && status == STATUS_ALERTED);
	return status;
}

// Lets the thread sleep for a number of milliseconds. Returns 0, or STATUS_USER_APC if an asynchronous call woke it. That needs
// `alertable`, and such a sleep starts over each time that the thread is alerted. Unlike the other functions, this one does not
// set the last error.
// @retail 0x2d63a8
extern "C" DWORD WINAPI SleepEx(DWORD milliseconds, BOOL alertable)
{
	LARGE_INTEGER time;
	LARGE_INTEGER *timeout;
	NTSTATUS status;

	timeout = XapiFormatTimeOut(&time, milliseconds);
	if (timeout == 0)
	{
		time.LowPart = 0;                    // forever: the longest time that there is
		time.HighPart = 0x80000000;
		timeout = &time;
	}
	do
	{
		status = KeDelayExecutionThread(UserMode, (BOOLEAN)alertable, timeout);
	} while (alertable && status == STATUS_ALERTED);
	return status == STATUS_USER_APC ? STATUS_USER_APC : 0;
}

// Waits for an object like WaitForSingleObjectEx, but asynchronous calls do not end the wait.
// @retail 0x2d63fa
DWORD WINAPI WaitForSingleObject(HANDLE object, DWORD milliseconds)
{
	return WaitForSingleObjectEx(object, milliseconds, FALSE);
}

// Waits for objects like WaitForMultipleObjectsEx, but asynchronous calls do not end the wait.
// @retail 0x2d640c
extern "C" DWORD WINAPI WaitForMultipleObjects(DWORD count, const HANDLE *objects, BOOL all, DWORD milliseconds)
{
	return WaitForMultipleObjectsEx(count, objects, all, milliseconds, FALSE);
}

// Lets the thread sleep for a number of milliseconds.
// @retail 0x2d6426
extern "C" void WINAPI Sleep(DWORD milliseconds)
{
	SleepEx(milliseconds, FALSE);
}
