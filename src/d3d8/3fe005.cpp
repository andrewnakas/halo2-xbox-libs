// Direct3D, display driver: starting and stopping the graphics chip, its objects, tiles, alarms.
// @flags /O1 /Oi /Ob1 /Gz
#include "d3d8_miniport.h"
#include <conio.h>
#pragma intrinsic(_outp)

int s_miniport::function_3fe005()
{
	KeInitializeDpc((PKDPC)deferred_call, (PKDEFERRED_ROUTINE)function_3febe0, this);
	event_1a4.type = 0;
	event_1a4.size = sizeof(s_event) / 4;
	event_1a4.signaled = 1;
	event_1a4.waiting.next = event_1a4.waiting.previous = &event_1a4.waiting;
	event_194.type = 0;
	event_194.size = sizeof(s_event) / 4;
	event_194.signaled = 1;
	event_194.waiting.next = event_194.waiting.previous = &event_194.waiting;
	if (!function_3fe165())
		return 0;
	if (!function_3fe190())
		return 0;
	dword level;
	dword vector = HalGetInterruptVector(3, (PKIRQL)&level);
	KeInitializeInterrupt((PKINTERRUPT)interrupt, (PKSERVICE_ROUTINE)function_3feac0, this, vector, (KIRQL)level, (KINTERRUPT_MODE)0, 1);
	if (!KeConnectInterrupt((PKINTERRUPT)interrupt))
		return 0;
	shutdown_order = 0;
	shutdown_routine = (void *)function_3ff490;
	HalRegisterShutdownNotification((PHAL_SHUTDOWN_REGISTRATION)&shutdown_routine, 1);
	if (!function_3fe1d3())
		return 0;
	for (dword k = 0; k < 2; k++)
	{
		for (dword i = 0; i < 256; i++)
		{
			gamma[k][i] = (byte)i;
			gamma[k][i + 0x100] = (byte)i;
			gamma[k][i + 0x200] = (byte)i;
		}
	}
	_outp(0x80c0, 1);
	dword value;
	HalReadWritePCISpace(1, 0, 0x4c, &value, 4, 0);
	((byte *)&value)[3] |= 0x1f;
	HalReadWritePCISpace(1, 0, 0x4c, &value, 4, 1);
	interrupts_enabled = 1;
	if (!function_3fe254())
		return 0;
	return 1;
}

int s_miniport::function_3fe165()
{
	registers = (s_registers *)0xfd000000;
	set_register(&REGISTER(0xfd000000, 0x1804), REGISTER(0xfd000000, 0x1804) | 4);
	REGISTER(0xfd000000, 0x600140) = 0;
	REGISTER(0xfd000000, 0x9140) = 0;
	return 1;
}

int s_miniport::function_3fe190()
{
	s_registers *registers = this->registers;
	dword value = REGISTER(registers, 0x1800);
	field_a8 = value >> 16 & 0xfffc;
	value = REGISTER(registers, 0x1808);
	field_c0 = value & 0xff;
	value = REGISTER(registers, 0x10020c);
	field_ac = value;
	field_bc = 0xfe502a;
	return 1;
}

int s_miniport::function_3fe1d3()
{
	s_registers *registers = this->registers;
	REGISTER(registers, 0x1830) = 0;
	REGISTER(registers, 0x180c) = 0xf800;
	function_401c33();
	field_b4 = 1;
	REGISTER(registers, 0x9200) = 0xde86;
	REGISTER(registers, 0x9210) = 0x1dcd;
	REGISTER(registers, 0x9420) = 0xffffffff;
	function_401d96();
	function_401e96();
	function_3fe2f3(0);
	function_401f65();
	field_134 = 2;
	function_401f9b();
	function_401fcb();
	return 1;
}

int s_miniport::function_3fe254()
{
	s_registers *registers = this->registers;
	dword value = REGISTER(registers, 0x184c);
	REGISTER(registers, 0x184c) = value & 0xfffffcff;
	REGISTER(registers, 0x184c) = value;
	REGISTER(registers, 0x200) = 0xffffffff;
	REGISTER(registers, 0x140) = field_b4;
	s_registers *display = this->registers;
	REGISTER(display, 0x600100) = 1;
	REGISTER(display, 0x600140) = 1;
	REGISTER(registers, 0x9400) = 0;
	REGISTER(registers, 0x9410) = 0;
	REGISTER(registers, 0x400720) = 0;
	function_40203c();
	REGISTER(registers, 0x400100) = 0xffffffff;
	REGISTER(registers, 0x400140) = 0xffffffff;
	function_402451();
	REGISTER(registers, 0x2100) = 0xffffffff;
	REGISTER(registers, 0x2140) = field_11c;
	field_820 = 0;
	next_alarm = -1;
	user_alarm = -1;
	return 1;
}

void s_miniport::function_3fe2f3(dword index)
{
	byte *gamma = this->gamma[index];
	for (dword i = 0; i < 256; i++)
	{
		gamma[i] = (byte)i;
		gamma[i + 0x100] = (byte)i;
		gamma[i + 0x200] = (byte)i;
	}
}

void __stdcall function_3fe32d(dword address, dword *base, dword *kind, dword flag)
{
	if (flag)
	{
		*base = address & 0xfffffff | 0x40000000;
		*kind = 3;
	}
	else if ((address & 0xf0000000) != 0x80000000)
	{
		*base = address;
		*kind = 2;
	}
	else
	{
		*base = address & 0xfffffff;
		*kind = 1;
	}
}

// an object that gives the chip access to a piece of memory
int s_miniport::function_3fe374(dword handle, dword kind, dword address, dword limit, s_graphics_object *object)
{
	s_registers *registers = this->registers;
	dword base = 0;
	dword place = 0;
	function_3fe32d(address, &base, &place, 0);
	dword value = base | 3;
	dword instance = next_instance++;
	dword type;
	switch (kind)
	{
	case 2:
		type = 2;
		break;
	case 3:
		type = 3;
		break;
	default:
		type = 0x3d;
		break;
	}
	type |= base << 20 | 0x3000;
	if (place == 2)
		;
	else if (place == 3)
		type |= 0x30000;
	else if (place == 1)
		type |= 0x20000;
	REGISTER(registers, 0x700008 + instance * 16) = value;
	REGISTER(registers, 0x70000c + instance * 16) = value;
	REGISTER(registers, 0x700000 + instance * 16) = type | 0x8000;
	REGISTER(registers, 0x700004 + instance * 16) = limit;
	memset(object, 0, sizeof(*object));
	object->field_6 = 0;
	object->handle = handle;
	object->kind = kind;
	object->instance = instance;
	return 1;
}

int s_miniport::function_3fe43d(s_graphics_object *object, s_channel **channel)
{
	channel_number = 0;
	field_104 = 0;
	field_110 = 0;
	field_118 = 0;
	dword instance = next_instance;
	next_instance = instance + 0x37f;
	field_108[1] = instance;
	function_4026ce(8, 0x80, 0x80, object);
	*channel = (s_channel *)((byte *)registers + ((channel_number + 0x80) << 16));
	return 1;
}

int s_miniport::function_3fe49b(const s_graphics_object *object)
{
	dword handle = object->handle;
	dword hash = ((handle >> 11 ^ handle) >> 11 ^ handle) & 0x7ff;
	function_402868(channel_number, object->instance, hash, handle, object->field_6);
	return 1;
}

void s_miniport::function_3fe4cb()
{
	s_registers *registers = this->registers;
	if (timer_running != 0)
	{
		REGISTER(registers, 0x9140) = 0;
		timer_running = 0;
	}
	if (AvGetSavedDataAddress() == 0)
		AvSendTVEncoderOption(registers, 9, 1, 0);
	for (int i = 0; i < 8; i++)
		function_3fe86a(i, 1);
	REGISTER(registers, 0x2044) = 0;
	drain(this, registers);
	volatile dword *control = &REGISTER(registers, 0x3220);
	*control = 0;
	while (*(volatile byte *)control & 0x10)
		;
	REGISTER(registers, 0x2500) = 0;
	REGISTER(registers, 0x3000) = 0;
	REGISTER(registers, 0x3050) = 0;
	REGISTER(registers, 0x3200) = 0;
	REGISTER(registers, 0x3250) = 0;
	function_4024d6(1);
	REGISTER(registers, 0x3210) = 0;
	REGISTER(registers, 0x3270) = 0;
	dword a = REGISTER(registers, 0x2500);
	dword b = REGISTER(registers, 0x3200);
	dword c = REGISTER(registers, 0x3250);
	REGISTER(registers, 0x2500) = 0;
	REGISTER(registers, 0x3200) = 0;
	REGISTER(registers, 0x3250) = 0;
	for (dword offset = 0; offset < 0x80; offset += 0x40)
	{
		if (field_108[0] != 0)
		{
			dword value = REGISTER((byte *)registers + offset, field_128);
			REGISTER((byte *)registers + offset, field_128 + 4) = value;
			REGISTER((byte *)registers + offset, field_128 + 0x10) = 0;
		}
	}
	REGISTER(registers, 0x3250) = c;
	REGISTER(registers, 0x3200) = b;
	REGISTER(registers, 0x2500) = a;
	REGISTER(registers, 0x2508) = 0;
	REGISTER(registers, 0x2140) = 0;
	function_4022f7(2);
	REGISTER(registers, 0x100200) = field_14c;
	REGISTER(registers, 0x100204) = field_150;
	REGISTER(registers, 0x200) = field_154;
	REGISTER(registers, 0x140) = field_158;
	HalRegisterShutdownNotification((PHAL_SHUTDOWN_REGISTRATION)&shutdown_routine, 0);
	KeDisconnectInterrupt((PKINTERRUPT)interrupt);
}

int s_miniport::function_3fe67f(dword index, dword memory, dword size, dword pitch, dword flags, dword start, dword offset)
{
	s_registers *registers = this->registers;
	dword saved;
	function_3fe927(&saved);
	dword second_bank = flags & 1;
	dword address_a = index * 4 + 0x10 & 0x1ffc | 0xea0000;
	dword address_b = index * 4 + 0x30 & 0x1ffc | 0xea0000;
	dword last = memory + size - 1;
	dword address_c = index * 4 + 0x50 & 0x1ffc | 0xea0000;
	volatile dword *first = &REGISTER(registers, 0x100240 + index * 16);
	volatile dword *second = &REGISTER(registers, 0x400900 + index * 16);
	byte *slot = (byte *)registers + index * 16;
	do
	{
		function_4022b8();
		REGISTER(slot, 0x100244) = last;
		REGISTER(slot, 0x100248) = pitch;
		REGISTER(slot, 0x400904) = last;
		REGISTER(slot, 0x400908) = pitch;
		if (second_bank)
		{
			*second = memory | 3;
			*first = memory | 3;
			REGISTER(registers, 0x400750) = address_a;
			REGISTER(registers, 0x400754) = memory | 3;
		}
		else
		{
			*second = memory | 1;
			*first = memory | 1;
			REGISTER(registers, 0x400750) = address_a;
			REGISTER(registers, 0x400754) = memory | 1;
		}
		REGISTER(registers, 0x400750) = address_b;
		REGISTER(registers, 0x400754) = last;
		REGISTER(registers, 0x400750) = address_c;
		REGISTER(registers, 0x400754) = pitch;
	}
	while (READ(registers, 0x100240 + index * 16) != READ(registers, 0x400900 + index * 16) || READ(registers, 0x100248 + index * 16) != READ(registers, 0x400908 + index * 16) ||
		((READ(registers, 0x100244 + index * 16) ^ READ(registers, 0x400904 + index * 16)) & 0xffffc000));
	if (flags & 0x80000000)
	{
		dword value = start >> 2 | 0x80000000;
		if (flags & 0x4000000)
			value |= 0x4000000;
		dword address = index * 4 + 0x90 & 0x1ffc | 0xea0000;
		do
		{
			function_4022b8();
			REGISTER(registers, 0x100300 + index * 4) = value;
			REGISTER(registers, 0x400980 + index * 4) = value;
			REGISTER(registers, 0x400750) = address;
			REGISTER(registers, 0x400754) = value;
		}
		while (READ(registers, 0x100300 + index * 4) != READ(registers, 0x400980 + index * 4));
		if (offset != 0)
		{
			value = index | offset | 0x80000000;
			do
			{
				function_4022b8();
				REGISTER(registers, 0x100324) = value;
				REGISTER(registers, 0x4009a0) = value;
			}
			while (READ(registers, 0x100324) != READ(registers, 0x4009a0));
		}
	}
	REGISTER(registers, 0x3220) = saved;
	return 1;
}

int s_miniport::function_3fe86a(dword index, dword offset)
{
	s_registers *registers = this->registers;
	dword saved;
	function_3fe927(&saved);
	dword address;
	volatile dword *first = &REGISTER(registers, 0x100240 + index * 16);
	volatile dword *second = &REGISTER(registers, 0x400900 + index * 16);
	address = index * 4 + 0x10 & 0x1ffc | 0xea0000;
	do
	{
		function_4022b8();
		REGISTER(registers, 0x100240 + index * 16) = 0;
		REGISTER(registers, 0x400900 + index * 16) = 0;
		REGISTER(registers, 0x400750) = address;
		REGISTER(registers, 0x400754) = 0;
	}
	while (READ(registers, 0x100240 + index * 16) != READ(registers, 0x400900 + index * 16));
	dword address_2 = index * 4 + 0x90 & 0x1ffc | 0xea0000;
	REGISTER(registers, 0x100300 + index * 4) = 0;
	REGISTER(registers, 0x400980 + index * 4) = 0;
	REGISTER(registers, 0x400750) = address_2;
	REGISTER(registers, 0x400754) = 0;
	if (offset != 0)
	{
		REGISTER(registers, 0x100324) = 0;
		REGISTER(registers, 0x4009a0) = 0;
	}
	REGISTER(registers, 0x3220) = saved;
	return 1;
}

void s_miniport::function_3fe927(dword *saved)
{
	s_registers *registers = this->registers;
	drain(this, registers);
	volatile dword *access = &REGISTER(registers, 0x3220);
	*saved = *access;
	*access = 0;
	while (*(volatile byte *)access & 0x10)
		;
}

void s_miniport::function_3fe98d(qword time, dword absolute)
{
	s_registers *registers = this->registers;
	dword slot = 0;
	qword value;
	if (absolute)
	{
		if (user_alarm == 0)
			slot = 1;
		value = time;
	}
	else
	{
		if (user_alarm != 0)
			slot = 1;
		user_alarm = slot;
		value = chip_time(registers) + time;
	}
	alarms[slot] = value;
	if ((alarms[0] < alarms[1] || alarms[1] == 0) && alarms[0] != 0)
		next_alarm = 0;
	else
		next_alarm = 1;
	time = alarms[next_alarm];
	if (time != 0)
	{
		REGISTER(registers, 0x9420) = (dword)time;
		if (timer_running == 0)
		{
			REGISTER(this->registers, 0x9140) = 1;
			timer_running = 1;
		}
	}
}

// the pixel clock of the high resolution modes on newer consoles
void s_miniport::function_3fea5b()
{
	s_registers *registers = this->registers;
	if (((byte *)&XboxHardwareInfo)[1] & 2)
		return;
	dword clock;
	switch (((byte *)&display_mode)[2])
	{
	case 0xf:
		clock = 0xdaebc;
		break;
	case 0x10:
		clock = 0xe2194;
		break;
	case 0x12:
		clock = 0x108e48;
		break;
	default:
		return;
	}
	REGISTER(registers, 0x680680) = clock;
	dword state = REGISTER(registers, 0x6806a0);
	REGISTER(registers, 0x6806a0) = ~state & 1;
}
