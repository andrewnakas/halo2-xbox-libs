// Memory units: the disk requests of the kernel.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

__forceinline long is_built_in_hub(c_node *node) { return node->type == NODE_HUB && (node->port & 0x7f) == 1; }

__forceinline word swap_word(word value)
{
	word swapped;
	((byte *)&swapped)[0] = HIBYTE(value);
	((byte *)&swapped)[1] = LOBYTE(value);
	return swapped;
}

#define IS_ERROR(status) (((status) & 0xc0000000) == 0xc0000000)

struct s_capacity                 // as the unit sends it, high byte first
{
	dword last_block;
	word erase_blocks;
	word block_size;
};

struct s_verify { LARGE_INTEGER offset; dword length; };

#define MARK ((const dword *)"951F0EF630DC46d9_CORRUPT_SECTOR")

#define STATE 0xf0000000
#define STEP 0x10000000

// Dispatch function: puts a disk request into the queue of the unit.
// @retail 0x40b676
long __stdcall memory_unit_queue_request(DEVICE_OBJECT *device, IRP *irp)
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
// @retail 0x40b6d0
void __stdcall memory_unit_finish_request(s_unit *unit, long status)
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

// The unit has told its capacity: works out its geometry and answers the request that asked for it.
// @retail 0x40b783
void __stdcall memory_unit_capacity_read(s_unit *unit, long status)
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
		dword blocks = memory_unit_swap_dword(capacity->last_block) + 1;
		qword total = (qword)blocks * size;
		if (block_size == 0)
			block_size = 0x2000;
		if (memory_unit_is_power_of_two(size) && size <= 0x1000 && block_size <= 0x4000 && !(block_size & 0xfff) && blocks != 0
			&& total >= block_size && total <= 0x100000000)
		{
			unit->partition_size.QuadPart = total;
			unit->block_size = block_size;
			unit->block_shift = memory_unit_lowest_bit(size);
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

// Lets the unit check a range of blocks itself.
// @retail 0x40b969
void __fastcall memory_unit_verify(s_unit *unit, IRP *irp)
{
	s_transfer *transfer = &unit->transfer;
	s_verify *verify = *(s_verify **)&STACK(irp)->buffer_offset;
	transfer->command.code[0] = SCSI_VERIFY;
	dword block = (dword)(verify->offset.QuadPart >> unit->block_shift);
	dword blocks = verify->length >> unit->block_shift;
	transfer->buffer = 0;
	transfer->length = 0;
	transfer->done = memory_unit_finish_request;
	transfer->timeout = (word)((verify->length >> 16) * 100);
	transfer->direction = 0;
	transfer->retries = 2;
	memset(transfer->command.code, 0, 16);
	transfer->command.code[0] = SCSI_VERIFY;
	transfer->command.address = memory_unit_swap_dword(block);
	transfer->command.count = swap_word((word)blocks);
	memory_unit_run_command(unit);
}

// A read is done: sectors that carry the mark of memory_unit_mark_corrupt become a read error.
// @retail 0x40b9ea
void __stdcall memory_unit_read_done(s_unit *unit, long status)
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
	memory_unit_finish_request(unit, status);
}

// The next step of a write whose first or last block is not whole: read the rest of the block, then write it back with the new
// data.
// @retail 0x40bab8
void __stdcall memory_unit_partial_write_step(s_unit *unit, long status)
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
		memory_unit_mark_corrupt(&unit->transfer);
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
		RemoveEntryList(g_unit_globals.waiting.Flink);
		irp->IoStatus.Information = stack->length;
		irp->IoStatus.Status = status;
		IofCompleteRequest(irp, 0);
		memory_unit_start_next_partial_write();
		IoStartNextPacket(unit->device);
		return;
	case 4 * STEP:
		{
			s_transfer *transfer = &unit->transfer;
			transfer->buffer = g_unit_globals.block;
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
			transfer->buffer = g_unit_globals.block;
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
	transfer->command.address = memory_unit_swap_dword(offset >> unit->block_shift);
	transfer->command.count = swap_word((word)(transfer->length >> unit->block_shift));
	memory_unit_run_command(unit);
}

// The same for a write that lies inside one block: read what is before and behind it, then write the block.
// @retail 0x40bc9e
void __stdcall memory_unit_small_write_step(s_unit *unit, long status)
{
	IRP *irp = unit->irp;
	dword state = unit->flags & STATE;
	s_io_stack *stack = STACK(irp);
	dword offset;
	if (status >= 0)
		state += STEP;
	else if ((state == 2 * STEP || state == 3 * STEP) && status == STATUS_DATA_ERROR)
	{
		memory_unit_mark_corrupt(&unit->transfer);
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
		RemoveEntryList(g_unit_globals.waiting.Flink);
		irp->IoStatus.Information = stack->length;
		irp->IoStatus.Status = status;
		IofCompleteRequest(irp, 0);
		memory_unit_start_next_partial_write();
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
			transfer->buffer = g_unit_globals.block + unit->transfer.length;
			transfer->length = unit->tail;
			offset = stack->offset + stack->length;
		}
		break;
	case 2 * STEP:
		{
			s_transfer *transfer = &unit->transfer;
			transfer->direction = 1;
			transfer->command.code[0] = SCSI_READ;
			transfer->buffer = g_unit_globals.block;
			dword part = unit->block_size - unit->head;
			unit->transfer.length = part;
			offset = stack->offset - part;
		}
		break;
	default:
		return;
	}
	s_transfer *transfer = &unit->transfer;
	transfer->command.address = memory_unit_swap_dword(offset >> unit->block_shift);
	transfer->command.count = swap_word((word)(unit->transfer.length >> unit->block_shift));
	memory_unit_run_command(unit);
}

// Asks the unit for its capacity.
// @retail 0x40be19
long __fastcall memory_unit_read_capacity(s_unit *unit, IRP *)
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
	transfer->done = memory_unit_capacity_read;
	transfer->timeout = 10;
	transfer->retries = 2;
	transfer->direction = 1;
	memset(transfer->command.code, 0, 16);
	transfer->command.code[0] = SCSI_READ_CAPACITY;
	memory_unit_run_command(unit);
	return STATUS_PENDING;
}

// The whole blocks are written: waits for the shared block, then writes the incomplete ones.
// @retail 0x40be76
void __stdcall memory_unit_begin_partial_write(s_unit *unit, long status)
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
		transfer->done = memory_unit_small_write_step;
	else
		transfer->done = memory_unit_partial_write_step;
	unit->flags |= STEP;
	if (IsListEmpty(&g_unit_globals.waiting))
	{
		InsertHeadList(&g_unit_globals.waiting, &irp->Tail.Overlay.ListEntry);
		transfer->done(unit, 0);
	}
	else
	{
		InsertTailList(&g_unit_globals.waiting, &irp->Tail.Overlay.ListEntry);
	}
}

// Control requests: geometry, partition and verify.
// @retail 0x40bf18
void __stdcall memory_unit_control(s_unit *unit, IRP *irp)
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
				result = memory_unit_read_capacity(unit, irp);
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
		memory_unit_verify(unit, irp);
		return;
	case IOCTL_DISK_GET_DRIVE_GEOMETRY:
		{
			DISK_GEOMETRY *geometry = (DISK_GEOMETRY *)irp->UserBuffer;
			if (unit->partition_size.QuadPart == 0)
				result = memory_unit_read_capacity(unit, irp);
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
// @retail 0x40bfe8
void __fastcall memory_unit_read_write(s_unit *unit, IRP *irp)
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
				memory_unit_begin_partial_write(unit, 0);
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
			memory_unit_begin_partial_write(unit, 0);
			return;
		}
		if (unit->flags & 0xe000000)
			unit->transfer.done = memory_unit_begin_partial_write;
		else
			unit->transfer.done = memory_unit_finish_request;
		unit->transfer.direction = 2;
		unit->transfer.command.code[0] = SCSI_WRITE;
	}
	else
	{
		unit->transfer.done = memory_unit_read_done;
		unit->transfer.direction = 1;
		unit->transfer.command.code[0] = SCSI_READ;
	}
	dword shift = unit->block_shift;
	s_transfer *transfer = &unit->transfer;
	transfer->buffer = buffer;
	transfer->length = length;
	transfer->timeout = 8;
	transfer->retries = 2;
	transfer->command.address = memory_unit_swap_dword(offset >> shift);
	transfer->command.count = swap_word((word)(length >> shift));
	memory_unit_run_command(unit);
}

// Starts the next disk request of a unit.
// @retail 0x40c178
void __stdcall memory_unit_start_request(DEVICE_OBJECT *device, IRP *irp)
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
		memory_unit_control(unit, irp);
		break;
	case 3:
		IoMarkIrpMustComplete(irp);
	case 2:
		memory_unit_read_write(unit, irp);
		break;
	}
}
