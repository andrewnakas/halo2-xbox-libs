// Memory units: start, attaching, mounting.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

extern s_need memory_unit_need_4087d0;
extern DRIVER_OBJECT memory_unit_driver_4087e0;
extern byte memory_unit_type_4087a8[];        // the public type of the memory units

extern "C" void __stdcall unit_timed_out_40cfec(KDPC *, void *, void *, void *);

extern DRIVER_OBJECT memory_unit_driver_4087e0;

// Driver start of the memory units: makes one device object for each unit that may be mounted at the same time.
void __stdcall start_memory_units_408940(c_needs *needs)
{
	STRING name;
	DEVICE_OBJECT *device;
	dword count;

	memset(&unit_globals_480fd8, 0, sizeof(unit_globals_480fd8));
	InitializeListHead(&unit_globals_480fd8.waiting);
	unit_globals_480fd8.slots = (s_unit_slot *)allocate_at_start_40c1e9(8 * sizeof(s_unit_slot), '__UM');
	memset(unit_globals_480fd8.slots, 0, 8 * sizeof(s_unit_slot));
	if (needs->no_preallocation_408d84() || (count = needs->preallocated_count_408d4d(memory_unit_type_4087a8) + 1) > 8)
		count = 8;
	RtlInitAnsiString(&name, "\\Device\\MU_0");
	for (dword i = 0; i < count; i++)
	{
		name.Buffer[11] = (char)(i > 9 ? i + 'A' : i + '0');
		if (IoCreateDevice(&memory_unit_driver_4087e0, sizeof(s_unit), &name, 0x3a, 0, &device) < 0)
			break;
		s_unit *unit = (s_unit *)device->DeviceExtension;
		memset(unit, 0, sizeof(*unit));
		unit->device = device;
		unit->index = i;
		unit->flags = 4;
		device->StackSize = 1;
		device->Flags |= 4;
		device->Flags &= ~0x10;
		free_unit_409c2d(unit);
	}
	memory_unit_need_4087d0.count = (byte)count;
	if (count > 1)
		memory_unit_need_4087d0.bulk_descriptors <<= 1;
	needs->add_need_408d90(&memory_unit_need_4087d0);
}

// Takes a unit from the free list.
s_unit *__stdcall take_unit_409c12()
{
	s_unit *unit = unit_globals_480fd8.free;
	if (unit != 0)
	{
		unit_globals_480fd8.free = unit->next;
		unit->flags = 0;
		unit->next = 0;
	}
	return unit;
}

// Clears a unit and puts it into the free list.
void __stdcall free_unit_409c2d(s_unit *unit)
{
	memset(&unit->irp, 0, sizeof(s_unit) - 0x10);
	unit->flags = 4;
	unit->next = unit_globals_480fd8.free;
	unit_globals_480fd8.free = unit;
}

// Driver attach: a memory unit was put in; looks for its two bulk endpoints.
void __stdcall attach_unit_409c55(c_node *node)
{
	dword port = node->get_slot_40b29f();
	dword which = 0;
	if (port >= 16)
	{
		port -= 16;
		which = 1;
	}
	s_unit_slot *slot = &unit_globals_480fd8.slots[port * 2 + which];
	s_endpoint_descriptor *descriptor = (s_endpoint_descriptor *)node->find_endpoint_40b229(2, 1, 0);
	if (descriptor != 0)
	{
		slot->in_number = descriptor->address;
		if (descriptor->packet_size != 0x40)
		{
			node->attach_done_40c8b2(USB_NOT_SUPPORTED);
			return;
		}
		descriptor = (s_endpoint_descriptor *)node->find_endpoint_40b229(2, 0, 0);
		if (descriptor != 0)
		{
			slot->out_number = descriptor->address;
			if (descriptor->packet_size != 0x40)
			{
				node->attach_done_40c8b2(USB_NOT_SUPPORTED);
				return;
			}
			node->set_extension_40b12e(slot);
			slot->node = node;
			slot->interface_number = node->interface_number_40b13b();
			node->set_type_index_40b13f(0);
			node->attach_done_40c8b2(0);
			return;
		}
	}
	node->attach_done_40c8b2(USB_NOT_SUPPORTED);
}

// The device object of the unit that is mounted at a port and slot.
DEVICE_OBJECT *__stdcall unit_device_409ceb(dword port, dword which)
{
	return unit_globals_480fd8.slots[port * 2 + which].unit->device;
}

// Closes one endpoint after the other; each finished request calls it again.
void __stdcall close_next_unit_endpoint_409d08(s_request *, void *context)
{
	s_unit *unit = (s_unit *)context;
	s_unit_slot *slot = unit->slot;
	if (unit->flags & 0x40000)
	{
		void *endpoint = unit->out_endpoint;
		unit->out_endpoint = 0;
		SET_CLOSE(&unit->close_request, endpoint, close_next_unit_endpoint_409d08, unit);
		unit->flags &= ~0x40000;
	}
	else if (unit->flags & 0x20000)
	{
		void *endpoint = unit->in_endpoint;
		unit->in_endpoint = 0;
		SET_CLOSE(&unit->close_request, endpoint, close_next_unit_endpoint_409d08, unit);
		unit->flags &= ~0x20000;
	}
	else if (unit->flags & 0x10000)
	{
		SET_CLOSE_CONTROL(&unit->close_request, close_next_unit_endpoint_409d08, unit);
		unit->flags &= ~0x10000;
	}
	else
	{
		unit->flags &= ~0x80000;
		unit->slot = 0;
		if (unit->flags & 1)
		{
			slot->unit = 0;
			KeSetEvent(&unit->closed, 0, 0);
			unit->flags &= ~1;
		}
		if (unit->flags & 2)
		{
			slot->node->detach_done_40c4e6();
			slot->node = 0;
			unit->flags = unit->flags & ~2 | 4;
		}
		return;
	}
	slot->node->send_request_40b4df((s_request *)&unit->close_request);
}

// Begins to close the endpoints of a unit, once.
void __fastcall begin_unit_close_409dda(s_unit *unit)
{
	if (!(unit->flags & 0x80000))
	{
		unit->flags |= 0x80000;
		close_next_unit_endpoint_409d08(0, unit);
	}
}

// Driver detach: a memory unit was taken out.
void __stdcall detach_unit_409df4(c_node *node)
{
	s_unit_slot *slot = (s_unit_slot *)node->get_extension_40b12a();
	s_unit *unit = slot->unit;
	if (unit != 0 && !(unit->flags & 4))
	{
		unit->flags |= 2;
		begin_unit_close_409dda(unit);
	}
	else
	{
		slot->node->detach_done_40c4e6();
		slot->node = 0;
	}
}

// Closes the endpoints of a unit, waits for that and frees it.
void __stdcall unmount_unit_409e29(dword port, dword which)
{
	s_unit_slot *slot = &unit_globals_480fd8.slots[port * 2 + which];
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	s_unit *unit = slot->unit;
	if (unit->slot != 0)
	{
		unit->flags |= 1;
		begin_unit_close_409dda(unit);
		KfLowerIrql(irql);
		KeWaitForSingleObject(&unit->closed, (KWAIT_REASON)0, 0, 0, 0);
	}
	else
	{
		slot->unit = 0;
		KfLowerIrql(irql);
	}
	free_unit_409c2d(unit);
}

// Opens the endpoints of the unit at a port and slot and gives the name of its device object.
long __stdcall mount_unit_409e96(dword port, dword which, STRING *name)
{
	long result = 0;
	s_unit_slot *slot = &unit_globals_480fd8.slots[port * 2 + which];
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	s_unit *unit = take_unit_409c12();
	if (unit == 0)
	{
		result = STATUS_NO_MEMORY;
		KfLowerIrql(irql);
		return result;
	}
	if (slot->node == 0)
	{
		free_unit_409c2d(unit);
		result = STATUS_DEVICE_NOT_CONNECTED;
		KfLowerIrql(irql);
		return result;
	}
	slot->unit = unit;
	unit->slot = slot;
	KeInitializeDpc(&unit->dpc, unit_timed_out_40cfec, unit);
	KeInitializeTimerEx(&unit->timer, (TIMER_TYPE)0);
	INIT_EVENT(&unit->closed, 0, 0);
	SET_OPEN_CONTROL(&unit->request);
	long status = slot->node->send_request_40b4df(&unit->request);
	if (status >= 0)
	{
		unit->flags |= 0x10000;
		SET_OPEN(&unit->request, slot->in_number, 2, 0, 0x40);
		status = slot->node->send_request_40b4df(&unit->request);
		if (status >= 0)
		{
			unit->flags |= 0x20000;
			unit->in_endpoint = unit->request.endpoint;
			SET_OPEN(&unit->request, slot->out_number, 2, 0, 0x40);
			status = slot->node->send_request_40b4df(&unit->request);
			if (status >= 0)
			{
				unit->flags |= 0x40000;
				unit->out_endpoint = unit->request.endpoint;
			}
		}
	}
	if (status < 0)
		result = nt_status_40b1b7(status);
	KfLowerIrql(irql);
	if ((result & 0xc0000000) == 0xc0000000)
		unmount_unit_409e29(port, which);
	else
	{
		name->Length = 12;
		sprintf(name->Buffer, "\\Device\\MU_%x", unit->index);
	}
	return result;
}

// Fills the table of the driver object; most requests are not supported.
void __stdcall init_unit_driver_40a04a()
{
	PDRIVER_DISPATCH invalid = IoInvalidDeviceRequest;
	memory_unit_driver_4087e0.MajorFunction[0] = invalid;
	memory_unit_driver_4087e0.MajorFunction[1] = invalid;
	memory_unit_driver_4087e0.MajorFunction[4] = invalid;
	memory_unit_driver_4087e0.MajorFunction[5] = invalid;
	memory_unit_driver_4087e0.MajorFunction[6] = invalid;
	memory_unit_driver_4087e0.MajorFunction[7] = invalid;
	memory_unit_driver_4087e0.MajorFunction[8] = invalid;
	memory_unit_driver_4087e0.MajorFunction[9] = invalid;
	memory_unit_driver_4087e0.MajorFunction[12] = invalid;
	memory_unit_driver_4087e0.MajorFunction[13] = invalid;
}
