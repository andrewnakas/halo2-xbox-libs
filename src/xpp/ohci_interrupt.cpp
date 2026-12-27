// Host controller: the interrupt, finished transfers, and what had to wait for the end of a frame.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

#define PHYSICAL(p) ((dword)(p) - g_host_memory.to_physical)
#define VIRTUAL(type, address) ((type *)(g_host_memory.to_physical + (address)))
#define ADDRESS(x) ((x) & ~0xf)   // the low four bits of a link are flags

__forceinline s_interval *at(s_interval *intervals, byte index)
{
	return &intervals[index];
}

extern dword g_interrupt_count;         // number of interrupts

// how many bytes of a descriptor were transferred
__forceinline long transferred(s_transfer_descriptor *descriptor)
{
	if (descriptor->buffer != 0)
	{
		long from = descriptor->buffer & 0xfff;
		long to = descriptor->end & 0xfff;
		long count;
		if (to >= from)
			count = descriptor->length - to + from;
		else
			count = descriptor->length - to + from - 0x1000;
		return count - 1;
	}
	return descriptor->length;
}

__forceinline void unlock_pages(s_isochronous_descriptor *descriptor)
{
	MmLockUnlockPhysicalPage(descriptor->buffer, 1);
	if ((descriptor->buffer ^ descriptor->end) & 0xfffff000)
		MmLockUnlockPhysicalPage(descriptor->end, 1);
}

// Interrupt routine: keeps the count of frames and leaves the rest to ohci_interrupt_dpc.
// @retail 0x40f07c
extern "C" BOOLEAN __stdcall ohci_interrupt(KINTERRUPT *, void *context)
{
	s_host *host = (s_host *)context;
	volatile s_registers *registers = host->registers;
	g_interrupt_count++;
	dword enabled = registers->interrupt_enable;
	dword interrupts = registers->interrupt_status & enabled;
	if (interrupts != 0 && enabled & 0x80000000)
	{
		registers->interrupt_disable = 0x80000000;
		if (interrupts & 1)
		{
			registers->interrupt_status = 1;
			interrupts &= ~1;
		}
		if (interrupts & 0x20)
		{
			host->frame_high += 0x10000 - ((host->shared->frame ^ host->frame_high) & 0x8000);
			registers->interrupt_status = 0x20;
			interrupts &= ~0x20;
		}
		if (interrupts != 0)
		{
			host->interrupts = interrupts;
			KeInsertQueueDpc(&host->interrupt_dpc, 0, 0);
		}
		else
			host->registers->interrupt_enable = 0x80000000;
		return 1;
	}
	return 0;
}

// keeps the length of a frame in step with the clock of the sound chip
// @retail 0x40f136
void __fastcall ohci_follow_sound_clock(s_host *host)
{
	dword high = host->frame_high;
	dword frame;
	dword clock;
	__asm cli
	frame = host->shared->frame;
	clock = *(volatile dword *)0xfe80200c;
	__asm sti
	frame = whole_frame(frame, high);
	dword elapsed = frame - host->clock_frame;
	if (elapsed < 20)
		return;
	long before = host->clock_offset;
	long offset = frame * 48 - clock;
	if (before == 0)
	{
		host->clock_drift = 0;
		host->clock_offset = offset;
		host->clock_frame = frame;
		return;
	}
	long drift = offset - before;
	if (drift < 0)
		drift += 47;
	drift /= 48;
	long old_drift = host->clock_drift;
	long change = drift - old_drift;
	long adjust = 0;
	if (change == 0)
	{
		if (drift != 0 && elapsed > 25000)
		{
			host->clock_frame = frame;
			adjust = 1;
		}
	}
	else
	{
		host->clock_drift = drift;
		host->clock_frame = frame;
		if (change > 3 || change < -3)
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
			if (interval.interval < 12001)
				interval.interval++;
		}
		else
		{
			if (interval.interval > 11985)
				interval.interval--;
		}
		interval.toggle ^= 1;
		registers->frame_interval = interval.value;
	}
}

// The last descriptor of a request is through.
// @retail 0x40f249
void __fastcall ohci_request_done(s_host *host, s_endpoint *endpoint, s_request *request)
{
	endpoint->running--;
	if (request->buffer != 0)
		MmLockUnlockBufferPages(request->buffer, request->locked, 1);
	if (request->flags & 1)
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
			endpoint->pauses--;
			if (endpoint->pauses == 0)
			{
				endpoint->flags &= ~0x20;
				endpoint->control.skip = 0;
			}
		}
	}
	request->flags |= 8;
	usb_finish_request(request);
}

// A descriptor is free again: starts requests that had to wait for one.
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

// A descriptor ended with an error or a short packet: gives back the others of its request.
// @retail 0x40f2f7
void __fastcall ohci_transfer_failed(s_host *host, s_transfer_descriptor *descriptor)
{
	s_request *request = descriptor->request;
	s_endpoint *endpoint = descriptor->endpoint;
	byte failed = 1;
	if (descriptor->control.condition == 9 && request->short_ok)
	{
		request->length += transferred(descriptor);
		request->status = 0;
		failed = 0;
	}
	else
	{
		if (descriptor->control.condition == 15)
			request->status = USB_CANCELLED;
		request->status = descriptor->control.condition | 0xc0000000;
	}
	dword next = ADDRESS(endpoint->head);
	byte last;
	do
	{
		last = descriptor->flags & 2;
		ohci_free_descriptor(descriptor);
		ohci_descriptor_done(host, endpoint);
		descriptor = VIRTUAL(s_transfer_descriptor, next);
		next = descriptor->next;
	}
	while (!(descriptor->kind == 2 && !failed) && !last);
	endpoint->head = ADDRESS(descriptor->address) | endpoint->head & 0xf;
	if (last)
		ohci_request_done(host, endpoint, request);
	if (endpoint->type == ENDPOINT_CONTROL || !failed)
		endpoint->head &= ~1;
}

// The controller is through with a descriptor.
// @retail 0x40f3eb
void __fastcall ohci_transfer_done(s_host *host, s_transfer_descriptor *descriptor)
{
	s_endpoint *endpoint = descriptor->endpoint;
	s_request *request = descriptor->request;
	if (descriptor->kind == 1)
	{
		ohci_free_descriptor(VIRTUAL(s_transfer_descriptor, descriptor->end - 7));
		g_host_memory.control_left++;
	}
	if (descriptor->control.condition != 0)
	{
		ohci_transfer_failed(host, descriptor);
		return;
	}
	request->length += transferred(descriptor);
	byte last = descriptor->flags & 2;
	ohci_free_descriptor(descriptor);
	ohci_descriptor_done(host, endpoint);
	if (last)
	{
		request->status = 0;
		ohci_request_done(host, endpoint, request);
	}
}

// Takes the descriptors of cancelled requests out of their endpoints.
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
		else if (endpoint->flags & 0x40)
		{
			endpoint->frame = frame + 1;
			endpoint->flags &= ~0x40;
			request->queued = left;
			left = request;
		}
		else
		{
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
			endpoint->head = ADDRESS(descriptor->next) | head & 0xf;
			descriptor->control.condition = 15;
			ohci_transfer_done(host, descriptor);
			if (before != 0)
			{
				VIRTUAL(s_transfer_descriptor, before)->next = ADDRESS(endpoint->head);
				endpoint->head = ADDRESS(first) | endpoint->head & 0xf;
			}
			endpoint->pauses--;
			if (endpoint->pauses == 0)
			{
				endpoint->flags &= ~0x20;
				endpoint->control.skip = 0;
			}
		}
	}
	host->cancelled = left;
	return left != 0 ? 1 : 0;
}

// Cancels everything that the controller has of an endpoint.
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
			descriptor->control.condition = 15;
			endpoint->head = ADDRESS(descriptor->next) | endpoint->head & 0xf;
			ohci_transfer_done(host, descriptor);
		}
		else
		{
			endpoint->tail = 0;
			endpoint->head &= 0xf;
			ohci_free_descriptor(descriptor);
			done = 1;
		}
	}
}

// @retail 0x40f5ef
byte __fastcall ohci_finish_flushed(s_host *host, dword frame)
{
	s_request *left = 0;
	while (host->flushed != 0)
	{
		s_request *request = host->flushed;
		host->flushed = request->queued;
		s_endpoint *endpoint = (s_endpoint *)request->endpoint;
		if (frame < endpoint->frame)
		{
			request->close.link = left;
			left = request;
		}
		else if (endpoint->flags & 0x40)
		{
			endpoint->frame = frame + 1;
			endpoint->flags &= ~0x40;
			request->close.link = left;
			left = request;
		}
		else
		{
			ohci_cancel_running(host, endpoint);
			endpoint->pauses--;
			if (endpoint->pauses == 0)
			{
				endpoint->flags &= ~0x20;
				endpoint->control.skip = 0;
			}
			request->status = 0;
			usb_finish_request(request);
		}
	}
	host->flushed = left;
	return left != 0 ? 1 : 0;
}

// Keeps the data toggle of closed endpoints and frees them.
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
		else if (endpoint->flags & 0x40)
		{
			endpoint->flags &= ~0x40;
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
				if (endpoint->control.direction == 2)
					mask <<= 16;
				if (endpoint->head & 2)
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

// What follows an interrupt: finished transfers, requests that waited for the end of the frame, changes at the ports.
// @retail 0x40f750
extern "C" void __stdcall ohci_interrupt_dpc(KDPC *, void *context, void *, void *)
{
	s_host *host = (s_host *)context;
	volatile s_registers *registers = host->registers;
	byte again = 0;
	dword interrupts = host->interrupts;
	host->interrupts = 0;
	ohci_follow_sound_clock(host);
	if (interrupts & 2)
	{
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
		interrupts &= ~2;
		registers->interrupt_status = 2;
		host->registers->command_status = 6;
	}
	if (interrupts & 4)
	{
		interrupts &= ~4;
		registers->interrupt_status = 4;
		registers->interrupt_disable = 4;
	}
	dword frame = ohci_current_frame(host);
	if (ohci_finish_cancelled(host, frame))
		again = 1;
	if (ohci_finish_flushed(host, frame))
		again = 1;
	if (ohci_finish_closed(host, frame))
		again = 1;
	if (again)
	{
		host->registers->interrupt_status = 4;
		host->registers->interrupt_enable = 4;
	}
	if (interrupts & 0x40)
	{
		ohci_root_hub_changed(host);
		interrupts &= ~0x40;
		registers->interrupt_status = 0x40;
	}
	if (interrupts != 0)
		registers->interrupt_status = interrupts;
	registers->interrupt_enable = 0x80000000;
}
