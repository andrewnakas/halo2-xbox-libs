// Direct3D: the push buffer (allocation, fences, waiting for space), drawing from arrays, reference counts of resources, first state of the device.
// @flags /O2 /Ob1 /Gz
#include "d3d8_lib.h"
#include <xboxkrnl/xboxkrnl.h>
#undef min
#undef max

extern dword data_404fd0;
extern dword data_407480[2];     // a stand-in for the registers of the channel

struct s_private_data
{
	s_private_data *next;
	s_resource *owner;
	byte unknown_8[0x14];
	dword flags;
	struct s_unknown *object;
};

struct s_unknown
{
	virtual HRESULT __stdcall query(const void *, void **) = 0;
	virtual dword __stdcall add_reference() = 0;
	virtual dword __stdcall release() = 0;
};

extern s_private_data *data_408644;

extern "C" void *__stdcall XMemAllocDefault(dword size, dword attributes);
extern "C" void __stdcall XMemFreeDefault(void *block, dword attributes);
void __stdcall function_0122c0(void *block, dword attributes);
void __stdcall function_401030(s_device *device, dword base);
void __stdcall function_400fa0();
void __stdcall function_3f5f30(dword stage, dword type, dword value);
void __stdcall function_3f5d20(dword stage, dword value);

HRESULT __stdcall function_3fa5e0(s_device *device)
{
	device->push_start = (dword *)XMemAllocDefault(data_40864c, 0xbc800000);
	if (device->push_start == 0)
		return 0x8007000e;
	device->push_end = device->push_start + (data_40864c >> 2);
	device->put = device->push_start;
	device->limit = device->push_start + (data_408648 >> 2) - 0x81;
	device->time = 5;
	*device->gpu_time = 3;
	dword count = (data_40864c - 1) / data_408648;
	dword bits = 0;
	do
	{
		count >>= 1;
		bits++;
	}
	while (count != 0);
	device->segment_mask = (1 << bits) - 1;
	device->segments = (s_fence *)XMemAllocDefault((1 << bits) * sizeof(s_fence), 0x64800000);
	return device->segments != 0 ? 0 : 0x8007000e;
}

dword __stdcall function_3fa680(dword flags)
{
	s_device *device = data_407488;
	push_dword *push = begin_push(device);
	dword time = device->time;
	push[0] = 0x4a310;
	dword low = time & 0x1f;
	push[1] = ((dword)push << 3 | low) << 2 | device->wraps & 3;
	push[2] = 0x41d70;
	push[3] = time;
	push[4] = 0x41d90;
	push[5] = 0;
	push[6] = 0x41d90;
	push[7] = 0;
	device->put = push + 8;
	dword index = (time >> 1) & 0x3f;
	device->recent[index].time = time;
	device->recent[index].push = push;
	if (flags & 1)
	{
		dword segment = (device->segment + 1) & device->segment_mask;
		device->segment = segment;
		device->segments[segment].time = time;
		device->segments[segment].push = push;
	}
	device->field_3c = 0;
	device->time += 2;
	if (!(flags & 2))
		function_3fac30(device);
	return time;
}

// a push buffer address behind the write position belongs to the next round
__forceinline dword unwrap(s_device *device, push_dword *push)
{
	if (push <= device->put)
		push = (push_dword *)((dword)push + device->wrap_size);
	return (dword)push;
}

dword __stdcall function_3fa750(s_device *device, s_fence *fence, push_dword *get)
{
	dword from = unwrap(device, get);
	int distance = unwrap(device, fence->push) - from;
	return distance >= 0 ? distance : 0;
}

s_fence *__stdcall function_3fa780(dword time)
{
	s_device *device = data_407488;
	dword now = device->time;
	dword age = now - time;
	dword index = -1;
	dword segment;
	if (age <= 0x80)
		index = (time >> 1) & 0x3f;
	else
	{
		segment = device->segment;
		if (now - device->segments[segment].time > age)
			index = (now >> 1) & 0x3f;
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
		dword start = unwrap(device, fence->push);
		dword end = (now >> 1) & 0x3f;
		for (dword i = (index + 1) & 0x3f; i != end; i = (i + 1) & 0x3f)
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

push_dword *__stdcall function_3fa880(s_device *device)
{
	push_dword *get = (push_dword *)(device->channel->get | 0x80000000);
	if (get >= device->push_start && get < device->push_end)
	{
		device->cached_wraps = device->wraps - (device->put < get);
		device->cached_get = get;
		return get;
	}
	dword reference = device->registers->field_400b10;
	dword behind = (device->wraps - reference) & 3;
	dword cached = device->wraps - device->cached_wraps;
	get = (dword *)((reference >> 5) & 0x7fffffc | 0x80000000);
	if (cached < behind || cached == behind && device->cached_get > get)
		return device->cached_get;
	device->cached_get = get;
	device->cached_wraps = device->wraps - behind;
	return get;
}

push_dword *__stdcall function_3fa900(s_device *device, dword wait)
{
	if (wait != 0)
	{
		dword reference;
		dword current;
		do
		{
			reference = device->registers->field_400b10;
			current = *device->gpu_time;
		}
		while (((current << 2 ^ reference) & 0x7c) != 0);
	}
	dword read = device->channel->get;
	push_dword *get = (push_dword *)(read | 0x80000000);
	if (!(get >= device->push_start && get < device->push_end))
	{
		dword time = *device->gpu_time + 2;
		if (time == device->time)
			return device->put;
		s_fence *fence = function_3fa780(time);
		if (fence != 0)
			return fence->push;
		get = device->put + 1;
	}
	return get;
}

void __stdcall function_3fa970(dword time, dword flags)
{
	s_device *device = data_407488;
	dword gpu_time = *device->gpu_time;
	if (device->time - time >= device->time - gpu_time)
		return;
	if (time == device->time)
		function_3fa680(0);
	s_fence *fence = function_3fa780(time);
	if (fence == 0)
		return;
	dword get = unwrap(device, function_3fa900(device, 0));
	int distance = unwrap(device, fence->push) - get;
	if (distance >= 0 && (dword)distance >= 0x2400)
	{
		if (device->callback != 0)
		{
			__asm emms
			device->callback_time = time;
			device->callback(flags);
			if (function_3fa750(device, fence, function_3fa900(device, 0)) < 0x2000)
				goto spin;
		}
		push_dword *push = fence->push;
		device->event_1dcc[1] = 0;
		if (!(flags & 8))
		{
			push[4] = 0x40110;
			push[5] = 0;
		}
		push[6] = 0x40100;
		push[7] = 5;
		function_3fade0();
		if (function_3fa750(device, fence, function_3fa900(device, 1)) < 0x2000)
		{
			push[4] = 0x40100;
			push[5] = 0;
			push[6] = 0x40100;
			push[7] = 0;
			function_3fade0();
			time = fence->time;
		}
		else
		{
			while (KeWaitForSingleObject(device->event_1dcc, (KWAIT_REASON)6, 1, 0, 0) != 0)
				;
			return;
		}
	}
spin:
	if (device->callback != 0)
	{
		__asm emms
		device->callback_time = time;
		device->callback(flags | 0x80000000);
	}
	do
		gpu_time = *device->gpu_time;
	while (device->time - time < device->time - gpu_time);
}

push_dword *__stdcall function_3faae0(dword wanted, dword size)
{
	s_device *device = data_407488;
	if (device->flags & 4)
	{
		device->recorded += (dword)device->put - device->recording->data;
		device->put = (dword *)device->recording->data;
		return device->put;
	}
	push_dword *put = device->put;
	push_dword *end = (dword *)((byte *)put + size);
	dword gpu_time = *device->gpu_time;
	push_dword *get = function_3fa880(device);
	if ((byte *)end + 0x4000 >= (byte *)device->push_end)
	{
		if ((dword *)((byte *)put + wanted) > device->push_end)
		{
			device->wraps++;
			device->wrap_size = (dword)device->put - (dword)device->push_start;
			*device->put = ((dword)device->push_start & 0xfffffff) + 1;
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
		dword time;
		push_dword *push;
		dword segment = device->segment;
		dword *middle = (dword *)((byte *)put + (data_40864c >> 1));
		do
		{
			time = device->segments[segment].time;
			segment = (segment - 1) & device->segment_mask;
			push = device->segments[segment].push;
			if (push < put)
				push = (dword *)((byte *)push + device->wrap_size);
		}
		while (push > middle && segment != device->segment && device->segments[segment].time > gpu_time);
		function_3fa970(time, 8);
	}
	device->limit = end - 0x81;
	if (device->flags & 0x800)
		device->flags |= 0x1000;
	else
		function_3fa680(3);
	function_3fac30(device);
	return device->put;
}

push_dword *__stdcall function_3fac20()
{
	return function_3faae0(data_408648 >> 1, data_408648);
}

__forceinline int channel_busy()
{
	s_registers *registers = data_407488->registers;
	dword a = registers->field_3240;
	dword b = registers->field_3244;
	if (a != b)
		return 1;
	dword c = registers->field_400700;
	return c != 0;
}

void __stdcall function_3fac30(s_device *device)
{
	dword put = (dword)(device->flags & 4 ? device->field_770 : device->put);
	if (!(device->flags & 0x2000))
	{
		function_3fade0();
		device->channel->put = put & 0xfffffff;
		if (data_404fd0 != 0)
		{
			while (channel_busy())
				;
			device->flags |= 0x2000;
		}
	}
	else
	{
		put = (dword)device->put & 0xfffffff;
		device->channel = (s_channel *)((byte *)data_407480 - 0x40);
		device->channel->put = put;
		device->channel->get = put;
		*device->gpu_time = device->time - 2;
		device->field_1de4 = device->field_2478;
	}
}

void __stdcall function_3face0(s_device *device)
{
	dword put = (dword)(device->flags & 4 ? device->field_770 : device->put);
	if (!(device->flags & 0x2000))
	{
		function_3fade0();
		device->channel->put = put & 0xfffffff;
		while (channel_busy())
			;
	}
}

// the device itself holds the resource, or its parent
__forceinline bool is_set(const s_resource *resource)
{
	if (resource->common & 0x780000)
		return true;
	s_resource *parent = parent_of(resource);
	return parent != 0 && (parent->common & 0x780000);
}

void __stdcall function_3fad50(s_resource *resource)
{
	s_device *device = data_407488;
	if (device == 0)
		return;
	s_resource *parent = parent_of(resource);
	if (parent != 0)
	{
		if (is_set(resource))
		{
			function_3fa970(device->time, 2);
			return;
		}
		resource = parent;
	}
	dword lock_time = resource->lock;
	if (is_set(resource))
	{
		function_3fa970(device->time, 2);
		return;
	}
	if (lock_time != 0)
		function_3fa970(lock_time, 0x10);
}

void __stdcall function_3fade0()
{
	s_registers *registers = data_407488->field_1c28;
	__asm sfence
	registers->field_100410 |= 0x10000;
	dword value;
	do
		value = registers->field_100410;
	while (value & 0x10000);
}

push_dword *__stdcall function_3fae10(dword count)
{
	function_401030(data_407488, 0);
	return reserve_push(count + 1);
}

void __stdcall function_3fae60(push_dword *push, dword method, const dword (*matrix)[4])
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

void __stdcall function_3faed0(dword type, dword start, dword count)
{
	s_device *device = data_407488;
	function_401030(device, 0);
	dword batches = ((count - 1) >> 8) + 1;
	push_dword *push = reserve_push(batches + 5);
	push[0] = 0x417fc;
	push[1] = type;
	push[2] = (batches << 18) + 0x40001810;
	while (count > 0x100)
	{
		push[3] = start | 0xff000000;
		push++;
		start += 0x100;
		count -= 0x100;
	}
	push[3] = (count - 1) << 24 | start;
	push[4] = 0x417fc;
	push[5] = 0;
	device->put = push + 6;
}

// the copy loops are assembly in retail
void __stdcall function_3fafa0(dword type, dword count, const word *indices)
{
	s_device *device = data_407488;
	function_401030(device, device->field_1c);
	device->flags |= 0x800;
	push_dword *push = reserve_push(0x209);
	push_1(push, 0x417fc, type);
	push += 2;
	dword unaligned = (dword)-(int)push >> 2 & 7;
	if (count >= unaligned * 2 + 0x3e)
	{
		if (unaligned != 0)
		{
			unaligned--;
			*push = (unaligned << 18) + 0x40001800;
			__asm
			{
				mov esi, indices
				mov edi, push
				add edi, 4
				mov ecx, unaligned
				rep movsd
			}
			indices += unaligned * 2;
			push += unaligned + 1;
			count -= unaligned * 2;
		}
		dword words;
		dword rest = count - count / 0x3fe * 0x3fe;
		if (rest >= 0x3e)
			words = ((rest >> 1) + 1 & ~0xf) - 1;
		else
			words = 0x1ff;
		do
		{
			*push = (words << 18) + 0x40001800;
			__asm
			{
				mov esi, indices
				mov edi, push
				mov ecx, words
				sub ecx, 0fh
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
			count -= words * 2;
			indices += words * 2;
			device->put = push + words + 1;
			push = reserve_push(0x204);
			words = 0x1ff;
		}
		while (count >= 0x3fe);
		__asm emms
	}
	dword words = count >> 1;
	*push = (words << 18) + 0x40001800;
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
	if (count & 1)
	{
		push_1(push, 0x41808, *indices);
		push += 2;
	}
	push_1(push, 0x417fc, 0);
	device->put = push + 2;
	dword flags = device->flags;
	device->flags = flags & ~0x1800;
	if (flags & 0x1000)
		function_3fa680(1);
}

void __stdcall function_3fb280(dword index, dword a, dword b)
{
	s_device *device = data_407488;
	push_dword *push = begin_push(device);
	push[0] = 0x81880 + index * 8;
	push[1] = a;
	push[2] = b;
	device->put = push + 3;
}

void __stdcall function_3fb2d0(int index, dword a, dword b, dword c, dword d)
{
	s_device *device = data_407488;
	push_dword *push = begin_push(device);
	dword method = index == -1 ? 0x1518 : 0x1a00 + index * 16;
	push[0] = method + 0x100000;
	push[1] = a;
	push[2] = b;
	push[3] = c;
	push[4] = d;
	device->put = push + 5;
}

void __stdcall function_3fb330(dword index, short a, short b)
{
	s_device *device = data_407488;
	push_dword *push = begin_push(device);
	push[0] = 0x41900 + index * 4;
	push[1] = b << 16 | (word)a;
	device->put = push + 2;
}

void __stdcall function_3fb380(dword index, byte a, byte b, byte c, byte d)
{
	s_device *device = data_407488;
	push_dword *push = begin_push(device);
	push[0] = 0x41940 + index * 4;
	push[1] = ((d << 8 | c) << 8 | b) << 8 | a;
	device->put = push + 2;
}

void __stdcall function_3fb3e0(dword index, dword color)
{
	s_device *device = data_407488;
	push_dword *push = begin_push(device);
	push[0] = 0x41940 + index * 4;
	push[1] = (color & 0xff00ff00) | (color & 0xff) << 16 | (color >> 16) & 0xff;
	device->put = push + 2;
}

void __stdcall function_3fb440(dword type)
{
	s_device *device = data_407488;
	function_400fa0();
	push_dword *push = begin_push(device);
	push[0] = 0x417fc;
	push[1] = type;
	device->put = push + 2;
	device->flags |= 0x800;
}

void __stdcall function_3fb480()
{
	s_device *device = data_407488;
	push_dword *push = begin_push(device);
	push[0] = 0x417fc;
	push[1] = 0;
	device->put = push + 2;
	dword flags = device->flags;
	device->flags = flags & ~0x1800;
	if (flags & 0x1000)
		function_3fa680(1);
}

void __stdcall function_3fb4d0(s_resource *owner)
{
	s_private_data **link = &data_408644;
	s_private_data *entry = *link;
	while (entry != 0)
	{
		if (entry->owner == owner)
		{
			*link = entry->next;
			if (entry->flags & 1)
				entry->object->release();
			XMemFreeDefault(entry, 0x24800000);
			entry = *link;
		}
		else
		{
			link = &entry->next;
			entry = entry->next;
		}
	}
}

void __stdcall function_3fb520(s_resource *resource)
{
	dword type = resource->common & 0x70000;
	if (type != 0x50000 || (resource->common & 0x80000000))
		function_3fad50(resource);
	function_3fb4d0(resource);
	dword block;
	if (type == 0x50000)
	{
		if (!(resource->common & 0x80000000))
			goto header;
	}
	else if (type == 0x20000)
	{
		if (resource->common & 0x80000000)
			goto header;
		block = resource->data;
		goto release;
	}
	else if (type == 0x10000 || type == 0x60000)
		goto header;
	block = resource->data | 0x80000000;
release:
	XMemFreeDefault((void *)block, 0xa1800000);
header:
	function_0122c0(resource, 0x24800000);
}

void __stdcall function_3fb5a0(s_resource *resource)
{
	if ((resource->common & 0x780000) == 0x80000)
	{
		s_resource *parent = parent_of(resource);
		if (parent != 0)
		{
			parent->common -= 0x80000;
			if (!(parent->common & 0x78ffff))
				function_3fb520(parent);
		}
		if (!(resource->common & 0xffff))
		{
			function_3fb520(resource);
			return;
		}
	}
	resource->common -= 0x80000;
}

__forceinline dword add_reference(s_resource *resource)
{
	if (!(resource->common & 0xffff))
	{
		s_resource *parent = parent_of(resource);
		if (parent != 0)
			function_3fb600(parent);
	}
	return ++resource->common & 0xffff;
}

dword __stdcall function_3fb600(s_resource *resource)
{
	return add_reference(resource);
}

dword __stdcall function_3fb640(s_resource *resource)
{
	if ((resource->common & 0xffff) == 1)
	{
		s_resource *parent = parent_of(resource);
		if (parent != 0)
			function_3fb640(parent);
		if (!(resource->common & 0x780000))
		{
			function_3fb520(resource);
			return 0;
		}
	}
	return --resource->common & 0xffff;
}

dword __stdcall function_3fb690(const s_surface *resource)
{
	switch (resource->common & 0x70000)
	{
	case 0:
		return 6;
	case 0x10000:
		return 7;
	case 0x20000:
		return 8;
	case 0x30000:
		return 9;
	case 0x40000:
		if (resource->format & 4)
			return 5;
		return (resource->format & 0xf0) > 0x20 ? 4 : 3;
	case 0x50000:
		return (resource->format & 0xf0) > 0x20 ? 2 : 1;
	case 0x60000:
		return 10;
	default:
		__assume(0);
	}
}

dword __stdcall function_3fb710(s_resource *resource)
{
	s_device *device = data_407488;
	s_resource *parent = parent_of(resource);
	if (parent != 0)
	{
		if (is_set(resource))
			return 1;
		resource = parent;
	}
	if (is_set(resource))
		return 1;
	dword time = resource->lock;
	if (time != 0)
	{
		dword gpu_time = *device->gpu_time;
		if (device->time - time < device->time - gpu_time)
			return 1;
	}
	resource->lock = 0;
	return 0;
}

s_surface *__stdcall function_3fb7a0(dword data, s_resource *parent, dword format, dword size)
{
	s_surface *surface = (s_surface *)XMemAllocDefault(sizeof(s_surface), 0x64800000);
	if (surface == 0)
		return 0;
	surface->common = 0x1050001;
	surface->data = data & 0xfffffff;
	surface->format = format;
	surface->size = size;
	surface->parent = parent;
	surface->lock = 0;
	add_reference(parent);
	return surface;
}

void __stdcall function_3fb810()
{
	s_device *device = data_407488;
	push_dword *push = begin_push(device);
	push_3(push, 0xc0180, 2, 3, 3);
	push[4] = 0x180190;
	push[5] = 4;
	push[6] = 9;
	push[7] = 10;
	push[8] = 3;
	push[9] = 3;
	push[10] = 8;
	push_1(push + 11, 0x401a8, 12);
	push_1(push + 13, 0x41d6c, 0);
	device->put = push + 15;
	push = begin_push(device);
	push_1(push, 0x409fc, 1);
	push_color(push + 2, 0x100a50, 0.0f, 0.0f, 0.0f, 1.0f);
	push_1(push + 7, 0x416bc, 1);
	push_1(push + 9, 0x41e78, 0x210000);
	push_1(push + 11, 0x41d80, 1);
	push_1(push + 13, 0x41e68, 0x7f800000);
	device->put = push + 15;
	function_3f6e10(0);
}

void __stdcall function_3fb910()
{
	s_device *device = data_407488;
	push_dword *push = begin_push(device);
	push_1(push, 0x40000, 0xd);
	push_1(push + 2, 0x42000, 0xe);
	push_1(push + 4, 0x44000, 0x10);
	push_1(push + 6, 0x46000, 0x11);
	push_1(push + 8, 0x4a000, 0x12);
	push += 10;
	push_1(push, 0x42180, 7);
	push_1(push + 2, 0x442fc, 3);
	memset(device->field_194c, 0, sizeof(device->field_194c));
	memset(device->field_192c, 0, sizeof(device->field_192c));
	device->field_192c[0] = 0;
	device->field_192c[1] = 3;
	push_2(push + 4, 0x86184, 3, 0xb);
	push += 7;
	push[0] = 0x1c4184;
	push[1] = 0x19;
	push[2] = 0x19;
	push[3] = 0x19;
	push[4] = 0x19;
	push[5] = 0x19;
	push[6] = 0x19;
	push[7] = 0x11;
	push += 8;
	device->put = push;
	function_3fb810();
}

extern void (__stdcall *const data_403af8[])(dword);      // the render states that have a function of their own, from number 136 on
extern const dword data_404080[];              // the first value of each render state
extern const byte data_404060[32];             // and of each texture stage state
extern const dword data_43e640[];
extern const dword data_43e6f0[];

__forceinline void set_render_state(int state, dword value)
{
	if (state < 92)
	{
		function_3f5cf0(data_43e6f0[state], value);
		data_407498[state] = value;
	}
	else if (state < 136)
	{
		data_407490 |= data_43e640[state - 92];
		data_407498[state] = value;
	}
	else
		data_403af8[state - 136](value);
}

__forceinline void clear_texture(dword stage)
{
	s_device *device = data_407488;
	s_resource *texture = device->textures[stage];
	if (texture != 0)
	{
		texture->lock = device->time;
		release_internal_reference(texture);
	}
	device->textures[stage] = 0;
	push_dword *push = begin_push(device);
	push_1(push, 0x41b0c + stage * 64, 0);
	device->put = push + 2;
	device->field_c[stage] = 0x80000000;
	data_407490 |= 0x4800;
}

void __stdcall function_3fba30()
{
	s_device *device = data_407488;
	for (dword i = 0; i < 10; i++)
		function_3f7ff0(i, data_403a98);
	for (dword state = 57; state < 166; state++)
	{
		if (state != 154 && state != 126 && state != 127)
			set_render_state(state, data_404080[state - 57]);
	}
	set_render_state(143, device->field_1a20 != 0);
	for (dword stage = 0; stage < 4; stage++)
	{
		for (dword type = 0; type < 32; type++)
			function_3f5f30(stage, type, data_404060[type]);
		function_3f5d20(stage, stage);
		clear_texture(stage);
	}
	device = data_407488;
	data_404dd0[0][12] = 4;
	data_404dd0[0][16] = 2;
	data_407490 |= 0x800;
	device->field_ef8 = 0.53125f;
	device->field_efc = 0.53125f;
	function_3f6f40(device);
	push_dword *push = begin_push(device);
	device->put = function_3f6190(device, push);
}
