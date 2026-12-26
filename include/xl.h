// Common types of the library sources.
#pragma once
typedef unsigned char byte;
typedef unsigned short word;
typedef unsigned long dword;
typedef __int64 int64;
typedef unsigned __int64 qword;
typedef long HRESULT;

#define SUCCEEDED(x) ((HRESULT)(x) >= 0)
#define FAILED(x) ((HRESULT)(x) < 0)
// evaluates its argument up to three times, as retail does with GetLastError()
#define HRESULT_FROM_WIN32(x) ((HRESULT)(x) <= 0 ? (HRESULT)(x) : (HRESULT)(((x) & 0xffff) | 0x80070000))

struct xuid_t { dword low, high, flags; };   // the online user id: 12 bytes, 4-byte aligned

// `mov eax,0; mov ecx,lock; mov edx,1; cmpxchg [ecx],edx`: 0 when the lock was free and is now taken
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
