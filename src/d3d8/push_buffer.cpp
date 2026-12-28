// The push buffer: its memory, the fences and segments in it, waiting for the chip, and making room. Begin with d3d_set_fence, then
// d3d_wait_for_fence and d3d_make_space. Then come drawing, the resources with their references (they wait for fences too), and the first commands
// and states of a new device.
//
// The chip has two answers for each fence: the fence's number in *gpu_time, and a word in its register `mark` that also says where the fence
// stands (see FENCE_MARK). The second tells how far the chip is while it reads a recorded push buffer and not this one.
// @flags /O2 /Ob1 /Gz
#include "d3d8_lib.h"
#include <xboxkrnl/xboxkrnl.h>
#include "layout_checks.h"
#undef min
#undef max

extern dword g_stop_after_kick;
extern dword g_stopped_channel[2];     // a stand-in for the registers of the channel

// the word that a fence leaves in `mark`: the place in the push buffer in bits 7 to 31, five bits of the number in bits 2 to 6, two bits of the round
#define FENCE_MARK(push, time, wraps) (((dword)(push) << 3 | (time) & 0x1f) << 2 | (wraps) & 3)
#define k_mark_time 0x7c
#define k_fence_dwords 8

#define k_recent_fences 64
#define RECENT_INDEX(time) (((time) >> 1) & k_recent_fences - 1)

// d3d_wait_for_fence, in bytes that the chip still has to read
#define k_sleep_distance 0x2400     // from here on the thread sleeps
#define k_too_close 0x2000          // the chip may have read what would be changed

#define k_indices_in_command 1022   // two in each of the 511 dwords that a command can have at most
#define k_fewest_for_blocks 62      // indices from which on the copy in blocks of 64 bytes is worth it: two blocks without the header

struct s_private_data             // what the title has attached to a resource
{
	s_private_data *next;
	s_resource *owner;
	byte unknown_8[0x14];
	dword flags;
	struct s_unknown *object;
};
CHECK_SIZE(s_private_data, 0x24);

#define k_private_data_is_object 1

struct s_unknown                  // the public IUnknown
{
	virtual HRESULT __stdcall query(const void *, void **) = 0;
	virtual dword __stdcall add_reference() = 0;
	virtual dword __stdcall release() = 0;
};
CHECK_SIZE(s_unknown, 0x4);

extern s_private_data *g_private_data;

void __stdcall d3d_send_changes_and_streams(s_device *device, dword base);
void __stdcall d3d_send_changes();
void __stdcall d3d_set_stage_state(dword stage, dword state, dword value);
void __stdcall D3DDevice_SetTextureStageState_TexCoordIndex(dword stage, dword value);

// Takes memory for the push buffer and for the list of its segments, and puts the write position at the start. Returns
// E_OUTOFMEMORY if there is none; what was taken until then stays for s_device::close.
// @retail 0x3fa5e0
HRESULT __stdcall d3d_create_push_buffer(s_device *device)
{
	device->push_start = (dword *)XMemAllocDefault(g_push_buffer_size, k_push_buffer_memory);
	if (device->push_start == 0)
		return k_error_no_memory;
	device->push_end = device->push_start + (g_push_buffer_size >> 2);
	device->put = device->push_start;
	device->limit = device->push_start + (g_segment_size >> 2) - (k_push_room + 1);
	device->time = 5;      // any numbers would do, 0 excepted
	*device->gpu_time = 3;
	dword count = (g_push_buffer_size - 1) / g_segment_size;
	dword bits = 0;
	do
	{
		count >>= 1;
		bits++;
	}
	while (count != 0);
	dword segments = 1 << bits;
	device->segment_mask = segments - 1;
	const dword &size = segments * sizeof(s_fence);      // a reference only for the compiler
	device->segments = (s_fence *)XMemAllocDefault(size, k_header_memory);
	return device->segments != 0 ? 0 : k_error_no_memory;
}

// Writes a fence: when the chip gets there, it writes the fence's number to memory. k_fence_new_segment also begins a segment,
// k_fence_no_kick keeps the chip from being told. Returns the number.
// @retail 0x3fa680
dword __stdcall d3d_set_fence(dword flags)
{
	s_device *device = g_current_device;
	push_dword *push = begin_push(device);
	dword time = device->time;
	push[0] = METHOD_ON(k_subchannel_pattern, 1, NV044_SET_MONOCHROME_COLOR0);
	push[1] = FENCE_MARK(push, time, device->wraps);
	push[2] = METHOD(1, NV097_BACK_END_WRITE_SEMAPHORE_RELEASE);
	push[3] = time;
	push[4] = METHOD(1, NV097_SET_COLOR_CLEAR_VALUE);      // two commands without effect: d3d_wait_for_fence writes others over them
	push[5] = 0;
	push[6] = METHOD(1, NV097_SET_COLOR_CLEAR_VALUE);
	push[7] = 0;
	device->put = push + k_fence_dwords;
	dword index = RECENT_INDEX(time);
	device->recent[index].time = time;
	device->recent[index].push = push;
	if (flags & k_fence_new_segment)
	{
		dword segment = (device->segment + 1) & device->segment_mask;
		device->segment = segment;
		device->segments[segment].time = time;
		device->segments[segment].push = push;
	}
	device->field_3c = 0;
	device->time += 2;
	if (!(flags & k_fence_no_kick))
		d3d_kick(device);
	return time;
}

// makes places in the push buffer comparable, in bytes: what lies up to the write position was written in this round, so after all that lies above
// it, which is left from the round before
__forceinline dword unwrap(s_device *device, push_dword *push)
{
	if (push <= device->put)
		push = (push_dword *)((dword)push + device->wrap_size);
	return (dword)push;
}

// Returns how many bytes the chip has to read until it reaches a fence, 0 if it is behind it already.
// @retail 0x3fa750
dword __stdcall d3d_distance_to_fence(s_device *device, s_fence *fence, push_dword *get)
{
	dword from = unwrap(device, get);
	int distance = unwrap(device, fence->push) - from;
	return distance >= 0 ? distance : 0;
}

// Finds the fence with a number, or the first segment behind it if it is too old to be in the short list. Null if its place in
// the push buffer has been used again.
// @retail 0x3fa780
s_fence *__stdcall d3d_find_fence(dword time)
{
	s_device *device = g_current_device;
	dword now = device->time;
	dword age = now - time;
	dword index = -1;
	dword segment;
	if (age <= 2 * k_recent_fences)
		index = RECENT_INDEX(time);
	else
	{
		segment = device->segment;
		if (now - device->segments[segment].time > age)      // later than the last segment: the oldest one of the list is the next behind it
			index = RECENT_INDEX(now);
		else
		{
			do
				segment = (segment + 1) & device->segment_mask;
			while (now - device->segments[segment].time > age);
		}
	}
	if (index != -1)
	{
		s_fence *fence = &device->recent[index];
		dword start = unwrap(device, fence->push);      // a later fence at a smaller address: the place was used again
		dword end = RECENT_INDEX(now);
		for (dword i = (index + 1) & k_recent_fences - 1; i != end; i = (i + 1) & k_recent_fences - 1)
		{
			if (unwrap(device, device->recent[i].push) < start)
				return 0;
		}
		return fence;
	}
	else
	{
		s_fence *segments = device->segments;
		s_fence *fence = &segments[segment];
		dword start = unwrap(device, fence->push);
		dword mask = device->segment_mask;
		dword end = (device->segment + 1) & mask;
		for (dword i = (segment + 1) & mask; i != end; i = (i + 1) & mask)
		{
			if (unwrap(device, segments[i].push) < start)
				return 0;
		}
		return fence;
	}
}

// Returns a place that the chip has certainly reached in the push buffer. While it runs commands elsewhere, that is the last
// fence that left its mark in the chip.
// @retail 0x3fa880
push_dword *__stdcall d3d_read_position(s_device *device)
{
	push_dword *get = (push_dword *)(device->channel->get | k_cached_address);
	if (get >= device->push_start && get < device->push_end)
	{
		device->cached_wraps = device->wraps - (device->put < get);
		device->cached_get = get;
		return get;
	}
	dword mark = device->registers->mark;
	dword behind = (device->wraps - mark) & 3;      // rounds
	dword cached = device->wraps - device->cached_wraps;
	get = (dword *)((mark >> 5) & 0x7fffffc | k_cached_address);
	if (cached < behind || cached == behind && device->cached_get > get)
		return device->cached_get;
	device->cached_get = get;
	device->cached_wraps = device->wraps - behind;
	return get;
}

// The same for a wait: while the chip is elsewhere, the fence that comes next counts. With `wait` it first waits until the two
// marks of the last fence agree.
// @retail 0x3fa900
push_dword *__stdcall d3d_read_position_for_wait(s_device *device, dword wait)
{
	if (wait != 0)
	{
		dword mark;
		dword current;
		do
		{
			mark = device->registers->mark;
			current = *device->gpu_time;
		}
		while (((current << 2 ^ mark) & k_mark_time) != 0);
	}
	dword read = device->channel->get;
	push_dword *get = (push_dword *)(read | k_cached_address);
	if (!(get >= device->push_start && get < device->push_end))
	{
		dword time = *device->gpu_time + 2;
		if (time == device->time)
			return device->put;
		s_fence *fence = d3d_find_fence(time);
		if (fence != 0)
			return fence->push;
		get = device->put + 1;      // as far away as possible
	}
	return get;
}

// Waits until the chip has reached a fence. If there is much left, the fence is changed into one that sets an event, and the
// thread sleeps; else it looks again and again. The title's callback hears of both. A fence whose place has been used again counts as reached.
// @retail 0x3fa970
void __stdcall d3d_wait_for_fence(dword time, dword flags)
{
	s_device *device = g_current_device;
	dword gpu_time = *device->gpu_time;
	if (device->time - time >= device->time - gpu_time)      // the chip is there already; differences, because the numbers may overflow
		return;
	if (time == device->time)
		d3d_set_fence(0);
	s_fence *fence = d3d_find_fence(time);
	if (fence == 0)
		return;
	dword get = unwrap(device, d3d_read_position_for_wait(device, 0));
	int distance = unwrap(device, fence->push) - get;
	if (distance >= 0 && (dword)distance >= k_sleep_distance)
	{
		if (device->callback != 0)
		{
			__asm emms      // the callback may use floating point numbers
			device->callback_time = time;
			device->callback(flags);
			if (d3d_distance_to_fence(device, fence, d3d_read_position_for_wait(device, 0)) < k_too_close)
				goto spin;
		}
		push_dword *push = fence->push;
		device->miniport.fence_event.signaled = 0;
		if (!(flags & k_wait_for_space))
		{
			push[4] = METHOD(1, NV097_WAIT_FOR_IDLE);
			push[5] = 0;
		}
		push[6] = METHOD(1, NV097_NO_OPERATION);
		push[7] = k_command_signal_fence;
		d3d_flush_write_buffer();
		if (d3d_distance_to_fence(device, fence, d3d_read_position_for_wait(device, 1)) < k_too_close)
		{
			push[4] = METHOD(1, NV097_NO_OPERATION);      // it may be too late for the change: take it back
			push[5] = 0;
			push[6] = METHOD(1, NV097_NO_OPERATION);
			push[7] = 0;
			d3d_flush_write_buffer();
			time = fence->time;
		}
		else
		{
			while (KeWaitForSingleObject(&device->miniport.fence_event, UserRequest, UserMode, 0, 0) != 0)
				;
			return;
		}
	}
spin:
	if (device->callback != 0)
	{
		__asm emms
		device->callback_time = time;
		device->callback(flags | k_wait_spins);
	}
	do
		gpu_time = *device->gpu_time;
	while (device->time - time < device->time - gpu_time);
}

// Makes room in the push buffer: at least `wanted` bytes, `size` if possible. At the end it begins again from the start; if the
// chip is still in the way, it waits. Then a new segment begins with a fence, or in the middle of a primitive the fence is left for later. Returns
// the write position.
// @retail 0x3faae0
push_dword *__stdcall d3d_make_space(dword wanted, dword size)
{
	s_device *device = g_current_device;
	if (device->flags & k_device_recording)
	{
		// the recording is longer than its memory: begin again. `recorded` counts on, so that the title can see how much it needs
		device->recorded += (dword)device->put - device->recording->data;
		device->put = (dword *)device->recording->data;
		return device->put;
	}
	push_dword *put = device->put;
	push_dword *end = (dword *)((byte *)put + size);
	dword gpu_time = *device->gpu_time;
	push_dword *get = d3d_read_position(device);
	if ((byte *)end + 0x4000 >= (byte *)device->push_end)      // near the end of the push buffer: all that is left, or back to the start
	{
		if ((dword *)((byte *)put + wanted) > device->push_end)
		{
			device->wraps++;
			device->wrap_size = (dword)device->put - (dword)device->push_start;
			*device->put = JUMP(device->push_start);
			if (get > device->put)
				get = device->push_start + 1;
			put = device->push_start;
			if (get == put)
				get = put + 1;
			end = (dword *)((byte *)put + size);
			device->put = put;
		}
		else
			end = device->push_end;
	}
	if (put < get && get <= end)
	{
		// the chip is in the new segment: wait for the first fence that leaves half of the push buffer free
		dword time;
		push_dword *push;
		dword segment = device->segment;
		dword *middle = (dword *)((byte *)put + (g_push_buffer_size >> 1));
		do
		{
			time = device->segments[segment].time;
			segment = (segment - 1) & device->segment_mask;
			push = device->segments[segment].push;
			if (push < put)
				push = (dword *)((byte *)push + device->wrap_size);
		}
		while (push > middle && segment != device->segment && device->segments[segment].time > gpu_time);
		d3d_wait_for_fence(time, k_wait_for_space);
	}
	device->limit = end - (k_push_room + 1);
	if (device->flags & k_device_drawing)
		device->flags |= k_device_fence_later;
	else
		d3d_set_fence(k_fence_new_segment | k_fence_no_kick);
	d3d_kick(device);
	return device->put;
}

// Makes room for half a segment at least. The functions in assembly call it.
// @retail 0x3fac20
push_dword *__stdcall D3DDevice_MakeSpace()
{
	return d3d_make_space(g_segment_size >> 1, g_segment_size);
}

// 1 while the chip has commands in its queue or draws. device.cpp has it, too.
__forceinline int channel_busy()
{
	s_registers *registers = g_current_device->registers;
	dword put = registers->queue_put;
	dword get = registers->queue_get;
	if (put != get)
		return 1;
	dword status = registers->graphics_status;
	return status != 0;
}

// Tells the chip how far it may read. If the pushing is switched off for a test, it is told nothing after the first time, and
// all counts as done.
// @retail 0x3fac30
void __stdcall d3d_kick(s_device *device)
{
	dword put = (dword)(device->flags & k_device_recording ? device->outside_put : device->put);
	if (!(device->flags & k_device_stopped))
	{
		d3d_flush_write_buffer();
		device->channel->put = put & k_physical_bits;
		if (g_stop_after_kick != 0)
		{
			while (channel_busy())
				;
			device->flags |= k_device_stopped;
		}
	}
	else
	{
		put = (dword)device->put & k_physical_bits;
		device->channel = (s_channel *)((byte *)g_stopped_channel - 0x40);      // only `put` and `get` have memory
		device->channel->put = put;
		device->channel->get = put;
		*device->gpu_time = device->time - 2;
		device->miniport.flip_count = device->swap_count;
	}
}

// Tells the chip how far it may read, and waits until it is idle.
// @retail 0x3face0
void __stdcall d3d_kick_and_wait(s_device *device)
{
	dword put = (dword)(device->flags & k_device_recording ? device->outside_put : device->put);
	if (!(device->flags & k_device_stopped))
	{
		d3d_flush_write_buffer();
		device->channel->put = put & k_physical_bits;
		while (channel_busy())
			;
	}
}

// the device itself holds the resource, or its parent
__forceinline bool is_set(const s_resource *resource)
{
	if (resource->common & k_resource_uses)
		return true;
	s_resource *parent = parent_of(resource);
	return parent != 0 && (parent->common & k_resource_uses);
}

// Waits until the chip does not use a resource any more. One that the device holds is waited for as if it were used until now. Without a device it
// returns at once.
// @retail 0x3fad50
void __stdcall d3d_wait_for_resource(s_resource *resource)
{
	s_device *device = g_current_device;
	if (device == 0)
		return;
	s_resource *parent = parent_of(resource);
	if (parent != 0)
	{
		if (is_set(resource))
		{
			d3d_wait_for_fence(device->time, k_wait_for_all);
			return;
		}
		resource = parent;
	}
	dword lock_time = resource->lock;
	if (is_set(resource))
	{
		d3d_wait_for_fence(device->time, k_wait_for_all);
		return;
	}
	if (lock_time != 0)
		d3d_wait_for_fence(lock_time, k_wait_for_resource);
}

// Empties the write buffers of processor and memory controller, so that the chip sees what was written.
// @retail 0x3fade0
void __stdcall d3d_flush_write_buffer()
{
	s_registers *registers = g_current_device->miniport.registers;
	__asm sfence
	registers->write_buffer |= k_write_buffer_flush;
	dword value;
	do
		value = registers->write_buffer;
	while (value & k_write_buffer_flush);
}

// Sends all marked changes and returns room for `count` dwords, which the title fills itself.
// @retail 0x3fae10
push_dword *__stdcall D3DDevice_BeginPush(dword count)
{
	d3d_send_changes_and_streams(g_current_device, 0);
	return reserve_push(count + 1);
}

// Writes a matrix with rows and columns exchanged, as the chip wants it.
// @retail 0x3fae60
void __stdcall d3d_push_matrix(push_dword *push, dword method, const dword (*matrix)[4])
{
	push[0] = method;
	push[1] = matrix[0][0];
	push[2] = matrix[1][0];
	push[3] = matrix[2][0];
	push[4] = matrix[3][0];
	push[5] = matrix[0][1];
	push[6] = matrix[1][1];
	push[7] = matrix[2][1];
	push[8] = matrix[3][1];
	push[9] = matrix[0][2];
	push[10] = matrix[1][2];
	push[11] = matrix[2][2];
	push[12] = matrix[3][2];
	push[13] = matrix[0][3];
	push[14] = matrix[1][3];
	push[15] = matrix[2][3];
	push[16] = matrix[3][3];
}

// Draws `count` vertices from `start` on, 256 for each value of the command. `count` must not be 0: it would count as 16777216 values.
// @retail 0x3faed0
void __stdcall D3DDevice_DrawVertices(dword type, dword start, dword count)
{
	s_device *device = g_current_device;
	d3d_send_changes_and_streams(device, 0);
	dword batches = ((count - 1) >> 8) + 1;
	push_dword *push = reserve_push(batches + 5);
	push_1(push, METHOD(1, NV097_SET_BEGIN_END), type);
	push_dword *header = push + 2;
	*header = (batches << 18) + REPEATED(NV097_DRAW_ARRAYS);      // each value: number of vertices - 1 in the highest byte, first vertex
	while (count > 256)
	{
		push[3] = start | 0xff000000;
		push++;
		start += 256;
		count -= 256;
	}
	push[3] = (count - 1) << 24 | start;
	push[4] = METHOD(1, NV097_SET_BEGIN_END);
	push[5] = 0;
	device->put = push + 6;
}

// Draws vertices by a list of indices, which are copied into the push buffer, two for each dword. The copy goes in blocks of 64 bytes past the
// processor's cache, as long as there are enough indices: first the few dwords until the push buffer is aligned to 32 bytes, then commands
// of 511 dwords (the first one shorter, so that the later ones are full), then the rest.
// @retail 0x3fafa0
void __stdcall D3DDevice_DrawIndexedVertices(dword type, dword count, const word *indices)
{
	s_device *device = g_current_device;
	d3d_send_changes_and_streams(device, device->base_index);
	device->flags |= k_device_drawing;
	push_dword *start = reserve_push(521);
	push_1(start, METHOD(1, NV097_SET_BEGIN_END), type);
	push_dword *push = start + 2;
	dword unaligned = (dword)-(int)push >> 2 & 7;      // dwords
	if (count >= unaligned * 2 + k_fewest_for_blocks)
	{
		if (unaligned != 0)
		{
			unaligned--;
			*push = (unaligned << 18) + REPEATED(NV097_ARRAY_ELEMENT16);
			__asm
			{
				mov esi, indices
				mov edi, push
				add edi, 4
				mov ecx, unaligned
				rep movsd
			}
			push += unaligned + 1;
			indices += unaligned * 2;
			count -= unaligned * 2;
		}
		dword words;
		dword rest = count - count / k_indices_in_command * k_indices_in_command;
		if (rest >= k_fewest_for_blocks)
			words = ((rest >> 1) + 1 & ~0xf) - 1;
		else
			words = k_indices_in_command / 2;
		do
		{
			*push = (words << 18) + REPEATED(NV097_ARRAY_ELEMENT16);
			__asm
			{
				mov esi, indices
				mov edi, push
				mov ecx, words
				sub ecx, 0fh          // the header and the first 15 dwords are one block
				shr ecx, 4
				prefetchnta [esi + 3ch]
				prefetchnta [esi + 5ch]
				mov eax, [esi]
				movq mm1, [esi + 4]
				movq mm2, [esi + 0ch]
				movq mm3, [esi + 14h]
				movq mm4, [esi + 1ch]
				movq mm5, [esi + 24h]
				movq mm6, [esi + 2ch]
				movq mm7, [esi + 34h]
				nop
				nop
				mov [edi + 4], eax
				movntq [edi + 8], mm1
				movntq [edi + 10h], mm2
				movntq [edi + 18h], mm3
				movntq [edi + 20h], mm4
				movntq [edi + 28h], mm5
				movntq [edi + 30h], mm6
				movntq [edi + 38h], mm7
				add esi, 3ch
				add edi, 40h
				align 16
again:
				prefetchnta [esi + 40h]
				prefetchnta [esi + 60h]
				movq mm0, [esi]
				movq mm1, [esi + 8]
				movq mm2, [esi + 10h]
				movq mm3, [esi + 18h]
				movq mm4, [esi + 20h]
				movq mm5, [esi + 28h]
				movq mm6, [esi + 30h]
				movq mm7, [esi + 38h]
				nop
				nop
				movntq [edi], mm0
				movntq [edi + 8], mm1
				movntq [edi + 10h], mm2
				movntq [edi + 18h], mm3
				movntq [edi + 20h], mm4
				movntq [edi + 28h], mm5
				movntq [edi + 30h], mm6
				movntq [edi + 38h], mm7
				add esi, 40h
				add edi, 40h
				dec ecx
				jne again
			}
			indices += words * 2;
			count -= words * 2;
			device->put = push + words + 1;
			push_dword *next = reserve_push(516);
			push = next;
			words = k_indices_in_command / 2;
		}
		while (count >= k_indices_in_command);
		__asm emms
	}
	dword words = count >> 1;
	*push = (words << 18) + REPEATED(NV097_ARRAY_ELEMENT16);
	__asm
	{
		mov esi, indices
		mov edi, push
		add edi, 4
		mov ecx, words
		rep movsd
	}
	indices += words * 2;
	push += words + 1;
	if (count & 1)      // the last one goes alone
	{
		push_1(push, METHOD(1, NV097_ARRAY_ELEMENT32), *indices);
		push += 2;
	}
	push_1(push, METHOD(1, NV097_SET_BEGIN_END), 0);
	device->put = push + 2;
	dword flags = device->flags;
	device->flags = flags & ~(k_device_fence_later | k_device_drawing);
	if (flags & k_device_fence_later)
		d3d_set_fence(k_fence_new_segment);
}

// Sets two floats of a vertex element, given as their bits. Element 0, the position, finishes the vertex.
// @retail 0x3fb280
void __stdcall D3DDevice_SetVertexData2f(dword index, dword a, dword b)
{
	s_device *device = g_current_device;
	push_dword *push = begin_push(device);
	push[0] = METHOD(2, NV097_SET_VERTEX_DATA2F_M) + index * 8;
	push[1] = a;
	push[2] = b;
	device->put = push + 3;
}

// Sets four floats; index -1 is a position too, by the method that finishes a vertex.
// @retail 0x3fb2d0
void __stdcall D3DDevice_SetVertexData4f(int index, dword a, dword b, dword c, dword d)
{
	s_device *device = g_current_device;
	push_dword *push = begin_push(device);
	dword method = index == -1 ? NV097_SET_VERTEX4F : NV097_SET_VERTEX_DATA4F_M + index * 16;
	push[0] = method + METHOD(4, 0);
	push[1] = a;
	push[2] = b;
	push[3] = c;
	push[4] = d;
	device->put = push + 5;
}

// Sets two short integers of a vertex element.
// @retail 0x3fb330
void __stdcall D3DDevice_SetVertexData2s(dword index, short a, short b)
{
	s_device *device = g_current_device;
	push_dword *push = begin_push(device);
	push[0] = METHOD(1, NV097_SET_VERTEX_DATA2S) + index * 4;
	push[1] = b << 16 | (word)a;
	device->put = push + 2;
}

// Sets four bytes of a vertex element.
// @retail 0x3fb380
void __stdcall D3DDevice_SetVertexData4ub(dword index, byte a, byte b, byte c, byte d)
{
	s_device *device = g_current_device;
	push_dword *push = begin_push(device);
	push[0] = METHOD(1, NV097_SET_VERTEX_DATA4UB) + index * 4;
	push[1] = ((d << 8 | c) << 8 | b) << 8 | a;
	device->put = push + 2;
}

// Sets a vertex element from a color; the chip wants red and blue exchanged.
// @retail 0x3fb3e0
void __stdcall D3DDevice_SetVertexDataColor(dword index, dword color)
{
	s_device *device = g_current_device;
	push_dword *push = begin_push(device);
	push[0] = METHOD(1, NV097_SET_VERTEX_DATA4UB) + index * 4;
	push[1] = EXCHANGE_RED_BLUE(color);
	device->put = push + 2;
}

// Begins primitives whose vertices the title gives one by one.
// @retail 0x3fb440
void __stdcall D3DDevice_Begin(dword type)
{
	s_device *device = g_current_device;
	d3d_send_changes();
	push_dword *push = begin_push(device);
	push[0] = METHOD(1, NV097_SET_BEGIN_END);
	push[1] = type;
	device->put = push + 2;
	device->flags |= k_device_drawing;
}

// Ends them. If the push buffer began a new segment in between, its fence is set now.
// @retail 0x3fb480
void __stdcall D3DDevice_End()
{
	s_device *device = g_current_device;
	push_dword *push = begin_push(device);
	push[0] = METHOD(1, NV097_SET_BEGIN_END);
	push[1] = 0;
	device->put = push + 2;
	dword flags = device->flags;
	device->flags = flags & ~(k_device_fence_later | k_device_drawing);
	if (flags & k_device_fence_later)
		d3d_set_fence(k_fence_new_segment);
}

// Frees the title's private data that hangs on a resource, and releases the objects among it.
// @retail 0x3fb4d0
void __stdcall d3d_free_private_data(s_resource *owner)
{
	s_private_data **link = &g_private_data;
	s_private_data *entry = *link;
	while (entry != 0)
	{
		if (entry->owner == owner)
		{
			*link = entry->next;
			if (entry->flags & k_private_data_is_object)
				entry->object->release();
			XMemFreeDefault(entry, k_header_memory_freed);
			entry = *link;
		}
		else
		{
			link = &entry->next;
			entry = entry->next;
		}
	}
}

// Frees a resource: waits until the chip does not use it, frees private data, memory and header. Memory that belongs to
// somebody else stays: that of a texture's level, and of index buffers and patches, which goes with the header. Whether this library has made the
// header (k_resource_allocated) is not looked at: the title must not give back the last reference to a resource that it has made itself.
// @retail 0x3fb520
void __stdcall d3d_destroy_resource(s_resource *resource)
{
	dword type = resource->common & k_resource_type;
	if (type != k_type_surface || (resource->common & k_resource_own_picture))
		d3d_wait_for_resource(resource);
	d3d_free_private_data(resource);
	dword block;
	if (type == k_type_surface)
	{
		if (!(resource->common & k_resource_own_picture))
			goto header;
	}
	else if (type == k_type_push_buffer)
	{
		if (resource->common & k_resource_own_picture)
			goto header;
		block = resource->data;      // the only kind whose address is not a physical one
		goto release;
	}
	else if (type == k_type_index_buffer || type == k_type_patches)      // their memory belongs to the header
		goto header;
	block = resource->data | k_cached_address;
release:
	XMemFreeDefault((void *)block, k_physical_memory_freed);
header:
	XMemFree(resource, k_header_memory_freed);
}

// Gives back one of the device's own references; with the last one also that to the texture of a surface. The resource is destroyed if the title has
// no reference either.
// @retail 0x3fb5a0
void __stdcall d3d_release_internal(s_resource *resource)
{
	if ((resource->common & k_resource_uses) == k_resource_use)
	{
		s_resource *parent = parent_of(resource);
		if (parent != 0)
		{
			parent->common -= k_resource_use;
			if (!(parent->common & k_resource_held))
				d3d_destroy_resource(parent);
		}
		if (!(resource->common & k_resource_references))
		{
			d3d_destroy_resource(resource);
			return;
		}
	}
	resource->common -= k_resource_use;
}

// Adds a reference of the title and returns the new number. The first one also holds the texture that a surface belongs to.
// @retail 0x3fb600
dword __stdcall d3d_add_reference(s_resource *resource)
{
	return add_reference(resource);
}

// Gives back a reference of the title and returns the number left. The last one destroys the resource, unless the device still
// uses it.
// @retail 0x3fb640
dword __stdcall D3DResource_Release(s_resource *resource)
{
	return release_reference(resource);
}

// Returns the public number of the kind of resource (D3DRTYPE_).
// @retail 0x3fb690
dword __stdcall d3d_resource_type(const s_surface *resource)
{
	switch (resource->common & k_resource_type)
	{
	case k_type_vertex_buffer:
		return _rtype_vertex_buffer;
	case k_type_index_buffer:
		return _rtype_index_buffer;
	case k_type_push_buffer:
		return _rtype_push_buffer;
	case k_type_palette:
		return _rtype_palette;
	case k_type_texture:
		if (resource->format & k_header_cube)
			return _rtype_cube_texture;
		return (resource->format & k_header_dimensions) > k_dimensions_2 ? _rtype_volume_texture : _rtype_texture;
	case k_type_surface:
		return (resource->format & k_header_dimensions) > k_dimensions_2 ? _rtype_volume : _rtype_surface;
	case k_type_patches:
		return _rtype_patches;
	default:
		__assume(0);
	}
}

// True if the chip has not reached this time yet. Differences from the device's time, so that an overflow does no harm.
__forceinline bool late(const s_device *device, dword time)
{
	dword gpu_time = *device->gpu_time;
	return device->time - time < device->time - gpu_time;
}

// 1 while the device holds the resource or the chip may still use it, else 0. Does not wait.
// @retail 0x3fb710
dword __fastcall D3DResource_IsBusy(s_resource *resource)
{
	s_device *device = g_current_device;
	s_resource *parent = parent_of(resource);
	if (parent != 0)
	{
		if (is_set(resource))
			return 1;
		resource = parent;
	}
	if (is_set(resource))
		return 1;
	dword result;
	if (resource->lock != 0 && late(device, resource->lock))
		result = 1;
	else
	{
		result = 0;
		resource->lock = result;
	}
	return result;
}

// Makes a surface that stands for one level of a texture and holds a reference to it. Null if there is no memory.
// @retail 0x3fb7a0
s_surface *__stdcall d3d_create_level_surface(dword data, s_resource *parent, dword format, dword size)
{
	s_surface *surface = (s_surface *)XMemAllocDefault(sizeof(s_surface), k_header_memory);
	if (surface == 0)
		return 0;
	surface->common = k_resource_allocated | k_type_surface | 1;
	surface->data = data & k_physical_bits;
	surface->format = format;
	surface->size = size;
	surface->parent = parent;
	surface->lock = 0;
	add_reference(parent);
	return surface;
}

// Sends the 3-D state that no render state covers: memory objects, eye position, edge flag, depth compression.
// @retail 0x3fb810
void __stdcall d3d_send_first_3d_state()
{
	s_device *device = g_current_device;
	push_dword *push = begin_push(device);
	push_3(push, METHOD(3, NV097_SET_CONTEXT_DMA_NOTIFIES), _object_notifier, _object_memory, _object_memory);
	push[4] = METHOD(6, NV097_SET_CONTEXT_DMA_STATE);
	push[5] = _object_memory_write;
	push[6] = _object_color;
	push[7] = _object_depth;
	push[8] = _object_memory;      // vertices
	push[9] = _object_memory;
	push[10] = _object_fence;
	push_1(push + 11, METHOD(1, NV097_SET_CONTEXT_DMA_REPORT), _object_reports);
	push_1(push + 13, METHOD(1, NV097_SET_SEMAPHORE_OFFSET), 0);
	device->put = push + 15;
	push = begin_push(device);
	push_1(push, METHOD(1, NV097_SET_PROVOKING_VERTEX), 1);
	push_color(push + 2, METHOD(4, NV097_SET_EYE_POSITION), 0.0f, 0.0f, 0.0f, 1.0f);
	push_1(push + 7, METHOD(1, NV097_SET_EDGE_FLAG), 1);
	push_1(push + 9, METHOD(1, NV097_SET_SHADER_OTHER_STAGE_INPUT), k_other_stage_input_before);
	push_1(push + 11, METHOD(1, NV097_SET_COMPRESS_ZBUFFER_EN), 1);
	push_1(push + 13, METHOD(1, NV097_SET_SHADOW_ZSLOPE_THRESHOLD), 0x7f800000);      // infinite
	device->put = push + 15;
	D3DDevice_SetShaderConstantMode(k_constants_fixed);
}

// Binds the chip's objects to the subchannels of the push buffer and tells each which memory it may use; then sends the first
// 3-D state.
// @retail 0x3fb910
void __stdcall d3d_bind_objects()
{
	s_device *device = g_current_device;
	push_dword *push = begin_push(device);
	push_1(push, METHOD(1, k_set_object), _object_3d);
	push_1(push + 2, METHOD_ON(k_subchannel_memory_copy, 1, k_set_object), _object_memory_copy);
	push_1(push + 4, METHOD_ON(k_subchannel_blit, 1, k_set_object), _object_blit);
	push_1(push + 6, METHOD_ON(k_subchannel_surfaces, 1, k_set_object), _object_surfaces);
	push_1(push + 8, METHOD_ON(k_subchannel_pattern, 1, k_set_object), _object_pattern);
	push += 10;
	push_1(push, METHOD_ON(k_subchannel_memory_copy, 1, NV039_SET_CONTEXT_DMA_NOTIFIES), _object_copy_notifier);
	push_1(push + 2, METHOD_ON(k_subchannel_blit, 1, NV09F_SET_OPERATION), NV09F_SET_OPERATION_SRCCOPY);
	memset(device->field_194c, 0, sizeof(device->field_194c));
	memset(device->copy_state, 0, sizeof(device->copy_state));
	device->copy_state[0] = 0;
	device->copy_state[1] = 3;
	push_2(push + 4, METHOD_ON(k_subchannel_surfaces, 2, NV062_SET_CONTEXT_DMA_IMAGE_SOURCE), _object_memory, _object_copy_target);
	push += 7;
	push[0] = METHOD_ON(k_subchannel_blit, 7, NV09F_SET_CONTEXTS);
	push[1] = _object_null;
	push[2] = _object_null;
	push[3] = _object_null;
	push[4] = _object_null;
	push[5] = _object_null;
	push[6] = _object_null;
	push[7] = _object_surfaces;
	push += 8;
	device->put = push;
	d3d_send_first_3d_state();
}

extern const dword g_first_render_states[];              // the first value of each render state from _rs_depth_function on
extern const byte g_first_stage_states[32];             // and of each texture stage state

// Takes the texture out of a stage and switches the stage off.
__forceinline void clear_texture(dword stage)
{
	s_device *device = g_current_device;
	s_resource *texture = device->textures[stage];
	if (texture != 0)
	{
		texture->lock = device->time;
		release_internal_reference(texture);
	}
	device->textures[stage] = 0;
	push_dword *push = begin_push(device);
	push_1(push, METHOD(1, NV097_SET_TEXTURE_CONTROL0) + stage * 64, 0);
	device->put = push + 2;
	device->texture_kinds[stage] = k_kind_none;
	g_changes |= k_changed_combiners | k_changed_texture_programs;
}

// Gives all matrices, render states and texture stage states their first values. Three render states stay out:
// d3d_create_buffers has set them.
// @retail 0x3fba30
void __stdcall d3d_set_first_states()
{
	s_device *device = g_current_device;
	for (dword i = 0; i < 10; i++)
		d3d_set_matrix(i, g_identity_matrix);
	for (dword state = _rs_depth_function; state < k_rs_count; state++)
	{
		if (state != _rs_multisample_mode && state != _rs_swap_filter && state != _rs_interval)
			set_render_state(state, g_first_render_states[state - _rs_depth_function]);
	}
	set_render_state(_rs_depth_test, device->own_depth_buffer != 0);
	for (dword stage = 0; stage < 4; stage++)
	{
		for (dword state = 0; state < k_ts_count; state++)
			d3d_set_stage_state(stage, state, g_first_stage_states[state]);
		D3DDevice_SetTextureStageState_TexCoordIndex(stage, stage);
		clear_texture(stage);
	}
	device = g_current_device;
	g_stage_states[0][_ts_color_operation] = _op_modulate;
	g_changes |= k_changed_combiners;
	g_stage_states[0][_ts_alpha_operation] = _op_argument_1;
	device->offset_x = 17.0f / 32.0f;
	device->offset_y = 17.0f / 32.0f;
	d3d_load_pass_through_program(device);
	push_dword *push = begin_push(device);
	device->put = d3d_push_viewport(device, push);
}
