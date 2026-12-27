// Host controller: opening, closing and flushing of endpoints, cancelling of requests; the dispatcher of all requests.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

// Takes an endpoint from the free list.
// @retail 0x40d73c
s_endpoint *__stdcall ohci_take_endpoint()
{
	s_endpoint *endpoint = g_host_memory.endpoints;
	if (endpoint != 0)
		g_host_memory.endpoints = endpoint->next;
	return endpoint;
}

// Opens a control, bulk or interrupt endpoint.
// @retail 0x40d74f
long __fastcall ohci_open_endpoint(s_host *host, s_request *request)
{
	long result = 0;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	s_endpoint *endpoint = ohci_take_endpoint();
	if (endpoint == 0)
		result = USB_NO_MEMORY;
	else
	{
		memset(endpoint, 0, sizeof(*endpoint));
		endpoint->address = (dword)endpoint - g_host_memory.to_physical;
		endpoint->type = request->open.type;
		endpoint->interval = request->open.interval;
		endpoint->bandwidth = usb_bus_time(request->open.packet_size, endpoint->type, request->open.low_speed);
		endpoint->control.address = request->open.address;
		endpoint->control.number = request->open.number;
		if (endpoint->type == ENDPOINT_CONTROL)
			endpoint->control.direction = 0;
		else
			endpoint->control.direction = request->open.number & 0x80 ? 2 : 1;
		endpoint->control.low_speed = request->open.low_speed;
		endpoint->control.skip = 1;
		endpoint->control.isochronous = 0;
		endpoint->control.packet_size = request->open.packet_size;
		endpoint->next_address = 0;
		endpoint->head = 0;
		endpoint->tail = 0;
		if (request->open.toggle != 0)
		{
			dword mask = 1 << endpoint->control.number;
			if (endpoint->control.direction == 2)
				mask <<= 16;
			if (mask & *request->open.toggle)
				endpoint->head = 2;
		}
		if (endpoint->type != ENDPOINT_CONTROL && endpoint->type != ENDPOINT_BULK)
			result = ohci_link_periodic_endpoint(host, endpoint);
		else
			ohci_link_endpoint(host, endpoint);
		if (result >= 0)
			request->endpoint = endpoint;
		else
		{
			request->endpoint = 0;
			endpoint->next = g_host_memory.endpoints;
			g_host_memory.endpoints = endpoint;
		}
	}
	request->status = result;
	KfLowerIrql(irql);
	return result;
}

// 1 = halted, 2 = has requests.
// @retail 0x40d8c3
long __fastcall ohci_get_endpoint_state(s_host *, s_request *request)
{
	s_endpoint *endpoint = (s_endpoint *)request->endpoint;
	request->state = endpoint->head & 1;
	if (endpoint->pending || endpoint->running)
		request->state |= 2;
	return 0;
}

// Clears (4) or sets (8) the data toggle, and clears the halt unless 1 is asked for.
// @retail 0x40d8e4
long __fastcall ohci_set_endpoint_state(s_host *, s_request *request)
{
	s_endpoint *endpoint = (s_endpoint *)request->endpoint;
	dword state = request->state;
	if (state & 4)
		endpoint->head &= ~2;
	if (state & 8)
		endpoint->head |= 2;
	if (!(state & 1) && endpoint->head & 1)
		endpoint->head &= ~1;
	return 0;
}

// Takes a request out of the control queue.
// @retail 0x40d912
void __fastcall ohci_unlink_control_request(s_host *host, s_request *request)
{
	s_request *before = 0;
	s_request *entry = host->control_queue;
	while (entry != request)
	{
		before = entry;
		entry = entry->queued;
	}
	if (before == 0)
		host->control_queue = entry->queued;
	else
		before->queued = entry->queued;
	if (request == host->control_queue_end)
		host->control_queue_end = before;
}

// Takes a request out of the bulk queue.
// @retail 0x40d94b
void __fastcall ohci_unlink_bulk_request(s_host *host, s_request *request)
{
	s_request *before = 0;
	s_request *entry = host->bulk_queue;
	while (entry != request)
	{
		before = entry;
		entry = entry->queued;
	}
	if (before == 0)
		host->bulk_queue = entry->queued;
	else
		before->queued = entry->queued;
	if (request == host->bulk_queue_end)
		host->bulk_queue_end = before;
}

// Takes a request out of the queue of an interrupt endpoint.
// @retail 0x40d984
void __fastcall ohci_unlink_interrupt_request(s_endpoint *endpoint, s_request *request)
{
	s_request *before = 0;
	s_request *entry = endpoint->queue;
	while (entry != request)
	{
		before = entry;
		entry = entry->queued;
	}
	if (before == 0)
		endpoint->queue = entry->queued;
	else
		before->queued = entry->queued;
	if (request == endpoint->queue_end)
		endpoint->queue_end = before;
}

// Cancels all requests of an endpoint that the controller does not have yet.
// @retail 0x40d9b3
void __fastcall ohci_cancel_queued_requests(s_host *host, s_endpoint *endpoint)
{
	if (endpoint->pending)
	{
		s_request **link, **end;
		s_request *request, *before;
		switch (endpoint->type)
		{
		case ENDPOINT_INTERRUPT:
			link = &endpoint->queue;
			end = &endpoint->queue_end;
			break;
		case ENDPOINT_BULK:
			link = &host->bulk_queue;
			end = &host->bulk_queue_end;
			break;
		case ENDPOINT_CONTROL:
			link = &host->control_queue;
			end = &host->control_queue_end;
			break;
		default:
			return;
		}
		do
		{
			request = *link;
			if (request->endpoint == endpoint)
			{
				*link = request->queued;
				request->status = USB_CANCELLED;
				endpoint->pending--;
				usb_finish_request(request);
			}
			else
			{
				before = request;
				link = &request->queued;
			}
		}
		while (*end != request);
		*end = before;
	}
}

// Lets the controller skip an endpoint. Its list may be changed when the current frame is over.
// @retail 0x40da29
void __fastcall ohci_pause_endpoint(s_host *host, s_endpoint *endpoint)
{
	endpoint->pauses++;
	if (!(endpoint->flags & 0x20))
	{
		endpoint->control.skip = 1;
		endpoint->frame = ohci_current_frame(host) + 1;
		if (host->interrupts != 0)
			endpoint->flags |= 0x40;
		host->registers->interrupt_status = 4;
		host->registers->interrupt_enable = 4;
		endpoint->flags |= 0x20;
	}
}

// At a reboot: switches the interrupts and the controller off.
// @retail 0x40da66
extern "C" void __stdcall ohci_shut_down(HAL_SHUTDOWN_REGISTRATION *registration)
{
	s_host *host = CONTAINING_RECORD(registration, s_host, shutdown);
	KIRQL irql = KfRaiseIrql(g_host_memory.interrupts[host->index].Irql);
	host->registers->interrupt_disable = 0x80000033;
	host->registers->control = 2;
	KfLowerIrql(irql);
}

// Cancels a request: at once if it is still queued, else at the end of the frame.
// @retail 0x40daa1
long __stdcall ohci_cancel_request(s_host *host, s_request *request)
{
	if (request->flags & 1)
		return USB_CANCELLING;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	s_endpoint *endpoint = (s_endpoint *)request->endpoint;
	long result;
	if (endpoint->flags & 0x10)
		result = USB_CANCELLING;
	else if (request->flags & 2)
	{
		switch (endpoint->type)
		{
		case ENDPOINT_CONTROL:
			ohci_unlink_control_request(host, request);
			break;
		case ENDPOINT_BULK:
			ohci_unlink_bulk_request(host, request);
			break;
		case ENDPOINT_INTERRUPT:
			ohci_unlink_interrupt_request(endpoint, request);
			break;
		default:
			result = USB_FAILED;
			goto done;
		}
		endpoint->pending--;
		request->flags |= 1;
		request->status = USB_CANCELLED;
		usb_finish_request(request);
		result = 0;
	}
	else
	{
		request->flags |= 1;
		request->queued = host->cancelled;
		host->cancelled = request;
		ohci_pause_endpoint(host, endpoint);
		result = USB_CANCELLING;
	}
done:
	KfLowerIrql(irql);
	return result;
}

// Closes an endpoint at the end of the frame.
// @retail 0x40db58
long __fastcall ohci_close_endpoint(s_host *host, s_request *request)
{
	s_endpoint *endpoint = (s_endpoint *)request->endpoint;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	endpoint->flags |= 0x10;
	ohci_cancel_queued_requests(host, endpoint);
	if (endpoint->type != ENDPOINT_CONTROL && endpoint->type != ENDPOINT_BULK)
		ohci_unlink_periodic_endpoint(host, endpoint);
	else
		ohci_unlink_endpoint(host, endpoint);
	ohci_pause_endpoint(host, endpoint);
	request->close.link = host->closed;
	host->closed = request;
	KfLowerIrql(irql);
	return USB_PENDING;
}

// Cancels all requests of an endpoint.
// @retail 0x40dbbf
long __fastcall ohci_flush_endpoint(s_host *host, s_request *request)
{
	s_endpoint *endpoint = (s_endpoint *)request->endpoint;
	long result = 0;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	ohci_cancel_queued_requests(host, endpoint);
	if (endpoint->running)
	{
		request->close.link = host->flushed;
		host->flushed = request;
		ohci_pause_endpoint(host, endpoint);
		result = USB_PENDING;
	}
	KfLowerIrql(irql);
	return result;
}

// Hands a request to the function that carries it out.
// @retail 0x40dc12
long __stdcall ohci_dispatch_request(s_host *host, s_request *request)
{
	long result;
	switch (request->function)
	{
	case USB_OPEN:
		result = ohci_open_endpoint(host, request);
		break;
	case USB_GET_STATE:
		result = ohci_get_endpoint_state(host, request);
		break;
	case USB_SET_STATE:
		result = ohci_set_endpoint_state(host, request);
		break;
	case USB_GET_FRAME:
		request->state = ohci_current_frame(host);
		result = 0;
		break;
	case USB_OPEN_ISOCHRONOUS:
		result = ohci_open_isochronous(host, request);
		break;
	case USB_ATTACH_BUFFER:
		result = ohci_attach_isochronous_buffer(host, request);
		break;
	case USB_START:
		result = ohci_start_isochronous(host, request);
		break;
	case USB_STOP:
		result = ohci_stop_isochronous(host, request);
		break;
	case USB_CONTROL:
	case USB_TRANSFER:
		result = ohci_transfer(host, request);
		break;
	case USB_CLOSE:
		result = ohci_close_endpoint(host, request);
		break;
	case USB_FLUSH:
		result = ohci_flush_endpoint(host, request);
		break;
	case USB_CLOSE_ISOCHRONOUS:
		result = ohci_close_isochronous(host, request);
		break;
	default:
		result = USB_UNKNOWN_FUNCTION;
		break;
	}
	if ((result & 0xc0000000) != 0x40000000)
	{
		request->status = result;
		usb_finish_request(request);
	}
	return result;
}
