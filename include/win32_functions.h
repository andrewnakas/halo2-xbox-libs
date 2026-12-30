// Functions of Win32 that several libraries call; src/xapilib defines them. C and C++ sources can include this. What only one library calls it
// declares for itself, and so does src/libcmt, which keeps the handles of files as numbers. The values for the parameters are in
// win32_values.h. Unless something else is said, a function that returns an int or a new object returns 0 on failure, and GetLastError then
// tells the reason.
#pragma once

struct s_overlapped;                                                          // see overlapped.h

#ifdef __cplusplus
extern "C" {
#endif

unsigned long __stdcall GetLastError(void);
void __stdcall SetLastError(unsigned long error);
void __stdcall RaiseException(unsigned long code, unsigned long flags, unsigned long count, const unsigned long *arguments);
void __stdcall OutputDebugStringA(const char *text);

int __stdcall CloseHandle(void *object);                                       // files, events, semaphores and threads
void *__stdcall CreateFileA(const char *path, unsigned long access, unsigned long share, void *security, unsigned long disposition,
	unsigned long flags, void *model);                                         // INVALID_HANDLE_VALUE = failed
int __stdcall DeleteFileA(const char *path);
// Read and write a file, and tell how a transfer has ended, with `wait` after waiting for that. They return 0 on failure, and also while the
// transfer goes on: then GetLastError gives ERROR_IO_PENDING, or ERROR_IO_INCOMPLETE for the third.
int __stdcall ReadFile(void *file, void *buffer, unsigned long size, unsigned long *read, struct s_overlapped *overlapped);
int __stdcall WriteFile(void *file, const void *buffer, unsigned long size, unsigned long *written, struct s_overlapped *overlapped);
int __stdcall GetOverlappedResult(void *file, struct s_overlapped *overlapped, unsigned long *transferred, int wait);
// These two return the lower 32 bits of the new position and of the size in bytes; 0xffffffff is a failure if GetLastError is not 0.
unsigned long __stdcall SetFilePointer(void *file, long distance, long *distance_high, unsigned long method);
unsigned long __stdcall GetFileSize(void *file, unsigned long *size_high);
int __stdcall SetEndOfFile(void *file);                                        // cuts the file off at its position, or makes it longer
int __stdcall FlushFileBuffers(void *file);

void *__stdcall CreateEventA(void *security, int manual, int set, const char *name);
int __stdcall SetEvent(void *event);
void *__stdcall CreateSemaphoreA(void *security, long count, long maximum, const char *name);
int __stdcall ReleaseSemaphore(void *semaphore, long count, long *previous);
unsigned long __stdcall WaitForSingleObject(void *object, unsigned long milliseconds);
	// returns WAIT_OBJECT_0, STATUS_TIMEOUT, STATUS_ABANDONED_WAIT_0 if the thread that owned a mutex has ended, or WAIT_FAILED
void __stdcall Sleep(unsigned long milliseconds);                              // 0 = only lets other threads run
int __stdcall SwitchToThread(void);                                            // lets another thread run; 0 = no other one was ready
unsigned long __stdcall GetCurrentThreadId(void);
unsigned long __stdcall GetTickCount(void);                                    // milliseconds since the console was started

void *__stdcall LocalAlloc(unsigned int flags, unsigned long size);            // from the process heap; does not set the last error
void *__stdcall LocalFree(void *memory);                                       // 0 = it is free

#ifdef __cplusplus
}
#endif
