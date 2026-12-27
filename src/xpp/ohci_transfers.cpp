// Host controller: transfers are cut into descriptors and queued.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

#define VIRTUAL(type, address) ((type *)(host_memory_55f000.to_physical + (address)))
#define ADDRESS(x) ((x) & ~0xf)

typedef void (__stdcall *packet_function)(void *context, void *packet_context, dword status);
void __stdcall function_37f38a(const s_media_packet *packet);
void __stdcall function_37f3a8(const s_media_packet *packet, dword done, void *callback, void *context, dword status);

__forceinline s_voice_transfer *idle_transfer(c_communicator *communicator)
{
	if (communicator->stream->idle & 1)
	{
		communicator->stream->idle &= ~1;
		return &communicator->stream->transfers[0];
	}
	if (communicator->stream->idle & 2)
	{
		communicator->stream->idle &= ~2;
		return &communicator->stream->transfers[1];
	}
	return 0;
}

// How many descriptors a request needs: one a packet, three more for a control request.
dword __fastcall count_descriptors_40ff20(s_request *request, s_endpoint *endpoint)
{
	dword count = 0;
	word packet_size = (word)endpoint->control.packet_size;
	if (request->length != 0)
	{
		count = request->length / packet_size;
		if (request->length % packet_size)
			count++;
	}
	if (endpoint->type == ENDPOINT_CONTROL)
		count += 3;
	return count;
}

// the piece of the buffer up to the end of its page; returns the physical address
dword __fastcall next_page_piece_40ff52(byte **buffer, dword *left, dword *count)
{
	dword address = MmGetPhysicalAddress(*buffer);
	*count = 0x1000 - ((dword)*buffer & 0xfff);
	if (*count > *left)
		*count = *left;
	*left -= *count;
	*buffer += *count;
	return address;
}

// Cuts a request into descriptors and hands them to the controller. A packet that crosses a page gets one descriptor with both
// addresses.
void __fastcall start_request_40ff8c(s_host *host, s_endpoint *endpoint, s_request *request)
{
	dword packet_size = endpoint->control.packet_size;
	dword left = request->length;
	dword count = 0;
	byte toggle = 0;
	byte index = (byte)host->index;
	dword rest_address = 0;
	dword rest = 0;
	s_transfer_descriptor *last = 0;
	s_transfer_descriptor *descriptor;
	endpoint->pending--;
	endpoint->running++;
	request->flags = request->flags & ~2 | 4;
	if (endpoint->tail != 0)
		descriptor = VIRTUAL(s_transfer_descriptor, endpoint->tail);
	else
	{
		descriptor = take_descriptor_40fec2(index);
		endpoint->head = ADDRESS(descriptor->address) | endpoint->head & 0xf;
	}
	s_transfer_descriptor *first = descriptor;
	if (endpoint->type == ENDPOINT_CONTROL)
	{
		s_transfer_descriptor *setup = take_descriptor_40fec2(0xfe - index);
		((dword *)setup)[0] = ((dword *)&request->setup)[0];
		((dword *)setup)[1] = ((dword *)&request->setup)[1];
		descriptor = take_descriptor_40fec2(index);
		toggle = 2;
		first->control.condition = 14;
		first->control.toggle = 2;
		first->control.delay = 7;
		first->control.errors = 0;
		first->control.direction = 0;
		first->control.rounding = 0;
		first->buffer = setup->address;
		first->next = descriptor->address;
		first->end = setup->address + 7;
		first->endpoint = endpoint;
		first->flags = 0;
		first->kind = 1;
		first->length = 0;
		first->request = request;
	}
	{
		byte *buffer;
		if (left != 0)
		{
			MmLockUnlockBufferPages(request->buffer, left, 0);
			buffer = (byte *)request->buffer;
		}
		else
			request->direction = 1;
		if (left != 0)
		{
			do
			{
				dword address = next_page_piece_40ff52(&buffer, &left, &count);
				while (count + rest >= packet_size || count != 0 && left == 0)
				{
					if (rest != 0)
					{
						dword take = packet_size - rest;
						descriptor->buffer = rest_address;
						if (count < take)
							take = count;
						descriptor->length = (byte)(rest + take);
						address += take;
						count -= take;
						rest = 0;
					}
					else
					{
						descriptor->buffer = address;
						if (count < packet_size)
						{
							descriptor->length = (byte)count;
							address += count;
							count = 0;
						}
						else
						{
							descriptor->length = (byte)packet_size;
							address += packet_size;
							count -= packet_size;
						}
					}
					descriptor->end = address - 1;
					descriptor->control.condition = 14;
					descriptor->control.rounding = 0;
					toggle ^= 1;
					descriptor->control.toggle = toggle;
					descriptor->endpoint = endpoint;
					descriptor->flags = 0;
					descriptor->kind = 0;
					descriptor->control.delay = 7;
					descriptor->control.direction = request->direction;
					descriptor->control.errors = 0;
					descriptor->request = request;
					last = descriptor;
					descriptor = take_descriptor_40fec2(index);
					last->next = descriptor->address;
				}
				rest_address = address;
				rest = count;
			}
			while (left != 0);
			if (last != 0 && request->short_ok)
				last->control.rounding = 1;
		}
	}
	if (endpoint->type == ENDPOINT_CONTROL)
	{
		descriptor->control.rounding = 0;
		descriptor->control.direction = request->direction == 2 ? 1 : 2;
		descriptor->control.delay = request->immediate;
		descriptor->control.toggle = 3;
		descriptor->control.errors = 0;
		descriptor->control.condition = 14;
		descriptor->buffer = 0;
		descriptor->end = 0;
		descriptor->endpoint = endpoint;
		descriptor->flags = 2;
		descriptor->kind = 2;
		descriptor->request = request;
		descriptor->length = 0;
		last = descriptor;
		descriptor = take_descriptor_40fec2(index);
		last->next = descriptor->address;
	}
	else
	{
		last->control.delay = request->immediate;
		last->flags = 2;
	}
	descriptor->kind = 3;
	request->locked = (word)request->length;
	request->length = 0;
	endpoint->tail = descriptor->address;
	if (endpoint->pauses == 0)
		endpoint->control.skip = 0;
	if (endpoint->type == ENDPOINT_CONTROL)
		host->registers->command_status = 2;
	else if (endpoint->type == ENDPOINT_BULK)
		host->registers->command_status = 4;
}

// Starts queued requests of an interrupt endpoint, up to three descriptors at a time.
void __fastcall start_interrupt_requests_41028a(s_host *host, s_endpoint *endpoint)
{
	while (endpoint->queue != 0)
	{
		s_request *request = endpoint->queue;
		if (endpoint->used + request->locked > 3)
			break;
		endpoint->queue = request->queued;
		if (endpoint->queue == 0)
			endpoint->queue_end = 0;
		endpoint->used += request->locked;
		start_request_40ff8c(host, endpoint, request);
	}
}

// Starts queued bulk requests while there are descriptors.
void __fastcall start_bulk_requests_4102dd(s_host *host)
{
	while (host->bulk_queue != 0)
	{
		s_request *request = host->bulk_queue;
		if (!take_bulk_descriptors_40ff01(request->locked))
			break;
		host->bulk_queue = request->queued;
		if (host->bulk_queue == 0)
			host->bulk_queue_end = 0;
		start_request_40ff8c(host, (s_endpoint *)request->endpoint, request);
	}
}

// Starts queued control requests while there are descriptors.
void __fastcall start_control_requests_41032a(s_host *host)
{
	while (host->control_queue != 0)
	{
		s_request *request = host->control_queue;
		if (!take_control_descriptors_40fee2(request->locked))
			break;
		host->control_queue = request->queued;
		if (host->control_queue == 0)
			host->control_queue_end = 0;
		start_request_40ff8c(host, (s_endpoint *)request->endpoint, request);
	}
}

long __fastcall queue_interrupt_request_410377(s_host *host, s_endpoint *endpoint, s_request *request)
{
	if (request->locked > 3)
		return USB_TOO_LONG;
	if (endpoint->queue_end != 0)
		endpoint->queue_end->queued = request;
	else
		endpoint->queue = request;
	endpoint->queue_end = request;
	start_interrupt_requests_41028a(host, endpoint);
	return USB_PENDING;
}

long __fastcall queue_bulk_request_4103aa(s_host *host, s_request *request)
{
	if (request->locked > host_memory_55f000.bulk_limit)
		return USB_TOO_LONG;
	if (host->bulk_queue != 0)
		host->bulk_queue_end->queued = request;
	else
		host->bulk_queue = request;
	host->bulk_queue_end = request;
	start_bulk_requests_4102dd(host);
	return USB_PENDING;
}

long __fastcall queue_control_request_4103e6(s_host *host, s_request *request)
{
	if (request->locked > host_memory_55f000.control_limit)
		return USB_TOO_LONG;
	if (host->control_queue != 0)
		host->control_queue_end->queued = request;
	else
		host->control_queue = request;
	host->control_queue_end = request;
	start_control_requests_41032a(host);
	return USB_PENDING;
}

// Queues a control, bulk or interrupt transfer.
long __fastcall transfer_410422(s_host *host, s_request *request)
{
	s_endpoint *endpoint = (s_endpoint *)request->endpoint;
	request->locked = (word)count_descriptors_40ff20(request, endpoint);
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	endpoint->pending++;
	request->queued = 0;
	request->flags = 2;
	long result;
	switch (endpoint->type)
	{
	case ENDPOINT_CONTROL:
		result = queue_control_request_4103e6(host, request);
		break;
	case ENDPOINT_BULK:
		result = queue_bulk_request_4103aa(host, request);
		break;
	case ENDPOINT_INTERRUPT:
		result = queue_interrupt_request_410377(host, endpoint, request);
		break;
	default:
		result = USB_FAILED;
		break;
	}
	if (result < 0)
	{
		request->flags = 0;
		endpoint->pending--;
	}
	KfLowerIrql(irql);
	return result;
}
