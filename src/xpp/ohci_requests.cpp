// Host controller: opening, closing and flushing of endpoints, cancelling of requests; the dispatcher of all requests. Begin with
// ohci_dispatch_request, to which c_node::send_request hands each request. The other way in is ohci_cancel_request. Transfers and
// isochronous endpoints have files of their own.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

// Takes an endpoint from the free list; 0 if it is empty.
// @retail 0x40d73c
s_endpoint *__stdcall ohci_take_endpoint()
{
	s_endpoint *endpoint = g_host_memory.endpoints;
	if (endpoint != 0)
		g_host_memory.endpoints = endpoint->next;
	return endpoint;
}

// Opens a control, bulk or interrupt endpoint and puts it into `endpoint` of the request. After USB_NO_MEMORY or USB_NO_BANDWIDTH that
// is 0, or as it was if there was no endpoint left. The controller skips the endpoint until it has something to do.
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
			endpoint->control.direction = DIRECTION_SETUP;    // the descriptors say it
		else
			endpoint->control.direction = request->open.number & ENDPOINT_IN ? DIRECTION_IN : DIRECTION_OUT;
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
			if (endpoint->control.direction == DIRECTION_IN)
				mask <<= 16;
			if (mask & *request->open.toggle)
				endpoint->head = HEAD_DATA1;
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

// Puts the state of an endpoint into `state` of the request: ENDPOINT_STATE_HALTED, ENDPOINT_STATE_BUSY. Returns 0, always.
// @retail 0x40d8c3
long __fastcall ohci_get_endpoint_state(s_host *, s_request *request)
{
	s_endpoint *endpoint = (s_endpoint *)request->endpoint;
	request->state = endpoint->head & HEAD_HALTED;
	if (endpoint->pending || endpoint->running)
		request->state |= ENDPOINT_STATE_BUSY;
	return 0;
}

// Lets an endpoint begin again with DATA0 or DATA1 if asked to, and clears its halt unless ENDPOINT_STATE_HALTED is asked for. This is
// only our side: the halt in the device is cleared with a request to it.
// @retail 0x40d8e4
long __fastcall ohci_set_endpoint_state(s_host *, s_request *request)
{
	s_endpoint *endpoint = (s_endpoint *)request->endpoint;
	dword state = request->state;
	if (state & ENDPOINT_STATE_DATA0)
		endpoint->head &= ~HEAD_DATA1;
	if (state & ENDPOINT_STATE_DATA1)
		endpoint->head |= HEAD_DATA1;
	if (!(state & ENDPOINT_STATE_HALTED) && endpoint->head & HEAD_HALTED)
		endpoint->head &= ~HEAD_HALTED;
	return 0;
}

// Takes a request out of a queue. It must be in it: nothing stops the search at the end. (A macro and not a function: with the queue as
// pointers the compiler makes other code.)
#define UNLINK_REQUEST(first, last, request) \
{ \
	s_request *before = 0; \
	s_request *entry = (first); \
	while (entry != (request)) \
	{ \
		before = entry; \
		entry = entry->queued; \
	} \
	if (before == 0) \
		(first) = entry->queued; \
	else \
		before->queued = entry->queued; \
	if ((request) == (last)) \
		(last) = before; \
}

// Takes a request out of the control queue.
// @retail 0x40d912
void __fastcall ohci_unlink_control_request(s_host *host, s_request *request)
{
	UNLINK_REQUEST(host->control_queue, host->control_queue_end, request)
}

// Takes a request out of the bulk queue.
// @retail 0x40d94b
void __fastcall ohci_unlink_bulk_request(s_host *host, s_request *request)
{
	UNLINK_REQUEST(host->bulk_queue, host->bulk_queue_end, request)
}

// Takes a request out of the queue of an interrupt endpoint.
// @retail 0x40d984
void __fastcall ohci_unlink_interrupt_request(s_endpoint *endpoint, s_request *request)
{
	UNLINK_REQUEST(endpoint->queue, endpoint->queue_end, request)
}

// Cancels all requests of an endpoint that the controller does not have yet. They finish with USB_CANCELLED before this returns.
// @retail 0x40d9b3
void __fastcall ohci_cancel_queued_requests(s_host *host, s_endpoint *endpoint)
{
	if (endpoint->pending)
	{
		s_request **link, **end;
		s_request *request;
		// Has no value if no request is kept, so *end gets a random one: a mistake of the original. It does no harm with bulk and control
		// requests, whose queues are empty when the first entry is 0; an interrupt endpoint that is only flushed might stumble over it.
		s_request *last_kept;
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
				last_kept = request;
				link = &request->queued;
			}
		}
		while (*end != request);
		*end = last_kept;
	}
}

// Lets the controller skip an endpoint. Its list may be changed when the current frame is over: this asks for the interrupt at the start
// of a frame, and ohci_interrupt_dpc then does what waits. If an interrupt is waiting for ohci_interrupt_dpc already, the endpoint has to
// stay alone for one frame more. resume_endpoint in ohci_interrupt.cpp is the opposite; each pause needs one.
// @retail 0x40da29
void __fastcall ohci_pause_endpoint(s_host *host, s_endpoint *endpoint)
{
	endpoint->pauses++;
	if (!(endpoint->flags & ENDPOINT_PAUSED))
	{
		endpoint->control.skip = 1;
		endpoint->frame = ohci_current_frame(host) + 1;
		if (host->interrupts != 0)
			endpoint->flags |= ENDPOINT_FRAME_MORE;
		host->registers->interrupt_status = INTERRUPT_FRAME;
		host->registers->interrupt_enable = INTERRUPT_FRAME;
		endpoint->flags |= ENDPOINT_PAUSED;
	}
}

// At a reboot: switches the interrupts and the controller off.
// @retail 0x40da66
extern "C" void __stdcall ohci_shut_down(HAL_SHUTDOWN_REGISTRATION *registration)
{
	s_host *host = CONTAINING_RECORD(registration, s_host, shutdown);
	KIRQL irql = KfRaiseIrql(g_host_memory.interrupts[host->index].Irql);
	host->registers->interrupt_disable = INTERRUPTS_AT_START;
	host->registers->control = CONTROL_RATIO;     // and state 0, reset
	KfLowerIrql(irql);
}

// Cancels a transfer. If it is still queued, it finishes with USB_CANCELLED before this returns 0. If the controller has it, it finishes
// at the end of the frame, and this returns USB_CANCELLING; so it does if the request is being cancelled already or its endpoint is being
// closed.
// @retail 0x40daa1
long __stdcall ohci_cancel_request(s_host *host, s_request *request)
{
	if (request->flags & REQUEST_IS_CANCELLED)
		return USB_CANCELLING;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	s_endpoint *endpoint = (s_endpoint *)request->endpoint;
	long result;
	if (endpoint->flags & ENDPOINT_CLOSING)
		result = USB_CANCELLING;
	else if (request->flags & REQUEST_IS_QUEUED)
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
		request->flags |= REQUEST_IS_CANCELLED;
		request->status = USB_CANCELLED;
		usb_finish_request(request);
		result = 0;
	}
	else
	{
		request->flags |= REQUEST_IS_CANCELLED;
		request->queued = host->cancelled;
		host->cancelled = request;
		ohci_pause_endpoint(host, endpoint);
		result = USB_CANCELLING;
	}
done:
	KfLowerIrql(irql);
	return result;
}

// Closes an endpoint: cancels its queued requests at once, and leaves the rest to ohci_finish_closed at the end of the frame. Always
// returns USB_PENDING.
// @retail 0x40db58
long __fastcall ohci_close_endpoint(s_host *host, s_request *request)
{
	s_endpoint *endpoint = (s_endpoint *)request->endpoint;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	endpoint->flags |= ENDPOINT_CLOSING;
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

// Cancels all requests of an endpoint. Queued ones finish at once; if there were no others, this returns 0. If the controller has some,
// it returns USB_PENDING, and ohci_finish_flushed cancels them at the end of the frame and finishes this request.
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

// Hands a request to the function that carries it out and returns the status. If that is not USB_PENDING or USB_CANCELLING, the request
// is over: it gets the status, and its callback is called here. Attaching, starting and stopping isochronous endpoints does that itself
// as well, so a callback would be called twice for them; their only user, the headset, gives none.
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
	if (!IS_PENDING(result))
	{
		request->status = result;
		usb_finish_request(request);
	}
	return result;
}
