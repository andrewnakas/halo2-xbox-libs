// The host controller's driver: opening, closing and flushing of endpoints, cancelling of requests; the dispatcher of all requests.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

// Sends a command, or ends it at once if the unit is gone.
void __fastcall run_unit_command_40d70e(s_unit *unit)
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (unit->flags & 6)
		unit->transfer.done(unit, STATUS_DEVICE_NOT_CONNECTED);
	else
		send_unit_command_40d465(unit);
	KfLowerIrql(irql);
}

// Takes an endpoint from the free list.
s_endpoint *__stdcall take_endpoint_40d73c()
{
	s_endpoint *endpoint = host_memory_55f000.endpoints;
	if (endpoint != 0)
		host_memory_55f000.endpoints = endpoint->next;
	return endpoint;
}

// Opens a control, bulk or interrupt endpoint.
long __fastcall open_endpoint_40d74f(s_host *host, s_request *request)
{
	long result = 0;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	s_endpoint *endpoint = take_endpoint_40d73c();
	if (endpoint == 0)
		result = USB_NO_MEMORY;
	else
	{
		memset(endpoint, 0, sizeof(*endpoint));
		endpoint->address = (dword)endpoint - host_memory_55f000.to_physical;
		endpoint->type = request->open.type;
		endpoint->interval = request->open.interval;
		endpoint->bandwidth = bus_time_40b054(request->open.packet_size, endpoint->type, request->open.low_speed);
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
			result = link_periodic_endpoint_40ed27(host, endpoint);
		else
			link_endpoint_40ec0d(host, endpoint);
		if (result >= 0)
			request->endpoint = endpoint;
		else
		{
			request->endpoint = 0;
			endpoint->next = host_memory_55f000.endpoints;
			host_memory_55f000.endpoints = endpoint;
		}
	}
	request->status = result;
	KfLowerIrql(irql);
	return result;
}

// 1 = halted, 2 = has requests.
long __fastcall get_endpoint_state_40d8c3(s_host *, s_request *request)
{
	s_endpoint *endpoint = (s_endpoint *)request->endpoint;
	request->state = endpoint->head & 1;
	if (endpoint->pending || endpoint->running)
		request->state |= 2;
	return 0;
}

// Clears (4) or sets (8) the data toggle, and clears the halt unless 1 is asked for.
long __fastcall set_endpoint_state_40d8e4(s_host *, s_request *request)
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
void __fastcall unlink_control_request_40d912(s_host *host, s_request *request)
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
void __fastcall unlink_bulk_request_40d94b(s_host *host, s_request *request)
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
void __fastcall unlink_interrupt_request_40d984(s_endpoint *endpoint, s_request *request)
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
void __fastcall cancel_queued_requests_40d9b3(s_host *host, s_endpoint *endpoint)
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
				finish_request_40b040(request);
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
void __fastcall pause_endpoint_40da29(s_host *host, s_endpoint *endpoint)
{
	endpoint->pauses++;
	if (!(endpoint->flags & 0x20))
	{
		endpoint->control.skip = 1;
		endpoint->frame = current_frame_40f112(host) + 1;
		if (host->interrupts != 0)
			endpoint->flags |= 0x40;
		host->registers->interrupt_status = 4;
		host->registers->interrupt_enable = 4;
		endpoint->flags |= 0x20;
	}
}

// At a reboot: switches the interrupts and the controller off.
extern "C" void __stdcall shut_down_host_40da66(HAL_SHUTDOWN_REGISTRATION *registration)
{
	s_host *host = CONTAINING_RECORD(registration, s_host, shutdown);
	KIRQL irql = KfRaiseIrql(host_memory_55f000.interrupts[host->index].Irql);
	host->registers->interrupt_disable = 0x80000033;
	host->registers->control = 2;
	KfLowerIrql(irql);
}

// Cancels a request: at once if it is still queued, else at the end of the frame.
long __stdcall cancel_host_request_40daa1(s_host *host, s_request *request)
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
			unlink_control_request_40d912(host, request);
			break;
		case ENDPOINT_BULK:
			unlink_bulk_request_40d94b(host, request);
			break;
		case ENDPOINT_INTERRUPT:
			unlink_interrupt_request_40d984(endpoint, request);
			break;
		default:
			result = USB_FAILED;
			goto done;
		}
		endpoint->pending--;
		request->flags |= 1;
		request->status = USB_CANCELLED;
		finish_request_40b040(request);
		result = 0;
	}
	else
	{
		request->flags |= 1;
		request->queued = host->cancelled;
		host->cancelled = request;
		pause_endpoint_40da29(host, endpoint);
		result = USB_CANCELLING;
	}
done:
	KfLowerIrql(irql);
	return result;
}

// Closes an endpoint at the end of the frame.
long __fastcall close_endpoint_40db58(s_host *host, s_request *request)
{
	s_endpoint *endpoint = (s_endpoint *)request->endpoint;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	endpoint->flags |= 0x10;
	cancel_queued_requests_40d9b3(host, endpoint);
	if (endpoint->type != ENDPOINT_CONTROL && endpoint->type != ENDPOINT_BULK)
		unlink_periodic_endpoint_40ef03(host, endpoint);
	else
		unlink_endpoint_40ec4a(host, endpoint);
	pause_endpoint_40da29(host, endpoint);
	request->close.link = host->closed;
	host->closed = request;
	KfLowerIrql(irql);
	return USB_PENDING;
}

// Cancels all requests of an endpoint.
long __fastcall flush_endpoint_40dbbf(s_host *host, s_request *request)
{
	s_endpoint *endpoint = (s_endpoint *)request->endpoint;
	long result = 0;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	cancel_queued_requests_40d9b3(host, endpoint);
	if (endpoint->running)
	{
		request->close.link = host->flushed;
		host->flushed = request;
		pause_endpoint_40da29(host, endpoint);
		result = USB_PENDING;
	}
	KfLowerIrql(irql);
	return result;
}

// Hands a request to the function that carries it out.
long __stdcall dispatch_request_40dc12(s_host *host, s_request *request)
{
	long result;
	switch (request->function)
	{
	case USB_OPEN:
		result = open_endpoint_40d74f(host, request);
		break;
	case USB_GET_STATE:
		result = get_endpoint_state_40d8c3(host, request);
		break;
	case USB_SET_STATE:
		result = set_endpoint_state_40d8e4(host, request);
		break;
	case USB_GET_FRAME:
		request->state = current_frame_40f112(host);
		result = 0;
		break;
	case USB_OPEN_ISOCHRONOUS:
		result = open_isochronous_40f878(host, request);
		break;
	case USB_ATTACH_BUFFER:
		result = attach_isochronous_buffer_40faf2(host, request);
		break;
	case USB_START:
		result = start_isochronous_40fc59(host, request);
		break;
	case USB_STOP:
		result = stop_isochronous_40fd78(host, request);
		break;
	case USB_CONTROL:
	case USB_TRANSFER:
		result = transfer_410422(host, request);
		break;
	case USB_CLOSE:
		result = close_endpoint_40db58(host, request);
		break;
	case USB_FLUSH:
		result = flush_endpoint_40dbbf(host, request);
		break;
	case USB_CLOSE_ISOCHRONOUS:
		result = close_isochronous_40fa25(host, request);
		break;
	default:
		result = USB_UNKNOWN_FUNCTION;
		break;
	}
	if ((result & 0xc0000000) != 0x40000000)
	{
		request->status = result;
		finish_request_40b040(request);
	}
	return result;
}
