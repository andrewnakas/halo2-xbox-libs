// Host controller: isochronous endpoints. A ring of descriptors followed by the endpoint, in one block.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

#define PHYSICAL(p) ((dword)(p) - host_memory_55f000.to_physical)
#define VIRTUAL(type, address) ((type *)(host_memory_55f000.to_physical + (address)))
#define ADDRESS(x) ((x) & ~0xf)   // the low four bits of a link are flags

__forceinline s_interval *at(s_interval *intervals, byte index)
{
	return &intervals[index];
}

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

struct s_isochronous_result { dword condition; dword count; word offsets[8]; };

// Opens an isochronous endpoint with its ring of descriptors.
long __fastcall open_isochronous_40f878(s_host *host, s_request *request)
{
	long result;
	dword count = host_memory_55f000.ring_size;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	void *block = take_isochronous_block_40f866();
	if (block == 0)
		result = USB_NO_MEMORY;
	else
	{
		memset(block, 0, count * sizeof(s_isochronous_descriptor) + sizeof(s_endpoint));
		s_endpoint *endpoint = (s_endpoint *)((s_isochronous_descriptor *)block + count);
		endpoint->descriptors = (s_isochronous_descriptor *)block;
		endpoint->address = PHYSICAL(endpoint);
		endpoint->type = ENDPOINT_ISOCHRONOUS;
		endpoint->interval = 1;
		endpoint->bandwidth = bus_time_40b054(request->open_isochronous.packet_size, 1, 0);
		endpoint->limit = (byte)count;
		endpoint->flags = request->open_isochronous.repeat & 1;
		endpoint->control.address = request->open_isochronous.address;
		endpoint->control.number = request->open_isochronous.number;
		endpoint->control.direction = request->open_isochronous.number & 0x80 ? 2 : 1;
		endpoint->control.low_speed = 0;
		endpoint->control.skip = 1;
		endpoint->control.isochronous = 1;
		endpoint->control.packet_size = request->open_isochronous.packet_size;
		endpoint->tail = PHYSICAL(endpoint->descriptors);
		endpoint->head = ADDRESS(endpoint->tail) | endpoint->head & 0xf;
		byte i;
		for (i = 0; i < count; i++)
		{
			dword next = PHYSICAL(&endpoint->descriptors[i]) + sizeof(s_isochronous_descriptor);
			endpoint->descriptors[i].previous = i - 1;
			endpoint->descriptors[i].index = i;
			endpoint->descriptors[i].endpoint = endpoint;
			endpoint->descriptors[i].context = 0;
			endpoint->descriptors[i].done = 0;
			endpoint->descriptors[i].control.isochronous = 1;
			endpoint->descriptors[i].next = next;
		}
		endpoint->descriptors[i - 1].next = 0;
		endpoint->descriptors[0].previous = i - 1;
		result = link_periodic_endpoint_40ed27(host, endpoint);
		if (result >= 0)
			request->endpoint = endpoint;
		else
		{
			request->endpoint = 0;
			*(void **)block = host_memory_55f000.isochronous_endpoints;
			host_memory_55f000.isochronous_endpoints = block;
		}
	}
	request->status = result;
	KfLowerIrql(irql);
	return result;
}

// Closes an isochronous endpoint at the end of the frame.
long __fastcall close_isochronous_40fa25(s_host *host, s_request *request)
{
	s_endpoint *endpoint = (s_endpoint *)request->endpoint;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	unlink_periodic_endpoint_40ef03(host, endpoint);
	pause_endpoint_40da29(host, endpoint);
	request->close.link = host->closed;
	host->closed = request;
	KfLowerIrql(irql);
	return USB_PENDING;
}

// Unlocks the buffers that are left and frees the block.
void __fastcall free_isochronous_40fa69(s_host *, s_request *request)
{
	s_endpoint *endpoint = (s_endpoint *)request->endpoint;
	dword index = endpoint->current - endpoint->attached + endpoint->limit;
	while (endpoint->attached)
	{
		endpoint->attached--;
		index %= endpoint->limit;
		s_isochronous_descriptor *descriptor = &endpoint->descriptors[index++];
		unlock_pages(descriptor);
	}
	endpoint->attached--;
	void *block = (s_isochronous_descriptor *)endpoint - endpoint->limit;
	*(void **)block = host_memory_55f000.isochronous_endpoints;
	host_memory_55f000.isochronous_endpoints = block;
	request->status = 0;
	finish_request_40b040(request);
}

// Puts a buffer into the ring.
long __fastcall attach_isochronous_buffer_40faf2(s_host *host, s_request *request)
{
	long result = 0;
	s_endpoint *endpoint = (s_endpoint *)request->endpoint;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (endpoint->limit == endpoint->attached)
		result = USB_RING_FULL;
	else
	{
		s_isochronous_descriptor *descriptor = &endpoint->descriptors[endpoint->current];
		s_isochronous_buffer *buffer = request->attach.buffer;
		endpoint->current = (endpoint->current + 1) % endpoint->limit;
		descriptor->done = buffer->done;
		descriptor->context = buffer->context;
		descriptor->endpoint = endpoint;
		descriptor->control.delay = request->attach.delay;
		descriptor->control.count = buffer->count - 1;
		dword offset = (dword)buffer->data & 0xfff;
		dword start = offset;
		for (dword i = 0; i < buffer->count; i++)
		{
			descriptor->offsets[i] = (word)offset | 0xe000;
			offset += buffer->lengths[i];
		}
		dword length = offset - start;
		MmLockUnlockBufferPages(buffer->data, length, 0);
		descriptor->buffer = MmGetPhysicalAddress(buffer->data);
		descriptor->end = MmGetPhysicalAddress(buffer->data + length - 1);
		if (endpoint->flags & 1)
			memcpy(descriptor->saved, descriptor->offsets, sizeof(descriptor->saved));
		if (endpoint->flags & 2)
		{
			dword frame = current_frame_40f112(host) + 1;
			if ((long)(endpoint->next_frame - frame) > 0)
				frame = endpoint->next_frame;
			descriptor->control.frame = frame;
			endpoint->next_frame = frame + buffer->count;
		}
		endpoint->attached++;
		if (endpoint->attached != endpoint->limit)
			endpoint->tail = descriptor->next;
	}
	KfLowerIrql(irql);
	request->status = result;
	finish_request_40b040(request);
	return result;
}

// Starts an isochronous endpoint at a given frame or at the next one.
long __fastcall start_isochronous_40fc59(s_host *host, s_request *request)
{
	long result = 0;
	s_endpoint *endpoint = (s_endpoint *)request->endpoint;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (endpoint->flags & 2)
	{
		result = USB_ALREADY_RUNNING;
		goto done;
	}
	dword frame;
	frame = current_frame_40f112(host);
	if (endpoint->flags & 4)
	{
		endpoint->flags &= ~4;
		if (endpoint->frame == frame)
		{
			KfLowerIrql(irql);
			LARGE_INTEGER delay;
			delay.QuadPart = -10000;
			KeDelayExecutionThread(0, 0, &delay);
			irql = KeRaiseIrqlToDpcLevel();
		}
		frame = current_frame_40f112(host);
	}
	if (endpoint->flags & 1 && endpoint->limit != endpoint->attached)
	{
		result = USB_RING_NOT_FULL;
		goto done;
	}
	dword start;
	start = frame + 1;
	if (!(request->start.at_once & 1))
	{
		long ahead = request->start.frame - start;
		if (ahead < 0 || ahead > 0x400)
		{
			result = USB_BAD_FRAME;
			goto done;
		}
		start = request->start.frame;
	}
	byte index;
	index = (byte)(endpoint->limit - endpoint->attached + endpoint->current) % endpoint->limit;
	do
	{
		endpoint->descriptors[index].control.frame = start;
		start += endpoint->descriptors[index].control.count + 1;
		index = (index + 1) % endpoint->limit;
	}
	while (index != endpoint->current);
	endpoint->control.skip = 0;
	endpoint->flags |= 2;
	endpoint->next_frame = start;
done:
	KfLowerIrql(irql);
	request->status = result;
	finish_request_40b040(request);
	return result;
}

long __fastcall stop_isochronous_40fd78(s_host *host, s_request *request)
{
	s_endpoint *endpoint = (s_endpoint *)request->endpoint;
	long result = 0;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (endpoint->flags & 2)
	{
		endpoint->control.skip = 1;
		endpoint->frame = current_frame_40f112(host) + 2;
		endpoint->flags = endpoint->flags & ~2 | 4;
	}
	else
		result = USB_NOT_RUNNING;
	KfLowerIrql(irql);
	request->status = result;
	finish_request_40b040(request);
	return result;
}

// The controller is through with a buffer: links the descriptor again and calls the callback.
void __fastcall isochronous_done_40fdd2(s_host *host, s_isochronous_descriptor *descriptor)
{
	s_endpoint *endpoint = descriptor->endpoint;
	s_isochronous_result result;
	result.condition = descriptor->control.condition;
	result.count = descriptor->control.count + 1;
	descriptor->next = 0;
	memcpy(result.offsets, descriptor->offsets, sizeof(result.offsets));
	void *context = descriptor->context;
	void (__stdcall *done)(void *, void *) = descriptor->done;
	byte link;
	dword address = PHYSICAL(descriptor);
	endpoint->descriptors[descriptor->previous].next = address;
	if (endpoint->flags & 1)
	{
		dword frame = current_frame_40f112(host) + 1;
		if ((long)(endpoint->next_frame - frame) >= 0)
			frame = endpoint->next_frame;
		descriptor->control.frame = frame;
		endpoint->next_frame = frame + descriptor->control.count + 1;
		memcpy(descriptor->offsets, descriptor->saved, sizeof(descriptor->offsets));
		endpoint->current = (endpoint->current + 1) % endpoint->limit;
		link = 1;
	}
	else
	{
		unlock_pages(descriptor);
		link = endpoint->attached == endpoint->limit;
		endpoint->attached--;
	}
	if (link)
		endpoint->tail = address;
	done(&result, context);
}
