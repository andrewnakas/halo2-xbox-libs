// USB host stack: walking the tree of nodes; small helpers of the memory units.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

c_node *c_node::function_40b0d2()
{
	if (parent != 0x80)
		return &data_484090.nodes[parent];
	return 0;
}

c_node *c_node::function_40b0e9()
{
	if (child != 0x80)
		return &data_484090.nodes[child];
	return 0;
}

c_node *c_node::function_40b100()
{
	if (sibling != 0x80)
		return &data_484090.nodes[sibling];
	return 0;
}

dword __stdcall function_40b656(dword value)
{
	dword swapped;
	((byte *)&swapped)[0] = ((byte *)&value)[3];
	((byte *)&swapped)[1] = ((byte *)&value)[2];
	((byte *)&swapped)[2] = ((byte *)&value)[1];
	((byte *)&swapped)[3] = ((byte *)&value)[0];
	return swapped;
}

void __stdcall function_40b710()
{
	if (!IsListEmpty(&data_480fd8.waiting))
	{
		IRP *irp = CONTAINING_RECORD(data_480fd8.waiting.Flink, IRP, Tail.Overlay.ListEntry);
		s_unit *unit = (s_unit *)STACK(irp)->device->DeviceExtension;
		unit->transfer.done(unit, 0);
	}
}

void __fastcall function_40b72c(s_transfer *transfer)
{
	for (dword i = 0; i < transfer->length; i += 0x1000)
		memcpy(transfer->buffer + i, "951F0EF630DC46d9_CORRUPT_SECTOR", 32);
}

long __stdcall function_40b753(dword value)
{
	return value > 1 && !(value & (value - 1));
}

byte __stdcall function_40b76d(dword value)
{
	byte count = 0;
	for (dword mask = 1; count < 32; count++, mask <<= 1)
		if (value & mask)
			break;
	return count;
}
