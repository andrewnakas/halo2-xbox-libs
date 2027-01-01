// Memory units: the disk requests of the kernel. They come in through memory_unit_queue_request. When it is the turn of one, the
// kernel calls memory_unit_start_request. It dispatches reads, writes and device controls. Internal controls have no case here.
// A memory unit can write only whole erase blocks. So a write is cut up: the whole blocks in it are written first, then the part
// of a block at each end. For such a part the rest of its block is read into the shared block, g_unit_globals.block, and then the
// block is written as a whole. memory_unit_begin_partial_write starts one of these two:
//   memory_unit_partial_write_step   the write has a part of a first block, of a last block, or of both
//   memory_unit_small_write_step     the write lies inside one block, and there is something to keep in front of it and after it
// There is only one shared block. The writes that need it are in the list g_unit_globals.waiting, and the first of them has it.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"
#include "layout_checks.h"

// Returns the two bytes of a word in reverse order.
__forceinline word swap_word(word value)
{
	word swapped;
	((byte *)&swapped)[0] = HIBYTE(value);
	((byte *)&swapped)[1] = LOBYTE(value);
	return swapped;
}

struct s_capacity                 // as the memory unit sends it, high byte first
{
	dword last_block;
	word blocks_per_erase_block;
	word block_bytes;             // of a block as the SCSI commands count
};
CHECK_SIZE(s_capacity, 0x8);

#define k_mark_bytes sizeof(k_corrupt_mark)
#define k_mark_words (k_mark_bytes / sizeof(dword))
#define MARK ((const dword *)k_corrupt_mark)
#define k_fail_text 'LIAF'                // "FAIL" in memory
#define k_protection_unknown 0xffffffff   // the protection of the memory was not changed

#define k_sector_offset (k_sector_bytes - 1)
#define k_sector_shift 12
#define k_erase_block_default 0x2000      // if the memory unit does not say
#define k_partition_most 0x100000000      // the offsets have 32 bits

#define k_read_write_time 8               // transfer.timeout_10ms: 80 ms
#define k_capacity_time 10                // 100 ms
#define k_verify_time 100                 // 1 s for each whole 64 KB, see memory_unit_verify

// Steps of a partial write: a number in the high four bits of s_unit::flags (k_unit_step), the step that is going on.
#define k_one_step 0x10000000
#define k_step_waits (1 * k_one_step)           // for the shared block
// of memory_unit_partial_write_step
#define k_ends_read_first (2 * k_one_step)      // what is in front of the new data in the first block
#define k_ends_write_first (3 * k_one_step)
#define k_ends_read_last (4 * k_one_step)       // what is after the new data in the last block
#define k_ends_write_last (5 * k_one_step)
#define k_ends_done (6 * k_one_step)
// of memory_unit_small_write_step
#define k_inside_read_front (2 * k_one_step)    // what is in front of the new data
#define k_inside_read_back (3 * k_one_step)     // what is after it
#define k_inside_write (4 * k_one_step)
#define k_inside_done (5 * k_one_step)

// Ends a write that needed the shared block: completes the request, starts the next write that waits for the shared block, and
// has the kernel start the next request of this memory unit.
__forceinline void finish_partial_write(s_unit *unit, IRP *irp, s_io_stack *stack, long status)
{
	unit->flags &= ~k_unit_step;
	RemoveEntryList(g_unit_globals.waiting.Flink);
	irp->IoStatus.Information = stack->length;
	irp->IoStatus.Status = status;
	IofCompleteRequest(irp, 0);
	memory_unit_start_next_partial_write();
	IoStartNextPacket(unit->device);
}

// Fills in the answer to a request for the partition: all of the memory unit.
#define ANSWER_PARTITION(unit, partition, irp) \
	(partition)->PartitionLength = (unit)->partition_size; \
	(partition)->RecognizedPartition = 1; \
	(irp)->IoStatus.Information = sizeof(*(partition));

// Sends the command of unit->transfer for transfer.length bytes from `offset` on.
__forceinline void run_transfer(s_unit *unit, dword offset)
{
	s_command *command = &unit->transfer.command;
	command->address = memory_unit_swap_dword(offset >> unit->block_shift);
	command->count = swap_word((word)(unit->transfer.length >> unit->block_shift));
	memory_unit_run_command(unit);
}

// Puts a disk request into the queue of the memory unit and returns STATUS_PENDING. If the memory unit was taken out, the
// request is completed at once, and the result is STATUS_DEVICE_NOT_CONNECTED. The kernel calls this through the table of the
// driver object.
// @retail 0x40b676
long __stdcall memory_unit_queue_request(DEVICE_OBJECT *device, IRP *irp)
{
	s_unit *unit = (s_unit *)device->DeviceExtension;
	long result = STATUS_PENDING;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (unit->flags & k_unit_gone)
	{
		result = STATUS_DEVICE_NOT_CONNECTED;
		irp->IoStatus.Status = result;
		IofCompleteRequest(irp, 0);
	}
	else
	{
		STACK(irp)->control |= k_sl_pending_returned;
		IoStartPacket(device, irp, 0);
	}
	KfLowerIrql(irql);
	return result;
}

// Completes the current disk request with `status` and has the kernel start the next one. The number of bytes that the request
// reports is transfer.length, or 0 after an error.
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

// Completes a request for the geometry or the partition when the capacity of the memory unit has arrived: works out both, notes
// them for later requests and gives the answer. If the capacity makes no sense, the request ends with STATUS_UNRECOGNIZED_VOLUME;
// if the command has failed, with its error.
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
		// the numbers of the answer, and whether they make sense
		dword logical_block_bytes = swap_word(capacity->block_bytes);
		dword erase_block_bytes = swap_word(capacity->blocks_per_erase_block) * logical_block_bytes;
		dword blocks = memory_unit_swap_dword(capacity->last_block) + 1;
		qword total = (qword)blocks * logical_block_bytes;     // bytes
		if (erase_block_bytes == 0)
			erase_block_bytes = k_erase_block_default;
		if (memory_unit_is_power_of_two_above_one(logical_block_bytes) && logical_block_bytes <= k_sector_bytes
			&& erase_block_bytes <= k_erase_block_most && !(erase_block_bytes & k_sector_offset) && blocks != 0
			&& total >= erase_block_bytes && total <= k_partition_most)
		{
			unit->partition_size.QuadPart = total;
			unit->erase_block_bytes = erase_block_bytes;
			unit->block_shift = memory_unit_lowest_bit(logical_block_bytes);
			// for the kernel an erase block is a track, and there is one on each cylinder
			unit->geometry.MediaType = FixedMedia;
			unit->geometry.Cylinders.QuadPart = total / erase_block_bytes;
			unit->geometry.TracksPerCylinder = 1;
			unit->geometry.SectorsPerTrack = erase_block_bytes >> k_sector_shift;
			unit->geometry.BytesPerSector = k_sector_bytes;
			// what the request asked for
			switch (stack->control_code)
			{
			case IOCTL_DISK_GET_PARTITION_INFO:
				{
					PARTITION_INFORMATION *partition = (PARTITION_INFORMATION *)irp->UserBuffer;
					memset(partition, 0, sizeof(*partition));
					ANSWER_PARTITION(unit, partition, unit->irp)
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

// Tells the memory unit to check a range of its blocks by itself; no data is moved. The disk request has a pointer to the range,
// an s_verify. As in the original each whole 64 KiB allows one second for the answer. Below 64 KiB the timer is due at once.
// Only 16 bits of the count of 10 ms units are kept. At 41 MiB the timeout wraps to 640 ms.
// @retail 0x40b969
void __fastcall memory_unit_verify(s_unit *unit, IRP *irp)
{
	s_transfer *transfer = &unit->transfer;
	s_verify *verify = STACK(irp)->verify;
	transfer->command.code[0] = k_scsi_verify;    // without effect: the whole command is cleared below
	dword block = (dword)(verify->offset.QuadPart >> unit->block_shift);
	dword blocks = verify->length >> unit->block_shift;
	transfer->buffer = 0;
	transfer->length = 0;
	transfer->done = memory_unit_finish_request;
	transfer->timeout_10ms = (word)((verify->length >> 16) * k_verify_time);
	transfer->direction = k_unit_direction_none;
	transfer->retries = k_memory_unit_retries;
	memset(transfer->command.code, 0, k_scsi_command_room);
	transfer->command.code[0] = k_scsi_verify;
	transfer->command.address = memory_unit_swap_dword(block);
	transfer->command.count = swap_word((word)blocks);
	memory_unit_run_command(unit);
}

// Completes a read. A sector beginning with k_corrupt_mark counts as lost, even if the data happens to match. The mark becomes
// the word "FAIL", over and over, and the read ends with STATUS_DATA_ERROR unless it has failed anyway. If the caller's memory is
// write protected, the protection is lifted for that moment.
// @retail 0x40b9ea
void __stdcall memory_unit_read_done(s_unit *unit, long status)
{
	byte *sector = unit->transfer.buffer;
	byte *end = sector + unit->transfer.length;
	for (; sector < end; sector += k_sector_bytes)
	{
		dword i = 0;
		while (((dword *)sector)[i] == MARK[i])
		{
			if (++i == k_mark_words)
			{
				// the whole mark is here
				dword old = MmQueryAddressProtect(sector);
				dword writable = k_protection_unknown;
				if (status >= 0)
					status = STATUS_DATA_ERROR;
				if (PAGE_READONLY == (old & (PAGE_READONLY | PAGE_READWRITE)))
				{
					writable = (old & ~PAGE_READONLY) | PAGE_READWRITE;
					MmSetAddressProtect(sector, k_mark_bytes, writable);
				}
				do
				{
					i--;
					((dword *)sector)[i] = k_fail_text;
				} while (i != 0);
				if (writable != k_protection_unknown)
					MmSetAddressProtect(sector, k_mark_bytes, old);
				break;
			}
		}
	}
	memory_unit_finish_request(unit, status);
}

// Does the next step of a write that has a part of a first or a last erase block. `status` is the result of the step before. For
// each of the two parts this reads what is to be kept of the block, then writes the block with that and the new data. An end at
// which the write has only whole blocks is left out. If the old data cannot be read (STATUS_DATA_ERROR), it is marked as
// corrupt and written like that; any other error ends the request.
// @retail 0x40bab8
void __stdcall memory_unit_partial_write_step(s_unit *unit, long status)
{
	dword step = unit->flags & k_unit_step;
	IRP *irp = unit->irp;
	s_io_stack *stack = STACK(irp);
	dword offset;

	if (status >= 0)
	{
		// the next step, without those for an end that has only whole blocks
		step += k_one_step;
		if (step == k_ends_read_first && !(unit->flags & k_unit_part_first))
			step = k_ends_read_last;
		if (step == k_ends_read_last && !(unit->flags & k_unit_part_last))
			step = k_ends_done;
	}
	else if ((step == k_ends_read_first || step == k_ends_read_last) && status == STATUS_DATA_ERROR)
	{
		memory_unit_mark_corrupt(&unit->transfer);
		status = 0;
		step += k_one_step;
	}
	else
		step = k_ends_done;
	unit->flags = unit->flags & ~k_unit_step | step;
	// Each partial block takes two commands. Read the untouched bytes before writing the whole block.
	switch (step)
	{
	case k_ends_done:
		finish_partial_write(unit, irp, stack, status);
		return;
	// The last block needs the bytes after the caller's data.
	case k_ends_read_last:
		{
			s_transfer *transfer = &unit->transfer;
			transfer->buffer = g_unit_globals.block;
			transfer->length = unit->erase_block_bytes - unit->last_part;
			transfer->direction = k_unit_direction_in;
			transfer->command.code[0] = k_scsi_read;
			offset = stack->offset + stack->length;
		}
		break;
	case k_ends_write_last:
		{
			s_transfer *transfer = &unit->transfer;
			transfer->buffer_from = 0;
			transfer->direction = k_unit_direction_out | k_unit_shared_ends;
			transfer->buffer_to = unit->last_part;
			transfer->command.code[0] = k_scsi_write;
			transfer->buffer = stack->buffer - unit->last_part + stack->length;
			transfer->length = unit->erase_block_bytes;
			offset = stack->offset - unit->last_part + stack->length;
		}
		break;
	// The first block uses the saved bytes as a prefix instead.
	case k_ends_write_first:
		{
			s_transfer *transfer = &unit->transfer;
			transfer->buffer_from = transfer->length;    // as much as was read
			transfer->direction = k_unit_direction_out | k_unit_shared_ends;
			transfer->buffer_to = unit->erase_block_bytes;
			transfer->buffer = stack->buffer;
			transfer->length = unit->erase_block_bytes;
			transfer->command.code[0] = k_scsi_write;
			offset = stack->offset - transfer->buffer_from;
		}
		break;
	case k_ends_read_first:
		{
			s_transfer *transfer = &unit->transfer;
			transfer->buffer = g_unit_globals.block;
			transfer->length = unit->erase_block_bytes - unit->first_part;
			transfer->direction = k_unit_direction_in;
			transfer->command.code[0] = k_scsi_read;
			offset = stack->offset - transfer->length;
		}
		break;
	default:
		return;
	}
	run_transfer(unit, offset);
}

// Does the next step of a write that lies inside one erase block. `status` is the result of the step before. The steps read what
// is in front of the new data, then what is after it, both into the shared block, and write the whole block. If old data
// cannot be read (STATUS_DATA_ERROR), it is marked as corrupt and written like that; any other error ends the request.
// @retail 0x40bc9e
void __stdcall memory_unit_small_write_step(s_unit *unit, long status)
{
	IRP *irp = unit->irp;
	dword step = unit->flags & k_unit_step;
	s_io_stack *stack = STACK(irp);
	dword offset;
	// which step comes next
	if (status >= 0)
		step += k_one_step;
	else if ((step == k_inside_read_front || step == k_inside_read_back) && status == STATUS_DATA_ERROR)
	{
		memory_unit_mark_corrupt(&unit->transfer);
		status = 0;
		step += k_one_step;
	}
	else
		step = k_inside_done;
	unit->flags = unit->flags & ~k_unit_step | step;
	// what it transfers: `offset` is where on the unit, the shared block or the caller's buffer the other end
	switch (step)
	{
	case k_inside_done:
		finish_partial_write(unit, irp, stack, status);
		return;
	case k_inside_write:
		{
			s_transfer *transfer = &unit->transfer;
			transfer->command.code[0] = k_scsi_write;
			transfer->direction = k_unit_direction_out | k_unit_shared_ends;
			transfer->buffer_from = unit->erase_block_bytes - unit->first_part;
			transfer->buffer_to = unit->erase_block_bytes - unit->bytes_after;
			transfer->buffer = stack->buffer;
			unit->transfer.length = unit->erase_block_bytes;
			offset = stack->offset - transfer->buffer_from;
		}
		break;
	case k_inside_read_back:
		{
			s_transfer *transfer = &unit->transfer;
			transfer->buffer = g_unit_globals.block + unit->transfer.length;
			transfer->length = unit->bytes_after;
			offset = stack->offset + stack->length;
		}
		break;
	case k_inside_read_front:
		{
			s_transfer *transfer = &unit->transfer;
			transfer->direction = k_unit_direction_in;
			transfer->command.code[0] = k_scsi_read;
			transfer->buffer = g_unit_globals.block;
			dword part = unit->erase_block_bytes - unit->first_part;
			unit->transfer.length = part;
			offset = stack->offset - part;
		}
		break;
	default:
		return;
	}
	run_transfer(unit, offset);
}

// Asks the memory unit for its capacity and returns STATUS_PENDING; memory_unit_capacity_read then completes the request.
// Returns STATUS_INSUFFICIENT_RESOURCES if there is no memory for the answer. The second parameter is not used.
// @retail 0x40be19
long __fastcall memory_unit_read_capacity(s_unit *unit, IRP *)
{
	s_transfer *transfer = &unit->transfer;
	void *capacity = ExAllocatePoolWithTag(sizeof(s_capacity), k_pool_tag_memory_units);
	if (capacity == 0)
	{
		unit->irp->IoStatus.Information = 0;
		return STATUS_INSUFFICIENT_RESOURCES;
	}
	transfer->buffer = (byte *)capacity;
	transfer->length = sizeof(s_capacity);
	transfer->done = memory_unit_capacity_read;
	transfer->timeout_10ms = k_capacity_time;
	transfer->retries = k_memory_unit_retries;
	transfer->direction = k_unit_direction_in;
	memset(transfer->command.code, 0, k_scsi_command_room);
	transfer->command.code[0] = k_scsi_read_capacity;
	memory_unit_run_command(unit);
	return STATUS_PENDING;
}

// Puts a write into the list of those that need the shared block, after its whole blocks were written or because it has none. If
// the shared block is free, the first step begins at once; otherwise memory_unit_start_next_partial_write starts it later.
// `status` is the result of writing the whole blocks; the request ends with it if it is an error.
// @retail 0x40be76
void __stdcall memory_unit_begin_partial_write(s_unit *unit, long status)
{
	s_transfer *transfer = &unit->transfer;
	unit->flags &= ~k_unit_step;
	IRP *irp = unit->irp;
	if (IS_ERROR(status))
	{
		irp->IoStatus.Information = 0;
		irp->IoStatus.Status = status;
		IofCompleteRequest(irp, 0);
		IoStartNextPacket(unit->device);
		return;
	}
	memset(transfer->command.code, 0, k_scsi_command_room);
	transfer->timeout_10ms = k_read_write_time;
	transfer->retries = k_memory_unit_retries;
	if (unit->flags & k_unit_part_inside)
		transfer->done = memory_unit_small_write_step;
	else
		transfer->done = memory_unit_partial_write_step;
	unit->flags |= k_step_waits;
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

// Answers a request for the partition or the geometry, or starts to verify a range. For the first two the memory unit is asked
// for its capacity if that is not known yet. Any other control request ends with STATUS_INVALID_DEVICE_REQUEST.
// @retail 0x40bf18
void __stdcall memory_unit_control(s_unit *unit, IRP *irp)
{
	long result;
	switch (STACK(irp)->control_code)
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
				ANSWER_PARTITION(unit, partition, irp)
				result = 0;
			}
		}
		break;
	case k_ioctl_disk_verify:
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

// Starts a read or write of whole sectors on a memory unit. A partial sector or a
// request beyond the end gives STATUS_INVALID_PARAMETER. Until the capacity is
// known, that rules out all nonempty requests. A valid zero-byte request succeeds.
// Writes start with whole erase blocks. Partial blocks at either end wait for the
// shared buffer. A write with only partial blocks joins that queue immediately.
// @retail 0x40bfe8
void __fastcall memory_unit_read_write(s_unit *unit, IRP *irp)
{
	s_io_stack *stack = STACK(irp);
	byte *buffer = 0;
	dword offset = stack->offset;
	dword length = stack->length;

	// The checks. After them `buffer` is the address of the caller's data; 0 = the request ends here.
	if ((offset & k_sector_offset) || (length & k_sector_offset) || *(int64 *)&stack->offset + length > unit->partition_size.QuadPart)
		irp->IoStatus.Status = STATUS_INVALID_PARAMETER;
	else if (length == 0)
		irp->IoStatus.Status = 0;
	else
	{
		if (stack->flags & k_io_complete_address)
			buffer = stack->buffer;
		else
			buffer = (byte *)irp->UserBuffer + stack->buffer_offset;
		stack->buffer = buffer;
	}
	if (buffer == 0)
	{
		irp->IoStatus.Information = 0;
		IofCompleteRequest(irp, 0);
		IoStartNextPacket(unit->device);
		return;
	}
	memset(unit->transfer.command.code, 0, k_scsi_command_room);
	if (stack->major == IRP_MJ_WRITE)
	{
		// The parts at the two ends are noted. From here on offset, buffer and length are those of the whole erase blocks between them.
		unit->flags &= ~k_unit_parts;
		dword into_block = offset % unit->erase_block_bytes;
		if (into_block != 0)
		{
			unit->first_part = unit->erase_block_bytes - into_block;
			// A write that ends inside this same block must preserve both ends.
			if (unit->first_part > length)
			{
				unit->flags |= k_unit_part_inside;
				unit->bytes_after = unit->first_part - length;
				memory_unit_begin_partial_write(unit, 0);
				return;
			}
			offset += unit->first_part;
			buffer += unit->first_part;
			length -= unit->first_part;
			unit->flags |= k_unit_part_first;
		}
		dword part = length % unit->erase_block_bytes;
		if (part != 0)
		{
			length -= part;
			unit->flags |= k_unit_part_last;
			unit->last_part = part;
		}
		if (length == 0)
		{
			memory_unit_begin_partial_write(unit, 0);
			return;
		}
		// Write whole blocks first. Their completion starts any work still needed at the ends.
		if (unit->flags & k_unit_parts)
			unit->transfer.done = memory_unit_begin_partial_write;
		else
			unit->transfer.done = memory_unit_finish_request;
		unit->transfer.direction = k_unit_direction_out;
		unit->transfer.command.code[0] = k_scsi_write;
	}
	else
	{
		unit->transfer.done = memory_unit_read_done;
		unit->transfer.direction = k_unit_direction_in;
		unit->transfer.command.code[0] = k_scsi_read;
	}
	// the command
	dword shift = unit->block_shift;
	s_transfer *transfer = &unit->transfer;
	transfer->buffer = buffer;
	transfer->length = length;
	transfer->timeout_10ms = k_read_write_time;
	transfer->retries = k_memory_unit_retries;
	transfer->command.address = memory_unit_swap_dword(offset >> shift);
	transfer->command.count = swap_word((word)(length >> shift));
	memory_unit_run_command(unit);
}

// Starts a disk request of a memory unit; the kernel calls this when it is the turn of the request. If the console is about to be
// restarted or switched off, the request ends with STATUS_REQUEST_ABORTED.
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
		// falls through to the next case
	case IRP_MJ_READ:
		memory_unit_read_write(unit, irp);
		break;
	}
}
