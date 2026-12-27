// Host controller: isochronous endpoints. Each is one block of memory: a ring of descriptors followed by the endpoint. Begin with
// ohci_attach_isochronous_buffer: a buffer with up to eight packets, one for each frame, takes the next descriptor of the ring.
// ohci_start_isochronous gives all attached buffers their frames, and ohci_isochronous_done hears when the controller is through with one.
// An endpoint that repeats plays the same full ring again and again; otherwise each buffer is used once.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"
#include "layout_checks.h"

#define PHYSICAL(p) ((dword)(p) - g_host_memory.to_physical)
#define ADDRESS(x) ((x) & ~k_link_flags)

#define k_packet_not_accessed 0xe000      // the bits above the offset of a packet, before the controller has been there
#define k_start_ahead_most 0x400          // so many frames after the next one an endpoint may start at most
#define k_frames_after_stop 2             // after so many frames the controller is surely done with a stopped endpoint

// lets the kernel move the pages of a buffer again: one, or two if it crosses a page
__forceinline void unlock_pages(s_isochronous_descriptor *descriptor)
{
	MmLockUnlockPhysicalPage(descriptor->buffer, 1);
	if ((descriptor->buffer ^ descriptor->end) & ~k_page_offset)
		MmLockUnlockPhysicalPage(descriptor->end, 1);
}

// What the callback of a buffer gets. After the transfer an offset has become the status of its packet: the condition in the high four
// bits, below it the number of bytes.
struct s_isochronous_result { dword condition; dword count; word offsets[8]; };
CHECK_SIZE(s_isochronous_result, 0x18);

// Opens an isochronous endpoint with its ring of descriptors and puts it into `endpoint` of the request. k_usb_no_memory if all blocks are
// in use, k_usb_no_bandwidth if the frame would be too full. The endpoint does not run yet.
// @retail 0x40f878
long __fastcall ohci_open_isochronous(s_host *host, s_request *request)
{
	long result;
	dword count = g_host_memory.ring_size;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	void *block = ohci_take_isochronous_block();
	if (block == 0)
		result = k_usb_no_memory;
	else
	{
		memset(block, 0, count * sizeof(s_isochronous_descriptor) + sizeof(s_endpoint));
		s_endpoint *endpoint = (s_endpoint *)((s_isochronous_descriptor *)block + count);
		endpoint->descriptors = (s_isochronous_descriptor *)block;
		endpoint->address = PHYSICAL(endpoint);
		endpoint->type = k_endpoint_isochronous;
		endpoint->interval = 1;
		endpoint->bandwidth = usb_bus_time(request->open_isochronous.packet_size, k_endpoint_isochronous, 0);
		endpoint->limit = (byte)count;
		endpoint->flags = request->open_isochronous.repeat & k_endpoint_repeats;
		endpoint->control.address = request->open_isochronous.address;
		endpoint->control.number = request->open_isochronous.number;
		endpoint->control.direction = request->open_isochronous.number & k_endpoint_in ? k_direction_in : k_direction_out;
		endpoint->control.low_speed = 0;
		endpoint->control.skip = 1;
		endpoint->control.isochronous = 1;
		endpoint->control.packet_size = request->open_isochronous.packet_size;
		endpoint->tail = PHYSICAL(endpoint->descriptors);
		endpoint->head = ADDRESS(endpoint->tail) | endpoint->head & k_link_flags;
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
		result = ohci_link_periodic_endpoint(host, endpoint);
		if (result >= 0)
			request->endpoint = endpoint;
		else
		{
			request->endpoint = 0;
			*(void **)block = g_host_memory.isochronous_endpoints;
			g_host_memory.isochronous_endpoints = block;
		}
	}
	request->status = result;
	KfLowerIrql(irql);
	return result;
}

// Closes an isochronous endpoint. Always returns k_usb_pending: at the end of the frame ohci_free_isochronous does the rest. The callbacks of
// buffers that are still attached are not called.
// @retail 0x40fa25
long __fastcall ohci_close_isochronous(s_host *host, s_request *request)
{
	s_endpoint *endpoint = (s_endpoint *)request->endpoint;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	ohci_unlink_periodic_endpoint(host, endpoint);
	ohci_pause_endpoint(host, endpoint);
	request->close.link = host->closed;
	host->closed = request;
	KfLowerIrql(irql);
	return k_usb_pending;
}

// The controller has left an isochronous endpoint that is to be closed: unlocks the buffers that are left, frees the block and finishes the
// request.
// @retail 0x40fa69
void __fastcall ohci_free_isochronous(s_host *, s_request *request)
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
	*(void **)block = g_host_memory.isochronous_endpoints;
	g_host_memory.isochronous_endpoints = block;
	request->status = 0;
	usb_finish_request(request);
}

// Puts a buffer with 1 to 8 packets into the ring; the number is not checked. If the endpoint runs, the buffer gets the frames behind the
// buffers before it, or the next frames if there are none. This request is over at once, with k_usb_ring_full if there is no place; when the
// controller is through with the buffer, the function in the buffer record is called.
// @retail 0x40faf2
long __fastcall ohci_attach_isochronous_buffer(s_host *host, s_request *request)
{
	long result = 0;
	s_endpoint *endpoint = (s_endpoint *)request->endpoint;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (endpoint->limit == endpoint->attached)
		result = k_usb_ring_full;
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
		dword offset = (dword)buffer->data & k_page_offset;
		dword start = offset;
		for (dword i = 0; i < buffer->count; i++)
		{
			descriptor->offsets[i] = (word)offset | k_packet_not_accessed;
			offset += buffer->lengths[i];
		}
		dword length = offset - start;
		MmLockUnlockBufferPages(buffer->data, length, 0);
		descriptor->buffer = MmGetPhysicalAddress(buffer->data);
		descriptor->end = MmGetPhysicalAddress(buffer->data + length - 1);
		if (endpoint->flags & k_endpoint_repeats)
			memcpy(descriptor->saved, descriptor->offsets, sizeof(descriptor->saved));
		if (endpoint->flags & k_endpoint_runs)
		{
			dword frame = ohci_current_frame(host) + 1;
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
	usb_finish_request(request);
	return result;
}

// Starts an isochronous endpoint at a given frame, or at the next one if `at_once` is set. The attached buffers get their frames one after
// the other. Fails with k_usb_already_running, with k_usb_ring_not_full if a ring that repeats has free places, and with k_usb_bad_frame if the
// given frame is over or too far away. Shortly after a stop this may wait for a millisecond, so not every caller may use it then.
// @retail 0x40fc59
long __fastcall ohci_start_isochronous(s_host *host, s_request *request)
{
	long result = 0;
	s_endpoint *endpoint = (s_endpoint *)request->endpoint;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (endpoint->flags & k_endpoint_runs)
	{
		result = k_usb_already_running;
		goto done;
	}
	dword frame;
	frame = ohci_current_frame(host);
	if (endpoint->flags & k_endpoint_stopped)
	{
		endpoint->flags &= ~k_endpoint_stopped;
		if (endpoint->frame == frame)
		{
			KfLowerIrql(irql);
			LARGE_INTEGER delay;
			delay.QuadPart = -MILLISECONDS(1);
			KeDelayExecutionThread(KernelMode, 0, &delay);
			irql = KeRaiseIrqlToDpcLevel();
		}
		frame = ohci_current_frame(host);
	}
	if (endpoint->flags & k_endpoint_repeats && endpoint->limit != endpoint->attached)
	{
		result = k_usb_ring_not_full;
		goto done;
	}
	dword start;
	start = frame + 1;
	if (!(request->start.at_once & 1))
	{
		long ahead = request->start.frame - start;
		if (ahead < 0 || ahead > k_start_ahead_most)
		{
			result = k_usb_bad_frame;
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
	endpoint->flags |= k_endpoint_runs;
	endpoint->next_frame = start;
done:
	KfLowerIrql(irql);
	request->status = result;
	usb_finish_request(request);
	return result;
}

// Lets the controller skip an isochronous endpoint. The attached buffers stay in the ring, and their callbacks are not called; after a new
// start they get new frames. k_usb_not_running if the endpoint is stopped already.
// @retail 0x40fd78
long __fastcall ohci_stop_isochronous(s_host *host, s_request *request)
{
	s_endpoint *endpoint = (s_endpoint *)request->endpoint;
	long result = 0;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (endpoint->flags & k_endpoint_runs)
	{
		endpoint->control.skip = 1;
		endpoint->frame = ohci_current_frame(host) + k_frames_after_stop;
		endpoint->flags = endpoint->flags & ~k_endpoint_runs | k_endpoint_stopped;
	}
	else
		result = k_usb_not_running;
	KfLowerIrql(irql);
	request->status = result;
	usb_finish_request(request);
	return result;
}

// The controller is through with a buffer: links its descriptor to the end of the ring again and calls the callback of the buffer. If the
// endpoint repeats, the buffer stays attached and locked and gets the next frames; otherwise it is given back. The result that the
// callback gets lies on the stack here: it is valid only until the callback returns.
// @retail 0x40fdd2
void __fastcall ohci_isochronous_done(s_host *host, s_isochronous_descriptor *descriptor)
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
	if (endpoint->flags & k_endpoint_repeats)
	{
		dword frame = ohci_current_frame(host) + 1;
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
	// The controller does not use the descriptor at the tail. In a full ring that was the last buffer, which can run from now on; in one
	// with free places the tail stands behind the last buffer already.
	if (link)
		endpoint->tail = address;
	done(&result, context);
}
