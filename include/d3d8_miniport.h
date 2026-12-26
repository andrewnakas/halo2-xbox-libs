// Direct3D: the functions of the display driver part.
#pragma once
#include "d3d8_lib.h"
#include <xboxkrnl/xboxkrnl.h>
#undef min
#undef max

// a register of the graphics chip by its byte offset
#define REGISTER(base, offset) (*(volatile dword *)((byte *)(base) + (offset)))
#define REGISTER8(base, offset) (*(volatile byte *)((byte *)(base) + (offset)))

int __stdcall function_3fe165(s_miniport *miniport);
int __stdcall function_3fe190(s_miniport *miniport);
int __stdcall function_3fe1d3(s_miniport *miniport);
int __stdcall function_3fe254(s_miniport *miniport);
void __stdcall function_3fe2f3(s_miniport *miniport, dword index);
void __stdcall function_3fe32d(dword address, dword *kind, dword *base, dword flag);
int __stdcall function_3fe374(s_miniport *miniport, dword handle, dword kind, dword address, dword limit, s_graphics_object *object);
void __stdcall function_3fe927(s_miniport *miniport, dword *saved);
void __stdcall function_3fe98d(s_miniport *miniport, qword time, dword absolute);
dword __fastcall function_3feab0(s_miniport *miniport);
byte __stdcall function_3feac0(void *interrupt, s_miniport *miniport);
void __stdcall function_3febe0(void *call, s_miniport *miniport, void *a, void *b);
dword __stdcall function_3fecc0(s_miniport *miniport);
dword __stdcall function_3fed90(s_miniport *miniport);
dword __stdcall function_3feea0(s_miniport *miniport);
dword __stdcall function_3feff0(s_miniport *miniport);
dword __stdcall function_3ff0b0(s_miniport *miniport);
void __stdcall function_3ff240(s_miniport *miniport, dword data);
void __stdcall function_3ff490(void **routine);
void __stdcall function_3ff500(dword channel, dword source, dword method, dword data);
void __stdcall function_3ff548(s_miniport *miniport, dword address);
void __stdcall function_3ff5c6(s_miniport *miniport, const byte *gamma);
void __stdcall function_3fe4cb(s_miniport *miniport);

void function_401c33();
void function_401d96();
void __stdcall function_401e96(s_miniport *miniport);
void __stdcall function_401f65(s_miniport *miniport);
void __stdcall function_401f9b(s_miniport *miniport);
void __stdcall function_401fcb(s_miniport *miniport);
void __stdcall function_40203c(s_miniport *miniport);
void __stdcall function_4022b8(s_miniport *miniport);
void __stdcall function_4022f7(s_miniport *miniport, dword channel);
void __stdcall function_402451(s_miniport *miniport);
void __stdcall function_4024d6(s_miniport *miniport, dword a);
void __stdcall function_4026ce(s_miniport *miniport, dword a, s_graphics_object *object, dword b, dword c);
void __stdcall function_402868(s_miniport *miniport, dword instance, dword channel, dword hash, dword handle, dword type);

extern dword data_40748c;     // what the video encoder says about the cable and the console's region
extern dword data_408650;     // the picture being shown

__forceinline void initialize_event(dword *event)
{
	((byte *)event)[0] = 0;
	((byte *)event)[2] = 4;
	event[1] = 1;
	dword *list = event + 2;
	list[1] = (dword)list;
	list[0] = (dword)list;
}

// lets the interrupt functions run by hand until the chip has emptied its queue
__forceinline void drain(s_miniport *miniport, s_registers *registers)
{
	while (!(REGISTER8(registers, 0x3214) & 0x10) || !(REGISTER8(registers, 0x2400) & 0x10) || (REGISTER8(registers, 0x3220) & 0x10))
	{
		function_3ff0b0(miniport);
		if (REGISTER(registers, 0x400100) != 0)
			function_3feff0(miniport);
		if (REGISTER(registers, 0x100) & 0x1000000)
			function_3fed90(miniport);
	}
}
