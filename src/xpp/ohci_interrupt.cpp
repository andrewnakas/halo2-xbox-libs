// Host controller: the interrupt, descriptors that are done, and what had to wait for the end of a frame. Begin with
// ohci_interrupt: it keeps count of the frames and has the kernel call ohci_interrupt_dpc soon after, which does the rest with
// the help of the others. That one also calls ohci_follow_sound_clock, which has nothing to do with interrupts: it keeps the
// frames in step with the sound chip.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"


#define SOUND_CLOCK (*(volatile dword *)0xfe80200c)     // a counter of the sound chip: samples, 48000 a second
#define k_samples_per_frame 48
#define k_clock_frames_least 20           // the clocks are compared again after so many frames, not earlier
#define k_clock_frames_steady 25000       // if the drift has not changed for so many frames, the length of a frame is changed again
#define k_clock_change_most 3             // frames. More than this at once is not drift: a clock was set back, so all begins anew
#define k_frame_interval_least 11985      // the length of a frame is only moved between these two, in bit times
#define k_frame_interval_most 12001

extern dword g_interrupt_count;           // nothing here reads it

// Returns how many bytes of a descriptor were moved. `buffer` is 0 when all were; otherwise it is the address of the next byte.
// The rest may cross a page, and then the two addresses have nothing in common but their offsets.
__forceinline long transferred(s_transfer_descriptor *descriptor)
{
	if (descriptor->buffer != 0)
	{
		long from = descriptor->buffer & k_page_offset;
		long to = descriptor->end & k_page_offset;
		long count;
		if (to >= from)
			count = descriptor->length - to + from;
		else
			count = descriptor->length - to + from - PAGE_SIZE;
		return count - 1;
	}
	return descriptor->length;
}

// Takes back one ohci_pause_endpoint. After the last one the controller may use the endpoint again.
__forceinline void resume_endpoint(s_endpoint *endpoint)
{
	endpoint->pauses--;
	if (endpoint->pauses == 0)
	{
		endpoint->flags &= ~k_endpoint_paused;
		endpoint->control.skip = 0;
	}
}

// Interrupt routine: keeps the count of frames and leaves the rest to ohci_interrupt_dpc. Until that is through, all interrupts
// of the controller are off; if there is nothing for it to do they are switched on again here. An overrun, more work than a
// frame holds, is only acknowledged. Returns 1 if the interrupt came from the controller, else 0, so that the kernel can ask
// others.
// @retail 0x40f07c
extern "C" BOOLEAN __stdcall ohci_interrupt(KINTERRUPT *, void *context)
{
	s_host *host = (s_host *)context;
	volatile s_registers *registers = host->registers;
	g_interrupt_count++;
	dword enabled = registers->interrupt_enable;
	dword interrupts = registers->interrupt_status & enabled;
	if (interrupts != 0 && enabled & k_interrupt_all)
	{
		registers->interrupt_disable = k_interrupt_all;
		if (interrupts & k_interrupt_overrun)
		{
			registers->interrupt_status = k_interrupt_overrun;
			interrupts &= ~k_interrupt_overrun;
		}
		if (interrupts & k_interrupt_frame_number)
		{
			// Bit 15 of the count has changed: 0x8000 more. If it looks as before, it has changed twice.
			host->frame_high += 0x10000 - ((host->shared->frame ^ host->frame_high) & 0x8000);
			registers->interrupt_status = k_interrupt_frame_number;
			interrupts &= ~k_interrupt_frame_number;
		}
		if (interrupts != 0)
		{
			host->interrupts = interrupts;
			KeInsertQueueDpc(&host->interrupt_dpc, 0, 0);
		}
		else
			host->registers->interrupt_enable = k_interrupt_all;
		return 1;
	}
	return 0;
}

// Keeps the length of a frame in step with the clock of the sound chip, so that a headset gives and takes as many samples as
// the sound chip plays. The first call notes how far apart the two clocks are. Later ones compare that with now, at most every
// k_clock_frames_least frames; if the clocks drift apart, the frames become one bit time longer or shorter.
// @retail 0x40f136
void __fastcall ohci_follow_sound_clock(s_host *host)
{
	// the two clocks, read at the same moment
	dword high = host->frame_high;
	dword frame;
	dword clock;
	__asm cli
	frame = host->shared->frame;
	clock = SOUND_CLOCK;
	__asm sti
	frame = whole_frame(frame, high);
	dword elapsed = frame - host->clock_frame;
	if (elapsed < k_clock_frames_least)
		return;
	long before = host->clock_offset;
	long offset = frame * k_samples_per_frame - clock;     // how far the sound clock is behind, in samples
	if (before == 0)
	{
		// the first time: only takes the measure
		host->clock_drift = 0;
		host->clock_offset = offset;
		host->clock_frame = frame;
		return;
	}
	// How much more it is behind than at first, in whole frames. As in the original a number below 0 is rounded towards 0 twice: the sound
	// clock counts as one frame ahead only when it is 95 samples ahead, not 48.
	long drift = offset - before;
	if (drift < 0)
		drift += k_samples_per_frame - 1;
	drift /= k_samples_per_frame;
	long old_drift = host->clock_drift;
	long change = drift - old_drift;
	// the length of a frame changes if the drift has grown, or if it has stayed for a long time
	long adjust = 0;
	if (change == 0)
	{
		if (drift != 0 && elapsed > k_clock_frames_steady)
		{
			host->clock_frame = frame;
			adjust = 1;
		}
	}
	else
	{
		host->clock_drift = drift;
		host->clock_frame = frame;
		if (change > k_clock_change_most || change < -k_clock_change_most)
		{
			host->clock_drift = 0;
			host->clock_offset = offset;
			host->clock_frame = frame;
		}
		else if (drift != 0 && (change > 0 && old_drift >= 0 || change < 0 && old_drift <= 0))
			adjust = 1;
	}
	if (adjust)
	{
		// one bit time longer if the sound clock is behind, else shorter
		volatile s_registers *registers = host->registers;
		u_frame_interval interval;
		interval.value = registers->frame_interval;
		if (drift > 0)
		{
			if (interval.interval < k_frame_interval_most)
				interval.interval++;
		}
		else
		{
			if (interval.interval > k_frame_interval_least)
				interval.interval--;
		}
		interval.toggle ^= 1;
		registers->frame_interval = interval.value;
	}
}

// Finishes a request whose last descriptor is done, with the status that it has, and unlocks its buffer. If it was to be
// cancelled but has ended by itself before, it is taken out of the list for that, and the pause of its endpoint is over.
// @retail 0x40f249
void __fastcall ohci_request_done(s_host *host, s_endpoint *endpoint, s_request *request)
{
	endpoint->running--;
	if (request->buffer != 0)
		MmLockUnlockBufferPages(request->buffer, request->locked_bytes, 1);
	if (request->flags & k_request_is_cancelled)
	{
		s_request *before = 0;
		s_request *entry = host->cancelled;
		while (entry != 0)
		{
			if (request == entry)
				break;
			before = entry;
			entry = entry->queued;
		}
		if (entry != 0)
		{
			if (before == 0)
				host->cancelled = entry->queued;
			else
				before->queued = entry->queued;
			entry->queued = 0;
			resume_endpoint(endpoint);
		}
	}
	request->flags |= k_request_is_finished;
	usb_finish_request(request);
}

// Ends the reservation of a descriptor that is free again, and starts requests that wait for one.
// @retail 0x40f2c5
void __fastcall ohci_descriptor_freed(s_host *host, s_endpoint *endpoint)
{
	switch (endpoint->type)
	{
	case k_endpoint_interrupt:
		endpoint->used--;
		ohci_start_interrupt_requests(host, endpoint);
		break;
	case k_endpoint_bulk:
		g_host_memory.bulk_left++;
		ohci_start_bulk_requests(host);
		break;
	case k_endpoint_control:
		g_host_memory.control_left++;
		ohci_start_control_requests(host);
		break;
	}
}

// Takes back a descriptor that has ended with an error or a short packet, and with it the others of its request, which are
// unused. The controller has halted the endpoint.
//   a short packet that the request allows   is a success. A control request goes on with its status packet; any other one ends here
//   anything else                            ends the request, with the condition in its status
// Then the halt is cleared on our side, but not after an error of a bulk or interrupt endpoint: the device has halted that,
// too, so its driver has to clear both.
// @retail 0x40f2f7
void __fastcall ohci_descriptor_failed(s_host *host, s_transfer_descriptor *descriptor)
{
	s_request *request = descriptor->request;
	s_endpoint *endpoint = descriptor->endpoint;
	byte failed = 1;
	if (descriptor->control.condition == k_condition_data_underrun && request->short_ok)
	{
		request->length += transferred(descriptor);
		request->status = 0;
		failed = 0;
	}
	else
	{
		if (descriptor->control.condition == k_condition_cancelled)
			request->status = k_usb_cancelled;    // the next line gives the same
		request->status = descriptor->control.condition | k_usb_condition;
	}
	// Frees this descriptor and those behind it: up to the last one of the request, or to the status packet if that is still to come.
	dword next = LINK_ADDRESS(endpoint->head);
	byte last;
	do
	{
		last = descriptor->flags & k_last_of_request;
		ohci_free_descriptor(descriptor);
		ohci_descriptor_freed(host, endpoint);
		descriptor = VIRTUAL(s_transfer_descriptor, next);
		next = descriptor->next;
	}
	while (!(descriptor->kind == k_kind_status && !failed) && !last);
	endpoint->head = LINK_ADDRESS(descriptor->address) | endpoint->head & k_link_flags;
	if (last)
		ohci_request_done(host, endpoint, request);
	if (endpoint->type == k_endpoint_control || !failed)
		endpoint->head &= ~k_head_halted;
}

// Takes back a descriptor that the controller is done with and adds its bytes to `length` of the request; the last one of a
// request finishes it with status 0. If it did not go well, ohci_descriptor_failed goes on. Cancelled descriptors come here,
// too, with k_condition_cancelled.
// @retail 0x40f3eb
void __fastcall ohci_descriptor_done(s_host *host, s_transfer_descriptor *descriptor)
{
	s_endpoint *endpoint = descriptor->endpoint;
	s_request *request = descriptor->request;
	if (descriptor->kind == k_kind_setup)
	{
		// the descriptor that holds the 8 bytes; `end` is the address of the last one
		ohci_free_descriptor(VIRTUAL(s_transfer_descriptor, descriptor->end - (sizeof(s_setup) - 1)));
		g_host_memory.control_left++;
	}
	if (descriptor->control.condition != k_condition_good)
	{
		ohci_descriptor_failed(host, descriptor);
		return;
	}
	request->length += transferred(descriptor);
	byte last = descriptor->flags & k_last_of_request;
	ohci_free_descriptor(descriptor);
	ohci_descriptor_freed(host, endpoint);
	if (last)
	{
		request->status = 0;
		ohci_request_done(host, endpoint, request);
	}
}

// Cancels the requests of the list `cancelled`: takes their descriptors out of the endpoints and finishes them with
// k_usb_cancelled. An endpoint that the controller may still be using has to wait. Returns 1 if some wait for a later frame,
// else 0.
// @retail 0x40f497
byte __fastcall ohci_finish_cancelled(s_host *host, dword frame)
{
	s_request *left = 0;
	while (host->cancelled != 0)
	{
		s_request *request = host->cancelled;
		host->cancelled = request->queued;
		s_endpoint *endpoint = (s_endpoint *)request->endpoint;
		if (frame < endpoint->frame)
		{
			request->queued = left;
			left = request;
		}
		else if (endpoint->flags & k_endpoint_frame_more)
		{
			endpoint->frame = frame + 1;
			endpoint->flags &= ~k_endpoint_frame_more;
			request->queued = left;
			left = request;
		}
		else
		{
			// Finds the first descriptor of the request. For ohci_descriptor_done the list of the endpoint then begins behind it, as if the
			// controller were done with it; the descriptors in front of it are put back afterwards.
			dword before = 0;
			dword head = endpoint->head;
			dword address = LINK_ADDRESS(head);
			dword first = address;
			s_transfer_descriptor *descriptor = VIRTUAL(s_transfer_descriptor, address);
			while (request != descriptor->request)
			{
				if (address == endpoint->tail)
					break;
				before = address;
				address = descriptor->next;
				descriptor = VIRTUAL(s_transfer_descriptor, address);
			}
			endpoint->head = LINK_ADDRESS(descriptor->next) | head & k_link_flags;
			descriptor->control.condition = k_condition_cancelled;
			ohci_descriptor_done(host, descriptor);
			if (before != 0)
			{
				VIRTUAL(s_transfer_descriptor, before)->next = LINK_ADDRESS(endpoint->head);
				endpoint->head = LINK_ADDRESS(first) | endpoint->head & k_link_flags;
			}
			resume_endpoint(endpoint);
		}
	}
	host->cancelled = left;
	return left != 0 ? 1 : 0;
}

// Cancels all requests of an endpoint that the controller has, and frees the unused descriptor at the end of its list. The
// requests are finished with k_usb_cancelled before this returns. The endpoint must be paused.
// @retail 0x40f599
void __fastcall ohci_cancel_running(s_host *host, s_endpoint *endpoint)
{
	byte done = 0;
	while (!done)
	{
		dword address = LINK_ADDRESS(endpoint->head);
		if (address == 0)
			break;
		s_transfer_descriptor *descriptor = VIRTUAL(s_transfer_descriptor, address);
		if (address != endpoint->tail)
		{
			descriptor->control.condition = k_condition_cancelled;
			endpoint->head = LINK_ADDRESS(descriptor->next) | endpoint->head & k_link_flags;
			ohci_descriptor_done(host, descriptor);
		}
		else
		{
			endpoint->tail = 0;
			endpoint->head &= k_link_flags;
			ohci_free_descriptor(descriptor);
			done = 1;
		}
	}
}

// Finishes the requests of the list `flushed`, after all that the controller has of their endpoints is cancelled. An endpoint
// that the controller may still be using has to wait. Returns 1 if some wait for a later frame, else 0.
// @retail 0x40f5ef
byte __fastcall ohci_finish_flushed(s_host *host, dword frame)
{
	s_request *left = 0;
	while (host->flushed != 0)
	{
		s_request *request = host->flushed;
		// A mistake: the list is linked by `close.link`, but the original goes on with `queued`, which such a request does not use. So after
		// the first one it follows whatever happens to stand there. Nothing in this library flushes an endpoint.
		host->flushed = request->queued;
		s_endpoint *endpoint = (s_endpoint *)request->endpoint;
		if (frame < endpoint->frame)
		{
			request->close.link = left;
			left = request;
		}
		else if (endpoint->flags & k_endpoint_frame_more)
		{
			endpoint->frame = frame + 1;
			endpoint->flags &= ~k_endpoint_frame_more;
			request->close.link = left;
			left = request;
		}
		else
		{
			ohci_cancel_running(host, endpoint);
			resume_endpoint(endpoint);
			request->status = 0;
			usb_finish_request(request);
		}
	}
	host->flushed = left;
	return left != 0 ? 1 : 0;
}

// Finishes the requests of the list `closed`: cancels what the controller has of the endpoint, notes for its next opening
// whether it goes on with DATA0 or DATA1, and frees it. An endpoint that the controller may still be using has to wait. Returns
// 1 if some wait for a later frame, else 0.
// @retail 0x40f676
byte __fastcall ohci_finish_closed(s_host *host, dword frame)
{
	s_request *left = 0;
	while (host->closed != 0)
	{
		s_request *request = host->closed;
		host->closed = request->close.link;
		s_endpoint *endpoint = (s_endpoint *)request->endpoint;
		if (frame < endpoint->frame)
		{
			request->close.link = left;
			left = request;
		}
		else if (endpoint->flags & k_endpoint_frame_more)
		{
			endpoint->flags &= ~k_endpoint_frame_more;
			request->close.link = left;
			left = request;
		}
		else if (request->function == k_usb_close_isochronous)
			ohci_free_isochronous(host, request);
		else
		{
			ohci_cancel_running(host, endpoint);
			dword *toggle = request->close.toggle;
			if (toggle != 0)
			{
				dword mask = 1 << endpoint->control.endpoint_number;
				if (endpoint->control.direction == k_direction_in)
					mask <<= k_in_toggle_shift;
				if (endpoint->head & k_head_data1)
					*toggle |= mask;
				else
					*toggle &= ~mask;
			}
			endpoint->next = g_host_memory.endpoints;
			g_host_memory.endpoints = endpoint;
			request->status = 0;
			usb_finish_request(request);
		}
	}
	host->closed = left;
	return left != 0 ? 1 : 0;
}

// Does the work that an interrupt has brought: descriptors that are done, requests that waited for the end of a frame, changes
// at the ports. At the end it switches the interrupts of the controller on again, which ohci_interrupt has switched off.
// @retail 0x40f750
extern "C" void __stdcall ohci_interrupt_dpc(KDPC *, void *context, void *, void *)
{
	s_host *host = (s_host *)context;
	volatile s_registers *registers = host->registers;
	byte again = 0;
	dword interrupts = host->interrupts;
	host->interrupts = 0;
	ohci_follow_sound_clock(host);
	if (interrupts & k_interrupt_done)
	{
		// The controller puts each descriptor that is done in front of the others. Turns the list round, then takes them in their order.
		s_transfer_descriptor *list = 0;
		dword *done_head = &host->shared->done_head;
		dword address = LINK_ADDRESS(*done_head);
		*done_head = 0;
		while (address != 0)
		{
			s_transfer_descriptor *descriptor = VIRTUAL(s_transfer_descriptor, address);
			address = descriptor->next;
			descriptor->next = (dword)list;
			list = descriptor;
		}
		while (list != 0)
		{
			s_transfer_descriptor *descriptor = list;
			list = (s_transfer_descriptor *)list->next;
			if (descriptor->control.isochronous)
				ohci_isochronous_done(host, (s_isochronous_descriptor *)descriptor);
			else
				ohci_descriptor_done(host, descriptor);
		}
		interrupts &= ~k_interrupt_done;
		registers->interrupt_status = k_interrupt_done;
		host->registers->command_status = k_command_control_filled | k_command_bulk_filled;
	}
	if (interrupts & k_interrupt_frame)
	{
		interrupts &= ~k_interrupt_frame;
		registers->interrupt_status = k_interrupt_frame;
		registers->interrupt_disable = k_interrupt_frame;
	}
	// What waited for the end of a frame. If something has to wait longer, the start of the next one interrupts again.
	dword frame = ohci_current_frame(host);
	if (ohci_finish_cancelled(host, frame))
		again = 1;
	if (ohci_finish_flushed(host, frame))
		again = 1;
	if (ohci_finish_closed(host, frame))
		again = 1;
	if (again)
	{
		host->registers->interrupt_status = k_interrupt_frame;
		host->registers->interrupt_enable = k_interrupt_frame;
	}
	if (interrupts & k_interrupt_root_hub)
	{
		ohci_root_hub_changed(host);
		interrupts &= ~k_interrupt_root_hub;
		registers->interrupt_status = k_interrupt_root_hub;
	}
	// anything else, k_interrupt_broken, is only acknowledged
	if (interrupts != 0)
		registers->interrupt_status = interrupts;
	registers->interrupt_enable = k_interrupt_all;
}
