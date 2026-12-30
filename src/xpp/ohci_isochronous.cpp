// Host controller: isochronous endpoints. Each is one block of memory: a ring of descriptors with the endpoint after it. Begin
// with ohci_attach_isochronous_buffer: a buffer with up to eight packets, one for each frame, gets the next descriptor of the
// ring. ohci_start_isochronous gives the attached buffers their frames, and ohci_isochronous_done takes a buffer back when the
// controller is done with it. An endpoint that repeats plays the same full ring again and again; otherwise each buffer is used
// once.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"
#include "layout_checks.h"

#define k_packet_not_accessed 0xe000      // k_condition_not_accessed in the high four bits; the lowest of them also belongs to the offset of a packet
#define k_start_ahead_most 0x400          // how many frames after the next one an endpoint may start at most
#define k_frames_after_stop 2             // the frames after which the controller surely leaves a stopped endpoint alone

// Lets the kernel move the pages of a buffer again: one, or two if it crosses from one to the next.
__forceinline void unlock_pages(s_isochronous_descriptor *descriptor)
{
	MmLockUnlockPhysicalPage(descriptor->buffer, 1);
	if ((descriptor->buffer ^ descriptor->end) & ~k_page_offset)
		MmLockUnlockPhysicalPage(descriptor->end, 1);
}

// What the callback of a buffer gets: the condition of the whole descriptor, the number of its packets and the status of each. That
// has the condition of the packet in the high four bits, k_condition_good and so on, and the number of its bytes below them.
struct s_isochronous_result { dword condition; dword count; word status[k_isochronous_packets_most]; };
CHECK_SIZE(s_isochronous_result, 0x18);

// Opens an isochronous endpoint with its ring of descriptors and puts it into `endpoint` of the request. It does not run yet.
// Returns 0, k_usb_no_memory if all blocks are in use, or k_usb_no_bandwidth if a frame would be too full.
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
		endpoint->ring_size = (byte)count;
		endpoint->flags = request->open_isochronous.repeat & k_endpoint_repeats;
		endpoint->control.device_address = request->open_isochronous.device_address;
		endpoint->control.endpoint_number = request->open_isochronous.endpoint_address;
		endpoint->control.direction = request->open_isochronous.endpoint_address & k_endpoint_in ? k_direction_in : k_direction_out;
		endpoint->control.low_speed = 0;
		endpoint->control.skip = 1;
		endpoint->control.isochronous = 1;
		endpoint->control.packet_size = request->open_isochronous.packet_size;
		// the ring; it is empty, so head and tail are the same
		endpoint->tail = PHYSICAL(endpoint->descriptors);
		endpoint->head = LINK_ADDRESS(endpoint->tail) | endpoint->head & k_link_flags;
		byte i;
		for (i = 0; i < count; i++)
		{
			dword next = PHYSICAL(&endpoint->descriptors[i + 1]);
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
			free_isochronous_block(block);
		}
	}
	request->status = result;
	KfLowerIrql(irql);
	return result;
}

// Begins to close an isochronous endpoint and returns k_usb_pending; ohci_free_isochronous does the rest after the frame. A buffer
// that the controller finishes before that still comes back; for those that are attached then no callback is called.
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

// Ends the closing of an isochronous endpoint: unlocks the buffers that are still attached, frees the block and finishes the
// request. The controller must have left the endpoint alone.
// @retail 0x40fa69
void __fastcall ohci_free_isochronous(s_host *, s_request *request)
{
	s_endpoint *endpoint = (s_endpoint *)request->endpoint;
	dword index = endpoint->current - endpoint->attached + endpoint->ring_size;     // the oldest one
	while (endpoint->attached--)
	{
		index %= endpoint->ring_size;
		s_isochronous_descriptor *descriptor = &endpoint->descriptors[index++];
		unlock_pages(descriptor);
	}
	void *block = (s_isochronous_descriptor *)endpoint - endpoint->ring_size;
	free_isochronous_block(block);
	request->status = 0;
	usb_finish_request(request);
}

// Puts a buffer into the ring. If the endpoint runs, the buffer gets the frames that follow those of the buffers before it, or the
// next ones from now on if these have passed. It must have 1 to 8 packets and lie in at most two pages, which is not checked: the
// controller knows only these two pages, and only they are unlocked afterward. The request ends at once: it returns 0, or
// k_usb_ring_full if there is no place. When the controller is done with the buffer, `done` of the s_isochronous_buffer is called;
// the s_isochronous_buffer itself is not needed anymore when this returns.
// @retail 0x40faf2
long __fastcall ohci_attach_isochronous_buffer(s_host *host, s_request *request)
{
	long result = 0;
	s_endpoint *endpoint = (s_endpoint *)request->endpoint;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (endpoint->ring_size == endpoint->attached)
		result = k_usb_ring_full;
	else
	{
		s_isochronous_descriptor *descriptor = &endpoint->descriptors[endpoint->current];
		s_isochronous_buffer *buffer = request->attach.buffer;
		endpoint->current = (endpoint->current + 1) % endpoint->ring_size;
		descriptor->done = buffer->done;
		descriptor->context = buffer->context;
		descriptor->endpoint = endpoint;
		descriptor->control.delay = request->attach.delay;
		descriptor->control.packets_minus_one = buffer->count - 1;
		// where each packet begins, counted from the page of the first one
		dword offset = ADDRESS_BITS(buffer->data, k_page_offset);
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
		// The controller stops in front of the descriptor at the tail. In a full ring that is this one, which has to wait; see
		// ohci_isochronous_done.
		endpoint->attached++;
		if (endpoint->attached != endpoint->ring_size)
			endpoint->tail = descriptor->next;
	}
	KfLowerIrql(irql);
	request->status = result;
	usb_finish_request(request);
	return result;
}

// Starts an isochronous endpoint in a given frame, or in the next one if `at_once` is set, and gives the attached buffers their
// frames, one after the other. Returns 0, k_usb_already_running if it runs, k_usb_ring_not_full if a ring that repeats has free
// places, or k_usb_bad_frame if the given frame comes before the next one or more than k_start_ahead_most frames after it. After a
// stop this may wait for a millisecond, so the caller must be one that may wait.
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
		// The controller may still be using it. As in the original a start after a stop waits only if the frame that was noted at
		// the stop is the current one, but not if it is still to come: the endpoint is then started again while the controller
		// may be using it.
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
	if (endpoint->flags & k_endpoint_repeats && endpoint->ring_size != endpoint->attached)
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
	// Begins with the oldest buffer. Without any buffer the loop goes once round the ring anyway, and each descriptor that was never
	// used counts as one frame, so the first buffer that is attached has to wait until that many frames have passed. The headset starts
	// like this.
	byte index;
	index = (byte)(endpoint->ring_size - endpoint->attached + endpoint->current) % endpoint->ring_size;
	do
	{
		endpoint->descriptors[index].control.frame = start;
		start += endpoint->descriptors[index].control.packets_minus_one + 1;
		index = (index + 1) % endpoint->ring_size;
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

// Stops an isochronous endpoint: tells the controller to skip it. The controller may go on with it for up to k_frames_after_stop
// frames, and a buffer that it finishes in that time still comes back. The others stay in the ring and get new frames when the
// endpoint is started again, without a call of their callbacks. Returns 0, or k_usb_not_running if the endpoint does not run.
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

// Takes back a buffer that the controller is done with: puts its descriptor at the end of the ring and calls the callback of the
// buffer. If the endpoint repeats, the buffer stays attached and gets the next frames; otherwise it is unlocked and its place is
// free. The s_isochronous_result that the callback gets is valid only until the callback returns.
// @retail 0x40fdd2
void __fastcall ohci_isochronous_done(s_host *host, s_isochronous_descriptor *descriptor)
{
	s_endpoint *endpoint = descriptor->endpoint;
	// the result, before the descriptor is used again
	s_isochronous_result result;
	result.condition = descriptor->control.condition;
	result.count = descriptor->control.packets_minus_one + 1;
	descriptor->next = 0;
	memcpy(result.status, descriptor->offsets, sizeof(result.status));
	void *context = descriptor->context;
	buffer_callback done = descriptor->done;
	byte move_tail;
	dword address = PHYSICAL(descriptor);
	endpoint->descriptors[descriptor->previous].next = address;
	if (endpoint->flags & k_endpoint_repeats)
	{
		dword frame = ohci_current_frame(host) + 1;
		if ((long)(endpoint->next_frame - frame) >= 0)
			frame = endpoint->next_frame;
		descriptor->control.frame = frame;
		endpoint->next_frame = frame + descriptor->control.packets_minus_one + 1;
		memcpy(descriptor->offsets, descriptor->saved, sizeof(descriptor->offsets));
		endpoint->current = (endpoint->current + 1) % endpoint->ring_size;
		move_tail = 1;
	}
	else
	{
		unlock_pages(descriptor);
		move_tail = endpoint->attached == endpoint->ring_size;
		endpoint->attached--;
	}
	// The controller does not use the descriptor at the tail. In a full ring that is the last buffer, which had to wait. The tail now moves on
	// to the descriptor that was just taken back, so the controller goes on with that buffer. In a ring with free places the tail is after the
	// last buffer already.
	if (move_tail)
		endpoint->tail = address;
	done(&result, context);
}
