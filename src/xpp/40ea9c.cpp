// The host controller's driver: ports, the lists of endpoints, bandwidth, the interrupt and what follows it, isochronous endpoints.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

#define PHYSICAL(p) ((dword)(p) - data_55f000.to_physical)
#define VIRTUAL(type, address) ((type *)(data_55f000.to_physical + (address)))
#define ADDRESS(x) ((x) & ~0xf)   // the low four bits of a link are flags

// ---- ports of the root hub

void __stdcall function_40ea9c(s_host *host, dword port, void (__stdcall *done)(long, void *), void *context)
{
	host->port_done = done;
	host->port_context = context;
	s_port_status status;
	status.current = 0x10;
	host->registers->root_port[port - 1] = status.value;
	start_timer(&host->port_timer, -1000000, &host->port_dpc);
}

void __stdcall function_40eae9(s_host *host, dword port)
{
	s_port_status status;
	status.current = 1;
	host->registers->root_port[port - 1] = status.value;
}

extern "C" void __stdcall function_40eb06(KDPC *, void *context, void *, void *)
{
	s_host *host = (s_host *)context;
	void (__stdcall *done)(long, void *) = host->port_done;
	void *port_context = host->port_context;
	if (done != 0)
	{
		host->port_done = 0;
		host->port_context = 0;
		done(0x80000600, port_context);
	}
}

void __fastcall function_40eb31(s_host *host)
{
	volatile s_registers *registers = host->registers;
	dword count = host->port_count;
	s_port_status status;
	status.value = registers->root_port[0];
	s_port_changes changes;
	memset(&changes, 0, sizeof(changes));
	dword mask = 1;
	for (dword i = 0; i < count; i++)
	{
		status.value = registers->root_port[i];
		if (status.changed & 0x10)
		{
			struct { void (__stdcall *done)(long, void *); void *context; } wait;
			wait.done = host->port_done;
			wait.context = host->port_context;
			if (wait.done != 0)
			{
				KeCancelTimer(&host->port_timer);
				host->port_done = 0;
				host->port_context = 0;
				wait.done((status.value & 0x200) << 15, wait.context);
			}
		}
		if (status.changed & 1)
		{
			changes.changed |= mask;
			if (status.current & 1)
				changes.connected |= mask;
		}
		status.current = 0;
		mask <<= 1;
		registers->root_port[i] = status.value;
	}
	function_40ea0d(host, &changes);
}

// ---- transfer descriptors and lists of endpoints

void __fastcall function_40ec0d(s_host *host, s_endpoint *endpoint)
{
	s_endpoint **list;
	volatile dword *head;
	if (endpoint->type == 0)
	{
		list = &host->control_list;
		head = &host->registers->control_head;
	}
	else
	{
		list = &host->bulk_list;
		head = &host->registers->bulk_head;
	}
	endpoint->next = *list;
	*list = endpoint;
	if (endpoint->next == 0)
		endpoint->next_address = 0;
	else
		endpoint->next_address = endpoint->next->address;
	*head = endpoint->address;
}

void __fastcall function_40ec4a(s_host *host, s_endpoint *endpoint)
{
	s_endpoint **list;
	volatile dword *head;
	if (endpoint->type == 0)
	{
		list = &host->control_list;
		head = &host->registers->control_head;
	}
	else
	{
		list = &host->bulk_list;
		head = &host->registers->bulk_head;
	}
	s_endpoint *entry = *list;
	s_endpoint *before = 0;
	do
	{
		if (endpoint == entry)
			break;
		before = entry;
		entry = entry->next;
	}
	while (entry != 0);
	if (before != 0)
	{
		before->next = entry->next;
		before->next_address = entry->next_address;
	}
	else
	{
		*list = entry->next;
		*head = entry->next_address;
	}
}

// ---- bandwidth of the endpoints that are polled

void __fastcall function_40ecb0(s_host *host, dword address, byte index)
{
	if (index >= 32)
		host->shared->periodic[function_40ec9a(5, index - 32)] = address;
	else
	{
		byte below = index * 2 + 1;
		for (byte i = 0; i < 2; i++)
		{
			s_interval *interval = &host->intervals[below];
			if (interval->first == 0)
				function_40ecb0(host, address, below);
			else
				interval->last->next_address = address;
			below = index << 1;
			if (below == 0)
				break;
		}
	}
}

__forceinline s_interval *at(s_interval *intervals, byte index)
{
	return &intervals[index];
}

__forceinline long load(s_interval *interval)
{
	return interval->below + interval->own;
}

__forceinline long load_of(s_host *host, byte index)
{
	s_interval *interval = &host->intervals[index];
	return interval->below + interval->own;
}

long __fastcall function_40ed27(s_host *host, s_endpoint *endpoint)
{
	byte index, last, end, i;
	word best;
	if (endpoint->type == 3)
	{
		s_interval *tree = host->intervals;
		byte size;
		for (size = 32; size > endpoint->interval; size >>= 1)
			;
		best = 12000;
		i = size;
		end = (size << 1) - 1;
		for (; i <= end; i++)
		{
			word load = tree[i].own + tree[i].above + tree[i].below;
			if (load < best)
			{
				best = load;
				index = i;
			}
		}
	}
	else
	{
		index = 0;
		best = host->intervals[0].below + host->intervals[0].own;
	}
	if (endpoint->bandwidth + best > host->field_414)
		return 0x80000800;
	s_interval *interval = at(host->intervals, index);
	endpoint->interval_index = index;
	interval->own += endpoint->bandwidth;
	if (index == 0)
	{
		last = 1;
		i = 1;
	}
	else
	{
		i = last = index;
		i <<= 1;
		last = last * 2 + 1;
	}
	while (last <= 64)
	{
		for (byte j = i; j <= last; j++)
			at(host->intervals, j)->above += endpoint->bandwidth;
		i <<= 1;
		last = last * 2 + 1;
	}
	i = index;
	s_interval *tree = host->intervals;
	while (i > 1)
	{
		byte beside = *(volatile byte *)&i ^ 1;
		s_interval *other = &host->intervals[beside];
		s_interval *one = &host->intervals[i];
		if (load(one) <= load(other))
			break;
		byte parent = i >> 1;
		tree[parent].below = (word)load(one);
		i = parent;
	}
	if (i == 1)
		host->intervals[0].below = load(&host->intervals[1]);
	if (interval->first == 0)
	{
		byte above = index;
		while (1)
		{
			above >>= 1;
			if (host->intervals[above].first != 0)
				break;
			if (above == 0)
				break;
		}
		s_endpoint *next = host->intervals[above].first;
		if (next != 0)
			endpoint->next_address = next->address;
		interval->last = interval->first = endpoint;
		endpoint->next = 0;
	}
	else
	{
		endpoint->next = interval->first;
		interval->first = endpoint;
		endpoint->next_address = endpoint->next->address;
	}
	function_40ecb0(host, endpoint->address, index);
	return 0;
}

void __fastcall function_40ef03(s_host *host, s_endpoint *endpoint)
{
	byte first, last;
	s_endpoint *before = 0;
	word bandwidth = endpoint->bandwidth;
	byte index = endpoint->interval_index;
	byte place = endpoint->interval_index;
	s_interval *interval = &host->intervals[index];
	s_endpoint *entry = interval->first;
	do
	{
		if (entry == endpoint)
			break;
		before = entry;
		entry = entry->next;
	}
	while (entry != 0);
	dword address;
	s_endpoint *after = entry->next;
	if (after == 0)
	{
		interval->last = before;
		address = 0;
		if (index != 0)
		{
			last = index;
			while (1)
			{
				last >>= 1;
				if (at(host->intervals, last)->first != 0)
					break;
				if (last == 0)
					break;
			}
			after = at(host->intervals, last)->first;
			if (after != 0)
				address = after->address;
		}
	}
	else
		address = after->address;
	if (before == 0)
	{
		interval->first = entry->next;
		function_40ecb0(host, address, place);
	}
	else
	{
		before->next = entry->next;
		before->next_address = address;
	}
	interval->own -= bandwidth;
	if (index == 0)
	{
		last = 1;
		first = 1;
	}
	else
	{
		first = last = index;
		first <<= 1;
		last = last * 2 + 1;
	}
	while (last <= 64)
	{
		for (byte i = first; i <= last; i++)
			at(host->intervals, i)->above -= endpoint->bandwidth;
		last <<= 1;
		first <<= 1;
		last++;
	}
	s_interval *tree = host->intervals;
	while (index > 1)
	{
		byte beside = index ^ 1;
		first = index >> 1;
		if ((tree[index].below + tree[index].own) <= (tree[beside].below + tree[beside].own))
		{
			if ((tree[beside].below + tree[beside].own) == tree[first].below)
				break;
			index = beside;
		}
		tree[first].below = (word)(tree[index].below + tree[index].own);
		index = first;
	}
	if (index == 1)
		host->intervals[0].below = load(&host->intervals[1]);
}

// ---- interrupt

extern dword data_48423c;         // number of interrupts

extern "C" BOOLEAN __stdcall function_40f07c(KINTERRUPT *, void *context)
{
	s_host *host = (s_host *)context;
	volatile s_registers *registers = host->registers;
	data_48423c++;
	dword enabled = registers->interrupt_enable;
	dword interrupts = registers->interrupt_status & enabled;
	if (interrupts != 0 && enabled & 0x80000000)
	{
		registers->interrupt_disable = 0x80000000;
		if (interrupts & 1)
		{
			registers->interrupt_status = 1;
			interrupts &= ~1;
		}
		if (interrupts & 0x20)
		{
			host->frame_high += 0x10000 - ((host->shared->frame ^ host->frame_high) & 0x8000);
			registers->interrupt_status = 0x20;
			interrupts &= ~0x20;
		}
		if (interrupts != 0)
		{
			host->interrupts = interrupts;
			KeInsertQueueDpc(&host->interrupt_dpc, 0, 0);
		}
		else
			host->registers->interrupt_enable = 0x80000000;
		return 1;
	}
	return 0;
}

// keeps the length of a frame in step with the clock of the sound chip
void __fastcall function_40f136(s_host *host)
{
	dword high = host->frame_high;
	dword frame;
	dword clock;
	__asm cli
	frame = host->shared->frame;
	clock = *(volatile dword *)0xfe80200c;
	__asm sti
	frame = whole_frame(frame, high);
	dword elapsed = frame - host->clock_frame;
	if (elapsed < 20)
		return;
	long before = host->clock_offset;
	long offset = frame * 48 - clock;
	if (before == 0)
	{
		host->clock_drift = 0;
		host->clock_offset = offset;
		host->clock_frame = frame;
		return;
	}
	long drift = offset - before;
	if (drift < 0)
		drift += 47;
	drift /= 48;
	long old_drift = host->clock_drift;
	long change = drift - old_drift;
	long adjust = 0;
	if (change == 0)
	{
		if (drift != 0 && elapsed > 25000)
		{
			host->clock_frame = frame;
			adjust = 1;
		}
	}
	else
	{
		host->clock_drift = drift;
		host->clock_frame = frame;
		if (change > 3 || change < -3)
		{
			host->clock_drift = 0;
			host->clock_offset = offset;
			host->clock_frame = frame;
		}
		else if (drift != 0 && (change > 0 && old_drift >= 0 || change < 0 && old_drift <= 0))
			adjust = 1;
	}
	if (adjust)
	{
		volatile s_registers *registers = host->registers;
		s_frame_interval interval;
		interval.value = registers->frame_interval;
		if (drift > 0)
		{
			if (interval.interval < 12001)
				interval.interval++;
		}
		else
		{
			if (interval.interval > 11985)
				interval.interval--;
		}
		interval.toggle ^= 1;
		registers->frame_interval = interval.value;
	}
}

// ---- finished transfers

void __fastcall function_40f249(s_host *host, s_endpoint *endpoint, s_request *request)
{
	endpoint->running--;
	if (request->buffer != 0)
		MmLockUnlockBufferPages(request->buffer, request->locked, 1);
	if (request->flags & 1)
	{
		s_request *before = 0;
		s_request *entry = host->cancelled;
		while (entry != 0)
		{
			if (request == entry)
				break;
			before = entry;
			entry = entry->queued;
		}
		if (entry != 0)
		{
			if (before == 0)
				host->cancelled = entry->queued;
			else
				before->queued = entry->queued;
			entry->queued = 0;
			endpoint->pauses--;
			if (endpoint->pauses == 0)
			{
				endpoint->flags &= ~0x20;
				endpoint->control.skip = 0;
			}
		}
	}
	request->flags |= 8;
	function_40b040(request);
}

void __fastcall function_40f2c5(s_host *host, s_endpoint *endpoint)
{
	switch (endpoint->type)
	{
	case 3:
		endpoint->used--;
		function_41028a(host, endpoint);
		break;
	case 2:
		data_55f000.field_26++;
		function_4102dd(host);
		break;
	case 0:
		data_55f000.field_22++;
		function_41032a(host);
		break;
	}
}

// how many bytes of a descriptor were transferred
__forceinline long transferred(s_transfer_descriptor *descriptor)
{
	if (descriptor->buffer != 0)
	{
		long from = descriptor->buffer & 0xfff;
		long to = descriptor->end & 0xfff;
		long count;
		if (to >= from)
			count = descriptor->length - to + from;
		else
			count = descriptor->length - to + from - 0x1000;
		return count - 1;
	}
	return descriptor->length;
}

void __fastcall function_40f2f7(s_host *host, s_transfer_descriptor *descriptor)
{
	s_request *request = descriptor->request;
	s_endpoint *endpoint = descriptor->endpoint;
	byte failed = 1;
	if (descriptor->control.condition == 9 && request->short_ok)
	{
		request->length += transferred(descriptor);
		request->status = 0;
		failed = 0;
	}
	else
	{
		if (descriptor->control.condition == 15)
			request->status = 0xc000000f;
		request->status = descriptor->control.condition | 0xc0000000;
	}
	dword next = ADDRESS(endpoint->head);
	byte last;
	do
	{
		last = descriptor->flags & 2;
		function_40ebf0(descriptor);
		function_40f2c5(host, endpoint);
		descriptor = VIRTUAL(s_transfer_descriptor, next);
		next = descriptor->next;
	}
	while (!(descriptor->kind == 2 && !failed) && !last);
	endpoint->head = ADDRESS(descriptor->address) | endpoint->head & 0xf;
	if (last)
		function_40f249(host, endpoint, request);
	if (endpoint->type == 0 || !failed)
		endpoint->head &= ~1;
}

void __fastcall function_40f3eb(s_host *host, s_transfer_descriptor *descriptor)
{
	s_endpoint *endpoint = descriptor->endpoint;
	s_request *request = descriptor->request;
	if (descriptor->kind == 1)
	{
		function_40ebf0(VIRTUAL(s_transfer_descriptor, descriptor->end - 7));
		data_55f000.field_22++;
	}
	if (descriptor->control.condition != 0)
	{
		function_40f2f7(host, descriptor);
		return;
	}
	request->length += transferred(descriptor);
	byte last = descriptor->flags & 2;
	function_40ebf0(descriptor);
	function_40f2c5(host, endpoint);
	if (last)
	{
		request->status = 0;
		function_40f249(host, endpoint, request);
	}
}

// ---- what had to wait for the end of a frame; the result tells whether something still waits

byte __fastcall function_40f497(s_host *host, dword frame)
{
	s_request *left = 0;
	while (host->cancelled != 0)
	{
		s_request *request = host->cancelled;
		host->cancelled = request->queued;
		s_endpoint *endpoint = (s_endpoint *)request->endpoint;
		if (frame < endpoint->frame)
		{
			request->queued = left;
			left = request;
		}
		else if (endpoint->flags & 0x40)
		{
			endpoint->frame = frame + 1;
			endpoint->flags &= ~0x40;
			request->queued = left;
			left = request;
		}
		else
		{
			dword before = 0;
			dword head = endpoint->head;
			dword address = ADDRESS(head);
			dword first = address;
			s_transfer_descriptor *descriptor = VIRTUAL(s_transfer_descriptor, address);
			while (request != descriptor->request)
			{
				if (address == endpoint->tail)
					break;
				before = address;
				address = descriptor->next;
				descriptor = VIRTUAL(s_transfer_descriptor, address);
			}
			endpoint->head = ADDRESS(descriptor->next) | head & 0xf;
			descriptor->control.condition = 15;
			function_40f3eb(host, descriptor);
			if (before != 0)
			{
				VIRTUAL(s_transfer_descriptor, before)->next = ADDRESS(endpoint->head);
				endpoint->head = ADDRESS(first) | endpoint->head & 0xf;
			}
			endpoint->pauses--;
			if (endpoint->pauses == 0)
			{
				endpoint->flags &= ~0x20;
				endpoint->control.skip = 0;
			}
		}
	}
	host->cancelled = left;
	return left != 0 ? 1 : 0;
}

void __fastcall function_40f599(s_host *host, s_endpoint *endpoint)
{
	byte done = 0;
	while (!done)
	{
		dword address = ADDRESS(endpoint->head);
		if (address == 0)
			break;
		s_transfer_descriptor *descriptor = VIRTUAL(s_transfer_descriptor, address);
		if (address != endpoint->tail)
		{
			descriptor->control.condition = 15;
			endpoint->head = ADDRESS(descriptor->next) | endpoint->head & 0xf;
			function_40f3eb(host, descriptor);
		}
		else
		{
			endpoint->tail = 0;
			endpoint->head &= 0xf;
			function_40ebf0(descriptor);
			done = 1;
		}
	}
}

byte __fastcall function_40f5ef(s_host *host, dword frame)
{
	s_request *left = 0;
	while (host->flushed != 0)
	{
		s_request *request = host->flushed;
		host->flushed = request->queued;
		s_endpoint *endpoint = (s_endpoint *)request->endpoint;
		if (frame < endpoint->frame)
		{
			request->close.link = left;
			left = request;
		}
		else if (endpoint->flags & 0x40)
		{
			endpoint->frame = frame + 1;
			endpoint->flags &= ~0x40;
			request->close.link = left;
			left = request;
		}
		else
		{
			function_40f599(host, endpoint);
			endpoint->pauses--;
			if (endpoint->pauses == 0)
			{
				endpoint->flags &= ~0x20;
				endpoint->control.skip = 0;
			}
			request->status = 0;
			function_40b040(request);
		}
	}
	host->flushed = left;
	return left != 0 ? 1 : 0;
}

byte __fastcall function_40f676(s_host *host, dword frame)
{
	s_request *left = 0;
	while (host->closed != 0)
	{
		s_request *request = host->closed;
		host->closed = request->close.link;
		s_endpoint *endpoint = (s_endpoint *)request->endpoint;
		if (frame < endpoint->frame)
		{
			request->close.link = left;
			left = request;
		}
		else if (endpoint->flags & 0x40)
		{
			endpoint->flags &= ~0x40;
			request->close.link = left;
			left = request;
		}
		else if (request->function == 0x4a)
			function_40fa69(host, request);
		else
		{
			function_40f599(host, endpoint);
			dword *toggle = request->close.toggle;
			if (toggle != 0)
			{
				dword mask = 1 << endpoint->control.number;
				if (endpoint->control.direction == 2)
					mask <<= 16;
				if (endpoint->head & 2)
					*toggle |= mask;
				else
					*toggle &= ~mask;
			}
			endpoint->next = data_55f000.endpoints;
			data_55f000.endpoints = endpoint;
			request->status = 0;
			function_40b040(request);
		}
	}
	host->closed = left;
	return left != 0 ? 1 : 0;
}

extern "C" void __stdcall function_40f750(KDPC *, void *context, void *, void *)
{
	s_host *host = (s_host *)context;
	volatile s_registers *registers = host->registers;
	byte again = 0;
	dword interrupts = host->interrupts;
	host->interrupts = 0;
	function_40f136(host);
	if (interrupts & 2)
	{
		s_transfer_descriptor *list = 0;
		dword *done_head = &host->shared->done_head;
		dword address = ADDRESS(*done_head);
		*done_head = 0;
		while (address != 0)
		{
			s_transfer_descriptor *descriptor = VIRTUAL(s_transfer_descriptor, address);
			address = descriptor->next;
			descriptor->next = (dword)list;
			list = descriptor;
		}
		while (list != 0)
		{
			s_transfer_descriptor *descriptor = list;
			list = (s_transfer_descriptor *)list->next;
			if (descriptor->control.isochronous)
				function_40fdd2(host, (s_isochronous_descriptor *)descriptor);
			else
				function_40f3eb(host, descriptor);
		}
		interrupts &= ~2;
		registers->interrupt_status = 2;
		host->registers->command_status = 6;
	}
	if (interrupts & 4)
	{
		interrupts &= ~4;
		registers->interrupt_status = 4;
		registers->interrupt_disable = 4;
	}
	dword frame = function_40f112(host);
	if (function_40f497(host, frame))
		again = 1;
	if (function_40f5ef(host, frame))
		again = 1;
	if (function_40f676(host, frame))
		again = 1;
	if (again)
	{
		host->registers->interrupt_status = 4;
		host->registers->interrupt_enable = 4;
	}
	if (interrupts & 0x40)
	{
		function_40eb31(host);
		interrupts &= ~0x40;
		registers->interrupt_status = 0x40;
	}
	if (interrupts != 0)
		registers->interrupt_status = interrupts;
	registers->interrupt_enable = 0x80000000;
}

// ---- isochronous endpoints: a ring of descriptors followed by the endpoint, in one block

long __fastcall function_40f878(s_host *host, s_request *request)
{
	long result;
	dword count = data_55f000.field_2c;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	void *block = function_40f866();
	if (block == 0)
		result = 0x80000100;
	else
	{
		memset(block, 0, count * sizeof(s_isochronous_descriptor) + sizeof(s_endpoint));
		s_endpoint *endpoint = (s_endpoint *)((s_isochronous_descriptor *)block + count);
		endpoint->descriptors = (s_isochronous_descriptor *)block;
		endpoint->address = PHYSICAL(endpoint);
		endpoint->type = 1;
		endpoint->interval = 1;
		endpoint->bandwidth = function_40b054(request->open_isochronous.packet_size, 1, 0);
		endpoint->limit = (byte)count;
		endpoint->flags = request->open_isochronous.repeat & 1;
		endpoint->control.address = request->open_isochronous.address;
		endpoint->control.number = request->open_isochronous.number;
		endpoint->control.direction = request->open_isochronous.number & 0x80 ? 2 : 1;
		endpoint->control.low_speed = 0;
		endpoint->control.skip = 1;
		endpoint->control.isochronous = 1;
		endpoint->control.packet_size = request->open_isochronous.packet_size;
		endpoint->tail = PHYSICAL(endpoint->descriptors);
		endpoint->head = ADDRESS(endpoint->tail) | endpoint->head & 0xf;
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
		result = function_40ed27(host, endpoint);
		if (result >= 0)
			request->endpoint = endpoint;
		else
		{
			request->endpoint = 0;
			*(void **)block = data_55f000.isochronous_endpoints;
			data_55f000.isochronous_endpoints = block;
		}
	}
	request->status = result;
	KfLowerIrql(irql);
	return result;
}

long __fastcall function_40fa25(s_host *host, s_request *request)
{
	s_endpoint *endpoint = (s_endpoint *)request->endpoint;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	function_40ef03(host, endpoint);
	function_40da29(host, endpoint);
	request->close.link = host->closed;
	host->closed = request;
	KfLowerIrql(irql);
	return 0x40000000;
}

__forceinline void unlock_pages(s_isochronous_descriptor *descriptor)
{
	MmLockUnlockPhysicalPage(descriptor->buffer, 1);
	if ((descriptor->buffer ^ descriptor->end) & 0xfffff000)
		MmLockUnlockPhysicalPage(descriptor->end, 1);
}

void __fastcall function_40fa69(s_host *, s_request *request)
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
	*(void **)block = data_55f000.isochronous_endpoints;
	data_55f000.isochronous_endpoints = block;
	request->status = 0;
	function_40b040(request);
}

long __fastcall function_40faf2(s_host *host, s_request *request)
{
	long result = 0;
	s_endpoint *endpoint = (s_endpoint *)request->endpoint;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (endpoint->limit == endpoint->attached)
		result = 0xc0000d00;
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
		dword offset = (dword)buffer->data & 0xfff;
		dword start = offset;
		for (dword i = 0; i < buffer->count; i++)
		{
			descriptor->offsets[i] = (word)offset | 0xe000;
			offset += buffer->lengths[i];
		}
		dword length = offset - start;
		MmLockUnlockBufferPages(buffer->data, length, 0);
		descriptor->buffer = MmGetPhysicalAddress(buffer->data);
		descriptor->end = MmGetPhysicalAddress(buffer->data + length - 1);
		if (endpoint->flags & 1)
			memcpy(descriptor->saved, descriptor->offsets, sizeof(descriptor->saved));
		if (endpoint->flags & 2)
		{
			dword frame = function_40f112(host) + 1;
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
	function_40b040(request);
	return result;
}

long __fastcall function_40fc59(s_host *host, s_request *request)
{
	long result = 0;
	s_endpoint *endpoint = (s_endpoint *)request->endpoint;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (endpoint->flags & 2)
	{
		result = 0xc0000e00;
		goto done;
	}
	dword frame;
	frame = function_40f112(host);
	if (endpoint->flags & 4)
	{
		endpoint->flags &= ~4;
		if (endpoint->frame == frame)
		{
			KfLowerIrql(irql);
			LARGE_INTEGER delay;
			delay.QuadPart = -10000;
			KeDelayExecutionThread(0, 0, &delay);
			irql = KeRaiseIrqlToDpcLevel();
		}
		frame = function_40f112(host);
	}
	if (endpoint->flags & 1 && endpoint->limit != endpoint->attached)
	{
		result = 0xc0001000;
		goto done;
	}
	dword start;
	start = frame + 1;
	if (!(request->start.at_once & 1))
	{
		long ahead = request->start.frame - start;
		if (ahead < 0 || ahead > 0x400)
		{
			result = 0xc0000b00;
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
	endpoint->flags |= 2;
	endpoint->next_frame = start;
done:
	KfLowerIrql(irql);
	request->status = result;
	function_40b040(request);
	return result;
}

long __fastcall function_40fd78(s_host *host, s_request *request)
{
	s_endpoint *endpoint = (s_endpoint *)request->endpoint;
	long result = 0;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (endpoint->flags & 2)
	{
		endpoint->control.skip = 1;
		endpoint->frame = function_40f112(host) + 2;
		endpoint->flags = endpoint->flags & ~2 | 4;
	}
	else
		result = 0xc0000f00;
	KfLowerIrql(irql);
	request->status = result;
	function_40b040(request);
	return result;
}

struct s_isochronous_result { dword condition; dword count; word offsets[8]; };

void __fastcall function_40fdd2(s_host *host, s_isochronous_descriptor *descriptor)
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
	if (endpoint->flags & 1)
	{
		dword frame = function_40f112(host) + 1;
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
	if (link)
		endpoint->tail = address;
	done(&result, context);
}
