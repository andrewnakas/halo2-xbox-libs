// Memory units: the disk requests of the kernel. They come in through memory_unit_queue_request; when their turn comes, the kernel calls
// memory_unit_start_request, which hands them to memory_unit_control or memory_unit_read_write.
// The unit can write only whole erase blocks. A write that does not begin and end with one goes through memory_unit_begin_partial_write:
//   memory_unit_partial_write_step   it covers parts of a first and a last block (the whole blocks between them are written before)
//   memory_unit_small_write_step     it lies inside one block
// Both read what has to stay of the block into the shared block g_unit_globals.block and then write the whole block. There is only one
// shared block, so these writes stand in the list g_unit_globals.waiting, and the first of them has it.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

__forceinline word swap_word(word value)
{
	word swapped;
	((byte *)&swapped)[0] = HIBYTE(value);
	((byte *)&swapped)[1] = LOBYTE(value);
	return swapped;
}

struct s_capacity                 // as the unit sends it, high byte first
{
	dword last_block;
	word blocks_per_erase_block;
	word block_bytes;             // of a block as the SCSI commands count
};

struct s_verify { LARGE_INTEGER offset; dword length; };

#define MARK_BYTES sizeof(CORRUPT_MARK)
#define MARK_WORDS (MARK_BYTES / sizeof(dword))
#define MARK ((const dword *)CORRUPT_MARK)
#define FAIL_TEXT 'LIAF'                // "FAIL" in memory
#define PROTECTION_UNKNOWN 0xffffffff


#define SECTOR_OFFSET (SECTOR_BYTES - 1)
#define SECTOR_SHIFT 12
#define ERASE_BLOCK_DEFAULT 0x2000      // if the unit does not say
#define ERASE_BLOCK_MOST 0x4000         // larger ones are not supported. The shared block has 0x3000 bytes: at least a sector is new
#define PARTITION_MOST 0x100000000      // the offsets have 32 bits

#define READ_WRITE_TIME 8               // transfer.timeout_10ms: 80 ms
#define CAPACITY_TIME 10                // 100 ms
#define VERIFY_TIME 100                 // 1 s, for each whole 64 KB; a smaller range gets no time at all

#define IO_COMPLETE_ADDRESS 0x80        // s_io_stack::flags: buffer_offset is an address and not an offset in the caller's buffer

// Steps of a partial write, in the high four bits of s_unit::flags (UNIT_STATE). Each is the one that is going on.
#define STEP 0x10000000
#define STEP_WAITS (1 * STEP)           // for the shared block
// of memory_unit_partial_write_step
#define ENDS_READ_FIRST (2 * STEP)      // what stands in front of the data in the first block
#define ENDS_WRITE_FIRST (3 * STEP)
#define ENDS_READ_LAST (4 * STEP)       // what stands behind the data in the last block
#define ENDS_WRITE_LAST (5 * STEP)
#define ENDS_DONE (6 * STEP)
// of memory_unit_small_write_step
#define INSIDE_READ_FRONT (2 * STEP)    // what stands in front of the data
#define INSIDE_READ_BACK (3 * STEP)     // what stands behind it
#define INSIDE_WRITE (4 * STEP)
#define INSIDE_DONE (5 * STEP)

// Ends a partial write: gives the shared block to the next one, completes the request and has the kernel start the next one.
__forceinline void finish_partial_write(s_unit *unit, IRP *irp, s_io_stack *stack, long status)
{
	unit->flags &= ~UNIT_STATE;
	RemoveEntryList(g_unit_globals.waiting.Flink);
	irp->IoStatus.Information = stack->length;
	irp->IoStatus.Status = status;
	IofCompleteRequest(irp, 0);
	memory_unit_start_next_partial_write();
	IoStartNextPacket(unit->device);
}

// Sends the command of unit->transfer for the bytes from `offset`; transfer.length tells how many. (The length is read through `unit` only
// for the compiler.)
__forceinline void run_transfer(s_unit *unit, dword offset)
{
	s_transfer *transfer = &unit->transfer;
	transfer->command.address = memory_unit_swap_dword(offset >> unit->block_shift);
	transfer->command.count = swap_word((word)(unit->transfer.length >> unit->block_shift));
	memory_unit_run_command(unit);
}

// Dispatch function: puts a disk request into the queue of the unit and returns STATUS_PENDING. If the unit is gone, the request is
// completed at once with STATUS_DEVICE_NOT_CONNECTED.
// @retail 0x40b676
long __stdcall memory_unit_queue_request(DEVICE_OBJECT *device, IRP *irp)
{
	s_unit *unit = (s_unit *)device->DeviceExtension;
	long result = STATUS_PENDING;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (unit->flags & UNIT_GONE)
	{
		result = STATUS_DEVICE_NOT_CONNECTED;
		irp->IoStatus.Status = result;
		IofCompleteRequest(irp, 0);
	}
	else
	{
		STACK(irp)->control |= SL_PENDING_RETURNED;
		IoStartPacket(device, irp, 0);
	}
	KfLowerIrql(irql);
	return result;
}

// Completes the current disk request with `status` and starts the next one. After an error it counts as 0 bytes.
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

// The unit has told its capacity, or has failed to: works out its geometry and answers the request that asked for it. A capacity that makes
// no sense gives STATUS_UNRECOGNIZED_VOLUME.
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
		dword logical_block_bytes = swap_word(capacity->block_bytes);
		dword erase_block_bytes = swap_word(capacity->blocks_per_erase_block) * logical_block_bytes;
		dword blocks = memory_unit_swap_dword(capacity->last_block) + 1;
		qword total = (qword)blocks * logical_block_bytes;
		if (erase_block_bytes == 0)
			erase_block_bytes = ERASE_BLOCK_DEFAULT;
		if (memory_unit_is_power_of_two_above_one(logical_block_bytes) && logical_block_bytes <= SECTOR_BYTES
			&& erase_block_bytes <= ERASE_BLOCK_MOST && !(erase_block_bytes & SECTOR_OFFSET) && blocks != 0
			&& total >= erase_block_bytes && total <= PARTITION_MOST)
		{
			unit->partition_size.QuadPart = total;
			unit->erase_block_bytes = erase_block_bytes;
			unit->block_shift = memory_unit_lowest_bit(logical_block_bytes);
			unit->geometry.MediaType = FixedMedia;
			unit->geometry.Cylinders.QuadPart = total / erase_block_bytes;
			unit->geometry.TracksPerCylinder = 1;
			unit->geometry.SectorsPerTrack = erase_block_bytes >> SECTOR_SHIFT;
			unit->geometry.BytesPerSector = SECTOR_BYTES;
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

// Lets the unit check a range of blocks itself; no data is transferred. The request that asks for it gives the address of the range.
// @retail 0x40b969
void __fastcall memory_unit_verify(s_unit *unit, IRP *irp)
{
	s_transfer *transfer = &unit->transfer;
	s_verify *verify = *(s_verify **)&STACK(irp)->buffer_offset;
	transfer->command.code[0] = SCSI_VERIFY;      // without effect, it is cleared below; retail has it as well
	dword block = (dword)(verify->offset.QuadPart >> unit->block_shift);
	dword blocks = verify->length >> unit->block_shift;
	transfer->buffer = 0;
	transfer->length = 0;
	transfer->done = memory_unit_finish_request;
	transfer->timeout_10ms = (word)((verify->length >> 16) * VERIFY_TIME);
	transfer->direction = UNIT_DIRECTION_NONE;
	transfer->retries = MEMORY_UNIT_RETRIES;
	memset(transfer->command.code, 0, SCSI_COMMAND_ROOM);
	transfer->command.code[0] = SCSI_VERIFY;
	transfer->command.address = memory_unit_swap_dword(block);
	transfer->command.count = swap_word((word)blocks);
	memory_unit_run_command(unit);
}

// A read is done: completes the request. If a sector carries the mark of memory_unit_mark_corrupt, its data was lost by an earlier write:
// the mark is overwritten with "FAIL" again and again, and a read that went well ends with STATUS_DATA_ERROR. The caller's memory may be
// write protected, so that is lifted for the moment.
// @retail 0x40b9ea
void __stdcall memory_unit_read_done(s_unit *unit, long status)
{
	byte *sector = unit->transfer.buffer;
	byte *end = sector + unit->transfer.length;
	for (; sector < end; sector += SECTOR_BYTES)
	{
		dword i = 0;
		while (((dword *)sector)[i] == MARK[i])
		{
			if (++i == MARK_WORDS)
			{
				dword old = MmQueryAddressProtect(sector);
				dword writable = PROTECTION_UNKNOWN;
				if (status >= 0)
					status = STATUS_DATA_ERROR;
				if (PAGE_READONLY == (old & (PAGE_READONLY | PAGE_READWRITE)))
				{
					writable = (old & ~PAGE_READONLY) | PAGE_READWRITE;
					MmSetAddressProtect(sector, MARK_BYTES, writable);
				}
				do
				{
					i--;
					((dword *)sector)[i] = FAIL_TEXT;
				} while (i != 0);
				if (writable != PROTECTION_UNKNOWN)
					MmSetAddressProtect(sector, MARK_BYTES, old);
				break;
			}
		}
	}
	memory_unit_finish_request(unit, status);
}

// A step of a write whose first or last erase block is not whole is over with `status`; does the next one. For each of the two blocks:
// reads the part that is not to be written, then writes the block with that and the new data. A block that is whole is left out. If the
// old part cannot be read, it is marked as corrupt and written like that; after any other error the request ends with it.
// @retail 0x40bab8
void __stdcall memory_unit_partial_write_step(s_unit *unit, long status)
{
	dword state = unit->flags & UNIT_STATE;
	IRP *irp = unit->irp;
	s_io_stack *stack = STACK(irp);
	dword offset;

	if (status >= 0)
	{
		state += STEP;
		if (state == ENDS_READ_FIRST && !(unit->flags & UNIT_PART_FIRST))
			state = ENDS_READ_LAST;
		if (state == ENDS_READ_LAST && !(unit->flags & UNIT_PART_LAST))
			state = ENDS_DONE;
	}
	else if ((state == ENDS_READ_FIRST || state == ENDS_READ_LAST) && status == STATUS_DATA_ERROR)
	{
		memory_unit_mark_corrupt(&unit->transfer);
		status = 0;
		state += STEP;
	}
	else
		state = ENDS_DONE;
	unit->flags = unit->flags & ~UNIT_STATE | state;
	switch (state)
	{
	case ENDS_DONE:
		finish_partial_write(unit, irp, stack, status);
		return;
	case ENDS_READ_LAST:
		{
			s_transfer *transfer = &unit->transfer;
			transfer->buffer = g_unit_globals.block;
			transfer->length = unit->erase_block_bytes - unit->tail;
			transfer->direction = UNIT_DIRECTION_IN;
			transfer->command.code[0] = SCSI_READ;
			offset = stack->offset + stack->length;
		}
		break;
	case ENDS_WRITE_LAST:
		{
			s_transfer *transfer = &unit->transfer;
			transfer->skip_head = 0;
			transfer->direction = UNIT_DIRECTION_OUT | UNIT_SHARED_ENDS;
			transfer->skip_tail = unit->tail;
			transfer->command.code[0] = SCSI_WRITE;
			transfer->buffer = (byte *)(stack->buffer_offset - unit->tail + stack->length);
			transfer->length = unit->erase_block_bytes;
			offset = stack->offset - unit->tail + stack->length;
		}
		break;
	case ENDS_WRITE_FIRST:
		{
			s_transfer *transfer = &unit->transfer;
			transfer->skip_head = transfer->length;       // as much as was read
			transfer->direction = UNIT_DIRECTION_OUT | UNIT_SHARED_ENDS;
			transfer->skip_tail = unit->erase_block_bytes;
			transfer->buffer = (byte *)stack->buffer_offset;
			transfer->length = unit->erase_block_bytes;
			transfer->command.code[0] = SCSI_WRITE;
			offset = stack->offset - transfer->skip_head;
		}
		break;
	case ENDS_READ_FIRST:
		{
			s_transfer *transfer = &unit->transfer;
			transfer->buffer = g_unit_globals.block;
			transfer->length = unit->erase_block_bytes - unit->head;
			transfer->direction = UNIT_DIRECTION_IN;
			transfer->command.code[0] = SCSI_READ;
			offset = stack->offset - transfer->length;
		}
		break;
	default:
		return;
	}
	run_transfer(unit, offset);
}

// A step of a write that lies inside one erase block is over with `status`; does the next one: reads what is before the data, then what is
// behind it, both into the shared block, and writes the whole block. If an old part cannot be read, it is marked as corrupt and written
// like that; after any other error the request ends with it.
// @retail 0x40bc9e
void __stdcall memory_unit_small_write_step(s_unit *unit, long status)
{
	IRP *irp = unit->irp;
	dword state = unit->flags & UNIT_STATE;
	s_io_stack *stack = STACK(irp);
	dword offset;
	if (status >= 0)
		state += STEP;
	else if ((state == INSIDE_READ_FRONT || state == INSIDE_READ_BACK) && status == STATUS_DATA_ERROR)
	{
		memory_unit_mark_corrupt(&unit->transfer);
		status = 0;
		state += STEP;
	}
	else
		state = INSIDE_DONE;
	unit->flags = unit->flags & ~UNIT_STATE | state;
	switch (state)
	{
	case INSIDE_DONE:
		finish_partial_write(unit, irp, stack, status);
		return;
	case INSIDE_WRITE:
		{
			s_transfer *transfer = &unit->transfer;
			transfer->command.code[0] = SCSI_WRITE;
			transfer->direction = UNIT_DIRECTION_OUT | UNIT_SHARED_ENDS;
			transfer->skip_head = unit->erase_block_bytes - unit->head;
			transfer->skip_tail = unit->erase_block_bytes - unit->tail;
			transfer->buffer = (byte *)stack->buffer_offset;
			unit->transfer.length = unit->erase_block_bytes;
			offset = stack->offset - transfer->skip_head;
		}
		break;
	case INSIDE_READ_BACK:
		{
			s_transfer *transfer = &unit->transfer;
			transfer->buffer = g_unit_globals.block + unit->transfer.length;
			transfer->length = unit->tail;
			offset = stack->offset + stack->length;
		}
		break;
	case INSIDE_READ_FRONT:
		{
			s_transfer *transfer = &unit->transfer;
			transfer->direction = UNIT_DIRECTION_IN;
			transfer->command.code[0] = SCSI_READ;
			transfer->buffer = g_unit_globals.block;
			dword part = unit->erase_block_bytes - unit->head;
			unit->transfer.length = part;
			offset = stack->offset - part;
		}
		break;
	default:
		return;
	}
	run_transfer(unit, offset);
}

// Asks the unit for its capacity and returns STATUS_PENDING; memory_unit_capacity_read completes the request.
// STATUS_INSUFFICIENT_RESOURCES if there is no memory for the answer.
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
	transfer->timeout_10ms = CAPACITY_TIME;
	transfer->retries = MEMORY_UNIT_RETRIES;
	transfer->direction = UNIT_DIRECTION_IN;
	memset(transfer->command.code, 0, SCSI_COMMAND_ROOM);
	transfer->command.code[0] = SCSI_READ_CAPACITY;
	memory_unit_run_command(unit);
	return STATUS_PENDING;
}

// The whole blocks of a write are written, with `status`, or there are none: puts the request into the list of those that need the shared
// block. If that is free, the first step begins at once, otherwise memory_unit_start_next_partial_write gets to it. If the whole blocks
// have failed, the request ends here.
// @retail 0x40be76
void __stdcall memory_unit_begin_partial_write(s_unit *unit, long status)
{
	s_transfer *transfer = &unit->transfer;
	unit->flags &= ~UNIT_STATE;
	IRP *irp = unit->irp;
	if (IS_ERROR(status))
	{
		irp->IoStatus.Information = 0;
		irp->IoStatus.Status = status;
		IofCompleteRequest(irp, 0);
		IoStartNextPacket(unit->device);
		return;
	}
	memset(transfer->command.code, 0, SCSI_COMMAND_ROOM);
	transfer->timeout_10ms = READ_WRITE_TIME;
	transfer->retries = MEMORY_UNIT_RETRIES;
	if (unit->flags & UNIT_PART_INSIDE)
		transfer->done = memory_unit_small_write_step;
	else
		transfer->done = memory_unit_partial_write_step;
	unit->flags |= STEP_WAITS;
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

// Control requests: geometry, partition and verify. The first two are answered at once if the capacity of the unit is known, else the unit
// is asked for it first. Others end with STATUS_INVALID_DEVICE_REQUEST.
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

// Reads and writes. If the unit does not answer well, the request ends with that error after MEMORY_UNIT_RETRIES more tries. A write is
// split into whole erase blocks, which are written first, and incomplete ones at its ends. A request that does not consist of whole
// sectors or reaches beyond the end ends with STATUS_INVALID_PARAMETER, one for 0 bytes with success.
// @retail 0x40bfe8
void __fastcall memory_unit_read_write(s_unit *unit, IRP *irp)
{
	s_io_stack *stack = STACK(irp);
	byte *buffer = 0;
	dword offset = stack->offset;
	dword length = stack->length;

	if ((offset & SECTOR_OFFSET) || (length & SECTOR_OFFSET) || *(int64 *)&stack->offset + length > unit->partition_size.QuadPart)
		irp->IoStatus.Status = STATUS_INVALID_PARAMETER;
	else if (length == 0)
		irp->IoStatus.Status = 0;
	else
	{
		if (stack->flags & IO_COMPLETE_ADDRESS)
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
	memset(unit->transfer.command.code, 0, SCSI_COMMAND_ROOM);
	if (stack->major == IRP_MJ_WRITE)
	{
		unit->flags &= ~UNIT_PARTS;
		dword part = offset % unit->erase_block_bytes;
		if (part != 0)
		{
			unit->head = unit->erase_block_bytes - part;
			if (unit->head > length)
			{
				unit->flags |= UNIT_PART_INSIDE;
				unit->tail = unit->head - length;
				memory_unit_begin_partial_write(unit, 0);
				return;
			}
			offset += unit->head;
			buffer += unit->head;
			length -= unit->head;
			unit->flags |= UNIT_PART_FIRST;
		}
		part = length % unit->erase_block_bytes;
		if (part != 0)
		{
			length -= part;
			unit->flags |= UNIT_PART_LAST;
			unit->tail = part;
		}
		if (length == 0)
		{
			memory_unit_begin_partial_write(unit, 0);
			return;
		}
		if (unit->flags & UNIT_PARTS)
			unit->transfer.done = memory_unit_begin_partial_write;
		else
			unit->transfer.done = memory_unit_finish_request;
		unit->transfer.direction = UNIT_DIRECTION_OUT;
		unit->transfer.command.code[0] = SCSI_WRITE;
	}
	else
	{
		unit->transfer.done = memory_unit_read_done;
		unit->transfer.direction = UNIT_DIRECTION_IN;
		unit->transfer.command.code[0] = SCSI_READ;
	}
	dword shift = unit->block_shift;
	s_transfer *transfer = &unit->transfer;
	transfer->buffer = buffer;
	transfer->length = length;
	transfer->timeout_10ms = READ_WRITE_TIME;
	transfer->retries = MEMORY_UNIT_RETRIES;
	transfer->command.address = memory_unit_swap_dword(offset >> shift);
	transfer->command.count = swap_word((word)(length >> shift));
	memory_unit_run_command(unit);
}

// Starts the next disk request of a unit; the kernel calls it. If the console is about to be reset or switched off, the request ends with
// STATUS_REQUEST_ABORTED.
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
	case IRP_MJ_DEVICE_CONTROL:
		memory_unit_control(unit, irp);
		break;
	case IRP_MJ_WRITE:
		IoMarkIrpMustComplete(irp);
	case IRP_MJ_READ:
		memory_unit_read_write(unit, irp);
		break;
	}
}
