// Memory units: the helpers of memory_unit_disk.cpp. The most important one is memory_unit_run_command, the way of all commands
// to the memory unit. They stand in a file of their own because the callers must not see their bodies: the compiler would use
// what it learns from them and make other code.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

// Returns the bytes of a dword in reverse order. SCSI sends the high byte first.
// @retail 0x40b656
dword __stdcall memory_unit_swap_dword(dword value)
{
	dword swapped;
	((byte *)&swapped)[0] = ((byte *)&value)[3];
	((byte *)&swapped)[1] = ((byte *)&value)[2];
	((byte *)&swapped)[2] = ((byte *)&value)[1];
	((byte *)&swapped)[3] = ((byte *)&value)[0];
	return swapped;
}

// Starts the next write that needs the shared block, by calling its transfer.done as if a step of it had just gone well. Does
// nothing if none waits.
// @retail 0x40b710
void __stdcall memory_unit_start_next_partial_write()
{
	if (!IsListEmpty(&g_unit_globals.waiting))
	{
		IRP *irp = CONTAINING_RECORD(g_unit_globals.waiting.Flink, IRP, Tail.Overlay.ListEntry);
		s_unit *unit = (s_unit *)STACK(irp)->device->DeviceExtension;
		unit->transfer.done(unit, 0);
	}
}

// Writes k_corrupt_mark into each sector of data that could not be read, so that a later read knows it (memory_unit_read_done).
// @retail 0x40b72c
void __fastcall memory_unit_mark_corrupt(s_transfer *transfer)
{
	for (dword i = 0; i < transfer->length; i += k_sector_bytes)
		memcpy(transfer->buffer + i, k_corrupt_mark, sizeof(k_corrupt_mark));
}

// Returns 1 if a number has exactly one bit set, but not for the number 1; else 0. So blocks of a single byte are not
// supported.
// @retail 0x40b753
long __stdcall memory_unit_is_power_of_two_above_one(dword value)
{
	return value > 1 && !(value & (value - 1));
}

// Returns the number of the lowest bit that is set, or 32 if there is none.
// @retail 0x40b76d
byte __stdcall memory_unit_lowest_bit(dword value)
{
	byte count = 0;
	for (dword mask = 1; count < 32; count++, mask <<= 1)
		if (value & mask)
			break;
	return count;
}

// Sends the command in unit->transfer. If the memory unit is gone, the command ends at once with STATUS_DEVICE_NOT_CONNECTED.
// @retail 0x40d70e
void __fastcall memory_unit_run_command(s_unit *unit)
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (unit->flags & k_unit_gone)
		unit->transfer.done(unit, STATUS_DEVICE_NOT_CONNECTED);
	else
		memory_unit_send_command(unit);
	KfLowerIrql(irql);
}
