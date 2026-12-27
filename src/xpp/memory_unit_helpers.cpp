// Memory units: small helpers. A file of its own: the callers do not see these functions.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

// The bytes of a dword in reverse order; SCSI sends the high byte first.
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

// Goes on with the next write that needs the shared block.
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

// Writes a mark into each sector that could not be read, so that a later read knows it.
// @retail 0x40b72c
void __fastcall memory_unit_mark_corrupt(s_transfer *transfer)
{
	for (dword i = 0; i < transfer->length; i += 0x1000)
		memcpy(transfer->buffer + i, "951F0EF630DC46d9_CORRUPT_SECTOR", 32);
}

// @retail 0x40b753
long __stdcall memory_unit_is_power_of_two(dword value)
{
	return value > 1 && !(value & (value - 1));
}

// The number of the lowest set bit, 32 if there is none.
// @retail 0x40b76d
byte __stdcall memory_unit_lowest_bit(dword value)
{
	byte count = 0;
	for (dword mask = 1; count < 32; count++, mask <<= 1)
		if (value & mask)
			break;
	return count;
}

// Sends a command, or ends it at once if the unit is gone.
// @retail 0x40d70e
void __fastcall memory_unit_run_command(s_unit *unit)
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (unit->flags & 6)
		unit->transfer.done(unit, STATUS_DEVICE_NOT_CONNECTED);
	else
		memory_unit_send_command(unit);
	KfLowerIrql(irql);
}
