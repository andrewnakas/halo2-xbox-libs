// Numbers and pointers that a thread and an interrupt, or two threads, may change at the same moment: each function here changes them in one
// instruction, so that nothing comes in between. The console has one processor, so the instructions need no lock. The heap library
// (src/other) has functions of its own with a lock, in other_lib.h. A header of its own, because the number of declarations in front of a
// class can change its code: the sources that need these functions include it, xnet.h does not.
#pragma once

// Adds one. Returns the new value.
inline long increment(volatile long *number)
{
	__asm
	{
		mov eax, 1
		mov ecx, number
		xadd [ecx], eax
		inc eax
	}
}

// Subtracts one. Returns the new value.
inline long decrement(volatile long *number)
{
	__asm
	{
		mov eax, 0xffffffff
		mov ecx, number
		xadd [ecx], eax
		dec eax
	}
}

// Stores `value` if the place is 0. Returns what was there before, so 0 means that the value was stored.
inline void *set_if_empty(void *volatile *place, void *value)
{
	__asm
	{
		mov eax, 0
		mov ecx, place
		mov edx, value
		cmpxchg [ecx], edx
	}
}
