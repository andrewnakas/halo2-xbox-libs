// What the sources of most libraries begin with: short names of types, the tests and conversions of an HRESULT, MIN and MAX, and try_lock.
#pragma once
typedef unsigned char byte;
typedef unsigned short word;
typedef unsigned long dword;
typedef __int64 int64;
typedef unsigned __int64 qword;
typedef long HRESULT;

#define SUCCEEDED(x) ((HRESULT)(x) >= 0)
#define FAILED(x) ((HRESULT)(x) < 0)
// Turns an error of Win32 into a result of functions. It evaluates its argument twice, as the original does with GetLastError().
#define HRESULT_FROM_WIN32(x) ((HRESULT)(x) <= 0 ? (HRESULT)(x) : (HRESULT)(((x) & 0xffff) | 0x80070000))

// They evaluate one of their arguments twice.
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

struct xuid_t { dword low, high, flags; };   // the online user id: 12 bytes, 4-byte aligned

// Takes a lock if it is free: the number goes from 0 to 1 in one instruction. Returns 0 if the lock was free and is now taken, 1 if somebody
// else has it.
inline long try_lock(long *lock)
{
	__asm
	{
		mov eax, 0
		mov ecx, lock
		mov edx, 1
		cmpxchg [ecx], edx
	}
}
