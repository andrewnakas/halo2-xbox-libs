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
	s_registers *registers = this->registers;
	dword value = READ(registers, 0x200);
	field_154 = value;
	if (value == 0)
		REGISTER(registers, 0x200) = value;
	field_158 = READ(registers, 0x140);
	REGISTER(registers, 0x200) = 0xffffffff;
	s_clock *clocks = (s_clock *)unknown_c4 + 0;
	clocks = (s_clock *)((byte *)this + 0xd0);
	dword *rates = (dword *)((byte *)this + 0xc4);
	dword one = 1;
	dword divider = READ(registers, 0x680504) & 0xff;
	dword multiplier = REGISTER(registers, 0x680504) >> 8 & 0xff;
	dword shift = READ(registers, 0x680504) >> 16 & 7;
	clocks[0].divider = divider;
	clocks[0].multiplier = multiplier;
	clocks[0].one = one;
	clocks[0].shift = shift;
	rates[0] = divider != 0 ? field_bc * multiplier / (one << shift) / divider : 0;
	divider = READ(registers, 0x680508) & 0xff;
	multiplier = REGISTER(registers, 0x680508) >> 8 & 0xff;
	shift = READ(registers, 0x680508) >> 16 & 7;
	clocks[1].divider = divider;
	clocks[1].multiplier = multiplier;
	clocks[1].one = one;
	clocks[1].shift = shift;
	rates[1] = divider != 0 ? field_bc * multiplier / (one << shift) / divider : 0;
	divider = READ(registers, 0x680500) & 0xff;
	multiplier = REGISTER(registers, 0x680500) >> 8 & 0xff;
	shift = READ(registers, 0x680500) >> 16 & 7;
	clocks[2].divider = divider;
	clocks[2].multiplier = multiplier;
	clocks[2].one = one;
	clocks[2].shift = shift;
	rates[2] = divider != 0 ? field_bc * multiplier / (one << shift) / divider : 0;
}

void s_miniport::function_401d96()
{
	s_registers *registers = this->registers;
	field_14c = READ(registers, 0x100200);
	field_150 = READ(registers, 0x100204);
	field_b0 = ((READ(registers, 0x1218) & 0x100) != 0x100) + 2;
	dword offset;
	dword end = (dword)MmClaimGpuInstanceMemory(0x5000, (SIZE_T *)&offset);
	field_10 = end - 0x5000;
	dword address = offset + 0x700000;
	field_130 = address;
	REGISTER(registers, 0x2210) = offset >> 8 & 0x1f0 | 0x3000000;
	address += 0x1000;
	field_128 = address;
	address += 0x80;
	field_12c = address;
	REGISTER(registers, 0x2214) = (address & 0x1fc00 | 0x200) << 7 | field_128 >> 8 & 0x1fc;
	next_instance = (address + 0x20 - 0x700000) >> 4;
	set_register(&REGISTER(registers, 0x100214), READ(registers, 0x100214) & ~1);
	for (dword i = 0x700000; i < 0x705000; i += 4)
		REGISTER(registers, offset + i) = 0;
	dword instance = next_instance;
	next_instance = instance + 8;
	*(dword *)((byte *)this + 0x140) = instance;
}

__forceinline void set_register8(volatile byte *place, byte value) { *place = value; }

void s_miniport::function_401e96()
{
	s_registers *registers = this->registers;
	REGISTER8(registers, 0x6013d4) = 0x1f;
	byte locked = READ8(registers, 0x6013d5);
	REGISTER8(registers, 0x6013d4) = 0x1f;
	REGISTER8(registers, 0x6013d5) = 0x57;
	REGISTER8(registers, 0x6013d4) = 0x52;
	byte value = READ8(registers, 0x6013d5);
	set_register8(&REGISTER8(registers, 0x6013d4), 0x52);
	value += 4;
	REGISTER8(registers, 0x6013d5) = value;
	REGISTER(registers, 0x8088) = READ(registers, 0x8088) & 0xfffff43f | 0x400;
	REGISTER(registers, 0x8088) = READ(registers, 0x8088) & 0xf43fffff | 0x4000000;
	REGISTER(registers, 0x808c) = READ(registers, 0x808c) & 0xfffff40f | 0x400;
	REGISTER(registers, 0x808c) = READ(registers, 0x808c) & 0xf40fffff | 0x4000000;
	REGISTER8(registers, 0x6013d4) = 0x20;
	REGISTER8(registers, 0x6013d5) = 0x29;
	REGISTER8(registers, 0x6013d4) = 0x1b;
	REGISTER8(registers, 0x6013d5) = 5;
	REGISTER(registers, 0x600804) = READ(registers, 0x600804) & 0xfffffffa | 2;
	if (locked == 0)
	{
		REGISTER8(registers, 0x6013d4) = 0x1f;
		REGISTER8(registers, 0x6013d5) = 0x99;
	}
}

void s_miniport::function_401f65()
{
	s_registers *registers = this->registers;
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
	s_registers *registers = this->registers;
	dword instance = *(dword *)((byte *)this + 0x140);
	REGISTER(registers, 0x400780) = instance & 0xffff;
	for (dword i = 0; i < 2; i++)
		REGISTER(registers, (instance + 0x70000) * 16 + i * 4) = 0;
}

void s_miniport::function_401fcb()
{
	s_registers *registers = this->registers;
	unknown_120[0] = 0xff;
	unknown_120[1] = 0x800000;
	field_11c = 0x1111111;
	REGISTER(registers, 0x3210) = 0;
	REGISTER(registers, 0x3270) = 0;
	REGISTER(registers, 0x3240) = 0;
	REGISTER(registers, 0x3244) = 0;
	REGISTER(registers, 0x3058) = 0;
	REGISTER(registers, 0x3258) = 0;
	REGISTER(registers, 0x2504) = field_104;
	REGISTER(registers, 0x2508) = 0;
	REGISTER(registers, 0x250c) = 0;
	REGISTER(registers, 0x3228) = 0;
	REGISTER(registers, 0x2410) = 0;
	REGISTER(registers, 0x2420) = 0;
}

void s_miniport::function_40203c()
{
	s_registers *registers = this->registers;
	dword *settings = (dword *)((byte *)this + 0x7ec);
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
	REGISTER(registers, 0x400780) = *(dword *)((byte *)this + 0x140) & 0xffff;
	function_4022b8();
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
	function_4022f7(field_134);
}

// waits until the graphics engine is idle, with the interrupts that it needs
void s_miniport::function_4022b8()
{
	s_registers *registers = this->registers;
	dword busy = REGISTER(registers, 0x400700);
	if (busy == 0)
		return;
	do
	{
		dword status = REGISTER(registers, 0x100);
		if (status & 0x1000)
			function_3feff0();
		if (status & 0x1000000)
			function_3fed90();
	}
	while (REGISTER(registers, 0x400700) != 0);
}


void s_miniport::function_4022f7(dword channel)
{
	s_registers *registers = this->registers;
	dword pending = REGISTER(registers, 0x400100);
	if (pending != 0)
		function_3feff0();
	dword access = REGISTER(registers, 0x400720);
	REGISTER(registers, 0x400720) = 0;
	function_4022b8();
	if (field_134 != channel)
		function_402418(field_134);
	field_134 = channel;
	if (channel == 2)
	{
		REGISTER(registers, 0x400144) = 0x10000100;
		REGISTER(registers, 0x400764) = 0x8000000;
		REGISTER(registers, 0x400720) = access | 1;
		return;
	}
	if (contexts[channel] != 0)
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
	REGISTER(registers, 0x400784) = unknown_138[channel] & 0xffff;
	REGISTER(registers, 0x400788) = 1;
	function_4022b8();
	REGISTER(registers, 0x400148) = REGISTER(registers, 0x400148) & 0xe0ffffff | bits;
	REGISTER(registers, 0x400144) = 0x10010100;
	set_register(&REGISTER(registers, 0x400764), REGISTER(registers, 0x400764) & 0xcfffffff);
}

void s_miniport::function_402418(dword channel)
{
	s_registers *registers = this->registers;
	if (channel != 2)
	{
		REGISTER(registers, 0x400784) = unknown_138[channel] & 0xffff;
		REGISTER(registers, 0x400788) = 2;
		function_4022b8();
		REGISTER(registers, 0x400144) = 0x10000000;
	}
}

void s_miniport::function_402451()
{
	s_registers *registers = this->registers;
	REGISTER(registers, 0x3224) = 0xf0078;
	REGISTER(registers, 0x2044) = 0x101ffff;
	REGISTER(registers, 0x2040) = unknown_120[0] & 0x3ff;
	REGISTER(registers, 0x2500) = 0;
	REGISTER(registers, 0x3000) = 0;
	REGISTER(registers, 0x3050) = 0;
	REGISTER(registers, 0x3200) = 0;
	volatile dword *busy = &REGISTER(registers, 0x3250);
	*busy = 0;
	REGISTER(registers, 0x3220) = 0;
	function_4024d6(1);
	REGISTER(registers, 0x3210) = 0;
	REGISTER(registers, 0x3270) = 0;
	*busy = 1;
	REGISTER(registers, 0x3200) = 1;
	REGISTER(registers, 0x2500) = 1;
	REGISTER(registers, 0x2500) = 0;
}

// makes another channel the current one of the queue
void s_miniport::function_4024d6(dword channel)
{
	s_registers *registers = this->registers;
	dword a = READ(registers, 0x2500);
	dword b = READ(registers, 0x3200);
	dword c = READ(registers, 0x3250);
	dword contexts = field_128;
	REGISTER(registers, 0x2500) = 0;
	REGISTER(registers, 0x3200) = 0;
	REGISTER(registers, 0x3250) = 0;
	dword old = READ(registers, 0x3204) & 0x1f;
	volatile dword *context = &REGISTER(registers, old * 64 + contexts);
	context[0] = READ(registers, 0x3240);
	context[1] = READ(registers, 0x3244);
	context[2] = READ(registers, 0x3248);
	context[3] = READ(registers, 0x322c);
	context[4] = READ(registers, 0x3228);
	context[5] = READ(registers, 0x3224);
	context[6] = READ(registers, 0x3280);
	context[7] = READ(registers, 0x3254);
	context[8] = READ(registers, 0x3268);
	context[9] = READ(registers, 0x3264);
	context[10] = READ(registers, 0x3260);
	context[11] = READ(registers, 0x326c);
	context[12] = READ(registers, 0x324c);
	if (READ(registers, 0x3204) & 0x100)
	{
		dword pending = READ(registers, 0x2508);
		dword bit = 1 << old;
		pending &= ~bit;
		if (READ(registers, 0x3240) != READ(registers, 0x3244))
			pending |= bit;
		REGISTER(registers, 0x2508) = pending;
	}
	REGISTER(registers, 0x3204) = channel & 0x1f;
	dword bit = 1 << channel;
	if ((field_104 & bit) && channel != 1)
		set_register(&REGISTER(registers, 0x3204), READ(registers, 0x3204) | 0x100);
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
	if ((field_104 & bit) && channel != 1)
		REGISTER(registers, 0x3220) = 1;
	REGISTER(registers, 0x204c) = 0x1fffff;
	REGISTER(registers, 0x3250) = c;
	REGISTER(registers, 0x3200) = b;
	REGISTER(registers, 0x2500) = a;
}

void s_miniport::function_4026ce(dword requests, dword trigger, dword size, s_graphics_object *object)
{
	dword channel = channel_number;
	s_registers *registers = this->registers;
	dword i = REGISTER(registers, 0x2500);
	REGISTER(registers, 0x2500) = 0;
	for (i = 0; i < 0xdfc; i++)
		((volatile dword *)registers)[field_108[1] * 4 + 0x1c0000 + i] = 0;
	((volatile dword *)registers)[*(dword *)((byte *)this + 0x140) * 4 + 0x1c0000 + channel] = field_108[1];
	unknown_138[channel] = field_108[1];
	volatile dword *context = &REGISTER(registers, channel * 64 + field_128);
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
	field_104 |= bit;
	REGISTER(registers, 0x2504) = field_104;
	REGISTER(registers, 0x3200) = 0;
	REGISTER(registers, 0x3250) = 0;
	REGISTER(registers, 0x3204) = channel & 0x1f;
	if (field_104 & bit)
		set_register(&REGISTER(registers, 0x3204), REGISTER(registers, 0x3204) | 0x100);
	REGISTER(registers, 0x3240) = 0;
	REGISTER(registers, 0x3244) = 0;
	REGISTER(registers, 0x322c) = object->instance;
	REGISTER(registers, 0x3230) = 0;
	REGISTER(registers, 0x3228) = 0;
	REGISTER(registers, 0x3280) = 0;
	REGISTER(registers, 0x3224) = control;
	if (field_104 & bit)
		REGISTER(registers, 0x3220) = 1;
	REGISTER(registers, 0x3250) = 1;
	REGISTER(registers, 0x3200) = 1;
	REGISTER(registers, 0x2500) = 1;
	field_108[0] |= bit;
}

// enters an object in the table of handles
void s_miniport::function_402868(dword instance, dword channel, dword hash, dword handle, dword type)
{
	s_registers *registers = this->registers;
	dword offset = field_130 + hash * 8;
	REGISTER(registers, offset) = handle;
	REGISTER(registers, offset + 4) = ((channel | 0xffffff80) << 8 | type) << 16 | instance & 0xffff;
}

#define WORD(n) (((volatile dword *)registers)[base + (n)])
#define STATE(offset) WORD((offset) / 4)

void s_miniport::function_402898()
{
	s_registers *registers = this->registers;
	dword instance = unknown_138[channel_number];
	dword base = (instance + 0x70000) * 4;
	dword i;
	set_register(&REGISTER(registers, (instance + 0x70000) * 16), REGISTER(registers, (instance + 0x70000) * 16) | 1);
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
		WORD(0x55c / 4 + i) = 0x7ff0000;
	for (i = 0; i < 8; i++)
		WORD(0x57c / 4 + i) = 0x7ff0000;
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
		WORD(0x62c / 4 + i) = 0;
	for (i = 0; i < 29; i++)
		WORD(0x6b8 / 4 + i) = 0;
	for (i = 0; i < 29; i++)
		WORD(0x72c / 4 + i) = 0;
	for (i = 0; i < 29; i++)
		WORD(0x7a0 / 4 + i) = 0;
	for (i = 0; i < 2; i++)
		WORD(0x814 / 4 + i) = 0;
	for (i = 0; i < 128; i++)
		WORD(0x81c / 4 + i) = 0;
	for (i = 0; i < 128; i++)
		WORD(0xa1c / 4 + i) = 0;
	for (i = 0; i < 128; i++)
		WORD(0xc1c / 4 + i) = 0;
	for (i = 0; i < 128; i++)
		WORD(0xe1c / 4 + i) = 0;
	for (i = 0; i < 192; i++)
		WORD(0x101c / 4 + i) = 0;
	for (i = 0; i < 480; i++)
		WORD(0x131c / 4 + i) = 0;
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
	next = part_a + 0xe0;
	WORD(next++) = 0x3f800000;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	next = part_a + 0xf0;
	WORD(next++) = 0x40000000;
	WORD(next++) = 0x3f800000;
	WORD(next++) = 0x3f000000;
	WORD(next++) = 0;
	next = part_a + 0xf4;
	WORD(next++) = 0x40000000;
	WORD(next++) = 0x3f800000;
	WORD(next++) = 0;
	WORD(next++) = 0xbf800000;
	next = part_a + 0xf8;
	WORD(next++) = 0;
	WORD(next++) = 0xbf800000;
	WORD(next++) = 0;
	WORD(next++) = 0;
	next = part_a + 0xe4;
	WORD(next++) = 0;
	WORD(next++) = 0x3f800000;
	WORD(next++) = 0;
	WORD(next++) = 0;
	next = part_a + 0xfc;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	next = part_b + 0x58;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	next = part_b + 0x40;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0xfe000;
	WORD(next++) = 0;
	next = part_b + 0x44;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	next = part_b + 0x4c;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(next++) = 0;
	next = part_b + 0x60;
	WORD(next++) = 0;
	WORD(next++) = 0x3f8;
	WORD(next++) = 0;
	WORD(next++) = 0;
	WORD(part_d + 1) = 0x2fe000;
	for (i = 0; i < 4; i++)
		WORD(part_e + 4 + i) = 0x1c527c;
	for (i = 0; i < 4; i++)
		WORD(part_e + 8 + i) = 0x1c527c;
}

