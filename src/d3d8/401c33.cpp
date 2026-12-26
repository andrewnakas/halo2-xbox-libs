// Direct3D, display driver: clocks, memory of the graphics chip, first values of its registers, switching between channels.
// @flags /O1 /Oi /Ob1 /Gz
#include "d3d8_miniport.h"

struct s_clock { dword divider, multiplier, one, shift; };

__forceinline dword clock_rate(s_miniport *miniport, dword divider, dword multiplier, dword shift)
{
	return divider != 0 ? miniport->field_bc * multiplier / (1 << shift) / divider : 0;
}

void s_miniport::function_401c33()
{
	s_miniport *miniport = this;
	s_registers *registers = miniport->registers;
	dword value = REGISTER(registers, 0x200);
	miniport->field_154 = value;
	if (value == 0)
		REGISTER(registers, 0x200) = value;
	miniport->field_158 = REGISTER(registers, 0x140);
	REGISTER(registers, 0x200) = 0xffffffff;
	s_clock *clocks = (s_clock *)miniport->unknown_c4 + 0;
	clocks = (s_clock *)((byte *)miniport + 0xd0);
	dword *rates = (dword *)((byte *)miniport + 0xc4);
	dword divider = REGISTER(registers, 0x680504) & 0xff;
	dword multiplier = REGISTER8(registers, 0x680505);
	dword shift = REGISTER(registers, 0x680504) >> 16 & 7;
	clocks[0].divider = divider;
	clocks[0].multiplier = multiplier;
	clocks[0].one = 1;
	clocks[0].shift = shift;
	rates[0] = clock_rate(miniport, divider, multiplier, shift);
	divider = REGISTER(registers, 0x680508) & 0xff;
	multiplier = REGISTER8(registers, 0x680509);
	shift = REGISTER(registers, 0x680508) >> 16 & 7;
	clocks[1].divider = divider;
	clocks[1].multiplier = multiplier;
	clocks[1].one = 1;
	clocks[1].shift = shift;
	rates[1] = clock_rate(miniport, divider, multiplier, shift);
	divider = REGISTER(registers, 0x680500) & 0xff;
	multiplier = REGISTER8(registers, 0x680501);
	shift = REGISTER(registers, 0x680500) >> 16 & 7;
	clocks[2].divider = divider;
	clocks[2].multiplier = multiplier;
	clocks[2].one = 1;
	clocks[2].shift = shift;
	rates[2] = clock_rate(miniport, divider, multiplier, shift);
}

void s_miniport::function_401d96()
{
	s_miniport *miniport = this;
	s_registers *registers = miniport->registers;
	miniport->field_14c = REGISTER(registers, 0x100200);
	miniport->field_150 = REGISTER(registers, 0x100204);
	miniport->field_b0 = ((REGISTER(registers, 0x1218) & 0x100) != 0x100) + 2;
	dword offset;
	dword end = (dword)MmClaimGpuInstanceMemory(0x5000, (SIZE_T *)&offset);
	miniport->field_10 = end - 0x5000;
	dword address = offset + 0x700000;
	miniport->field_130 = address;
	REGISTER(registers, 0x2210) = offset >> 8 & 0x1f0 | 0x3000000;
	address += 0x1000;
	miniport->field_128 = address;
	address += 0x80;
	miniport->field_12c = address;
	REGISTER(registers, 0x2214) = (address & 0x1fc00 | 0x200) << 7 | miniport->field_128 >> 8 & 0x1fc;
	miniport->next_instance = (address + 0x20 - 0x700000) >> 4;
	set_register(&REGISTER(registers, 0x100214), REGISTER(registers, 0x100214) & ~1);
	for (dword i = 0x700000; i < 0x705000; i += 4)
		REGISTER(registers, offset + i) = 0;
	dword instance = miniport->next_instance;
	miniport->next_instance = instance + 8;
	*(dword *)((byte *)miniport + 0x140) = instance;
}

void s_miniport::function_401e96()
{
	s_miniport *miniport = this;
	s_registers *registers = miniport->registers;
	REGISTER8(registers, 0x6013d4) = 0x1f;
	byte locked = REGISTER8(registers, 0x6013d5);
	REGISTER8(registers, 0x6013d4) = 0x1f;
	REGISTER8(registers, 0x6013d5) = 0x57;
	REGISTER8(registers, 0x6013d4) = 0x52;
	byte value = REGISTER8(registers, 0x6013d5);
	REGISTER8(registers, 0x6013d4) = 0x52;
	REGISTER8(registers, 0x6013d5) = value + 4;
	REGISTER(registers, 0x8088) = REGISTER(registers, 0x8088) & 0xfffff43f | 0x400;
	REGISTER(registers, 0x8088) = REGISTER(registers, 0x8088) & 0xf43fffff | 0x4000000;
	REGISTER(registers, 0x808c) = REGISTER(registers, 0x808c) & 0xfffff40f | 0x400;
	REGISTER(registers, 0x808c) = REGISTER(registers, 0x808c) & 0xf40fffff | 0x4000000;
	REGISTER8(registers, 0x6013d4) = 0x20;
	REGISTER8(registers, 0x6013d5) = 0x29;
	REGISTER8(registers, 0x6013d4) = 0x1b;
	REGISTER8(registers, 0x6013d5) = 5;
	REGISTER(registers, 0x600804) = REGISTER(registers, 0x600804) & 0xfffffffa | 2;
	if (locked == 0)
	{
		REGISTER8(registers, 0x6013d4) = 0x1f;
		REGISTER8(registers, 0x6013d5) = 0x99;
	}
}

void s_miniport::function_401f65()
{
	s_miniport *miniport = this;
	s_registers *registers = miniport->registers;
	for (dword i = 0; i < 2; i++)
	{
		REGISTER(registers, 0x8910 + i * 4) = 0x1000;
		REGISTER(registers, 0x8918 + i * 4) = 0x1000;
		REGISTER(registers, 0x8938 + i * 4) = 0x100000;
		REGISTER(registers, 0x8940 + i * 4) = 0x100000;
		REGISTER(registers, 0x8930 + i * 4) = 0;
		REGISTER(registers, 0x8928 + i * 4) = 0xffffffff;
	}
}

void s_miniport::function_401f9b()
{
	s_miniport *miniport = this;
	s_registers *registers = miniport->registers;
	dword instance = *(dword *)((byte *)miniport + 0x140);
	REGISTER(registers, 0x400780) = instance & 0xffff;
	for (dword i = 0; i < 2; i++)
		REGISTER(registers, (instance + 0x70000) * 16 + i * 4) = 0;
}

void s_miniport::function_401fcb()
{
	s_miniport *miniport = this;
	s_registers *registers = miniport->registers;
	miniport->unknown_120[0] = 0xff;
	miniport->unknown_120[1] = 0x800000;
	miniport->field_11c = 0x1111111;
	REGISTER(registers, 0x3210) = 0;
	REGISTER(registers, 0x3270) = 0;
	REGISTER(registers, 0x3240) = 0;
	REGISTER(registers, 0x3244) = 0;
	REGISTER(registers, 0x3058) = 0;
	REGISTER(registers, 0x3258) = 0;
	REGISTER(registers, 0x2504) = miniport->field_104;
	REGISTER(registers, 0x2508) = 0;
	REGISTER(registers, 0x250c) = 0;
	REGISTER(registers, 0x3228) = 0;
	REGISTER(registers, 0x2410) = 0;
	REGISTER(registers, 0x2420) = 0;
}

void s_miniport::function_40203c()
{
	s_miniport *miniport = this;
	s_registers *registers = miniport->registers;
	dword *settings = (dword *)((byte *)miniport + 0x7ec);
	set_register(&REGISTER(registers, 0x200), REGISTER(registers, 0x200) & ~0x1000);
	set_register(&REGISTER(registers, 0x200), REGISTER(registers, 0x200) | 0x1000);
	settings[0] = 0;
	settings[4] = 0;
	settings[7] = 0;
	settings[10] = 0;
	settings[1] = 0x118700;
	settings[2] = 0x28c3ff;
	settings[3] = 0xf3de0479;
	settings[5] = 4;
	settings[6] = 0x45ead10e;
	settings[8] = 0x78;
	settings[9] = 0x40;
	REGISTER(registers, 0x400080) = settings[0];
	REGISTER(registers, 0x400084) = settings[1];
	REGISTER(registers, 0x400880) = settings[2];
	REGISTER(registers, 0x40008c) = settings[3];
	REGISTER(registers, 0x400090) = settings[4];
	REGISTER(registers, 0x400094) = settings[5];
	REGISTER(registers, 0x400b80) = settings[6];
	REGISTER(registers, 0x400b84) = settings[7];
	REGISTER(registers, 0x400098) = settings[8];
	REGISTER(registers, 0x40009c) = settings[9];
	REGISTER(registers, 0x400b88) = settings[10];
	REGISTER(registers, 0x400780) = *(dword *)((byte *)miniport + 0x140) & 0xffff;
	miniport->function_4022b8();
	dword value;
	for (int i = 0; i < 8; i++)
	{
		value = REGISTER(registers, 0x100244 + i * 16);
		REGISTER(registers, 0x400904 + i * 16) = value;
		REGISTER(registers, 0x400750) = 0x30 + i * 4 & 0x1ffc | 0xea0000;
		REGISTER(registers, 0x400754) = value;
		value = REGISTER(registers, 0x100248 + i * 16);
		REGISTER(registers, 0x400908 + i * 16) = value;
		REGISTER(registers, 0x400750) = 0x50 + i * 4 & 0x1ffc | 0xea0000;
		REGISTER(registers, 0x400754) = value;
		value = REGISTER(registers, 0x100240 + i * 16);
		REGISTER(registers, 0x400900 + i * 16) = value;
		REGISTER(registers, 0x400750) = 0x10 + i * 4 & 0x1ffc | 0xea0000;
		REGISTER(registers, 0x400754) = value;
	}
	for (int i = 0; i < 8; i++)
	{
		value = REGISTER(registers, 0x100300 + i * 4);
		REGISTER(registers, 0x400980 + i * 4) = value;
		REGISTER(registers, 0x400750) = 0x90 + i * 4 & 0x1ffc | 0xea0000;
		REGISTER(registers, 0x400754) = value;
	}
	value = REGISTER(registers, 0x100324);
	REGISTER(registers, 0x4009a0) = value;
	REGISTER(registers, 0x400750) = 0xea000c;
	REGISTER(registers, 0x400754) = value;
	value = REGISTER(registers, 0x100200);
	REGISTER(registers, 0x4009a4) = value;
	REGISTER(registers, 0x400750) = 0xea0000;
	REGISTER(registers, 0x400754) = value;
	value = REGISTER(registers, 0x100204);
	REGISTER(registers, 0x4009a8) = value;
	REGISTER(registers, 0x400750) = 0xea0004;
	REGISTER(registers, 0x400754) = value;
	REGISTER(registers, 0x40014c) = 0;
	REGISTER(registers, 0x400150) = 0;
	REGISTER(registers, 0x400154) = 0;
	REGISTER(registers, 0x400158) = 0;
	REGISTER(registers, 0x400144) = 0x10000000;
	REGISTER(registers, 0x400764) = 0x8000000;
	miniport->function_4022f7(miniport->field_134);
}

// waits until the graphics engine is idle, with the interrupts that it needs
void s_miniport::function_4022b8()
{
	s_miniport *miniport = this;
	s_registers *registers = miniport->registers;
	dword busy = REGISTER(registers, 0x400700);
	if (busy == 0)
		return;
	do
	{
		dword status = REGISTER(registers, 0x100);
		if (status & 0x1000)
			miniport->function_3feff0();
		if (status & 0x1000000)
			miniport->function_3fed90();
	}
	while (REGISTER(registers, 0x400700) != 0);
}


void s_miniport::function_4022f7(dword channel)
{
	s_miniport *miniport = this;
	s_registers *registers = miniport->registers;
	dword pending = REGISTER(registers, 0x400100);
	if (pending != 0)
		miniport->function_3feff0();
	dword access = REGISTER(registers, 0x400720);
	REGISTER(registers, 0x400720) = 0;
	miniport->function_4022b8();
	if (miniport->field_134 != channel)
		miniport->function_402418(miniport->field_134);
	miniport->field_134 = channel;
	if (channel == 2)
	{
		REGISTER(registers, 0x400144) = 0x10000100;
		REGISTER(registers, 0x400764) = 0x8000000;
		REGISTER(registers, 0x400720) = access | 1;
		return;
	}
	if (miniport->contexts[channel] != 0)
	{
		REGISTER(registers, 0x400080) = 0x70000;
		dword value = REGISTER(registers, 0x400080);
		REGISTER(registers, 0x400080) = 0;
		value = REGISTER(registers, 0x400080);
		REGISTER(registers, 0x400750) = 0x3d0000;
		for (dword i = 0; i < 15; i++)
			REGISTER(registers, 0x400754) = 0;
	}
	set_register(&REGISTER(registers, 0x400084), REGISTER(registers, 0x400084) | 0x1000000);
	dword bits = (channel & 0x1f) << 24;
	REGISTER(registers, 0x400148) = bits;
	REGISTER(registers, 0x400784) = miniport->unknown_138[channel] & 0xffff;
	REGISTER(registers, 0x400788) = 1;
	miniport->function_4022b8();
	REGISTER(registers, 0x400148) = REGISTER(registers, 0x400148) & 0xe0ffffff | bits;
	REGISTER(registers, 0x400144) = 0x10010100;
	set_register(&REGISTER(registers, 0x400764), REGISTER(registers, 0x400764) & 0xcfffffff);
}

void s_miniport::function_402418(dword channel)
{
	s_miniport *miniport = this;
	s_registers *registers = miniport->registers;
	if (channel != 2)
	{
		REGISTER(registers, 0x400784) = miniport->unknown_138[channel] & 0xffff;
		REGISTER(registers, 0x400788) = 2;
		miniport->function_4022b8();
		REGISTER(registers, 0x400144) = 0x10000000;
	}
}

void s_miniport::function_402451()
{
	s_miniport *miniport = this;
	s_registers *registers = miniport->registers;
	REGISTER(registers, 0x3224) = 0xf0078;
	REGISTER(registers, 0x2044) = 0x101ffff;
	REGISTER(registers, 0x2040) = miniport->unknown_120[0] & 0x3ff;
	REGISTER(registers, 0x2500) = 0;
	REGISTER(registers, 0x3000) = 0;
	REGISTER(registers, 0x3050) = 0;
	REGISTER(registers, 0x3200) = 0;
	REGISTER(registers, 0x3250) = 0;
	REGISTER(registers, 0x3220) = 0;
	miniport->function_4024d6(1);
	REGISTER(registers, 0x3210) = 0;
	REGISTER(registers, 0x3270) = 0;
	REGISTER(registers, 0x3250) = 1;
	REGISTER(registers, 0x3200) = 1;
	REGISTER(registers, 0x2500) = 1;
	REGISTER(registers, 0x2500) = 0;
}

// makes another channel the current one of the queue
void s_miniport::function_4024d6(dword channel)
{
	s_miniport *miniport = this;
	s_registers *registers = miniport->registers;
	dword a = REGISTER(registers, 0x2500);
	dword b = REGISTER(registers, 0x3200);
	dword c = REGISTER(registers, 0x3250);
	dword contexts = miniport->field_128;
	REGISTER(registers, 0x2500) = 0;
	REGISTER(registers, 0x3200) = 0;
	REGISTER(registers, 0x3250) = 0;
	dword old = REGISTER(registers, 0x3204) & 0x1f;
	volatile dword *context = &REGISTER(registers, old * 64 + contexts);
	context[0] = REGISTER(registers, 0x3240);
	context[1] = REGISTER(registers, 0x3244);
	context[2] = REGISTER(registers, 0x3248);
	context[3] = REGISTER(registers, 0x322c);
	context[4] = REGISTER(registers, 0x3228);
	context[5] = REGISTER(registers, 0x3224);
	context[6] = REGISTER(registers, 0x3280);
	context[7] = REGISTER(registers, 0x3254);
	context[8] = REGISTER(registers, 0x3268);
	context[9] = REGISTER(registers, 0x3264);
	context[10] = REGISTER(registers, 0x3260);
	context[11] = REGISTER(registers, 0x326c);
	context[12] = REGISTER(registers, 0x324c);
	if (REGISTER(registers, 0x3204) & 0x100)
	{
		dword pending = REGISTER(registers, 0x2508);
		dword bit = 1 << old;
		pending &= ~bit;
		if (REGISTER(registers, 0x3240) != REGISTER(registers, 0x3244))
			pending |= bit;
		REGISTER(registers, 0x2508) = pending;
	}
	REGISTER(registers, 0x3204) = channel & 0x1f;
	dword bit = 1 << channel;
	if ((miniport->field_104 & bit) && channel != 1)
		set_register(&REGISTER(registers, 0x3204), REGISTER(registers, 0x3204) | 0x100);
	context = &REGISTER(registers, channel * 64 + contexts);
	REGISTER(registers, 0x3240) = context[0];
	REGISTER(registers, 0x3244) = context[1];
	REGISTER(registers, 0x3248) = context[2];
	REGISTER(registers, 0x322c) = context[3];
	REGISTER(registers, 0x3228) = context[4];
	REGISTER(registers, 0x3224) = context[5];
	REGISTER(registers, 0x3280) = context[6];
	REGISTER(registers, 0x3254) = context[7];
	REGISTER(registers, 0x3268) = context[8];
	REGISTER(registers, 0x3264) = context[9];
	REGISTER(registers, 0x3260) = context[10];
	REGISTER(registers, 0x326c) = context[11];
	REGISTER(registers, 0x324c) = context[12];
	if ((miniport->field_104 & bit) && channel != 1)
		REGISTER(registers, 0x3220) = 1;
	REGISTER(registers, 0x204c) = 0x1fffff;
	REGISTER(registers, 0x3250) = c;
	REGISTER(registers, 0x3200) = b;
	REGISTER(registers, 0x2500) = a;
}

void s_miniport::function_4026ce(dword requests, dword trigger, dword size, s_graphics_object *object)
{
	s_miniport *miniport = this;
	dword channel = miniport->channel_number;
	s_registers *registers = miniport->registers;
	dword i = REGISTER(registers, 0x2500);
	REGISTER(registers, 0x2500) = 0;
	for (i = 0; i < 0xdfc; i++)
		((volatile dword *)registers)[miniport->field_108[1] * 4 + 0x1c0000 + i] = 0;
	((volatile dword *)registers)[*(dword *)((byte *)miniport + 0x140) * 4 + 0x1c0000 + channel] = miniport->field_108[1];
	miniport->unknown_138[channel] = miniport->field_108[1];
	volatile dword *context = &REGISTER(registers, channel * 64 + miniport->field_128);
	for (i = 0; i < 16; i++)
		context[i] = 0;
	context[3] = object->instance;
	if (trigger < 8)
		trigger = 8;
	if (trigger > 0x100)
		trigger = 0x100;
	trigger = (trigger >> 3) - 1;
	if (size < 0x20)
		size = 0x20;
	if (size > 0x100)
		size = 0x100;
	size = (size >> 5) - 1;
	if (requests > 15)
		requests = 15;
	dword control = (((requests & 0x1f) << 3 | size & 7) << 10 | trigger & 0x1f) << 3;
	context[5] = control;
	dword bit = 1 << channel;
	miniport->field_104 |= bit;
	REGISTER(registers, 0x2504) = miniport->field_104;
	REGISTER(registers, 0x3200) = 0;
	REGISTER(registers, 0x3250) = 0;
	REGISTER(registers, 0x3204) = channel & 0x1f;
	if (miniport->field_104 & bit)
		set_register(&REGISTER(registers, 0x3204), REGISTER(registers, 0x3204) | 0x100);
	REGISTER(registers, 0x3240) = 0;
	REGISTER(registers, 0x3244) = 0;
	REGISTER(registers, 0x322c) = object->instance;
	REGISTER(registers, 0x3230) = 0;
	REGISTER(registers, 0x3228) = 0;
	REGISTER(registers, 0x3280) = 0;
	REGISTER(registers, 0x3224) = control;
	if (miniport->field_104 & bit)
		REGISTER(registers, 0x3220) = 1;
	REGISTER(registers, 0x3250) = 1;
	REGISTER(registers, 0x3200) = 1;
	REGISTER(registers, 0x2500) = 1;
	miniport->field_108[0] |= bit;
}

// enters an object in the table of handles
void s_miniport::function_402868(dword instance, dword channel, dword hash, dword handle, dword type)
{
	s_miniport *miniport = this;
	s_registers *registers = miniport->registers;
	volatile dword *entry = &REGISTER(registers, miniport->field_130 + hash * 8);
	entry[0] = handle;
	entry[1] = ((channel | 0xffffff80) << 8 | type) << 16 | instance & 0xffff;
}

#define WORD(n) (((volatile dword *)registers)[base + (n)])
#define STATE(offset) WORD((offset) / 4)

__forceinline void set_four(s_registers *registers, dword index, dword a, dword b, dword c, dword d)
{
	volatile dword *words = (volatile dword *)registers;
	words[index++] = a;
	words[index++] = b;
	words[index++] = c;
	words[index] = d;
}

// the first state of the graphics engine
void s_miniport::function_402898()
{
	s_miniport *miniport = this;
	s_registers *registers = miniport->registers;
	dword instance = miniport->unknown_138[miniport->channel_number];
	dword base = (instance + 0x70000) * 4;
	dword i;
	WORD(0) |= 1;
	STATE(0x33c) = 0xffff0000;
	STATE(0x340) = 0;
	STATE(0x344) = 0;
	STATE(0x348) = 0;
	STATE(0x34c) = 0;
	STATE(0x350) = 0;
	STATE(0x354) = 0;
	STATE(0x358) = 0;
	STATE(0x35c) = 0;
	STATE(0x360) = 0;
	STATE(0x364) = 0;
	STATE(0x368) = 0;
	STATE(0x36c) = 0;
	STATE(0x370) = 0;
	STATE(0x374) = 0;
	STATE(0x378) = 0;
	STATE(0x37c) = 0;
	STATE(0x380) = 0;
	STATE(0x384) = 0;
	STATE(0x388) = 0;
	STATE(0x38c) = 0;
	STATE(0x390) = 0;
	STATE(0x394) = 0;
	STATE(0x398) = 0;
	STATE(0x39c) = 0;
	STATE(0x3a0) = 0xfff0000;
	STATE(0x3a4) = 0xfff0000;
	STATE(0x3a8) = 0;
	STATE(0x3ac) = 0;
	STATE(0x3b0) = 0;
	STATE(0x3b4) = 0;
	STATE(0x3b8) = 0;
	STATE(0x3bc) = 0;
	STATE(0x3c0) = 0;
	STATE(0x3c4) = 0;
	STATE(0x3c8) = 0;
	STATE(0x3cc) = 0;
	STATE(0x3d0) = 0;
	STATE(0x3d4) = 0;
	STATE(0x3d8) = 0;
	STATE(0x3dc) = 0;
	STATE(0x3e0) = 0;
	STATE(0x3e4) = 0;
	STATE(0x3e8) = 0;
	STATE(0x3ec) = 0;
	STATE(0x3f0) = 0;
	STATE(0x3f4) = 0;
	STATE(0x3f8) = 0;
	STATE(0x3fc) = 0;
	STATE(0x400) = 0;
	STATE(0x404) = 0;
	STATE(0x408) = 0;
	STATE(0x40c) = 0;
	STATE(0x410) = 0;
	STATE(0x414) = 0;
	STATE(0x418) = 0;
	STATE(0x41c) = 0;
	STATE(0x420) = 0;
	STATE(0x424) = 0;
	STATE(0x428) = 0;
	STATE(0x42c) = 0;
	STATE(0x430) = 0;
	STATE(0x434) = 0;
	STATE(0x438) = 0;
	STATE(0x43c) = 0;
	STATE(0x440) = 0;
	STATE(0x444) = 0;
	STATE(0x448) = 0;
	STATE(0x44c) = 0;
	STATE(0x450) = 0;
	STATE(0x454) = 0;
	STATE(0x458) = 0;
	STATE(0x45c) = 0;
	STATE(0x460) = 0;
	STATE(0x464) = 0;
	STATE(0x468) = 0;
	STATE(0x46c) = 0;
	STATE(0x470) = 0;
	STATE(0x474) = 0;
	STATE(0x478) = 0;
	STATE(0x47c) = 0x101;
	STATE(0x480) = 0;
	STATE(0x484) = 0;
	STATE(0x488) = 0;
	STATE(0x48c) = 0;
	STATE(0x490) = 0x111;
	STATE(0x494) = 0;
	STATE(0x498) = 0;
	STATE(0x49c) = 0;
	STATE(0x4a0) = 0;
	STATE(0x4a4) = 0;
	STATE(0x4a8) = 0x44400000;
	STATE(0x4ac) = 0;
	STATE(0x4b0) = 0;
	STATE(0x4b4) = 0;
	STATE(0x4b8) = 0;
	STATE(0x4bc) = 0;
	STATE(0x4c0) = 0;
	STATE(0x4c4) = 0;
	STATE(0x4c8) = 0;
	STATE(0x4cc) = 0;
	STATE(0x4d0) = 0;
	STATE(0x4d4) = 0x30303;
	STATE(0x4d8) = 0x30303;
	STATE(0x4dc) = 0x30303;
	STATE(0x4e0) = 0x30303;
	STATE(0x4e4) = 0;
	STATE(0x4e8) = 0;
	STATE(0x4ec) = 0;
	STATE(0x4f0) = 0;
	STATE(0x4f4) = 0x80000;
	STATE(0x4f8) = 0x80000;
	STATE(0x4fc) = 0x80000;
	STATE(0x500) = 0x80000;
	STATE(0x504) = 0;
	STATE(0x508) = 0;
	STATE(0x50c) = 0x1012000;
	STATE(0x510) = 0x1012000;
	STATE(0x514) = 0x1012000;
	STATE(0x518) = 0x1012000;
	STATE(0x51c) = 0x105b8;
	STATE(0x520) = 0x105b8;
	STATE(0x524) = 0x105b8;
	STATE(0x528) = 0x105b8;
	STATE(0x52c) = 0x80008;
	STATE(0x530) = 0x80008;
	STATE(0x534) = 0x80008;
	STATE(0x538) = 0x80008;
	STATE(0x53c) = 0;
	STATE(0x540) = 0;
	STATE(0x544) = 0;
	STATE(0x548) = 0;
	STATE(0x54c) = 0;
	STATE(0x550) = 0;
	STATE(0x554) = 0;
	STATE(0x558) = 0;
	for (i = 0; i < 8; i++)
		STATE(0x55c + i * 4) = 0x7ff0000;
	for (i = 0; i < 8; i++)
		STATE(0x57c + i * 4) = 0x7ff0000;
	STATE(0x59c) = 0;
	STATE(0x5a0) = 0;
	STATE(0x5a4) = 0x4b7fffff;
	STATE(0x5a8) = 0;
	STATE(0x5ac) = 0;
	STATE(0x5b0) = 0;
	STATE(0x5b4) = 0;
	STATE(0x5b8) = 0;
	STATE(0x5bc) = 0;
	STATE(0x5c0) = 0;
	STATE(0x5c4) = 0;
	STATE(0x5c8) = 0;
	STATE(0x5cc) = 0;
	STATE(0x5d0) = 0;
	STATE(0x5d4) = 0;
	STATE(0x5d8) = 0;
	STATE(0x5dc) = 0;
	STATE(0x5e0) = 0;
	STATE(0x5e4) = 0;
	STATE(0x5e8) = 0;
	STATE(0x5ec) = 0;
	STATE(0x5f0) = 0;
	STATE(0x5f4) = 0;
	STATE(0x5f8) = 0;
	STATE(0x5fc) = 1;
	STATE(0x600) = 0;
	STATE(0x604) = 0x4000;
	STATE(0x608) = 0;
	STATE(0x60c) = 0;
	STATE(0x610) = 1;
	STATE(0x614) = 0;
	STATE(0x618) = 0x40000;
	STATE(0x61c) = 0x10000;
	STATE(0x620) = 0;
	STATE(0x624) = 0;
	STATE(0x628) = 0;
	for (i = 0; i < 35; i++)
		STATE(0x62c + i * 4) = 0;
	for (i = 0; i < 29; i++)
		STATE(0x6b8 + i * 4) = 0;
	for (i = 0; i < 29; i++)
		STATE(0x72c + i * 4) = 0;
	for (i = 0; i < 29; i++)
		STATE(0x7a0 + i * 4) = 0;
	for (i = 0; i < 2; i++)
		STATE(0x814 + i * 4) = 0;
	for (i = 0; i < 128; i++)
		STATE(0x81c + i * 4) = 0;
	for (i = 0; i < 128; i++)
		STATE(0xa1c + i * 4) = 0;
	for (i = 0; i < 128; i++)
		STATE(0xc1c + i * 4) = 0;
	for (i = 0; i < 128; i++)
		STATE(0xe1c + i * 4) = 0;
	for (i = 0; i < 192; i++)
		STATE(0x101c + i * 4) = 0;
	for (i = 0; i < 480; i++)
		STATE(0x131c + i * 4) = 0;
	dword next = 0x1a9c / 4;
	for (i = 0; i < 136; i++)
	{
		WORD(next++) = 0x10700ff9;
		WORD(next++) = 0x436086c;
		WORD(next++) = 0xc001b;
		WORD(next++) = 0;
	}
	dword part_a = next;
	for (i = 0; i < 768; i++)
		WORD(next++) = 0;
	dword part_b = next;
	for (i = 0; i < 104; i++)
		WORD(next++) = 0;
	dword part_c = next;
	for (i = 0; i < 208; i++)
		WORD(next++) = 0;
	dword part_d = next;
	for (i = 0; i < 4; i++)
		WORD(next++) = 0;
	dword part_e = next;
	for (i = 0; i < 20; i++)
		WORD(next++) = 0;
	for (i = 0; i < 15; i++)
		WORD(next++) = 0;
	for (i = 0; i < 14; i++)
		WORD(next++) = 0;
	for (i = 0; i < 68; i++)
		WORD(next++) = 0;
	for (i = 0; i < 32; i++)
		WORD(next++) = 0;
	for (i = 0; i < 15; i++)
		WORD(next++) = 0;
	WORD(next) = 0;
	set_four(registers, base + part_a + 0xe0, 0x3f800000, 0, 0, 0);
	set_four(registers, base + part_a + 0xf0, 0x40000000, 0x3f800000, 0x3f000000, 0);
	set_four(registers, base + part_a + 0xf4, 0x40000000, 0x3f800000, 0, 0xbf800000);
	set_four(registers, base + part_a + 0xf8, 0, 0xbf800000, 0, 0);
	set_four(registers, base + part_a + 0xfc, 0, 0, 0, 0);
	set_four(registers, base + part_b + 0x58, 0, 0, 0, 0);
	set_four(registers, base + part_b + 0x40, 0, 0, 0xfe000, 0);
	set_four(registers, base + part_b + 0x44, 0, 0, 0, 0);
	set_four(registers, base + part_b + 0x4c, 0, 0, 0, 0);
	set_four(registers, base + part_b + 0x60, 0, 0x3f8, 0, 0);
	WORD(part_d) = 0x2fe000;
	for (i = 0; i < 4; i++)
		WORD(part_e + i) = 0x1c527c;
	for (i = 0; i < 4; i++)
		WORD(part_e + 8 + i) = 0x1c527c;
}

