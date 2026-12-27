// USB host stack: walking the tree of nodes; small helpers of the memory units.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

c_node *c_node::get_parent_40b0d2()
{
	if (parent != 0x80)
		return &usb_nodes_484090.nodes[parent];
	return 0;
}

c_node *c_node::get_child_40b0e9()
{
	if (child != 0x80)
		return &usb_nodes_484090.nodes[child];
	return 0;
}

c_node *c_node::get_sibling_40b100()
{
	if (sibling != 0x80)
		return &usb_nodes_484090.nodes[sibling];
	return 0;
}

// The bytes of a dword in reverse order; SCSI sends the high byte first.
dword __stdcall swap_dword_40b656(dword value)
{
	dword swapped;
	((byte *)&swapped)[0] = ((byte *)&value)[3];
	((byte *)&swapped)[1] = ((byte *)&value)[2];
	((byte *)&swapped)[2] = ((byte *)&value)[1];
	((byte *)&swapped)[3] = ((byte *)&value)[0];
	return swapped;
}

// Goes on with the next write that needs the shared block.
void __stdcall start_next_partial_write_40b710()
{
	if (!IsListEmpty(&unit_globals_480fd8.waiting))
	{
		IRP *irp = CONTAINING_RECORD(unit_globals_480fd8.waiting.Flink, IRP, Tail.Overlay.ListEntry);
		s_unit *unit = (s_unit *)STACK(irp)->device->DeviceExtension;
		unit->transfer.done(unit, 0);
	}
}

// Writes a mark into each sector that could not be read, so that a later read knows it.
void __fastcall mark_corrupt_40b72c(s_transfer *transfer)
{
	for (dword i = 0; i < transfer->length; i += 0x1000)
		memcpy(transfer->buffer + i, "951F0EF630DC46d9_CORRUPT_SECTOR", 32);
}

long __stdcall is_power_of_two_40b753(dword value)
{
	return value > 1 && !(value & (value - 1));
}

// The number of the lowest set bit, 32 if there is none.
byte __stdcall lowest_bit_40b76d(dword value)
{
	byte count = 0;
	for (dword mask = 1; count < 32; count++, mask <<= 1)
		if (value & mask)
			break;
	return count;
}
