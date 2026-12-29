// Host controller: hands out all requests; opens, closes and flushes endpoints; cancels transfers. Begin with
// ohci_dispatch_request, to which c_node::send_request hands each request. The other way in is ohci_cancel_request. Transfers
// and isochronous endpoints have files of their own.
// A request that still waits in a queue of ours can be canceled at once. But the descriptors of an endpoint must not be changed
// while the controller may be using them. So a request that takes some away first pauses the endpoint (ohci_pause_endpoint) and
// goes into a list of the host: `canceled`, `flushed` or `closed`. When the frame is over, ohci_interrupt_dpc calls
// ohci_finish_canceled, ohci_finish_flushed and ohci_finish_closed, which do the work.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

// Takes an endpoint out of the free list and returns it; 0 if the list is empty.
// @retail 0x40d73c
s_endpoint *__stdcall ohci_take_endpoint()
{
	s_endpoint *endpoint = g_host_memory.endpoints;
	if (endpoint != 0)
		g_host_memory.endpoints = endpoint->next;
	return endpoint;
}

// Opens a control, bulk or interrupt endpoint and puts it into `endpoint` of the request. Returns 0, k_usb_no_bandwidth if a
// frame would be too full, or k_usb_no_memory if no endpoint is free. `endpoint` is 0 after the first of these errors, but stays
// as it was after the second. The controller skips the endpoint until there is something to do.
// @retail 0x40d74f
long __fastcall ohci_open_endpoint(s_host *host, s_request *request)
{
	long result = 0;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	s_endpoint *endpoint = ohci_take_endpoint();
	if (endpoint == 0)
		result = k_usb_no_memory;
	else
	{
		memset(endpoint, 0, sizeof(*endpoint));
		endpoint->address = PHYSICAL(endpoint);
		endpoint->type = request->open.type;
		endpoint->interval = request->open.interval;
		endpoint->bandwidth = usb_bus_time(request->open.packet_size, endpoint->type, request->open.low_speed);
		endpoint->control.device_address = request->open.device_address;
		endpoint->control.endpoint_number = request->open.endpoint_address;
		if (endpoint->type == k_endpoint_control)
			endpoint->control.direction = k_direction_setup;    // means that each descriptor has a direction of its own
		else
			endpoint->control.direction = request->open.endpoint_address & k_endpoint_in ? k_direction_in : k_direction_out;
		endpoint->control.low_speed = request->open.low_speed;
		endpoint->control.skip = 1;
		endpoint->control.isochronous = 0;
		endpoint->control.packet_size = request->open.packet_size;
		endpoint->next_address = 0;
		endpoint->head = 0;
		endpoint->tail = 0;
		// the endpoint goes on with the packet, DATA0 or DATA1, that was next when it was closed the last time
		if (request->open.toggle != 0)
		{
			if (toggle_bit(endpoint) & *request->open.toggle)
				endpoint->head = k_head_data1;
		}
		if (endpoint->type != k_endpoint_control && endpoint->type != k_endpoint_bulk)
			result = ohci_link_periodic_endpoint(host, endpoint);
		else
			ohci_link_endpoint(host, endpoint);
		if (result >= 0)
			request->endpoint = endpoint;
		else
		{
			request->endpoint = 0;
			free_endpoint(endpoint);
		}
	}
	request->status = result;
	KfLowerIrql(irql);
	return result;
}

// Puts the state of an endpoint, k_endpoint_state_halted and k_endpoint_state_busy, into `state` of the request. Always returns
// 0.
// @retail 0x40d8c3
long __fastcall ohci_get_endpoint_state(s_host *, s_request *request)
{
	s_endpoint *endpoint = (s_endpoint *)request->endpoint;
	request->state = endpoint->head & k_head_halted;
	if (endpoint->pending || endpoint->running)
		request->state |= k_endpoint_state_busy;
	return 0;
}

// Clears the halt of an endpoint, unless `state` of the request has k_endpoint_state_halted, and sets the next packet to DATA0 or
// DATA1 if `state` has one of these. Always returns 0. This changes only our side; the halt in the device is cleared with a
// request to it.
// @retail 0x40d8e4
long __fastcall ohci_set_endpoint_state(s_host *, s_request *request)
{
	s_endpoint *endpoint = (s_endpoint *)request->endpoint;
	dword state = request->state;
	if (state & k_endpoint_state_data0)
		endpoint->head &= ~k_head_data1;
	if (state & k_endpoint_state_data1)
		endpoint->head |= k_head_data1;
	if (!(state & k_endpoint_state_halted) && endpoint->head & k_head_halted)
		endpoint->head &= ~k_head_halted;
	return 0;
}

// Takes a request out of a queue. The request must be in it, because nothing stops the search at the end. (A macro and not a
// function, because with pointers to the two ends of the queue the compiler makes other code.)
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

// Cancels all requests of an endpoint that still wait in a queue and finishes them with k_usb_canceled before it returns.
// @retail 0x40d9b3
void __fastcall ohci_cancel_queued_requests(s_host *host, s_endpoint *endpoint)
{
	if (endpoint->pending)
	{
		s_request **link, **end;
		s_request *request;
		// The last request that stays in the queue. A mistake of the original: this has no value if none stays, and then *end gets whatever
		// stands there. For bulk and control requests that does no harm, because a new request looks only at the first entry to see whether the
		// queue is empty. But ohci_queue_interrupt_request looks at the end, so after a flush an interrupt endpoint would use a wrong pointer.
		s_request *last_kept;
		switch (endpoint->type)
		{
		case k_endpoint_interrupt:
			link = &endpoint->queue;
			end = &endpoint->queue_end;
			break;
		case k_endpoint_bulk:
			link = &host->bulk_queue;
			end = &host->bulk_queue_end;
			break;
		case k_endpoint_control:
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
				request->status = k_usb_canceled;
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

// Makes the controller skip an endpoint and asks for an interrupt at the start of the next frame, from which on the controller
// surely leaves the endpoint alone. If other interrupts wait for ohci_interrupt_dpc already, the endpoint has to rest for one
// frame more. Each pause needs a resume_endpoint (ohci_interrupt.cpp), unless the endpoint is closed.
// @retail 0x40da29
void __fastcall ohci_pause_endpoint(s_host *host, s_endpoint *endpoint)
{
	endpoint->pauses++;
	if (!(endpoint->flags & k_endpoint_paused))
	{
		endpoint->control.skip = 1;
		endpoint->frame = ohci_current_frame(host) + 1;
		if (host->interrupts != 0)
			endpoint->flags |= k_endpoint_frame_more;
		host->registers->interrupt_status = k_interrupt_frame;
		host->registers->interrupt_enable = k_interrupt_frame;
		endpoint->flags |= k_endpoint_paused;
	}
}

// Switches off the interrupts of the controller and the controller itself. The kernel calls this when the console restarts or is
// switched off.
// @retail 0x40da66
extern "C" void __stdcall ohci_shut_down(HAL_SHUTDOWN_REGISTRATION *registration)
{
	s_host *host = CONTAINING_RECORD(registration, s_host, shutdown);
	KIRQL irql = KfRaiseIrql(g_host_memory.interrupts[host->index].Irql);
	host->registers->interrupt_disable = k_interrupts_at_start;
	host->registers->control = k_control_ratio;     // with k_state_reset
	KfLowerIrql(irql);
}

// Cancels a transfer. If it still waits in a queue, this finishes it with k_usb_canceled and returns 0. If the controller has it
// already, this returns k_usb_canceling; ohci_finish_canceled finishes the transfer after the frame, unless it ends by itself
// before that. The result is k_usb_canceling, too, if the transfer is being canceled already or its endpoint is being closed,
// and k_usb_failed for an endpoint of a type that has no queue.
// @retail 0x40daa1
long __stdcall ohci_cancel_request(s_host *host, s_request *request)
{
	if (request->flags & k_request_is_canceled)
		return k_usb_canceling;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	s_endpoint *endpoint = (s_endpoint *)request->endpoint;
	long result;
	if (endpoint->flags & k_endpoint_closing)
		result = k_usb_canceling;
	else if (request->flags & k_request_is_queued)
	{
		switch (endpoint->type)
		{
		case k_endpoint_control:
			ohci_unlink_control_request(host, request);
			break;
		case k_endpoint_bulk:
			ohci_unlink_bulk_request(host, request);
			break;
		case k_endpoint_interrupt:
			ohci_unlink_interrupt_request(endpoint, request);
			break;
		default:
			result = k_usb_failed;
			goto done;
		}
		endpoint->pending--;
		request->flags |= k_request_is_canceled;
		request->status = k_usb_canceled;
		usb_finish_request(request);
		result = 0;
	}
	else
	{
		// the controller has it
		request->flags |= k_request_is_canceled;
		request->queued = host->canceled;
		host->canceled = request;
		ohci_pause_endpoint(host, endpoint);
		result = k_usb_canceling;
	}
done:
	KfLowerIrql(irql);
	return result;
}

// Begins to close an endpoint: cancels its requests that wait in a queue and takes it out of the controller's lists.
// ohci_finish_closed does the rest after the frame and finishes this request. Always returns k_usb_pending.
// @retail 0x40db58
long __fastcall ohci_close_endpoint(s_host *host, s_request *request)
{
	s_endpoint *endpoint = (s_endpoint *)request->endpoint;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	endpoint->flags |= k_endpoint_closing;
	ohci_cancel_queued_requests(host, endpoint);
	if (endpoint->type != k_endpoint_control && endpoint->type != k_endpoint_bulk)
		ohci_unlink_periodic_endpoint(host, endpoint);
	else
		ohci_unlink_endpoint(host, endpoint);
	ohci_pause_endpoint(host, endpoint);
	request->close.link = host->closed;
	host->closed = request;
	KfLowerIrql(irql);
	return k_usb_pending;
}

// Cancels all requests of an endpoint, but leaves it open. Requests that wait in a queue are finished at once, and if there are
// no others this returns 0. If the controller has some, this returns k_usb_pending; ohci_finish_flushed cancels them after the
// frame and then finishes this request. Nothing in this library flushes an endpoint.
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
		result = k_usb_pending;
	}
	KfLowerIrql(irql);
	return result;
}

// Hands a request to the function that carries it out and returns the status. Unless that is k_usb_pending or k_usb_canceling,
// the request is over: this puts the status into it and calls its callback. As in the original the functions that attach a buffer
// to an isochronous endpoint, start it and stop it have done the same already, so that a callback is called twice. The headset,
// the only user of these requests, gives none with them; it never stops an endpoint.
// @retail 0x40dc12
long __stdcall ohci_dispatch_request(s_host *host, s_request *request)
{
	long result;
	switch (request->function)
	{
	case k_usb_open:
		result = ohci_open_endpoint(host, request);
		break;
	case k_usb_get_state:
		result = ohci_get_endpoint_state(host, request);
		break;
	case k_usb_set_state:
		result = ohci_set_endpoint_state(host, request);
		break;
	case k_usb_get_frame:
		request->state = ohci_current_frame(host);
		result = 0;
		break;
	case k_usb_open_isochronous:
		result = ohci_open_isochronous(host, request);
		break;
	case k_usb_attach_buffer:
		result = ohci_attach_isochronous_buffer(host, request);
		break;
	case k_usb_start_isochronous:
		result = ohci_start_isochronous(host, request);
		break;
	case k_usb_stop_isochronous:
		result = ohci_stop_isochronous(host, request);
		break;
	case k_usb_control:
	case k_usb_transfer:
		result = ohci_transfer(host, request);
		break;
	case k_usb_close:
		result = ohci_close_endpoint(host, request);
		break;
	case k_usb_flush:
		result = ohci_flush_endpoint(host, request);
		break;
	case k_usb_close_isochronous:
		result = ohci_close_isochronous(host, request);
		break;
	default:
		result = k_usb_unknown_function;
		break;
	}
	if (!IS_PENDING(result))
	{
		request->status = result;
		usb_finish_request(request);
	}
	return result;
}
