// USB host stack: the list of needs, the tree of nodes, the dispatch of requests; the disk requests of the memory units.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

c_needs::c_needs(dword count, s_preallocation *in_types)
{
	type_count = count;
	types = in_types;
	node_count = 0;
	most_interfaces = 0;
	memset(normal, 0, sizeof(normal));
	memset(more, 0, sizeof(more));
	memset(other, 0, sizeof(other));
	memset(&pool, 0, sizeof(pool));
}

// Takes a node from the free list.
c_node *c_nodes::take_node_40aff0()
{
	byte index = free;
	free = nodes[index].parent;
	nodes[index].parent = 0x80;
	nodes[index].child = 0x80;
	nodes[index].sibling = 0x80;
	nodes[index].extension = 0;
	nodes[index].type_index = 0xff;
	return &nodes[index];
}

// Calls the callback of a request.
void __stdcall finish_request_40b040(s_request *request)
{
	if (request->done != 0)
		request->done(request, request->context);
}

// How much of a frame a packet takes, in bit times; low speed devices need eight times as much.
word __stdcall bus_time_40b054(word size, byte kind, byte low_speed)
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

// The driver for a device class or an interface class.
s_driver *__stdcall find_driver_40b09d(dword kind)
{
	for (s_driver **driver = drivers_begin_4086d4; driver < drivers_end_4086ec; driver++)
		if (*driver != 0 && HIBYTE(kind) == (*driver)->class_code && LOBYTE(kind) == (*driver)->kind)
			return *driver;
	return 0;
}

void c_node::cancel_request_40b117(s_request *request)
{
	cancel_host_request_40daa1(HOST(controller), request);
}

void *c_node::get_extension_40b12a()
{
	return extension;
}

// Sets the driver's own pointer and returns the old one.
void *c_node::set_extension_40b12e(void *in_extension)
{
	void *old = extension;
	extension = in_extension;
	return old;
}

// The number of the interface; nodes of interfaces keep it in the field `child`.
byte c_node::interface_number_40b13b()
{
	return child;
}

// Sets which public type of the driver this device belongs to.
void c_node::set_type_index_40b13f(byte value)
{
	type_index = value;
}

#define TRANSFER_ERRORS \
	case 0xc0000000: case 0xc0000001: case 0xc0000002: case 0xc0000003: case 0xc0000004: \
	case 0xc0000005: case 0xc0000006: case 0xc0000007: case 0xc0000008: case 0xc0000009: \
	case 0xc000000a: case 0xc000000b: case 0xc000000c: case 0xc000000d: case 0xc000000e

// The Win32 error code for the status of a request.
long __stdcall win32_error_40b149(long status)
{
	switch (status)
	{
	TRANSFER_ERRORS:
	case 0xc0000010:
	case USB_WRONG_LENGTH:
		return ERROR_IO_DEVICE;
	case USB_NO_BANDWIDTH:
		return ERROR_NO_SYSTEM_RESOURCES;
	case USB_NO_MEMORY:
		return ERROR_OUTOFMEMORY;
	case 0xc000000f:
		return ERROR_CANCELLED;
	default:
		return ERROR_GEN_FAILURE;
	case USB_PENDING:
		return ERROR_IO_PENDING;
	case 0:
		return 0;
	}
}

// The kernel's status code for the status of a request.
long __stdcall nt_status_40b1b7(long status)
{
	switch (status)
	{
	TRANSFER_ERRORS:
	case 0xc0000010:
	case USB_WRONG_LENGTH:
		return STATUS_IO_DEVICE_ERROR;
	case USB_NO_BANDWIDTH:
	case USB_NO_MEMORY:
		return STATUS_INSUFFICIENT_RESOURCES;
	case 0xc000000f:
		return STATUS_CANCELLED;
	default:
		return STATUS_UNSUCCESSFUL;
	case USB_PENDING:
		return STATUS_PENDING;
	case 0:
		return 0;
	}
}

void *c_node::get_interface_descriptor_40b223()
{
	return usb_nodes_484090.interface_descriptor;
}

// The endpoint descriptor of the current interface with this type and direction; `skip` leaves out the first ones.
void *c_node::find_endpoint_40b229(byte in_type, byte in, byte skip)
{
	s_endpoint_descriptor *descriptor = (s_endpoint_descriptor *)usb_nodes_484090.interface_descriptor;
	byte *end = usb_nodes_484090.configuration + *(word *)(usb_nodes_484090.configuration + 2);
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

dword c_node::get_slot_40b29f()
{
	return slot;
}

// Opens the control endpoint. The interfaces of one device share it.
long c_node::open_control_endpoint_40b2a3(s_request *request)
{
	c_node *device = 0;
	if (type == NODE_INTERFACE)
	{
		device = get_parent_40b0d2();
		if (device->endpoint != 0)
		{
			endpoint = device->endpoint;
			request->status = 0;
			finish_request_40b040(request);
			return 0;
		}
	}
	request->open.address = address;
	request->open.number = 0;
	request->open.type = 0;
	request->open.packet_size = packet_size;
	request->open.low_speed = port >> 7;
	request->open.toggle = 0;
	request->function = USB_OPEN;
	long result = dispatch_request_40dc12(HOST(controller), request);
	if (SUCCEEDED(result))
	{
		endpoint = request->endpoint;
		if (device != 0)
			device->endpoint = request->endpoint;
	}
	request->endpoint = 0;
	return result;
}

// Closes the control endpoint, unless another interface of the device still uses it.
long c_node::close_control_endpoint_40b329(s_request *request)
{
	void *old = endpoint;
	endpoint = 0;
	if (type == NODE_INTERFACE)
	{
		for (c_node *node = get_parent_40b0d2()->get_child_40b0e9(); node != 0; node = node->get_sibling_40b100())
		{
			if (node->endpoint == old)
			{
				request->status = 0;
				finish_request_40b040(request);
				return 0;
			}
		}
		get_parent_40b0d2()->endpoint = 0;
	}
	request->function = USB_CLOSE;
	request->endpoint = old;
	request->close.next = 0;
	return dispatch_request_40dc12(HOST(controller), request);
}

// The node behind a port.
c_node *c_node::find_child_40b395(byte in_port)
{
	c_node *node = get_child_40b0e9();
	while (node != 0 && (node->port & ~0x80) != (in_port & ~0x80))
		node = node->get_sibling_40b100();
	return node;
}

// Puts a node at the end of the children.
void c_node::add_child_40b3c6(c_node *node)
{
	byte index = node - usb_nodes_484090.nodes;
	node->sibling = 0x80;
	node->parent = this - usb_nodes_484090.nodes;
	c_node *last = get_child_40b0e9();
	if (last == 0)
		child = index;
	else
	{
		while (last->sibling != 0x80)
			last = last->get_sibling_40b100();
		last->sibling = index;
	}
}

// Takes a node out of the tree; false if it was the only child.
byte c_node::remove_child_40b40e(c_node *node)
{
	c_node *before = get_child_40b0e9();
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
			if (before->get_sibling_40b100() == node)
				break;
			before = before->get_sibling_40b100();
		}
		if (before != 0)
			before->sibling = node->sibling;
	}
	node->sibling = 0x80;
	node->parent = 0x80;
	return more;
}

// Works out the slot from the ports on the way: 0..3 a controller's own port, 16 more for what sits in the third port of the
// hub there, 0x20 = not a place for devices.
void c_node::find_slot_40b46a(c_node **path, dword depth)
{
	slot = (path[1]->port & 0x7f) - 1;
	if ((long)slot >= 4)
	{
		slot = 0x20;
		return;
	}
	slot ^= 2;
	if (path[depth]->type == NODE_HUB)
	{
		if (depth != 1 && !(more_hubs_4086f0 && depth == 2))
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

// Fills in address and speed and hands a request to the host controller. Without a callback it waits for the end.
long c_node::send_request_40b4df(s_request *request)
{
	KEVENT event;
	byte wait = 0;
	long result;

	if ((request->function & 0x40) && request->done == 0)
	{
		wait = 1;
		INIT_EVENT(&event, 0, 0);
		request->done = set_event_when_done_40a4e6;
		request->context = &event;
	}
	switch (request->function)
	{
	case USB_CLOSE_CONTROL:
		result = close_control_endpoint_40b329(request);
		break;
	case USB_OPEN_CONTROL:
		result = open_control_endpoint_40b2a3(request);
		break;
	case USB_CLOSE:
		request->open.toggle = &toggle;
		goto send;
	case USB_CONTROL:
		if (request->endpoint == 0)
			request->endpoint = endpoint;
		if (request->setup.request == 9)
			toggle = 0;
		goto send;
	case USB_OPEN_ISOCHRONOUS:
		request->open.address = address;
		goto send;
	case USB_OPEN:
		request->open.address = address;
		request->open.toggle = &toggle;
		request->open.low_speed = port >> 7;
	default:
send:
		result = dispatch_request_40dc12(HOST(controller), request);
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

__forceinline long is_built_in_hub(c_node *node) { return node->type == NODE_HUB && (node->port & 0x7f) == 1; }

// The same on hardware with a built-in hub, which is left out of the way.
void c_node::find_slot_behind_hub_40b5c9(c_node **path, dword depth)
{
	if (!is_built_in_hub(path[1]))
		slot = 0x20;
	else if (depth == 1)
		slot = 0;
	else
	{
		path[1] = path[0];
		find_slot_40b46a(path + 1, depth - 1);
	}
}

// Finds the way from the root to this node, and from that its slot.
void c_node::set_slot_40b60b()
{
	c_node *path[6];
	dword i = 5;
	c_node *node = this;
	path[i] = this;
	do
	{
		i--;
		path[i] = path[i + 1]->get_parent_40b0d2();
	} while (path[i]->type != NODE_ROOT);

	dword depth = 5 - i;
	c_node **start = &path[i];
	if (XboxHardwareInfo.Flags & 1)
		find_slot_behind_hub_40b5c9(start, depth);
	else
		find_slot_40b46a(start, depth);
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

// Dispatch function: puts a disk request into the queue of the unit.
long __stdcall queue_unit_request_40b676(DEVICE_OBJECT *device, IRP *irp)
{
	s_unit *unit = (s_unit *)device->DeviceExtension;
	long result = STATUS_PENDING;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (unit->flags & 6)
	{
		result = STATUS_DEVICE_NOT_CONNECTED;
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

// Completes the current disk request and starts the next one.
void __stdcall finish_unit_request_40b6d0(s_unit *unit, long status)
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

// The unit has told its capacity: works out its geometry and answers the request that asked for it.
void __stdcall capacity_read_40b783(s_unit *unit, long status)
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
		dword blocks = swap_dword_40b656(capacity->last_block) + 1;
		qword total = (qword)blocks * size;
		if (block_size == 0)
			block_size = 0x2000;
		if (is_power_of_two_40b753(size) && size <= 0x1000 && block_size <= 0x4000 && !(block_size & 0xfff) && blocks != 0
			&& total >= block_size && total <= 0x100000000)
		{
			unit->partition_size.QuadPart = total;
			unit->block_size = block_size;
			unit->block_shift = lowest_bit_40b76d(size);
			unit->geometry.MediaType = FixedMedia;
			unit->geometry.Cylinders.QuadPart = total / block_size;
			unit->geometry.TracksPerCylinder = 1;
			unit->geometry.SectorsPerTrack = block_size >> 12;
			unit->geometry.BytesPerSector = 0x1000;
			switch (stack->offset_high)
			{
			case IOCTL_DISK_GET_PARTITION_INFO:
				{
					PARTITION_INFORMATION *partition = (PARTITION_INFORMATION *)irp->UserBuffer;
					memset(partition, 0, sizeof(*partition));
					partition->PartitionLength = unit->partition_size;
					partition->RecognizedPartition = 1;
					unit->irp->IoStatus.Information = sizeof(*partition);
					unit->irp->IoStatus.Status = 0;
				}
				break;
			case IOCTL_DISK_GET_DRIVE_GEOMETRY:
				*(DISK_GEOMETRY *)irp->UserBuffer = unit->geometry;
				unit->irp->IoStatus.Information = sizeof(DISK_GEOMETRY);
				unit->irp->IoStatus.Status = 0;
				break;
			}
		}
		else
		{
			irp->IoStatus.Information = 0;
			unit->irp->IoStatus.Status = STATUS_UNRECOGNIZED_VOLUME;
		}
	}
	ExFreePool(capacity);
	IofCompleteRequest(unit->irp, 0);
	IoStartNextPacket(unit->device);
}

struct s_verify { LARGE_INTEGER offset; dword length; };

// Lets the unit check a range of blocks itself.
void __fastcall verify_unit_40b969(s_unit *unit, IRP *irp)
{
	s_transfer *transfer = &unit->transfer;
	s_verify *verify = *(s_verify **)&STACK(irp)->buffer_offset;
	transfer->command.code[0] = SCSI_VERIFY;
	dword block = (dword)(verify->offset.QuadPart >> unit->block_shift);
	dword blocks = verify->length >> unit->block_shift;
	transfer->buffer = 0;
	transfer->length = 0;
	transfer->done = finish_unit_request_40b6d0;
	transfer->timeout = (word)((verify->length >> 16) * 100);
	transfer->direction = 0;
	transfer->retries = 2;
	memset(transfer->command.code, 0, 16);
	transfer->command.code[0] = SCSI_VERIFY;
	transfer->command.address = swap_dword_40b656(block);
	transfer->command.count = swap_word((word)blocks);
	run_unit_command_40d70e(unit);
}

#define MARK ((const dword *)"951F0EF630DC46d9_CORRUPT_SECTOR")

// A read is done: sectors that carry the mark of mark_corrupt become a read error.
void __stdcall unit_read_done_40b9ea(s_unit *unit, long status)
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
					status = STATUS_DATA_ERROR;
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
	finish_unit_request_40b6d0(unit, status);
}

#define STATE 0xf0000000
#define STEP 0x10000000

// The next step of a write whose first or last block is not whole: read the rest of the block, then write it back with the new
// data.
void __stdcall partial_write_step_40bab8(s_unit *unit, long status)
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
	else if ((state == 2 * STEP || state == 4 * STEP) && status == STATUS_DATA_ERROR)
	{
		mark_corrupt_40b72c(&unit->transfer);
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
		RemoveEntryList(unit_globals_480fd8.waiting.Flink);
		irp->IoStatus.Information = stack->length;
		irp->IoStatus.Status = status;
		IofCompleteRequest(irp, 0);
		start_next_partial_write_40b710();
		IoStartNextPacket(unit->device);
		return;
	case 4 * STEP:
		{
			s_transfer *transfer = &unit->transfer;
			transfer->buffer = unit_globals_480fd8.block;
			transfer->length = unit->block_size - unit->tail;
			transfer->direction = 1;
			transfer->command.code[0] = SCSI_READ;
			offset = stack->offset + stack->length;
		}
		break;
	case 5 * STEP:
		{
			s_transfer *transfer = &unit->transfer;
			transfer->skip_head = 0;
			transfer->direction = 6;
			transfer->skip_tail = unit->tail;
			transfer->command.code[0] = SCSI_WRITE;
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
			transfer->command.code[0] = SCSI_WRITE;
			offset = stack->offset - transfer->skip_head;
		}
		break;
	case 2 * STEP:
		{
			s_transfer *transfer = &unit->transfer;
			transfer->buffer = unit_globals_480fd8.block;
			transfer->length = unit->block_size - unit->head;
			transfer->direction = 1;
			transfer->command.code[0] = SCSI_READ;
			offset = stack->offset - transfer->length;
		}
		break;
	default:
		return;
	}
	s_transfer *transfer = &unit->transfer;
	transfer->command.address = swap_dword_40b656(offset >> unit->block_shift);
	transfer->command.count = swap_word((word)(transfer->length >> unit->block_shift));
	run_unit_command_40d70e(unit);
}

// The same for a write that lies inside one block: read what is before and behind it, then write the block.
void __stdcall small_write_step_40bc9e(s_unit *unit, long status)
{
	IRP *irp = unit->irp;
	dword state = unit->flags & STATE;
	s_io_stack *stack = STACK(irp);
	dword offset;
	if (status >= 0)
		state += STEP;
	else if ((state == 2 * STEP || state == 3 * STEP) && status == STATUS_DATA_ERROR)
	{
		mark_corrupt_40b72c(&unit->transfer);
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
		RemoveEntryList(unit_globals_480fd8.waiting.Flink);
		irp->IoStatus.Information = stack->length;
		irp->IoStatus.Status = status;
		IofCompleteRequest(irp, 0);
		start_next_partial_write_40b710();
		IoStartNextPacket(unit->device);
		return;
	case 4 * STEP:
		{
			s_transfer *transfer = &unit->transfer;
			transfer->command.code[0] = SCSI_WRITE;
			transfer->direction = 6;
			transfer->skip_head = unit->block_size - unit->head;
			transfer->skip_tail = unit->block_size - unit->tail;
			transfer->buffer = (byte *)stack->buffer_offset;
			unit->transfer.length = unit->block_size;
			offset = stack->offset - transfer->skip_head;
		}
		break;
	case 3 * STEP:
		{
			s_transfer *transfer = &unit->transfer;
			transfer->buffer = unit_globals_480fd8.block + unit->transfer.length;
			transfer->length = unit->tail;
			offset = stack->offset + stack->length;
		}
		break;
	case 2 * STEP:
		{
			s_transfer *transfer = &unit->transfer;
			transfer->direction = 1;
			transfer->command.code[0] = SCSI_READ;
			transfer->buffer = unit_globals_480fd8.block;
			dword part = unit->block_size - unit->head;
			unit->transfer.length = part;
			offset = stack->offset - part;
		}
		break;
	default:
		return;
	}
	s_transfer *transfer = &unit->transfer;
	transfer->command.address = swap_dword_40b656(offset >> unit->block_shift);
	transfer->command.count = swap_word((word)(unit->transfer.length >> unit->block_shift));
	run_unit_command_40d70e(unit);
}

// Asks the unit for its capacity.
long __fastcall read_capacity_40be19(s_unit *unit, IRP *)
{
	s_transfer *transfer = &unit->transfer;
	void *capacity = ExAllocatePoolWithTag(sizeof(s_capacity), '__UM');
	if (capacity == 0)
	{
		unit->irp->IoStatus.Information = 0;
		return STATUS_INSUFFICIENT_RESOURCES;
	}
	transfer->buffer = (byte *)capacity;
	transfer->length = sizeof(s_capacity);
	transfer->done = capacity_read_40b783;
	transfer->timeout = 10;
	transfer->retries = 2;
	transfer->direction = 1;
	memset(transfer->command.code, 0, 16);
	transfer->command.code[0] = SCSI_READ_CAPACITY;
	run_unit_command_40d70e(unit);
	return STATUS_PENDING;
}

// The whole blocks are written: waits for the shared block, then writes the incomplete ones.
void __stdcall begin_partial_write_40be76(s_unit *unit, long status)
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
		transfer->done = small_write_step_40bc9e;
	else
		transfer->done = partial_write_step_40bab8;
	unit->flags |= STEP;
	if (IsListEmpty(&unit_globals_480fd8.waiting))
	{
		InsertHeadList(&unit_globals_480fd8.waiting, &irp->Tail.Overlay.ListEntry);
		transfer->done(unit, 0);
	}
	else
	{
		InsertTailList(&unit_globals_480fd8.waiting, &irp->Tail.Overlay.ListEntry);
	}
}

// Control requests: geometry, partition and verify.
void __stdcall unit_control_40bf18(s_unit *unit, IRP *irp)
{
	long result;
	switch (STACK(irp)->offset_high)
	{
	default:
		irp->IoStatus.Information = 0;
		result = STATUS_INVALID_DEVICE_REQUEST;
		break;
	case IOCTL_DISK_GET_PARTITION_INFO:
		{
			PARTITION_INFORMATION *partition = (PARTITION_INFORMATION *)irp->UserBuffer;
			memset(partition, 0, sizeof(*partition));
			if (unit->partition_size.QuadPart == 0)
				result = read_capacity_40be19(unit, irp);
			else
			{
				partition->PartitionLength = unit->partition_size;
				partition->RecognizedPartition = 1;
				irp->IoStatus.Information = sizeof(*partition);
				result = 0;
			}
		}
		break;
	case IOCTL_DISK_VERIFY:
		verify_unit_40b969(unit, irp);
		return;
	case IOCTL_DISK_GET_DRIVE_GEOMETRY:
		{
			DISK_GEOMETRY *geometry = (DISK_GEOMETRY *)irp->UserBuffer;
			if (unit->partition_size.QuadPart == 0)
				result = read_capacity_40be19(unit, irp);
			else
			{
				result = 0;
				*geometry = unit->geometry;
				irp->IoStatus.Information = sizeof(*geometry);
			}
		}
		break;
	}
	if (result != STATUS_PENDING)
	{
		irp->IoStatus.Status = result;
		IofCompleteRequest(irp, 0);
		IoStartNextPacket(unit->device);
	}
}

// Reads and writes. A write is split into whole blocks and incomplete ones at its ends.
void __fastcall unit_read_write_40bfe8(s_unit *unit, IRP *irp)
{
	s_io_stack *stack = STACK(irp);
	byte *buffer = 0;
	dword offset = stack->offset;
	dword length = stack->length;

	if ((offset & 0xfff) || (length & 0xfff) || *(int64 *)&stack->offset + length > unit->partition_size.QuadPart)
		irp->IoStatus.Status = STATUS_INVALID_PARAMETER;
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
				begin_partial_write_40be76(unit, 0);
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
			begin_partial_write_40be76(unit, 0);
			return;
		}
		if (unit->flags & 0xe000000)
			unit->transfer.done = begin_partial_write_40be76;
		else
			unit->transfer.done = finish_unit_request_40b6d0;
		unit->transfer.direction = 2;
		unit->transfer.command.code[0] = SCSI_WRITE;
	}
	else
	{
		unit->transfer.done = unit_read_done_40b9ea;
		unit->transfer.direction = 1;
		unit->transfer.command.code[0] = SCSI_READ;
	}
	dword shift = unit->block_shift;
	s_transfer *transfer = &unit->transfer;
	transfer->buffer = buffer;
	transfer->length = length;
	transfer->timeout = 8;
	transfer->retries = 2;
	transfer->command.address = swap_dword_40b656(offset >> shift);
	transfer->command.count = swap_word((word)(length >> shift));
	run_unit_command_40d70e(unit);
}

// Starts the next disk request of a unit.
void __stdcall start_unit_request_40c178(DEVICE_OBJECT *device, IRP *irp)
{
	s_unit *unit = (s_unit *)device->DeviceExtension;
	s_io_stack *stack = STACK(irp);
	if (HalIsResetOrShutdownPending())
	{
		irp->IoStatus.Status = STATUS_REQUEST_ABORTED;
		IofCompleteRequest(irp, 0);
		IoStartNextPacket(device);
		return;
	}
	stack->device = device;
	unit->irp = irp;
	switch (stack->major)
	{
	case 10:
		unit_control_40bf18(unit, irp);
		break;
	case 3:
		IoMarkIrpMustComplete(irp);
	case 2:
		unit_read_write_40bfe8(unit, irp);
		break;
	}
}

// ---- memory and nodes

extern dword start_page_left_408864;         // what is left of the page the initialisation may use

// Memory that is never freed: first the rest of the page of the start-up code, then the pool.
void *__stdcall allocate_at_start_40c1e9(dword size, dword tag)
{
	dword needed = (size + 3) & ~3;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	void *result;
	if (start_page_left_408864 >= needed)
	{
		result = (void *)(0x80001000 - start_page_left_408864);
		start_page_left_408864 -= needed;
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
	type = NODE_FREE;
	parent = 0x80;
	child = 0x80;
	sibling = 0x80;
}

// Puts a node back into the free list.
void c_nodes::free_node_40c263(c_node *node)
{
	byte index = node - nodes;
	nodes[index].type = NODE_FREE;
	nodes[index].parent = free;
	free = index;
}

// A device was connected to a port: enumerates it, or puts it into the queue. A new device gets 100 ms to settle.
void c_node::device_connected_40c295(byte in_port, byte value)
{
	c_node *node = usb_nodes_484090.take_node_40aff0();
	if (node != 0)
	{
		node->type = NODE_WAITING;
		node->port = in_port;
		node->next = 0;
		node->controller = controller;
		add_child_40b3c6(node);
		if (usb_nodes_484090.busy)
		{
			node->address = value;
			KeQuerySystemTime(&node->time);
			node->time.QuadPart += 1000000;
			node->next = 0;
			if (usb_nodes_484090.waiting == 0)
				usb_nodes_484090.waiting = node;
			else
			{
				c_node *last = usb_nodes_484090.waiting;
				while (last->next != 0)
					last = last->next;
				last->next = node;
			}
		}
		else
		{
			node->type = NODE_CURRENT;
			usb_nodes_484090.tries = value;
			usb_nodes_484090.busy = 1;
			usb_nodes_484090.removed = 0;
			usb_nodes_484090.current = node;
			usb_nodes_484090.state = 0x80;
			node->address = 0;
			usb_nodes_484090.timer_state = 0;
			start_timer(&usb_nodes_484090.timer, -1000000, &usb_nodes_484090.dpc);
		}
	}
}
