// USB host stack: the list of needs, the tree of nodes, the dispatch of requests; the disk requests of the memory units.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

c_needs::c_needs(dword count, s_preallocation *in_types)
{
	type_count = count;
	types = in_types;
	node_count = 0;
	field_a1 = 0;
	memset(normal, 0, sizeof(normal));
	memset(more, 0, sizeof(more));
	memset(other, 0, sizeof(other));
	memset(&pool, 0, sizeof(pool));
}

c_node *c_nodes::function_40aff0()
{
	byte index = free;
	free = nodes[index].parent;
	nodes[index].parent = 0x80;
	nodes[index].child = 0x80;
	nodes[index].sibling = 0x80;
	nodes[index].extension = 0;
	nodes[index].field_7 = 0xff;
	return &nodes[index];
}

void __stdcall function_40b040(s_request *request)
{
	if (request->done != 0)
		request->done(request, request->context);
}

word __stdcall function_40b054(word size, byte kind, byte low_speed)
{
	dword overheads[4] = { 0, 9, 0, 13 };
	dword overhead = overheads[kind];
	dword time = (size + overhead) * 56 / 6;
	if (overhead == 0)
		time = 0;
	if (low_speed)
		time *= 8;
	return time;
}

s_driver *__stdcall function_40b09d(dword kind)
{
	for (s_driver **driver = data_4086d4; driver < data_4086ec; driver++)
		if (*driver != 0 && HIBYTE(kind) == (*driver)->class_code && LOBYTE(kind) == (*driver)->field_0)
			return *driver;
	return 0;
}

void c_node::function_40b117(s_request *request)
{
	function_40daa1(HOST(controller), request);
}

void *c_node::function_40b12a()
{
	return extension;
}

void *c_node::function_40b12e(void *in_extension)
{
	void *old = extension;
	extension = in_extension;
	return old;
}

byte c_node::function_40b13b()
{
	return child;
}

void c_node::function_40b13f(byte value)
{
	field_7 = value;
}

#define TRANSFER_ERRORS \
	case 0xc0000000: case 0xc0000001: case 0xc0000002: case 0xc0000003: case 0xc0000004: \
	case 0xc0000005: case 0xc0000006: case 0xc0000007: case 0xc0000008: case 0xc0000009: \
	case 0xc000000a: case 0xc000000b: case 0xc000000c: case 0xc000000d: case 0xc000000e

long __stdcall function_40b149(long status)
{
	switch (status)
	{
	TRANSFER_ERRORS:
	case 0xc0000010:
	case 0x80000000:
		return 0x45d;
	case 0x80000800:
		return 0x5aa;
	case 0x80000100:
		return 0xe;
	case 0xc000000f:
		return 0x4c7;
	default:
		return 0x1f;
	case 0x40000000:
		return 0x3e5;
	case 0:
		return 0;
	}
}

long __stdcall function_40b1b7(long status)
{
	switch (status)
	{
	TRANSFER_ERRORS:
	case 0xc0000010:
	case 0x80000000:
		return 0xc0000185;
	case 0x80000800:
	case 0x80000100:
		return 0xc000009a;
	case 0xc000000f:
		return 0xc0000120;
	default:
		return 0xc0000001;
	case 0x40000000:
		return 0x103;
	case 0:
		return 0;
	}
}

void *c_node::function_40b223()
{
	return data_484090.interface_descriptor;
}

void *c_node::function_40b229(byte in_type, byte in, byte skip)
{
	s_endpoint_descriptor *descriptor = (s_endpoint_descriptor *)data_484090.interface_descriptor;
	byte *end = data_484090.configuration + *(word *)(data_484090.configuration + 2);
	s_endpoint_descriptor *result = 0;
	do
	{
		if (descriptor->length == 0)
			break;
		descriptor = (s_endpoint_descriptor *)((byte *)descriptor + descriptor->length);
		if ((byte *)descriptor >= end)
			break;
		if (descriptor->type == 5 && (descriptor->attributes & 3) == in_type && in_type != 0
			&& !(descriptor->address & 0x80) == !in && skip-- == 0)
		{
			result = descriptor;
			break;
		}
	} while (descriptor->type != 4);
	return result;
}

dword c_node::function_40b29f()
{
	return slot;
}

long c_node::function_40b2a3(s_request *request)
{
	c_node *device = 0;
	if (type == 5)
	{
		device = function_40b0d2();
		if (device->endpoint != 0)
		{
			endpoint = device->endpoint;
			request->status = 0;
			function_40b040(request);
			return 0;
		}
	}
	request->open.address = address;
	request->open.number = 0;
	request->open.type = 0;
	request->open.packet_size = packet_size;
	request->open.low_speed = port >> 7;
	request->open.toggle = 0;
	request->function = 2;
	long result = function_40dc12(HOST(controller), request);
	if (SUCCEEDED(result))
	{
		endpoint = request->endpoint;
		if (device != 0)
			device->endpoint = request->endpoint;
	}
	request->endpoint = 0;
	return result;
}

long c_node::function_40b329(s_request *request)
{
	void *old = endpoint;
	endpoint = 0;
	if (type == 5)
	{
		for (c_node *node = function_40b0d2()->function_40b0e9(); node != 0; node = node->function_40b100())
		{
			if (node->endpoint == old)
			{
				request->status = 0;
				function_40b040(request);
				return 0;
			}
		}
		function_40b0d2()->endpoint = 0;
	}
	request->function = 0x43;
	request->endpoint = old;
	request->close.next = 0;
	return function_40dc12(HOST(controller), request);
}

c_node *c_node::function_40b395(byte in_port)
{
	c_node *node = function_40b0e9();
	while (node != 0 && (node->port & ~0x80) != (in_port & ~0x80))
		node = node->function_40b100();
	return node;
}

void c_node::function_40b3c6(c_node *node)
{
	byte index = node - data_484090.nodes;
	node->sibling = 0x80;
	node->parent = this - data_484090.nodes;
	c_node *last = function_40b0e9();
	if (last == 0)
		child = index;
	else
	{
		while (last->sibling != 0x80)
			last = last->function_40b100();
		last->sibling = index;
	}
}

byte c_node::function_40b40e(c_node *node)
{
	c_node *before = function_40b0e9();
	byte more = 1;
	if (before == node)
	{
		child = node->sibling;
		if (child == 0x80)
			more = 0;
	}
	else
	{
		while (before != 0)
		{
			if (before->function_40b100() == node)
				break;
			before = before->function_40b100();
		}
		if (before != 0)
			before->sibling = node->sibling;
	}
	node->sibling = 0x80;
	node->parent = 0x80;
	return more;
}

void c_node::function_40b46a(c_node **path, dword depth)
{
	slot = (path[1]->port & 0x7f) - 1;
	if ((long)slot >= 4)
	{
		slot = 0x20;
		return;
	}
	slot ^= 2;
	if (path[depth]->type == 1)
	{
		if (depth != 1 && !(data_4086f0 && depth == 2))
			slot = 0x20;
	}
	else if (depth > 1)
	{
		dword number = (path[2]->port & 0x7f) - 1;
		if (number > 3)
			slot = 0x20;
		else if (number == 2)
			slot += 0x10;
	}
}

long c_node::function_40b4df(s_request *request)
{
	KEVENT event;
	byte wait = 0;
	long result;

	if ((request->function & 0x40) && request->done == 0)
	{
		wait = 1;
		init_event(&event, 0, 0);
		request->done = function_40a4e6;
		request->context = &event;
	}
	switch (request->function)
	{
	case 0xc3:
		result = function_40b329(request);
		break;
	case 0x82:
		result = function_40b2a3(request);
		break;
	case 0x43:
		request->open.toggle = &toggle;
		goto send;
	case 0x40:
		if (request->endpoint == 0)
			request->endpoint = endpoint;
		if (request->setup.request == 9)
			toggle = 0;
		goto send;
	case 9:
		request->open.address = address;
		goto send;
	case 2:
		request->open.address = address;
		request->open.toggle = &toggle;
		request->open.low_speed = port >> 7;
	default:
send:
		result = function_40dc12(HOST(controller), request);
		break;
	}
	if (wait)
	{
		if ((result & 0xc0000000) == 0x40000000)
		{
			KeWaitForSingleObject(&event, (KWAIT_REASON)0, 0, 0, 0);
			result = request->status;
		}
		request->done = 0;
		request->context = 0;
	}
	return result;
}

__forceinline long is_built_in_hub(c_node *node) { return node->type == 1 && (node->port & 0x7f) == 1; }

void c_node::function_40b5c9(c_node **path, dword depth)
{
	if (!is_built_in_hub(path[1]))
		slot = 0x20;
	else if (depth == 1)
		slot = 0;
	else
	{
		path[1] = path[0];
		function_40b46a(path + 1, depth - 1);
	}
}

void c_node::function_40b60b()
{
	c_node *path[6];
	dword i = 5;
	c_node *node = this;
	path[i] = this;
	do
	{
		i--;
		path[i] = path[i + 1]->function_40b0d2();
	} while (path[i]->type != 0);

	dword depth = 5 - i;
	c_node **start = &path[i];
	if (XboxHardwareInfo.Flags & 1)
		function_40b5c9(start, depth);
	else
		function_40b46a(start, depth);
}

// ---- memory units: the disk requests

__forceinline word swap_word(word value)
{
	word swapped;
	((byte *)&swapped)[0] = HIBYTE(value);
	((byte *)&swapped)[1] = LOBYTE(value);
	return swapped;
}

#define IS_ERROR(status) (((status) & 0xc0000000) == 0xc0000000)

long __stdcall function_40b676(DEVICE_OBJECT *device, IRP *irp)
{
	s_unit *unit = (s_unit *)device->DeviceExtension;
	long result = 0x103;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (unit->flags & 6)
	{
		result = 0xc000009d;
		irp->IoStatus.Status = result;
		IofCompleteRequest(irp, 0);
	}
	else
	{
		STACK(irp)->control |= 1;
		IoStartPacket(device, irp, 0);
	}
	KfLowerIrql(irql);
	return result;
}

void __stdcall function_40b6d0(s_unit *unit, long status)
{
	s_transfer *transfer = &unit->transfer;
	unit->irp->IoStatus.Status = status;
	if (IS_ERROR(status))
		unit->irp->IoStatus.Information = 0;
	else
		unit->irp->IoStatus.Information = transfer->length;
	IofCompleteRequest(unit->irp, 0);
	IoStartNextPacket(unit->device);
}

struct s_capacity                 // as the unit sends it, high byte first
{
	dword last_block;
	word erase_blocks;
	word block_size;
};

void __stdcall function_40b783(s_unit *unit, long status)
{
	s_capacity *capacity = (s_capacity *)unit->transfer.buffer;
	IRP *irp = unit->irp;
	s_io_stack *stack = STACK(irp);

	if (IS_ERROR(status))
	{
		irp->IoStatus.Information = 0;
		unit->irp->IoStatus.Status = status;
	}
	else
	{
		dword size = swap_word(capacity->block_size);
		dword block_size = swap_word(capacity->erase_blocks) * size;
		dword blocks = function_40b656(capacity->last_block) + 1;
		qword total = (qword)blocks * size;
		if (block_size == 0)
			block_size = 0x2000;
		if (function_40b753(size) && size <= 0x1000 && block_size <= 0x4000 && !(block_size & 0xfff) && blocks != 0
			&& total >= block_size && total <= 0x100000000)
		{
			unit->partition_size.QuadPart = total;
			unit->block_size = block_size;
			unit->block_shift = function_40b76d(size);
			unit->geometry.MediaType = FixedMedia;
			unit->geometry.Cylinders.QuadPart = total / block_size;
			unit->geometry.TracksPerCylinder = 1;
			unit->geometry.SectorsPerTrack = block_size >> 12;
			unit->geometry.BytesPerSector = 0x1000;
			switch (stack->offset_high)
			{
			case 0x74004:
				{
					PARTITION_INFORMATION *partition = (PARTITION_INFORMATION *)irp->UserBuffer;
					memset(partition, 0, sizeof(*partition));
					partition->PartitionLength = unit->partition_size;
					partition->RecognizedPartition = 1;
					unit->irp->IoStatus.Information = sizeof(*partition);
					unit->irp->IoStatus.Status = 0;
				}
				break;
			case 0x70000:
				*(DISK_GEOMETRY *)irp->UserBuffer = unit->geometry;
				unit->irp->IoStatus.Information = sizeof(DISK_GEOMETRY);
				unit->irp->IoStatus.Status = 0;
				break;
			}
		}
		else
		{
			irp->IoStatus.Information = 0;
			unit->irp->IoStatus.Status = 0xc000014f;
		}
	}
	ExFreePool(capacity);
	IofCompleteRequest(unit->irp, 0);
	IoStartNextPacket(unit->device);
}

struct s_verify { LARGE_INTEGER offset; dword length; };

void __fastcall function_40b969(s_unit *unit, IRP *irp)
{
	s_transfer *transfer = &unit->transfer;
	s_verify *verify = *(s_verify **)&STACK(irp)->buffer_offset;
	transfer->command.code[0] = 0x2f;
	dword block = (dword)(verify->offset.QuadPart >> unit->block_shift);
	dword blocks = verify->length >> unit->block_shift;
	transfer->buffer = 0;
	transfer->length = 0;
	transfer->done = function_40b6d0;
	transfer->timeout = (word)((verify->length >> 16) * 100);
	transfer->direction = 0;
	transfer->retries = 2;
	memset(transfer->command.code, 0, 16);
	transfer->command.code[0] = 0x2f;
	transfer->command.address = function_40b656(block);
	transfer->command.count = swap_word((word)blocks);
	function_40d70e(unit);
}

#define MARK ((const dword *)"951F0EF630DC46d9_CORRUPT_SECTOR")

void __stdcall function_40b9ea(s_unit *unit, long status)
{
	byte *sector = unit->transfer.buffer;
	byte *end = sector + unit->transfer.length;
	for (; sector < end; sector += 0x1000)
	{
		dword i = 0;
		while (((dword *)sector)[i] == MARK[i])
		{
			if (++i == 8)
			{
				dword old = MmQueryAddressProtect(sector);
				dword writable = 0xffffffff;
				if (status >= 0)
					status = 0xc000003e;
				if (2 == (old & 6))
				{
								writable = (old & ~2) | 4;
					MmSetAddressProtect(sector, 0x20, writable);
				}
				do
				{
					i--;
					((dword *)sector)[i] = 'LIAF';
				} while (i != 0);
				if (writable != 0xffffffff)
					MmSetAddressProtect(sector, 0x20, old);
				break;
			}
		}
	}
	function_40b6d0(unit, status);
}

#define STATE 0xf0000000
#define STEP 0x10000000

void __stdcall function_40bab8(s_unit *unit, long status)
{
	dword state = unit->flags & STATE;
	IRP *irp = unit->irp;
	s_io_stack *stack = STACK(irp);
	dword offset;

	if (status >= 0)
	{
		state += STEP;
		if (state == 2 * STEP && !(unit->flags & 0x2000000))
			state = 4 * STEP;
		if (state == 4 * STEP && !(unit->flags & 0x4000000))
			state = 6 * STEP;
	}
	else if ((state == 2 * STEP || state == 4 * STEP) && status == 0xc000003e)
	{
		function_40b72c(&unit->transfer);
		status = 0;
		state += STEP;
	}
	else
		state = 6 * STEP;
	unit->flags = unit->flags & ~STATE | state;
	switch (state)
	{
	case 6 * STEP:
		unit->flags &= ~STATE;
		RemoveEntryList(data_480fd8.waiting.Flink);
		irp->IoStatus.Information = stack->length;
		irp->IoStatus.Status = status;
		IofCompleteRequest(irp, 0);
		function_40b710();
		IoStartNextPacket(unit->device);
		return;
	case 4 * STEP:
		{
			s_transfer *transfer = &unit->transfer;
			transfer->buffer = data_480fd8.block;
			transfer->length = unit->block_size - unit->tail;
			transfer->direction = 1;
			transfer->command.code[0] = 0x28;
			offset = stack->offset + stack->length;
		}
		break;
	case 5 * STEP:
		{
			s_transfer *transfer = &unit->transfer;
			transfer->skip_head = 0;
			transfer->direction = 6;
			transfer->skip_tail = unit->tail;
			transfer->command.code[0] = 0x2a;
			transfer->buffer = (byte *)(stack->buffer_offset - unit->tail + stack->length);
			transfer->length = unit->block_size;
			offset = stack->offset - unit->tail + stack->length;
		}
		break;
	case 3 * STEP:
		{
			s_transfer *transfer = &unit->transfer;
			transfer->skip_head = transfer->length;
			transfer->direction = 6;
			transfer->skip_tail = unit->block_size;
			transfer->buffer = (byte *)stack->buffer_offset;
			transfer->length = unit->block_size;
			transfer->command.code[0] = 0x2a;
			offset = stack->offset - transfer->skip_head;
		}
		break;
	case 2 * STEP:
		{
			s_transfer *transfer = &unit->transfer;
			transfer->buffer = data_480fd8.block;
			transfer->length = unit->block_size - unit->head;
			transfer->direction = 1;
			transfer->command.code[0] = 0x28;
			offset = stack->offset - transfer->length;
		}
		break;
	default:
		return;
	}
	s_transfer *transfer = &unit->transfer;
	transfer->command.address = function_40b656(offset >> unit->block_shift);
	transfer->command.count = swap_word((word)(transfer->length >> unit->block_shift));
	function_40d70e(unit);
}

void __stdcall function_40bc9e(s_unit *unit, long status)
{
	IRP *irp = unit->irp;
	s_io_stack *stack = STACK(irp);
	dword state = unit->flags & STATE;
	dword offset;

	if (status >= 0)
		state += STEP;
	else if ((state == 2 * STEP || state == 3 * STEP) && status == 0xc000003e)
	{
		function_40b72c(&unit->transfer);
		status = 0;
		state += STEP;
	}
	else
		state = 5 * STEP;
	unit->flags = unit->flags & ~STATE | state;
	switch (state)
	{
	case 5 * STEP:
		unit->flags &= ~STATE;
		RemoveEntryList(data_480fd8.waiting.Flink);
		irp->IoStatus.Information = stack->length;
		irp->IoStatus.Status = status;
		IofCompleteRequest(irp, 0);
		function_40b710();
		IoStartNextPacket(unit->device);
		return;
	case 4 * STEP:
		{
			s_transfer *transfer = &unit->transfer;
			transfer->command.code[0] = 0x2a;
			transfer->direction = 6;
			transfer->skip_head = unit->block_size - unit->head;
			transfer->skip_tail = unit->block_size - unit->tail;
			transfer->buffer = (byte *)stack->buffer_offset;
			transfer->length = unit->block_size;
			offset = stack->offset - transfer->skip_head;
		}
		break;
	case 3 * STEP:
		{
			s_transfer *transfer = &unit->transfer;
			transfer->buffer = data_480fd8.block + transfer->length;
			transfer->length = unit->tail;
			offset = stack->offset + stack->length;
		}
		break;
	case 2 * STEP:
		{
			s_transfer *transfer = &unit->transfer;
			transfer->direction = 1;
			transfer->command.code[0] = 0x28;
			transfer->buffer = data_480fd8.block;
			transfer->length = unit->block_size - unit->head;
			offset = stack->offset - transfer->length;
		}
		break;
	default:
		return;
	}
	s_transfer *transfer = &unit->transfer;
	transfer->command.address = function_40b656(offset >> unit->block_shift);
	transfer->command.count = swap_word((word)(transfer->length >> unit->block_shift));
	function_40d70e(unit);
}

long __fastcall function_40be19(s_unit *unit, IRP *)
{
	s_transfer *transfer = &unit->transfer;
	void *capacity = ExAllocatePoolWithTag(sizeof(s_capacity), '__UM');
	if (capacity == 0)
	{
		unit->irp->IoStatus.Information = 0;
		return 0xc000009a;
	}
	transfer->buffer = (byte *)capacity;
	transfer->length = sizeof(s_capacity);
	transfer->done = function_40b783;
	transfer->timeout = 10;
	transfer->retries = 2;
	transfer->direction = 1;
	memset(transfer->command.code, 0, 16);
	transfer->command.code[0] = 0x25;
	function_40d70e(unit);
	return 0x103;
}

void __stdcall function_40be76(s_unit *unit, long status)
{
	s_transfer *transfer = &unit->transfer;
	unit->flags &= ~STATE;
	IRP *irp = unit->irp;
	if (IS_ERROR(status))
	{
		irp->IoStatus.Information = 0;
		irp->IoStatus.Status = status;
		IofCompleteRequest(irp, 0);
		IoStartNextPacket(unit->device);
		return;
	}
	memset(transfer->command.code, 0, 16);
	transfer->timeout = 8;
	transfer->retries = 2;
	if (unit->flags & 0x8000000)
		transfer->done = function_40bc9e;
	else
		transfer->done = function_40bab8;
	unit->flags |= STEP;
	if (IsListEmpty(&data_480fd8.waiting))
	{
		InsertHeadList(&data_480fd8.waiting, &irp->Tail.Overlay.ListEntry);
		transfer->done(unit, 0);
	}
	else
	{
		InsertTailList(&data_480fd8.waiting, &irp->Tail.Overlay.ListEntry);
	}
}

void __stdcall function_40bf18(s_unit *unit, IRP *irp)
{
	long result;
	switch (STACK(irp)->offset_high)
	{
	default:
		irp->IoStatus.Information = 0;
		result = 0xc0000010;
		break;
	case 0x74004:
		{
			PARTITION_INFORMATION *partition = (PARTITION_INFORMATION *)irp->UserBuffer;
			memset(partition, 0, sizeof(*partition));
			if (unit->partition_size.QuadPart == 0)
				result = function_40be19(unit, irp);
			else
			{
				partition->PartitionLength = unit->partition_size;
				partition->RecognizedPartition = 1;
				irp->IoStatus.Information = sizeof(*partition);
				result = 0;
			}
		}
		break;
	case 0x70014:
		function_40b969(unit, irp);
		return;
	case 0x70000:
		{
			DISK_GEOMETRY *geometry = (DISK_GEOMETRY *)irp->UserBuffer;
			if (unit->partition_size.QuadPart == 0)
				result = function_40be19(unit, irp);
			else
			{
				result = 0;
				*geometry = unit->geometry;
				irp->IoStatus.Information = sizeof(*geometry);
			}
		}
		break;
	}
	if (result != 0x103)
	{
		irp->IoStatus.Status = result;
		IofCompleteRequest(irp, 0);
		IoStartNextPacket(unit->device);
	}
}

void __fastcall function_40bfe8(s_unit *unit, IRP *irp)
{
	s_io_stack *stack = STACK(irp);
	byte *buffer = 0;
	dword offset = stack->offset;
	dword length = stack->length;

	if ((offset & 0xfff) || (length & 0xfff) || *(int64 *)&stack->offset + length > unit->partition_size.QuadPart)
		irp->IoStatus.Status = 0xc000000d;
	else if (length == 0)
		irp->IoStatus.Status = 0;
	else
	{
		if (stack->flags & 0x80)
			buffer = (byte *)stack->buffer_offset;
		else
			buffer = (byte *)irp->UserBuffer + stack->buffer_offset;
		stack->buffer_offset = (dword)buffer;
	}
	if (buffer == 0)
	{
		irp->IoStatus.Information = 0;
		IofCompleteRequest(irp, 0);
		IoStartNextPacket(unit->device);
		return;
	}
	memset(unit->transfer.command.code, 0, 16);
	if (stack->major == 3)
	{
		unit->flags &= ~0xe000000;
		dword part = offset % unit->block_size;
		if (part != 0)
		{
			unit->head = unit->block_size - part;
			if (unit->head > length)
			{
				unit->flags |= 0x8000000;
				unit->tail = unit->head - length;
				function_40be76(unit, 0);
				return;
			}
			offset += unit->head;
			buffer += unit->head;
			length -= unit->head;
			unit->flags |= 0x2000000;
		}
		part = length % unit->block_size;
		if (part != 0)
		{
			length -= part;
			unit->flags |= 0x4000000;
			unit->tail = part;
		}
		if (length == 0)
		{
			function_40be76(unit, 0);
			return;
		}
		if (unit->flags & 0xe000000)
			unit->transfer.done = function_40be76;
		else
			unit->transfer.done = function_40b6d0;
		unit->transfer.direction = 2;
		unit->transfer.command.code[0] = 0x2a;
	}
	else
	{
		unit->transfer.done = function_40b9ea;
		unit->transfer.direction = 1;
		unit->transfer.command.code[0] = 0x28;
	}
	dword shift = unit->block_shift;
	s_transfer *transfer = &unit->transfer;
	transfer->buffer = buffer;
	transfer->length = length;
	transfer->timeout = 8;
	transfer->retries = 2;
	transfer->command.address = function_40b656(offset >> shift);
	transfer->command.count = swap_word((word)(length >> shift));
	function_40d70e(unit);
}

void __stdcall function_40c178(DEVICE_OBJECT *device, IRP *irp)
{
	s_unit *unit = (s_unit *)device->DeviceExtension;
	s_io_stack *stack = STACK(irp);
	if (HalIsResetOrShutdownPending())
	{
		irp->IoStatus.Status = 0xc0000240;
		IofCompleteRequest(irp, 0);
		IoStartNextPacket(device);
		return;
	}
	stack->device = device;
	unit->irp = irp;
	switch (stack->major)
	{
	case 10:
		function_40bf18(unit, irp);
		break;
	case 3:
		IoMarkIrpMustComplete(irp);
	case 2:
		function_40bfe8(unit, irp);
		break;
	}
}

// ---- memory and nodes

extern dword data_408864;         // what is left of the page the initialisation may use

void *__stdcall function_40c1e9(dword size, dword tag)
{
	dword needed = (size + 3) & ~3;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	void *result;
	if (data_408864 >= needed)
	{
		result = (void *)(0x80001000 - data_408864);
		data_408864 -= needed;
		KfLowerIrql(irql);
		memset(result, 0xcc, needed);
	}
	else
	{
		KfLowerIrql(irql);
		result = ExAllocatePoolWithTag(size, tag);
	}
	return result;
}

c_node::c_node()
{
	type = 0xff;
	parent = 0x80;
	child = 0x80;
	sibling = 0x80;
}

void c_nodes::function_40c263(c_node *node)
{
	byte index = node - nodes;
	nodes[index].type = 0xff;
	nodes[index].parent = free;
	free = index;
}

inline void start_timer(KTIMER *timer, int64 time, KDPC *dpc)
{
	LARGE_INTEGER due;
	due.QuadPart = time;
	KeSetTimer(timer, due, dpc);
}

void c_node::function_40c295(byte in_port, byte value)
{
	c_node *node = data_484090.function_40aff0();
	if (node != 0)
	{
		node->type = 0xfe;
		node->port = in_port;
		node->next = 0;
		node->controller = controller;
		function_40b3c6(node);
		if (data_484090.busy)
		{
			node->address = value;
			KeQuerySystemTime(&node->time);
			node->time.QuadPart += 1000000;
			node->next = 0;
			if (data_484090.waiting == 0)
				data_484090.waiting = node;
			else
			{
				c_node *last = data_484090.waiting;
				while (last->next != 0)
					last = last->next;
				last->next = node;
			}
		}
		else
		{
			node->type = 0xfd;
			data_484090.port = value;
			data_484090.busy = 1;
			data_484090.field_1 = 0;
			data_484090.current = node;
			data_484090.state = 0x80;
			node->address = 0;
			data_484090.timer_state = 0;
			start_timer(&data_484090.timer, -1000000, &data_484090.dpc);
		}
	}
}
