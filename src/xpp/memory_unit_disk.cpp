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
