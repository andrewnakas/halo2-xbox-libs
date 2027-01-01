// The driver: the chip's interrupts, and the software commands from the push buffer. Begin with d3d_handle_deferred, which checks the
// interrupt status, and s_miniport::run_command. Pictures are shown in two steps. A software command puts the picture into `flips` with the
// number of its retrace, and show_due_pictures gives it to the display. The command calls that at once, in case the picture is due already, and
// each counted retrace calls it again. In modes with half pictures d3d_handle_interrupt can set the address even earlier.
// @flags /O2 /Ob1 /Gz
#include "d3d8_miniport.h"
#include <conio.h>
#include "layout_checks.h"
#pragma intrinsic(_inp)

extern const char g_text_chip_error[];
extern const char g_text_error_details[];
extern const char g_text_new_line[];

void __cdecl d3d_debug_print(const char *format, ...);    // patches.cpp

// the `type` of an error
#define k_error_of_engine 0
#define k_error_of_queue 1
#define k_error_of_command 3

void __stdcall d3d_run_patches(s_patch *patch);    // patches.cpp

// Reads the processor's clock counter; only the low half is used.
// @asm 0x3feab0
// @retail 0x3feab0
dword s_miniport::read_processor_clock()
{
	__asm rdtsc
}

// Asks the console which half picture is shown, and keeps the answer in `first_field`. The bit means the opposite at 50 hertz.
__forceinline void read_field(s_miniport *miniport)
{
	dword field = ~(_inp(k_field_port) >> 5) & 1;
	miniport->first_field = field;
	if ((miniport->display_mode & k_display_kind) == k_display_50_hertz)
		miniport->first_field = field == 0;
}

// Handles the chip's interrupt; the kernel calls this. The work is left to d3d_handle_deferred, and until that is done the chip does not interrupt
// again. Only one thing cannot wait: when the display shows half pictures (k_mode_fields, or high definition with k_mode_interlaced), a retrace
// needs the address of the next one at once. Returns 1, or 0 if the driver or the chip has its interrupts switched off: then the interrupt belongs
// to somebody else.
// @retail 0x3feac0
byte __stdcall d3d_handle_interrupt(void *interrupt, s_miniport *miniport)
{
	s_registers *registers = miniport->registers;
	if (miniport->interrupts_enabled == 0 || READ(registers, NV_PMC_INTR_EN_0) == 0)
		return 0;
	dword kind = miniport->display_mode & k_display_kind;
	dword interlaced = kind == k_display_high_definition && (miniport->mode_flags & k_mode_interlaced) ? 1 : 0;
	if (miniport->deferred_call_pending == 0 && ((miniport->mode_flags & k_mode_fields) || interlaced)
		&& (READ(registers, NV_PMC_INTR_0) & NV_PMC_INTR_0_PCRTC))
	{
		read_field(miniport);
		dword index = miniport->flip_count & 1;
		miniport->deferred_call_pending = 1;
		if (miniport->flips[index].pending != 0 && miniport->flips[index].retrace == miniport->retrace_count + 1)      // handle_retrace has not counted yet
			g_shown_picture = miniport->flips[index].address;
		miniport->show_picture(g_shown_picture);
	}
	WRITE(registers, NV_PMC_INTR_EN_0, 0);
	KeInsertQueueDpc((PKDPC)miniport->deferred_call, 0, 0);
	return 1;
}

// Does the work of an interrupt; the kernel calls this soon after it, at a level at which other interrupts are possible. Goes through the units of
// the chip that have interrupted, and once more as long as the graphics engine or the queue has something left; then lets the chip interrupt again.
// @retail 0x3febe0
void __stdcall d3d_handle_deferred(void *call, s_miniport *miniport, void *argument_1, void *argument_2)
{
	s_registers *registers = miniport->registers;
	dword again;
	do
	{
		dword status = REGISTER(registers, NV_PMC_INTR_0);
		again = 0;
		if (status & NV_PMC_INTR_0_PGRAPH)
			again = miniport->handle_graphics();
		if (status & ~NV_PMC_INTR_0_PGRAPH)
		{
			if (status & NV_PMC_INTR_0_PTIMER)
				again |= miniport->handle_timer();
			if (status & NV_PMC_INTR_0_PCRTC)
			{
				if (miniport->retrace_interval == 0)      // else the timer counts the retraces, and the real ones are only acknowledged
					again |= miniport->handle_retrace();
				else
				{
					do
					{
						WRITE(registers, NV_PCRTC_INTR_0, 1);
						status = REGISTER(registers, NV_PMC_INTR_0);
					}
					while (status & NV_PMC_INTR_0_PCRTC);
				}
			}
			if (status & NV_PMC_INTR_0_PFIFO)
				again |= d3d_handle_fifo(miniport);
			if (status & NV_PMC_INTR_0_PVIDEO)
			{
				s_registers *registers = miniport->registers;
				if (REGISTER8(registers, NV_PVIDEO_INTR) & 1)
					WRITE(registers, NV_PVIDEO_INTR, 1);
			}
		}
	}
	while (again != 0);
	miniport->deferred_call_pending = again;
	WRITE(registers, NV_PMC_INTR_EN_0, miniport->allowed_interrupts);
}

// Takes the pictures out of `flips` whose retrace is the current one and gives each to show_picture, with its gamma table if a new one is waiting.
// Ends at the first that has another retrace, even a past one. Returns how many pictures it took: 0, 1 or 2. While a new mode waits for its first
// picture (`mode_pending`), show_picture leaves the display as it is; the pictures count as shown all the same.
// @retail 0x3fecc0
dword s_miniport::show_due_pictures()
{
	dword count = 0;
	s_registers *registers = this->registers;
	for (;;)
	{
		dword index = flip_count & 1;
		if (flips[index].pending == 0 || retrace_count != flips[index].retrace)
			break;
		flips[index].pending = 0;
		g_shown_picture = flips[index].address;
		show_picture(g_shown_picture);
		dword next = flip_count & 1;
		if (gamma_pending[next] == 1)
		{
			load_gamma(gamma[next]);
			gamma_pending[next] = 0;
		}
		WRITE(registers, NV_PGRAPH_INCREMENT, READ(registers, NV_PGRAPH_INCREMENT) | NV_PGRAPH_INCREMENT_READ_3D);
		flip_count++;
		count++;
	}
	return count;
}

struct s_retrace { dword count, flips, kind; };      // for the title's callback: retraces and pictures until now, k_retrace_ number
CHECK_SIZE(s_retrace, 0xc);

#define k_retrace_nothing 0
#define k_retrace_shown 1       // a new picture counts as shown, see show_due_pictures
#define k_retrace_late 2        // one should be, but none was ready

// Counts a vertical retrace, shows what is due and calls the title's callback if set. Always returns 0.
// @retail 0x3fed90
dword s_miniport::handle_retrace()
{
	s_registers *registers = this->registers;
	// the time from one retrace to the next, in processor clocks
	dword now = read_processor_clock();
	if (retrace_clock != 0)
		retrace_length = now - retrace_clock;
	retrace_clock = now;
	retrace_count++;
	byte saved = READ8(registers, NV_PRMCIO_CRX);
	// the picture for this retrace
	dword kind = k_retrace_nothing;
	if (show_due_pictures() != 0)
		kind = k_retrace_shown;
	else if (retrace_count == next_flip_retrace)
	{
		next_flip_retrace++;
		kind = k_retrace_late;
	}
	if (!(mode_flags & k_mode_fields))      // in field mode only the interrupt handler samples the field
		read_field(this);
	// acknowledges it, then wakes who waits for it and tells the title
	do
		WRITE(registers, NV_PCRTC_INTR_0, 1);
	while (READ(registers, NV_PMC_INTR_0) & NV_PMC_INTR_0_PCRTC);
	KeSetEvent((PKEVENT)&retrace_event, 1, 0);
	if (retrace_callback != 0)
	{
		s_retrace data;
		data.count = retrace_count;
		data.flips = flip_count;
		data.kind = kind;
		retrace_callback(&data);
	}
	REGISTER8(registers, NV_PRMCIO_CRX) = saved;
	return 0;
}

// Handles an alarm of the timer. The title's alarm calls its callback if set. The driver counts a retrace for a positive interval. The first alarm
// counts as due without a look at the clock; the other one is handled too if the clock says that it is due by now. If none is set, switches the
// timer's interrupts off. Always returns 0. Nothing in this library sets the title's alarm or its callback, see set_alarm.
// @retail 0x3feea0
dword s_miniport::handle_timer()
{
	REGISTER(registers, NV_PTIMER_INTR_0) = 1;
	if (next_alarm != -1 && alarms[next_alarm] != 0)
	{
		int round = 0;      // the other alarm may be due by now too
		do
		{
			int index = next_alarm;
			next_alarm = (index + 1) % 2;
			alarms[index] = 0;
			if (index == user_alarm)
			{
				void (__cdecl *callback)(void *) = alarm_callback;
				user_alarm = -1;
				if (callback != 0)
				{
					alarm_callback = 0;
					callback(alarm_context);
				}
			}
			else if (retrace_interval > 0)
			{
				next_retrace_time += retrace_interval;
				set_alarm(next_retrace_time, 1);
				handle_retrace();
			}
			qword time = alarms[next_alarm];
			if (time == 0 || chip_time(registers) < time)
				break;
			round++;
		}
		while (round < 2);
	}
	else
	{
		REGISTER(registers, NV_PTIMER_INTR_EN_0) = 0;
		timer_running = 0;
	}
	return 0;
}

// Handles an interrupt of the graphics engine: a switch of channels, a software command from the push buffer, or an error. Methods that the chip does
// not know are passed over. Returns the interrupts that are left.
// @retail 0x3feff0
dword s_miniport::handle_graphics()
{
	s_registers *registers = this->registers;
	WRITE(registers, NV_PGRAPH_FIFO, 0);
	dword status = REGISTER(registers, NV_PGRAPH_INTR);
	dword method = REGISTER(registers, NV_PGRAPH_TRAPPED_ADDR);
	dword source = REGISTER(registers, NV_PGRAPH_NSOURCE);
	method &= NV_PGRAPH_TRAPPED_ADDR_MTHD;
	if (status & NV_PGRAPH_INTR_CONTEXT_SWITCH)
	{
		dword channel = method >> 20 & 0x1f;      // as in the original these bits are cut off above, so it is always channel 0; the driver opens no other
		WRITE(registers, NV_PGRAPH_INTR, NV_PGRAPH_INTR_CONTEXT_SWITCH);
		while (REGISTER(this->registers, NV_PGRAPH_STATUS) != 0)
			;
		switch_graphics_channel(channel);
		status = REGISTER(registers, NV_PGRAPH_INTR);
		if (status == 0)
			goto done;
	}
	WRITE(registers, NV_PGRAPH_INTR, status);
	if (source != 0 && (status & (NV_PGRAPH_INTR_ERROR | NV_PGRAPH_INTR_NOTIFY)))
	{
		dword data = REGISTER(registers, NV_PGRAPH_TRAPPED_DATA_LOW);
		if (!(source & NV_PGRAPH_NSOURCE_ILLEGAL_MTHD))
		{
			if (method == NV097_NO_OPERATION)
				run_command(data);
			else
				d3d_stop_on_error(k_error_of_engine, source, method, data);
		}
	}
done:
	WRITE(registers, NV_PGRAPH_FIFO, 1);
	return REGISTER(registers, NV_PGRAPH_INTR);
}

// Prints what the chip was doing and stops in the debugger.
__forceinline void report_error(dword type, dword source, dword method, dword data)
{
	d3d_debug_print(g_text_chip_error);
	dword status = REGISTER(k_chip_address, NV_PGRAPH_CTX_SWITCH1);
	d3d_debug_print(g_text_new_line);
	d3d_debug_print(g_text_error_details, type, source, status & 0xff, method, data);
	__asm int 3
}

// Handles an interrupt of the queue. After an error in the queue itself it starts the queue again. An error in the push buffer is printed and stops
// in the debugger; if the program goes on, the chip passes over the dword at which it stopped, unless that is the write position. Returns the
// interrupts that are left, with the lowest bit of the register for errors added: not 0 if there is more to do.
// @retail 0x3ff0b0
dword __stdcall d3d_handle_fifo(s_miniport *miniport)
{
	s_registers *registers = miniport->registers;
	dword status = READ(registers, NV_PFIFO_INTR_0);
	// two that are only acknowledged
	if (status & NV_PFIFO_INTR_0_SEMAPHORE)
		WRITE(registers, NV_PFIFO_INTR_0, NV_PFIFO_INTR_0_SEMAPHORE);
	if (status & NV_PFIFO_INTR_0_ACQUIRE_TIMEOUT)
		WRITE(registers, NV_PFIFO_INTR_0, NV_PFIFO_INTR_0_ACQUIRE_TIMEOUT);
	status = READ(registers, NV_PFIFO_INTR_0);
	if (status & NV_PFIFO_INTR_0_CACHE_ERROR)
	{
		// an error in the queue
		dword busy = READ(registers, NV_PFIFO_CACHE1_PULL0);
		WRITE(registers, NV_PFIFO_CACHES, 0);
		WRITE(registers, NV_PFIFO_CACHE1_PULL0, 0);
		WRITE(registers, NV_PFIFO_INTR_0, NV_PFIFO_INTR_0_CACHE_ERROR);
		dword looks_left = 0xffff;      // looks no more often than that whether the queue has finished looking up a handle
		do
		{
			if (!(busy & NV_PFIFO_CACHE1_PULL0_HASH_BUSY))
				break;
			busy = READ(registers, NV_PFIFO_CACHE1_PULL0);
		}
		while (--looks_left != 0);
		WRITE(registers, NV_PFIFO_CACHE1_HASH, 0);
		WRITE(registers, NV_PFIFO_CACHE1_PULL0, 1);
		WRITE(registers, NV_PFIFO_CACHES, 1);
	}
	if (status & NV_PFIFO_INTR_0_DMA_PUSHER)
	{
		// an error in the push buffer
		report_error(k_error_of_queue, 0, 0, 0);
		WRITE(registers, NV_PFIFO_INTR_0, NV_PFIFO_INTR_0_DMA_PUSHER);
		WRITE(registers, NV_PFIFO_CACHE1_DMA_STATE, 0);
		if (READ(registers, NV_PFIFO_CACHE1_DMA_PUT) != READ(registers, NV_PFIFO_CACHE1_DMA_GET))
			WRITE(registers, NV_PFIFO_CACHE1_DMA_GET, READ(registers, NV_PFIFO_CACHE1_DMA_GET) + 4);
	}
	if (READ(registers, NV_PFIFO_CACHE1_DMA_PUSH) & NV_PFIFO_CACHE1_DMA_PUSH_STATUS)
	{
		// the chip has stopped reading the push buffer: it goes on when the queue is empty; engine and retraces are looked after meanwhile
		while (!(READ(registers, NV_PFIFO_CACHE1_STATUS) & k_low_mark) && READ(registers, NV_PFIFO_INTR_0) == 0)
		{
			if (READ(registers, NV_PGRAPH_INTR) != 0)
				miniport->handle_graphics();
			if (READ(registers, NV_PMC_INTR_0) & NV_PMC_INTR_0_PCRTC)
				miniport->handle_retrace();
		}
		if (READ8(registers, NV_PFIFO_CACHE1_STATUS) & k_low_mark)
		{
			while (READ8(registers, NV_PFIFO_CACHES) & 0x10)      // until the chip clears this bit, whose meaning is not known
				;
			WRITE(registers, NV_PFIFO_CACHE1_DMA_PUSH, READ(registers, NV_PFIFO_CACHE1_DMA_PUSH) & ~NV_PFIFO_CACHE1_DMA_PUSH_STATUS);
		}
	}
	// nothing left: the queue runs
	if (READ(registers, NV_PFIFO_INTR_0) == 0)
	{
		WRITE(registers, NV_PFIFO_CACHE1_PULL0, 1);
		WRITE(registers, NV_PFIFO_CACHES, 1);
	}
	status = READ(registers, NV_PFIFO_INTR_0);
	return status | READ(registers, NV_PFIFO_CACHE_ERROR) & 1;
}

struct s_swap                 // for the title's callback
{
	dword count;              // pictures ordered until now
	dword retrace;            // the one at which this picture is to be shown
	dword late;               // 0 = the retrace that the interval asks for is still to come, 1 = it is the current one, and so on; 0 without an interval
	dword time;               // processor clocks until then
	dword frame_time;         // processor clocks of an interval
};
CHECK_SIZE(s_swap, 0x14);

// Runs a software command from the push buffer, for which the chip has stopped. `data` has a k_command_ number in the low five bits and an argument
// above. Commands with two arguments find them in two registers of the engine, those for the values with which depth and color are cleared: methods
// in front of the command have set these. An unknown command is printed and stops in the debugger.
// @retail 0x3ff240
void s_miniport::run_command(dword data)
{
	s_registers *registers = this->registers;
	dword argument = data >> k_command_bits;
	switch (data & k_command_mask)
	{
	case k_command_show_picture:
	{
		dword interval = argument & k_show_interval;
		dword at_once = argument & k_show_at_once;
		dword address = argument & k_show_address;
		// the retrace for this picture: `interval` after that of the last one; if that has come already, the next one, or with `at_once` the current one
		dword retrace = last_flip_retrace + interval;
		dword late = 0;
		int time = 0;
		int distance = retrace - retrace_count;
		if (distance <= 0)
		{
			if (interval != 0)
				late = 1 - distance;
			retrace = retrace_count;
			if (at_once == 0)
				retrace = retrace_count + 1;
			distance = retrace - retrace_count;
		}
		next_flip_retrace = retrace + interval;
		last_flip_retrace = retrace;
		if (retrace_length != 0)      // how long it is until then
		{
			dword now = read_processor_clock();
			time = retrace_length * distance + retrace_clock - now;
			if (time < 0)
				time = 0;
		}
		// notes the picture, and shows it if it is due already
		dword index = flips_ordered & 1;
		flips[index].pending = 1;
		flips[index].retrace = retrace;
		flips[index].address = address;
		flips_ordered++;
		show_due_pictures();
		// Report the scheduled retrace even when the picture is still waiting.
		if (swap_callback != 0)
		{
			s_swap swap;
			swap.count = flips_ordered;
			swap.retrace = retrace;
			swap.late = late;
			swap.time = time;
			swap.frame_time = retrace_length * interval;
			swap_callback(&swap);
		}
		break;
	}
	// Device patches use an index. The other patch commands supply the address.
	case k_command_patch_of_device:
		g_device.patches_waiting--;
		d3d_run_patches(&g_device.patches[argument]);
		d3d_flush_write_buffer();
		break;
	case k_command_patch_counted:
		g_device.patches_waiting--;      // falls through to the next case
	case k_command_patch:
		d3d_run_patches(FROM_SHORT_ADDRESS(s_patch, argument | k_cached_address));
		d3d_flush_write_buffer();
		break;
	case k_command_signal_fence:
		KeSetEvent((PKEVENT)&fence_event, 1, 0);
		break;
	case k_command_callback:
	case k_command_callback_idle:
	{
		// The depth register holds the function to call and the color register holds its argument.
		title_callback callback = (title_callback)FROM_SHORT_ADDRESS(void, REGISTER(registers, NV_PGRAPH_ZSTENCILCLEARVALUE));
		callback(REGISTER(registers, NV_PGRAPH_COLORCLEARVALUE));
		break;
	}
	case k_command_noise:
		WRITE(registers, NV_PGRAPH_RDI_INDEX, k_rdi_noise);
		WRITE(registers, NV_PGRAPH_RDI_DATA, argument);
		WRITE(registers, NV_PGRAPH_RDI_INDEX, k_rdi_noise_2);
		WRITE(registers, NV_PGRAPH_RDI_DATA, argument);
		break;
	case k_command_write_register:
	{
		dword offset = REGISTER(registers, NV_PGRAPH_ZSTENCILCLEARVALUE);
		WRITE(registers, offset, REGISTER(registers, NV_PGRAPH_COLORCLEARVALUE));
		break;
	}
	case k_command_nothing:
		break;
	default:
		report_error(k_error_of_command, 0, 0, data);
		break;
	}
}

// Stops the driver; the kernel calls this when the console is about to restart. `routine` points to `shutdown_routine` of the driver.
// @retail 0x3ff490
void __stdcall d3d_shut_down(void **routine)
{
	s_miniport *miniport = (s_miniport *)((byte *)routine - offsetof(s_miniport, shutdown_routine));
	s_registers *registers = miniport->registers;
	if (g_video_settings != 0)
	{
		if ((g_video_settings & k_mode_cable) != AV_PACK_SCART && (g_video_settings & k_mode_cable) != AV_PACK_VGA)
			WRITE(registers, 0x68084c, 0x800080);
		else
			WRITE(registers, 0x68084c, 0);
	}
	WRITE(registers, NV_PMC_INTR_EN_0, 0);
	miniport->stop();
}

// Prints an error that the graphics engine has reported, and stops in the debugger.
// @retail 0x3ff500
void __stdcall d3d_stop_on_error(dword type, dword source, dword method, dword data)
{
	report_error(type, source, method, data);
}
