// Host controller: transfers. Begin with ohci_transfer, which puts a request into the queue for its kind. The functions
// ohci_start_control_requests, ohci_start_bulk_requests and ohci_start_interrupt_requests take requests out of the queues as
// long as there are descriptors for them, and ohci_start_request builds the descriptors and hands them to the controller. They
// come back in ohci_interrupt.cpp.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"


#define k_control_extra_descriptors 3     // the setup packet, its 8 bytes, which lie in a descriptor of their own, and the status packet
#define k_interrupt_descriptors_most 3    // that an interrupt endpoint may have at a time
#define k_tag_setup_bytes 0xfe            // s_transfer_descriptor::allocation_tag, less the number of the host

// Puts a request at the end of a queue, which has its first and its last request and is linked by `queued`.
#define APPEND_REQUEST(first, last, request) \
	if ((first) != 0) \
		(last)->queued = (request); \
	else \
		(first) = (request); \
	(last) = (request);

// Takes the first request, which is `request`, out of a queue.
#define DROP_FIRST_REQUEST(first, last, request) \
	(first) = (request)->queued; \
	if ((first) == 0) \
		(last) = 0;

// Starts the requests of a queue, the first one first, as long as `reserve` gives descriptors for the next one.
#define START_REQUESTS(host, first, last, reserve) \
	while ((first) != 0) \
	{ \
		s_request *request = (first); \
		if (!reserve(request->descriptors_needed)) \
			break; \
		DROP_FIRST_REQUEST(first, last, request) \
		ohci_start_request(host, (s_endpoint *)request->endpoint, request); \
	}

// Returns how many descriptors a request needs: one for each packet of data, and three more for a control request. For a bulk
// or interrupt request without data that is 0, but ohci_start_request cannot do without a descriptor there: such a request must
// not be made.
// @retail 0x40ff20
dword __fastcall ohci_count_descriptors(s_request *request, s_endpoint *endpoint)
{
	dword count = 0;
	word packet_size = (word)endpoint->control.packet_size;
	if (request->length != 0)
	{
		count = request->length / packet_size;
		if (request->length % packet_size)
			count++;
	}
	if (endpoint->type == k_endpoint_control)
		count += k_control_extra_descriptors;
	return count;
}

// Cuts the next piece off a buffer: up to the end of the page, or all that is left. Returns the physical address where the
// piece begins and puts its size into `count`. `buffer` moves behind the piece, and `left` becomes what is left after it.
// @retail 0x40ff52
dword __fastcall ohci_next_page_piece(byte **buffer, dword *left, dword *count)
{
	dword address = MmGetPhysicalAddress(*buffer);
	*count = PAGE_SIZE - ((dword)*buffer & k_page_offset);
	if (*count > *left)
		*count = *left;
	*left -= *count;
	*buffer += *count;
	return address;
}

// Cuts a request into descriptors and hands them to the controller. The descriptors must have been counted and reserved before;
// nothing can fail here. A packet may cross from one page to the next, which may lie anywhere in memory: it still gets one
// descriptor, with the address of its first and of its last byte.
// @retail 0x40ff8c
void __fastcall ohci_start_request(s_host *host, s_endpoint *endpoint, s_request *request)
{
	dword packet_size = endpoint->control.packet_size;
	dword left = request->length;
	dword count = 0;
	byte toggle = 0;
	byte index = (byte)host->index;       // marks the descriptors as taken for this host
	dword rest_address = 0;
	dword rest = 0;
	s_transfer_descriptor *last = 0;
	s_transfer_descriptor *descriptor;
	// The request leaves the queue. Its first descriptor is the unused one at the end of the endpoint's list; the first request of an
	// endpoint takes a new one.
	endpoint->pending--;
	endpoint->running++;
	request->flags = request->flags & ~k_request_is_queued | k_request_is_started;
	if (endpoint->tail != 0)
		descriptor = VIRTUAL(s_transfer_descriptor, endpoint->tail);
	else
	{
		descriptor = ohci_take_descriptor(index);
		endpoint->head = LINK_ADDRESS(descriptor->address) | endpoint->head & k_link_flags;
	}
	// The setup packet of a control request. Its 8 bytes are copied into a second descriptor, because they must lie in memory that the
	// controller can read.
	s_transfer_descriptor *first = descriptor;
	if (endpoint->type == k_endpoint_control)
	{
		s_transfer_descriptor *setup = ohci_take_descriptor(k_tag_setup_bytes - index);
		((dword *)setup)[0] = ((dword *)&request->setup)[0];
		((dword *)setup)[1] = ((dword *)&request->setup)[1];
		descriptor = ohci_take_descriptor(index);
		toggle = k_toggle_data0;
		first->control.condition = k_condition_not_accessed;
		first->control.toggle = k_toggle_data0;
		first->control.delay = k_delay_no_interrupt;
		first->control.errors = 0;
		first->control.direction = k_direction_setup;
		first->control.rounding = 0;
		first->buffer = setup->address;
		first->next = descriptor->address;
		first->end = setup->address + sizeof(s_setup) - 1;
		first->endpoint = endpoint;
		first->flags = 0;
		first->kind = k_kind_setup;
		first->length = 0;
		first->request = request;
	}
	// The data: one descriptor for each packet, page by page. What is left at the end of a page and does not fill a packet, `rest` bytes at
	// `rest_address`, waits for the next page. (`left` is asked twice for the compiler: one `if` around all of it makes other code.)
	{
		byte *buffer;
		if (left != 0)
		{
			MmLockUnlockBufferPages(request->buffer, left, 0);
			buffer = (byte *)request->buffer;
		}
		else
			request->direction = k_direction_out;
		if (left != 0)
		{
			do
			{
				// `count` bytes at `address`
				dword address = ohci_next_page_piece(&buffer, &left, &count);
				while (count + rest >= packet_size || count != 0 && left == 0)
				{
					if (rest != 0)
					{
						// a packet that crosses from the last page into this one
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
					descriptor->control.condition = k_condition_not_accessed;
					descriptor->control.rounding = 0;
					toggle ^= 1;          // of a control request: DATA1, DATA0 and so on; else it stays below 2: as the endpoint says
					descriptor->control.toggle = toggle;
					descriptor->endpoint = endpoint;
					descriptor->flags = 0;
					descriptor->kind = k_kind_data;
					descriptor->control.delay = k_delay_no_interrupt;
					descriptor->control.direction = request->direction;
					descriptor->control.errors = 0;
					descriptor->request = request;
					last = descriptor;
					descriptor = ohci_take_descriptor(index);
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
	// The status packet of a control request, which goes against the direction of the data. Only the last descriptor reports its end.
	if (endpoint->type == k_endpoint_control)
	{
		descriptor->control.rounding = 0;
		descriptor->control.direction = request->direction == k_direction_in ? k_direction_out : k_direction_in;
		descriptor->control.delay = request->interrupt_delay;
		descriptor->control.toggle = k_toggle_data1;
		descriptor->control.errors = 0;
		descriptor->control.condition = k_condition_not_accessed;
		descriptor->buffer = 0;
		descriptor->end = 0;
		descriptor->endpoint = endpoint;
		descriptor->flags = k_last_of_request;
		descriptor->kind = k_kind_status;
		descriptor->request = request;
		descriptor->length = 0;
		last = descriptor;
		descriptor = ohci_take_descriptor(index);
		last->next = descriptor->address;
	}
	else
	{
		last->control.delay = request->interrupt_delay;
		last->flags = k_last_of_request;
	}
	// One more descriptor, unused, is the new end of the list. As soon as `tail` has its address the controller may use the ones before it.
	// `length` counts from now on what was moved.
	descriptor->kind = k_kind_tail;
	request->locked_bytes = (word)request->length;
	request->length = 0;
	endpoint->tail = descriptor->address;
	if (endpoint->pauses == 0)
		endpoint->control.skip = 0;
	if (endpoint->type == k_endpoint_control)
		host->registers->command_status = k_command_control_filled;
	else if (endpoint->type == k_endpoint_bulk)
		host->registers->command_status = k_command_bulk_filled;
}

// Starts the requests that wait at an interrupt endpoint, the first one first, as long as the next one fits into the
// k_interrupt_descriptors_most descriptors that the endpoint may have at a time.
// @retail 0x41028a
void __fastcall ohci_start_interrupt_requests(s_host *host, s_endpoint *endpoint)
{
	while (endpoint->queue != 0)
	{
		s_request *request = endpoint->queue;
		if (endpoint->used + request->descriptors_needed > k_interrupt_descriptors_most)
			break;
		DROP_FIRST_REQUEST(endpoint->queue, endpoint->queue_end, request)
		endpoint->used += request->descriptors_needed;
		ohci_start_request(host, endpoint, request);
	}
}

// Starts the bulk requests that wait, the first one first, as long as there are descriptors for the next one.
// @retail 0x4102dd
void __fastcall ohci_start_bulk_requests(s_host *host)
{
	START_REQUESTS(host, host->bulk_queue, host->bulk_queue_end, ohci_reserve_bulk_descriptors)
}

// Starts the control requests that wait, the first one first, as long as there are descriptors for the next one.
// @retail 0x41032a
void __fastcall ohci_start_control_requests(s_host *host)
{
	START_REQUESTS(host, host->control_queue, host->control_queue_end, ohci_reserve_control_descriptors)
}

// Puts an interrupt request into the queue of its endpoint, starts what can be started, and returns k_usb_pending. A request
// that could never be started is refused with k_usb_too_long.
// @retail 0x410377
long __fastcall ohci_queue_interrupt_request(s_host *host, s_endpoint *endpoint, s_request *request)
{
	if (request->descriptors_needed > k_interrupt_descriptors_most)
		return k_usb_too_long;
	if (endpoint->queue_end != 0)
		endpoint->queue_end->queued = request;
	else
		endpoint->queue = request;
	endpoint->queue_end = request;
	ohci_start_interrupt_requests(host, endpoint);
	return k_usb_pending;
}

// Puts a bulk request into the queue, starts what can be started, and returns k_usb_pending. A request that could never be
// started is refused with k_usb_too_long.
// @retail 0x4103aa
long __fastcall ohci_queue_bulk_request(s_host *host, s_request *request)
{
	if (request->descriptors_needed > g_host_memory.bulk_limit)
		return k_usb_too_long;
	APPEND_REQUEST(host->bulk_queue, host->bulk_queue_end, request)
	ohci_start_bulk_requests(host);
	return k_usb_pending;
}

// Puts a control request into the queue, starts what can be started, and returns k_usb_pending. A request that could never be
// started is refused with k_usb_too_long.
// @retail 0x4103e6
long __fastcall ohci_queue_control_request(s_host *host, s_request *request)
{
	if (request->descriptors_needed > g_host_memory.control_limit)
		return k_usb_too_long;
	APPEND_REQUEST(host->control_queue, host->control_queue_end, request)
	ohci_start_control_requests(host);
	return k_usb_pending;
}

// Queues a control, bulk or interrupt transfer and returns k_usb_pending; the callback tells the end. Returns k_usb_too_long
// for a request that needs more descriptors than its kind may have, and k_usb_failed for another type of endpoint; such a
// request is not queued.
// @retail 0x410422
long __fastcall ohci_transfer(s_host *host, s_request *request)
{
	s_endpoint *endpoint = (s_endpoint *)request->endpoint;
	request->descriptors_needed = (word)ohci_count_descriptors(request, endpoint);
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	endpoint->pending++;
	request->queued = 0;
	request->flags = k_request_is_queued;
	long result;
	switch (endpoint->type)
	{
	case k_endpoint_control:
		result = ohci_queue_control_request(host, request);
		break;
	case k_endpoint_bulk:
		result = ohci_queue_bulk_request(host, request);
		break;
	case k_endpoint_interrupt:
		result = ohci_queue_interrupt_request(host, endpoint, request);
		break;
	default:
		result = k_usb_failed;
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
