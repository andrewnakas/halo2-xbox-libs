// Host controller: the interrupt, finished transfers, and what had to wait for the end of a frame. Begin with ohci_interrupt: it only
// keeps count of the frames and has the kernel call ohci_interrupt_dpc soon after, which does the work with the help of all the others.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

#define VIRTUAL(type, address) ((type *)(g_host_memory.to_physical + (address)))
#define ADDRESS(x) ((x) & ~LINK_FLAGS)

#define SOUND_CLOCK (*(volatile dword *)0xfe80200c)     // a counter of the sound chip, 48000 a second
#define SOUND_TICKS_PER_FRAME 48
#define CLOCK_FRAMES_LEAST 20           // the clocks are compared again after so many frames, not earlier
#define CLOCK_FRAMES_STEADY 25000       // if the drift has not changed for so many frames, the length of the frame is changed again
#define CLOCK_CHANGE_MOST 3             // more than this is not drift: something was set back, so it begins anew
#define FRAME_INTERVAL_LEAST 11985      // the length of a frame is only moved between these two, in bit times
#define FRAME_INTERVAL_MOST 12001

extern dword g_interrupt_count;         // number of interrupts

// How many bytes of a descriptor were transferred. `buffer` is 0 when all are; otherwise the controller has left it at the next one. The
// rest may cross a page, and then the two addresses say nothing about each other but for their offsets.
__forceinline long transferred(s_transfer_descriptor *descriptor)
{
	if (descriptor->buffer != 0)
	{
		long from = descriptor->buffer & PAGE_OFFSET;
		long to = descriptor->end & PAGE_OFFSET;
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
		endpoint->flags &= ~ENDPOINT_PAUSED;
		endpoint->control.skip = 0;
	}
}

// Interrupt routine: keeps the count of frames and leaves the rest to ohci_interrupt_dpc, with all interrupts of the controller off until
// that is through. If there is nothing left to do they are switched on again here. Returns 1 if the interrupt came from the controller,
// 0 if it did not, so that the kernel can ask others.
// @retail 0x40f07c
extern "C" BOOLEAN __stdcall ohci_interrupt(KINTERRUPT *, void *context)
{
	s_host *host = (s_host *)context;
	volatile s_registers *registers = host->registers;
	g_interrupt_count++;
	dword enabled = registers->interrupt_enable;
	dword interrupts = registers->interrupt_status & enabled;
	if (interrupts != 0 && enabled & INTERRUPT_ALL)
	{
		registers->interrupt_disable = INTERRUPT_ALL;
		if (interrupts & INTERRUPT_OVERRUN)
		{
			registers->interrupt_status = INTERRUPT_OVERRUN;
			interrupts &= ~INTERRUPT_OVERRUN;
		}
		if (interrupts & INTERRUPT_FRAME_NUMBER)
		{
			// bit 15 has changed: 0x8000 more. If it looks as before, it has changed twice.
			host->frame_high += 0x10000 - ((host->shared->frame ^ host->frame_high) & 0x8000);
			registers->interrupt_status = INTERRUPT_FRAME_NUMBER;
			interrupts &= ~INTERRUPT_FRAME_NUMBER;
		}
		if (interrupts != 0)
		{
			host->interrupts = interrupts;
			KeInsertQueueDpc(&host->interrupt_dpc, 0, 0);
		}
		else
			host->registers->interrupt_enable = INTERRUPT_ALL;
		return 1;
	}
	return 0;
}

// Keeps the length of a frame in step with the clock of the sound chip, so that a headset gives and takes as many samples as the sound
// chip plays. Compares how far both have come since the last look, and makes the frame one bit time longer or shorter if they drift apart.
// @retail 0x40f136
void __fastcall ohci_follow_sound_clock(s_host *host)
{
	dword high = host->frame_high;
	dword frame;
	dword clock;
	__asm cli
	frame = host->shared->frame;
	clock = SOUND_CLOCK;
	__asm sti
	frame = whole_frame(frame, high);
	dword elapsed = frame - host->clock_frame;
	if (elapsed < CLOCK_FRAMES_LEAST)
		return;
	long before = host->clock_offset;
	long offset = frame * SOUND_TICKS_PER_FRAME - clock;
	if (before == 0)
	{
		// the first time: only takes the measure
		host->clock_drift = 0;
		host->clock_offset = offset;
		host->clock_frame = frame;
		return;
	}
	long drift = offset - before;
	if (drift < 0)
		drift += SOUND_TICKS_PER_FRAME - 1;
	drift /= SOUND_TICKS_PER_FRAME;
	long old_drift = host->clock_drift;
	long change = drift - old_drift;
	long adjust = 0;
	if (change == 0)
	{
		if (drift != 0 && elapsed > CLOCK_FRAMES_STEADY)
		{
			host->clock_frame = frame;
			adjust = 1;
		}
	}
	else
	{
		host->clock_drift = drift;
		host->clock_frame = frame;
		if (change > CLOCK_CHANGE_MOST || change < -CLOCK_CHANGE_MOST)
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
		volatile s_registers *registers = host->registers;
		s_frame_interval interval;
		interval.value = registers->frame_interval;
		if (drift > 0)
		{
			if (interval.interval < FRAME_INTERVAL_MOST)
				interval.interval++;
		}
		else
		{
			if (interval.interval > FRAME_INTERVAL_LEAST)
				interval.interval--;
		}
		interval.toggle ^= 1;
		registers->frame_interval = interval.value;
	}
}

// The last descriptor of a request is through: unlocks the buffer and finishes the request with the status that it has. If the request
// was to be cancelled but has ended by itself before, it is taken out of the list for that, and the endpoint need not wait for it.
// @retail 0x40f249
void __fastcall ohci_request_done(s_host *host, s_endpoint *endpoint, s_request *request)
{
	endpoint->running--;
	if (request->buffer != 0)
		MmLockUnlockBufferPages(request->buffer, request->locked_bytes, 1);
	if (request->flags & REQUEST_IS_CANCELLED)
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
	request->flags |= REQUEST_IS_FINISHED;
	usb_finish_request(request);
}

// A descriptor is free again: counts it for its kind and starts requests that had to wait for one.
// @retail 0x40f2c5
void __fastcall ohci_descriptor_done(s_host *host, s_endpoint *endpoint)
{
	switch (endpoint->type)
	{
	case ENDPOINT_INTERRUPT:
		endpoint->used--;
		ohci_start_interrupt_requests(host, endpoint);
		break;
	case ENDPOINT_BULK:
		g_host_memory.bulk_left++;
		ohci_start_bulk_requests(host);
		break;
	case ENDPOINT_CONTROL:
		g_host_memory.control_left++;
		ohci_start_control_requests(host);
		break;
	}
}

// A descriptor ended with an error or a short packet: gives back the others of its request, which the controller has not used, and
// finishes the request, after an error with USB_CONDITION and the condition. A short packet is no error if the request allows it: then a
// control request still has its status packet to come, and finishes with that. The controller has halted the endpoint; that is cleared
// here, but not after an error of a bulk or interrupt endpoint: its driver has to do that, with a request to the device as well.
// @retail 0x40f2f7
void __fastcall ohci_transfer_failed(s_host *host, s_transfer_descriptor *descriptor)
{
	s_request *request = descriptor->request;
	s_endpoint *endpoint = descriptor->endpoint;
	byte failed = 1;
	if (descriptor->control.condition == CONDITION_DATA_UNDERRUN && request->short_ok)
	{
		request->length += transferred(descriptor);
		request->status = 0;
		failed = 0;
	}
	else
	{
		if (descriptor->control.condition == CONDITION_CANCELLED)
			request->status = USB_CANCELLED;      // the same as what the next line gives
		request->status = descriptor->control.condition | USB_CONDITION;
	}
	dword next = ADDRESS(endpoint->head);
	byte last;
	do
	{
		last = descriptor->flags & LAST_OF_REQUEST;
		ohci_free_descriptor(descriptor);
		ohci_descriptor_done(host, endpoint);
		descriptor = VIRTUAL(s_transfer_descriptor, next);
		next = descriptor->next;
	}
	while (!(descriptor->kind == KIND_STATUS && !failed) && !last);
	endpoint->head = ADDRESS(descriptor->address) | endpoint->head & LINK_FLAGS;
	if (last)
		ohci_request_done(host, endpoint, request);
	if (endpoint->type == ENDPOINT_CONTROL || !failed)
		endpoint->head &= ~HEAD_HALTED;
}

// The controller is through with a descriptor: counts its bytes and gives it back; the last one of a request finishes it with status 0.
// Anything but CONDITION_GOOD goes to ohci_transfer_failed. The callers that cancel come here with CONDITION_CANCELLED.
// @retail 0x40f3eb
void __fastcall ohci_transfer_done(s_host *host, s_transfer_descriptor *descriptor)
{
	s_endpoint *endpoint = descriptor->endpoint;
	s_request *request = descriptor->request;
	if (descriptor->kind == KIND_SETUP)
	{
		// the descriptor that holds the 8 bytes; `end` is the address of the last one
		ohci_free_descriptor(VIRTUAL(s_transfer_descriptor, descriptor->end - (sizeof(s_setup) - 1)));
		g_host_memory.control_left++;
	}
	if (descriptor->control.condition != CONDITION_GOOD)
	{
		ohci_transfer_failed(host, descriptor);
		return;
	}
	request->length += transferred(descriptor);
	byte last = descriptor->flags & LAST_OF_REQUEST;
	ohci_free_descriptor(descriptor);
	ohci_descriptor_done(host, endpoint);
	if (last)
	{
		request->status = 0;
		ohci_request_done(host, endpoint, request);
	}
}

// Takes the descriptors of cancelled requests out of their endpoints and finishes the requests, if the controller has left the endpoint
// alone long enough. True if some have to wait for a later frame.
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
		else if (endpoint->flags & ENDPOINT_FRAME_MORE)
		{
			endpoint->frame = frame + 1;
			endpoint->flags &= ~ENDPOINT_FRAME_MORE;
			request->queued = left;
			left = request;
		}
		else
		{
			// Finds the first descriptor of the request. For ohci_transfer_done the list then begins behind it, as if the controller had
			// worked it off; the descriptors in front of it are put back afterwards.
			dword before = 0;
			dword head = endpoint->head;
			dword address = ADDRESS(head);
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
			endpoint->head = ADDRESS(descriptor->next) | head & LINK_FLAGS;
			descriptor->control.condition = CONDITION_CANCELLED;
			ohci_transfer_done(host, descriptor);
			if (before != 0)
			{
				VIRTUAL(s_transfer_descriptor, before)->next = ADDRESS(endpoint->head);
				endpoint->head = ADDRESS(first) | endpoint->head & LINK_FLAGS;
			}
			resume_endpoint(endpoint);
		}
	}
	host->cancelled = left;
	return left != 0 ? 1 : 0;
}

// Cancels everything that the controller has of an endpoint and frees the unused descriptor at the end of its list. The requests finish
// with USB_CANCELLED before this returns.
// @retail 0x40f599
void __fastcall ohci_cancel_running(s_host *host, s_endpoint *endpoint)
{
	byte done = 0;
	while (!done)
	{
		dword address = ADDRESS(endpoint->head);
		if (address == 0)
			break;
		s_transfer_descriptor *descriptor = VIRTUAL(s_transfer_descriptor, address);
		if (address != endpoint->tail)
		{
			descriptor->control.condition = CONDITION_CANCELLED;
			endpoint->head = ADDRESS(descriptor->next) | endpoint->head & LINK_FLAGS;
			ohci_transfer_done(host, descriptor);
		}
		else
		{
			endpoint->tail = 0;
			endpoint->head &= LINK_FLAGS;
			ohci_free_descriptor(descriptor);
			done = 1;
		}
	}
}

// Cancels everything that the controller has of the endpoints that ohci_flush_endpoint was asked to flush, and finishes those requests, if
// the controller has left the endpoint alone long enough. True if some have to wait for a later frame.
// @retail 0x40f5ef
byte __fastcall ohci_finish_flushed(s_host *host, dword frame)
{
	s_request *left = 0;
	while (host->flushed != 0)
	{
		s_request *request = host->flushed;
		// The list is linked by `close.link`, but the original goes on with `queued`, a field that these requests do not have. A mistake:
		// after the first request it follows whatever stands there.
		host->flushed = request->queued;
		s_endpoint *endpoint = (s_endpoint *)request->endpoint;
		if (frame < endpoint->frame)
		{
			request->close.link = left;
			left = request;
		}
		else if (endpoint->flags & ENDPOINT_FRAME_MORE)
		{
			endpoint->frame = frame + 1;
			endpoint->flags &= ~ENDPOINT_FRAME_MORE;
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

// Closes the endpoints that ohci_close_endpoint and ohci_close_isochronous were asked to close, if the controller has left them alone long
// enough: cancels what is left, keeps the data toggle if the caller wants it, for when the endpoint is opened again, frees the endpoint
// and finishes the request. True if some have to wait for a later frame.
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
		else if (endpoint->flags & ENDPOINT_FRAME_MORE)
		{
			endpoint->flags &= ~ENDPOINT_FRAME_MORE;
			request->close.link = left;
			left = request;
		}
		else if (request->function == USB_CLOSE_ISOCHRONOUS)
			ohci_free_isochronous(host, request);
		else
		{
			ohci_cancel_running(host, endpoint);
			dword *toggle = request->close.toggle;
			if (toggle != 0)
			{
				dword mask = 1 << endpoint->control.number;
				if (endpoint->control.direction == DIRECTION_IN)
					mask <<= 16;
				if (endpoint->head & HEAD_DATA1)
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

// What follows an interrupt: finished transfers, requests that waited for the end of the frame, changes at the ports. Then it switches the
// interrupts of the controller on again, which ohci_interrupt has switched off.
// @retail 0x40f750
extern "C" void __stdcall ohci_interrupt_dpc(KDPC *, void *context, void *, void *)
{
	s_host *host = (s_host *)context;
	volatile s_registers *registers = host->registers;
	byte again = 0;
	dword interrupts = host->interrupts;
	host->interrupts = 0;
	ohci_follow_sound_clock(host);
	if (interrupts & INTERRUPT_DONE)
	{
		// The controller puts each finished descriptor in front of the others: turns the list round, then takes them in their order.
		s_transfer_descriptor *list = 0;
		dword *done_head = &host->shared->done_head;
		dword address = ADDRESS(*done_head);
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
				ohci_transfer_done(host, descriptor);
		}
		interrupts &= ~INTERRUPT_DONE;
		registers->interrupt_status = INTERRUPT_DONE;
		host->registers->command_status = COMMAND_CONTROL_FILLED | COMMAND_BULK_FILLED;
	}
	if (interrupts & INTERRUPT_FRAME)
	{
		interrupts &= ~INTERRUPT_FRAME;
		registers->interrupt_status = INTERRUPT_FRAME;
		registers->interrupt_disable = INTERRUPT_FRAME;
	}
	// what waited for the end of a frame; if something has to wait longer, the start of the next one interrupts again
	dword frame = ohci_current_frame(host);
	if (ohci_finish_cancelled(host, frame))
		again = 1;
	if (ohci_finish_flushed(host, frame))
		again = 1;
	if (ohci_finish_closed(host, frame))
		again = 1;
	if (again)
	{
		host->registers->interrupt_status = INTERRUPT_FRAME;
		host->registers->interrupt_enable = INTERRUPT_FRAME;
	}
	if (interrupts & INTERRUPT_ROOT_HUB)
	{
		ohci_root_hub_changed(host);
		interrupts &= ~INTERRUPT_ROOT_HUB;
		registers->interrupt_status = INTERRUPT_ROOT_HUB;
	}
	if (interrupts != 0)
		registers->interrupt_status = interrupts;
	registers->interrupt_enable = INTERRUPT_ALL;
}
