// Direct3D: the functions of the display driver part.
#pragma once
#include "d3d8_lib.h"
#include <xboxkrnl/xboxkrnl.h>
#undef min
#undef max

// a register of the graphics chip by its byte offset
#define REGISTER(base, offset) (*(volatile dword *)((byte *)(base) + (offset)))
#define REGISTER8(base, offset) (*(volatile byte *)((byte *)(base) + (offset)))

__forceinline dword read_register(const void *base, dword offset)
{
	dword value = *(volatile dword *)((byte *)base + offset);
	return value;
}

__forceinline byte read_register8(const void *base, dword offset)
{
	byte value = *(volatile byte *)((byte *)base + offset);
	return value;
}

#define READ(base, offset) read_register((void *)(base), offset)
#define READ8(base, offset) read_register8((void *)(base), offset)

__forceinline void set_register(volatile dword *place, dword value) { *place = value; }

void __stdcall function_3fe32d(dword address, dword *base, dword *kind, dword flag);
byte __stdcall function_3feac0(void *interrupt, s_miniport *miniport);
void __stdcall function_3febe0(void *call, s_miniport *miniport, void *a, void *b);
dword __stdcall function_3ff0b0(s_miniport *miniport);
void __stdcall function_3ff490(void **routine);
void __stdcall function_3ff500(dword channel, dword source, dword method, dword data);


// the chip's clock: the high half is read twice, because it may change in between
__forceinline qword chip_time(s_registers *registers)
{
	LARGE_INTEGER time;
	time.HighPart = REGISTER(registers, 0x9410);
	time.LowPart = REGISTER(registers, 0x9400);
	time.HighPart = REGISTER(registers, 0x9410);
	return time.QuadPart;
}

extern dword data_40748c;     // what the video encoder says about the cable and the console's region
extern dword data_408650;     // the picture being shown

// lets the interrupt functions run by hand until the chip has emptied its queue
__forceinline void drain(s_miniport *miniport, s_registers *registers)
{
	while (!(REGISTER8(registers, 0x3214) & 0x10) || !(REGISTER8(registers, 0x2400) & 0x10) || (REGISTER8(registers, 0x3220) & 0x10))
	{
		function_3ff0b0(miniport);
		if (REGISTER(registers, 0x400100) != 0)
			miniport->function_3feff0();
		if (REGISTER(registers, 0x100) & 0x1000000)
			miniport->function_3fed90();
	}
}
