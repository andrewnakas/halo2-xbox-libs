// Host controller: transfers. Begin with ohci_transfer, which puts a request into the queue for its kind.
// ohci_start_control_requests, ohci_start_bulk_requests and ohci_start_interrupt_requests take requests out of the queues as
// long as there are descriptors for them. ohci_start_request then fills the descriptors and hands them to the controller; they
// come back in ohci_interrupt.cpp.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

#define k_control_extra_descriptors 3     // the setup packet, its 8 bytes, which lie in a descriptor of their own, and the status packet
#define k_interrupt_descriptors_most 3    // for the requests of one interrupt endpoint at a time; the unused one at the end does not count
#define k_tag_setup_bytes 0xfe            // s_transfer_descriptor::allocation_tag, less the number of the host

// Puts a request at the end of a queue.
#define APPEND_REQUEST(queue, request) \
	if ((queue).first != 0) \
		(queue).last->next = (request); \
	else \
		(queue).first = (request); \
	(queue).last = (request);

// Takes the first request, which is `request`, out of a queue.
#define DROP_FIRST_REQUEST(queue, request) \
	(queue).first = (request)->next; \
	if ((queue).first == 0) \
		(queue).last = 0;

// Starts the requests of a queue in their order, as long as `reserve` gets the descriptors for the next one.
#define START_REQUESTS(host, queue, reserve) \
	while ((queue).first != 0) \
	{ \
		s_request *request = (queue).first; \
		if (!reserve(request->descriptors_needed)) \
			break; \
		DROP_FIRST_REQUEST(queue, request) \
		ohci_start_request(host, (s_endpoint *)request->endpoint, request); \
	}

// Returns how many descriptors have to be reserved for a request: one for each packet of data, and three more for a control
// request. For a bulk or interrupt request without data that is 0, but such a request must not be made: ohci_start_request then
// uses a null pointer. The unused descriptor at the end of each endpoint's list does not count here.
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

// Cuts the next piece off a buffer: up to the end of the page, or all that is left. Returns the physical address of the piece
// and puts its size in bytes into `count`. `buffer` moves on to what follows the piece, and `left` gets the bytes that remain.
// @retail 0x40ff52
dword __fastcall ohci_next_page_piece(byte **buffer, dword *left, dword *count)
{
	dword address = MmGetPhysicalAddress(*buffer);
	*count = PAGE_SIZE - ADDRESS_BITS(*buffer, k_page_offset);
	if (*count > *left)
		*count = *left;
	*left -= *count;
	*buffer += *count;
	return address;
}

// Fills the descriptor of the setup packet of a control request. The 8 bytes of the packet are in the descriptor `setup`; `next`
// is the descriptor for the packet after it.
__forceinline void fill_setup_packet(s_transfer_descriptor *first, s_transfer_descriptor *setup, s_transfer_descriptor *next,
	s_endpoint *endpoint, s_request *request)
{
	first->control.condition = k_condition_not_accessed;
	first->control.toggle = k_toggle_data0;
	first->control.delay = k_delay_no_interrupt;
	first->control.errors = 0;
	first->control.direction = k_direction_setup;
	first->control.rounding = 0;
	first->buffer = setup->address;
	first->next = next->address;
	first->end = setup->address + sizeof(s_setup) - 1;
	first->endpoint = endpoint;
	first->flags = 0;
	first->kind = k_kind_setup;
	first->length = 0;
	first->request = request;
}

// Fills the descriptor of the status packet, which ends a control request and goes against the direction of the data. It is the
// last one of the request, so its end is reported.
__forceinline void fill_status_packet(s_transfer_descriptor *descriptor, s_endpoint *endpoint, s_request *request)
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
}

// Hands the packets of a request to the controller. `unused` is one more descriptor, the new end of the endpoint's list: as soon as `tail`
// has its address, the controller may use those before it. From now on `length` of the request counts the bytes that were moved.
__forceinline void hand_over(s_host *host, s_endpoint *endpoint, s_request *request, s_transfer_descriptor *unused)
{
	unused->kind = k_kind_tail;
	request->locked_bytes = (word)request->length;
	request->length = 0;
	endpoint->tail = unused->address;
	if (endpoint->pauses == 0)
		endpoint->control.skip = 0;
	if (endpoint->type == k_endpoint_control)
		host->registers->command_status = k_command_control_filled;
	else if (endpoint->type == k_endpoint_bulk)
		host->registers->command_status = k_command_bulk_filled;
}

// Cuts a request into packets, fills a descriptor for each and hands them to the controller. The descriptors were counted and
// reserved before, so nothing can fail here; but only a control request may be without data: another one would need `last`, which
// is null then. A packet may cross from one page to the next, which may lie anywhere in physical memory: it still gets one
// descriptor, with the address of its first and of its last byte.
// @retail 0x40ff8c
void __fastcall ohci_start_request(s_host *host, s_endpoint *endpoint, s_request *request)
{
	dword packet_size = endpoint->control.packet_size;
	dword left = request->length;         // bytes of the buffer after the current page
	dword page_left = 0;                  // bytes in the current page
	byte toggle = 0;
	byte index = (byte)host->index;       // marks the descriptors as taken for this host
	dword begun_address = 0;              // where a packet begins that goes on from the page before into this one
	dword begun = 0;                      // how many of its bytes lie there, 0 if there is no such packet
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
		fill_setup_packet(first, setup, descriptor, endpoint, request);
	}
	// The data: one descriptor for each packet, page by page. What remains at the end of a page and does not fill a packet, `begun` bytes
	// at `begun_address`, waits for the next page.
	byte *buffer;
	if (left != 0)
	{
		MmLockUnlockBufferPages(request->buffer, left, 0);
		buffer = (byte *)request->buffer;
	}
	else
		request->direction = k_direction_out;
	while (left != 0)
	{
		dword address = ohci_next_page_piece(&buffer, &left, &page_left);     // moves through the page with page_left
		while (page_left + begun >= packet_size || page_left != 0 && left == 0)
		{
			if (begun != 0)
			{
				// a packet that crosses from the last page into this one
				dword take = packet_size - begun;
				descriptor->buffer = begun_address;
				if (page_left < take)
					take = page_left;
				descriptor->length = (byte)(begun + take);
				address += take;
				page_left -= take;
				begun = 0;
			}
			else
			{
				descriptor->buffer = address;
				if (page_left < packet_size)
				{
					descriptor->length = (byte)page_left;
					address += page_left;
					page_left = 0;
				}
				else
				{
					descriptor->length = (byte)packet_size;
					address += packet_size;
					page_left -= packet_size;
				}
			}
			descriptor->end = address - 1;
			descriptor->control.condition = k_condition_not_accessed;
			descriptor->control.rounding = 0;
			toggle ^= 1;          // for a control request DATA1, DATA0 and so on; for others it stays below 2: as the endpoint says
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
		begun_address = address;
		begun = page_left;
	}
	if (last != 0 && request->short_ok)
		last->control.rounding = 1;
	// The last packet: that of a control request is the status packet. Only the last descriptor of a request asks for an interrupt, and
	// ends the request.
	if (endpoint->type == k_endpoint_control)
	{
		fill_status_packet(descriptor, endpoint, request);
		last = descriptor;
		descriptor = ohci_take_descriptor(index);
		last->next = descriptor->address;
	}
	else
	{
		last->control.delay = request->interrupt_delay;
		last->flags = k_last_of_request;
	}
	hand_over(host, endpoint, request, descriptor);
}

// Starts the requests that wait at an interrupt endpoint, in their order, as long as the next one fits into the
// k_interrupt_descriptors_most descriptors that the requests of the endpoint may have at a time.
// @retail 0x41028a
void __fastcall ohci_start_interrupt_requests(s_host *host, s_endpoint *endpoint)
{
	while (endpoint->queue.first != 0)
	{
		s_request *request = endpoint->queue.first;
		if (endpoint->used + request->descriptors_needed > k_interrupt_descriptors_most)
			break;
		DROP_FIRST_REQUEST(endpoint->queue, request)
		endpoint->used += request->descriptors_needed;
		ohci_start_request(host, endpoint, request);
	}
}

// Starts the bulk requests that wait, in their order, as long as there are descriptors for the next one.
// @retail 0x4102dd
void __fastcall ohci_start_bulk_requests(s_host *host)
{
	START_REQUESTS(host, host->bulk_queue, ohci_reserve_bulk_descriptors)
}

// Starts the control requests that wait, in their order, as long as there are descriptors for the next one.
// @retail 0x41032a
void __fastcall ohci_start_control_requests(s_host *host)
{
	START_REQUESTS(host, host->control_queue, ohci_reserve_control_descriptors)
}

// Puts an interrupt request into the queue of its endpoint, starts what can be started and returns k_usb_pending. If the request
// needs more descriptors than it could ever get, it is not queued, and the result is k_usb_too_long. Unlike APPEND_REQUEST this asks
// the last entry whether the queue is empty; ohci_cancel_queued_requests says when that goes wrong.
// @retail 0x410377
long __fastcall ohci_queue_interrupt_request(s_host *host, s_endpoint *endpoint, s_request *request)
{
	if (request->descriptors_needed > k_interrupt_descriptors_most)
		return k_usb_too_long;
	if (endpoint->queue.last != 0)
		endpoint->queue.last->next = request;
	else
		endpoint->queue.first = request;
	endpoint->queue.last = request;
	ohci_start_interrupt_requests(host, endpoint);
	return k_usb_pending;
}

// Puts a bulk request into the queue, starts what can be started and returns k_usb_pending. If the request needs more descriptors
// than it could ever get, it is not queued, and the result is k_usb_too_long.
// @retail 0x4103aa
long __fastcall ohci_queue_bulk_request(s_host *host, s_request *request)
{
	if (request->descriptors_needed > g_host_memory.bulk_limit)
		return k_usb_too_long;
	APPEND_REQUEST(host->bulk_queue, request)
	ohci_start_bulk_requests(host);
	return k_usb_pending;
}

// Puts a control request into the queue, starts what can be started and returns k_usb_pending. If the request needs more
// descriptors than it could ever get, it is not queued, and the result is k_usb_too_long.
// @retail 0x4103e6
long __fastcall ohci_queue_control_request(s_host *host, s_request *request)
{
	if (request->descriptors_needed > g_host_memory.control_limit)
		return k_usb_too_long;
	APPEND_REQUEST(host->control_queue, request)
	ohci_start_control_requests(host);
	return k_usb_pending;
}

// Queues a control, bulk or interrupt transfer and returns k_usb_pending; the callback tells when it has ended. Only a control
// transfer may be without data, which is not checked (ohci_start_request). Returns k_usb_too_long for a request that needs more
// descriptors than its kind may have, and k_usb_failed for an endpoint of another type; then nothing is queued.
// @retail 0x410422
long __fastcall ohci_transfer(s_host *host, s_request *request)
{
	s_endpoint *endpoint = (s_endpoint *)request->endpoint;
	request->descriptors_needed = (word)ohci_count_descriptors(request, endpoint);
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	endpoint->pending++;
	request->next = 0;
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
