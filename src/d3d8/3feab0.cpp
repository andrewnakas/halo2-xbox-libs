// Direct3D, display driver: interrupts (vertical blank, timer, graphics, queue), software methods, shutdown.
// @flags /O2 /Ob1 /Gz
#include "d3d8_miniport.h"
#include <conio.h>
#pragma intrinsic(_inp)

extern const char data_404380[];
extern const char data_404338[];
extern const char *data_4536c4;
extern dword data_405030;
extern s_fence data_405244[];     // what waits for the end of a frame

void __cdecl function_403320(const char *text, ...);
void __stdcall function_403280(void *entry);

// @asm 0x3feab0
dword s_miniport::function_3feab0()
{
	__asm rdtsc
}

__forceinline void read_field(s_miniport *miniport)
{
	dword field = ~(_inp(0x80c0) >> 5) & 1;
	miniport->field_1d0 = field;
	if ((miniport->display_mode & 0xc0000000) == 0x40000000)
		miniport->field_1d0 = field == 0;
}

byte __stdcall function_3feac0(void *interrupt, s_miniport *miniport)
{
	s_registers *registers = miniport->registers;
	if (miniport->interrupts_enabled == 0 || REGISTER(registers, 0x140) == 0)
		return 0;
	dword kind = miniport->display_mode & 0xc0000000;
	dword interlaced = kind == 0x80000000 && (miniport->field_1b4 & 0x200000) ? 1 : 0;
	if (miniport->deferred_call_pending == 0 && ((miniport->field_1b4 & 0x1000000) || interlaced) && (REGISTER(registers, 0x100) & 0x1000000))
	{
		read_field(miniport);
		dword index = miniport->flip_count & 1;
		miniport->deferred_call_pending = 1;
		if (miniport->flips[index].pending != 0 && miniport->flips[index].field_4 == miniport->retrace_count + 1)
			data_408650 = miniport->flips[index].field_8;
		miniport->function_3ff548(data_408650);
	}
	REGISTER(registers, 0x140) = 0;
	KeInsertQueueDpc((PKDPC)miniport->deferred_call, 0, 0);
	return 1;
}

void __stdcall function_3febe0(void *call, s_miniport *miniport, void *a, void *b)
{
	s_registers *registers = miniport->registers;
	dword again;
	do
	{
		dword status = REGISTER(registers, 0x100);
		again = 0;
		if (status & 0x1000)
			again = miniport->function_3feff0();
		if (status & ~0x1000)
		{
			if (status & 0x100000)
				again |= miniport->function_3feea0();
			if (status & 0x1000000)
			{
				if (miniport->field_820 == 0)
					again |= miniport->function_3fed90();
				else
				{
					do
					{
						REGISTER(registers, 0x600100) = 1;
						status = REGISTER(registers, 0x100);
					}
					while (status & 0x1000000);
				}
			}
			if (status & 0x100)
				again |= function_3ff0b0(miniport);
			if (status & 0x10000)
			{
				s_registers *registers = miniport->registers;
				if (REGISTER8(registers, 0x8100) & 1)
					REGISTER(registers, 0x8100) = 1;
			}
		}
	}
	while (again != 0);
	miniport->deferred_call_pending = again;
	REGISTER(registers, 0x140) = miniport->field_b4;
}

// shows the pictures whose time has come
dword s_miniport::function_3fecc0()
{
	s_miniport *miniport = this;
	dword count = 0;
	s_registers *registers = miniport->registers;
	while (miniport->flips[miniport->flip_count & 1].pending != 0)
	{
		dword index = miniport->flip_count & 1;
		if (miniport->retrace_count != miniport->flips[index].field_4)
			break;
		miniport->flips[index].pending = 0;
		data_408650 = miniport->flips[index].field_8;
		miniport->function_3ff548(data_408650);
		index = miniport->flip_count & 1;
		if (miniport->gamma_pending[index] == 1)
		{
			miniport->function_3ff5c6(miniport->gamma[index]);
			miniport->gamma_pending[index] = 0;
		}
		set_register(&REGISTER(registers, 0x40071c), REGISTER(registers, 0x40071c) | 2);
		miniport->flip_count++;
		count++;
	}
	return count;
}

struct s_retrace { dword count, flips, kind; };

dword s_miniport::function_3fed90()
{
	s_miniport *miniport = this;
	s_registers *registers = miniport->registers;
	dword now = miniport->function_3feab0();
	if (miniport->field_1d8 != 0)
		miniport->field_1d4 = now - miniport->field_1d8;
	miniport->field_1d8 = now;
	miniport->retrace_count++;
	byte saved = REGISTER8(registers, 0x6013d4);
	dword kind = 0;
	if (miniport->function_3fecc0() != 0)
		kind = 1;
	else if (miniport->retrace_count == miniport->field_1c4)
	{
		miniport->field_1c4++;
		kind = 2;
	}
	if (!(miniport->field_1b4 & 0x1000000))
		read_field(miniport);
	do
		REGISTER(registers, 0x600100) = 1;
	while (REGISTER(registers, 0x100) & 0x1000000);
	KeSetEvent((PKEVENT)miniport->event_194, 1, 0);
	if (miniport->retrace_callback != 0)
	{
		s_retrace data;
		data.count = miniport->retrace_count;
		data.flips = miniport->flip_count;
		data.kind = kind;
		miniport->retrace_callback(&data);
	}
	REGISTER8(registers, 0x6013d4) = saved;
	return 0;
}

dword s_miniport::function_3feea0()
{
	s_miniport *miniport = this;
	REGISTER(miniport->registers, 0x9100) = 1;
	if (miniport->next_alarm == -1 || miniport->alarms[miniport->next_alarm] == 0)
	{
		REGISTER(miniport->registers, 0x9140) = 0;
		miniport->timer_running = 0;
		return 0;
	}
	int round = 0;
	do
	{
		int index = miniport->next_alarm;
		miniport->next_alarm = (index + 1) % 2;
		miniport->alarms[index] = 0;
		if (index == miniport->user_alarm)
		{
			void (__cdecl *callback)(void *) = miniport->alarm_callback;
			miniport->user_alarm = -1;
			if (callback != 0)
			{
				miniport->alarm_callback = 0;
				callback(miniport->alarm_context);
			}
		}
		else if (miniport->field_820 > 0)
		{
			miniport->field_828 += miniport->field_820;
			miniport->function_3fe98d(miniport->field_828, 1);
			miniport->function_3fed90();
		}
		qword time = miniport->alarms[miniport->next_alarm];
		if (time == 0)
			break;
		s_registers *registers = miniport->registers;
		dword high = REGISTER(registers, 0x9410);
		dword low = REGISTER(registers, 0x9400);
		high = REGISTER(registers, 0x9410);
		if (((qword)high << 32 | low) < time)
			break;
		round++;
	}
	while (round < 2);
	return 0;
}

dword s_miniport::function_3feff0()
{
	s_miniport *miniport = this;
	s_registers *registers = miniport->registers;
	REGISTER(registers, 0x400720) = 0;
	dword status = REGISTER(registers, 0x400100);
	dword method = REGISTER(registers, 0x400704) & 0x1ffc;
	dword source = REGISTER(registers, 0x400108);
	if (status & 0x1000)
	{
		dword channel = method >> 20 & 0x1f;
		REGISTER(registers, 0x400100) = 0x1000;
		while (REGISTER(miniport->registers, 0x400700) != 0)
			;
		miniport->function_4022f7(channel);
		status = REGISTER(registers, 0x400100);
		if (status == 0)
			goto done;
	}
	REGISTER(registers, 0x400100) = status;
	if (source != 0 && !(status & 0x100001))
	{
		dword data = REGISTER(registers, 0x400708);
		if (!(source & 0x40))
		{
			if (method == 0x100)
				miniport->function_3ff240(data);
			else
				function_3ff500(0, source, method, data);
		}
	}
done:
	REGISTER(registers, 0x400720) = 1;
	return REGISTER(registers, 0x400100);
}

__forceinline void report_error(dword kind, dword channel, dword method, dword data)
{
	function_403320(data_404380);
	dword status = REGISTER(0xfd000000, 0x40014c);
	function_403320(data_4536c4);
	function_403320(data_404338, kind, channel, status & 0xff, method, data);
	__asm int 3
}

dword __stdcall function_3ff0b0(s_miniport *miniport)
{
	s_registers *registers = miniport->registers;
	dword status = REGISTER(registers, 0x2100);
	if (status & 0x100000)
		REGISTER(registers, 0x2100) = 0x100000;
	if (status & 0x1000000)
		REGISTER(registers, 0x2100) = 0x1000000;
	status = REGISTER(registers, 0x2100);
	if (status & 1)
	{
		dword busy = REGISTER(registers, 0x3250);
		REGISTER(registers, 0x2500) = 0;
		REGISTER(registers, 0x3250) = 0;
		REGISTER(registers, 0x2100) = 1;
		for (dword i = 0xffff; (busy & 0x1000) && i != 0; i--)
			busy = REGISTER(registers, 0x3250);
		REGISTER(registers, 0x3258) = 0;
		REGISTER(registers, 0x3250) = 1;
		REGISTER(registers, 0x2500) = 1;
	}
	if (status & 0x1000)
	{
		report_error(1, 0, 0, 0);
		REGISTER(registers, 0x2100) = 0x1000;
		REGISTER(registers, 0x3228) = 0;
		if (REGISTER(registers, 0x3240) != REGISTER(registers, 0x3244))
			REGISTER(registers, 0x3244) += 4;
	}
	if (REGISTER(registers, 0x3220) & 0x1000)
	{
		while (!(REGISTER(registers, 0x3214) & 0x10) && REGISTER(registers, 0x2100) == 0)
		{
			if (REGISTER(registers, 0x400100) != 0)
				miniport->function_3feff0();
			if (REGISTER(registers, 0x100) & 0x1000000)
				miniport->function_3fed90();
		}
		if (REGISTER8(registers, 0x3214) & 0x10)
		{
			while (REGISTER8(registers, 0x2500) & 0x10)
				;
			set_register(&REGISTER(registers, 0x3220), REGISTER(registers, 0x3220) & ~0x1000);
		}
	}
	if (REGISTER(registers, 0x2100) == 0)
	{
		REGISTER(registers, 0x3250) = 1;
		REGISTER(registers, 0x2500) = 1;
	}
	status = REGISTER(registers, 0x2100);
	return status | REGISTER(registers, 0x2080) & 1;
}

struct s_swap { dword count, picture, late, time, frame_time; };

// a command that the push buffer gives to the processor
void s_miniport::function_3ff240(dword data)
{
	s_miniport *miniport = this;
	s_registers *registers = miniport->registers;
	dword argument = data >> 5;
	switch (data & 0x1f)
	{
	case 1:
	{
		dword interval = argument & 7;
		dword address = argument & ~0xf;
		dword wait = argument & 8;
		dword picture = miniport->field_1c8 + interval;
		int distance = picture - miniport->retrace_count;
		dword late = 0;
		int time = 0;
		if (distance <= 0)
		{
			if (interval != 0)
				late = 1 - distance;
			picture = miniport->retrace_count;
			if (wait == 0)
				picture = miniport->retrace_count + 1;
			distance = picture - miniport->retrace_count;
		}
		miniport->field_1c4 = picture + interval;
		miniport->field_1c8 = picture;
		if (miniport->field_1d4 != 0)
		{
			dword now = miniport->function_3feab0();
			time = miniport->field_1d4 * distance + miniport->field_1d8 - now;
			if (time < 0)
				time = 0;
		}
		dword index = miniport->field_1cc & 1;
		miniport->flips[index].pending = 1;
		miniport->flips[index].field_4 = picture;
		miniport->flips[index].field_8 = address;
		miniport->field_1cc++;
		miniport->function_3fecc0();
		if (miniport->swap_callback != 0)
		{
			s_swap swap;
			swap.count = miniport->field_1cc;
			swap.picture = picture;
			swap.late = late;
			swap.time = time;
			swap.frame_time = miniport->field_1d4 * interval;
			miniport->swap_callback(&swap);
		}
		break;
	}
	case 5:
		KeSetEvent((PKEVENT)miniport->event_1a4, 1, 0);
		break;
	case 6:
	case 7:
		((void (__cdecl *)(dword))REGISTER(registers, 0x401a88))(REGISTER(registers, 0x40186c));
		break;
	case 8:
		REGISTER(registers, 0x400750) = 0xe00050;
		REGISTER(registers, 0x400754) = argument;
		REGISTER(registers, 0x400750) = 0xdf0008;
		REGISTER(registers, 0x400754) = argument;
		break;
	case 9:
		REGISTER(registers, REGISTER(registers, 0x401a88)) = REGISTER(registers, 0x40186c);
		break;
	case 11:
		break;
	case 12:
		data_405030--;
		function_403280((void *)(argument | 0x80000000));
		function_3fade0();
		break;
	case 13:
		data_405030--;
		function_403280((byte *)data_405244 + argument * 20);
		function_3fade0();
		break;
	case 14:
		function_403280((void *)(argument | 0x80000000));
		function_3fade0();
		break;
	default:
		report_error(3, 0, 0, data);
		break;
	}
}

void __stdcall function_3ff490(void **routine)
{
	s_miniport *miniport = (s_miniport *)((byte *)routine - 0x164);
	s_registers *registers = miniport->registers;
	if (data_40748c != 0)
	{
		if ((data_40748c & 0xff) != 3 && (data_40748c & 0xff) != 5)
			REGISTER(registers, 0x68084c) = 0x800080;
		else
			REGISTER(registers, 0x68084c) = 0;
	}
	REGISTER(registers, 0x140) = 0;
	miniport->function_3fe4cb();
}

void __stdcall function_3ff500(dword channel, dword source, dword method, dword data)
{
	report_error(channel, source, method, data);
}
