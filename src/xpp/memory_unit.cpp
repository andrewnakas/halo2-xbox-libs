// Memory units: start, attaching, mounting.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

extern s_need g_memory_unit_need;
extern DRIVER_OBJECT g_memory_unit_driver;
extern byte g_memory_unit_type[];        // the public type of the memory units

extern "C" void __stdcall memory_unit_timed_out(KDPC *, void *, void *, void *);

extern DRIVER_OBJECT g_memory_unit_driver;

// Driver start of the memory units: makes one device object for each unit that may be mounted at the same time.
// @retail 0x408940
void __stdcall memory_unit_start(c_needs *needs)
{
	STRING name;
	DEVICE_OBJECT *device;
	dword count;

	memset(&g_unit_globals, 0, sizeof(g_unit_globals));
	InitializeListHead(&g_unit_globals.waiting);
	g_unit_globals.slots = (s_unit_slot *)usb_allocate_at_start(8 * sizeof(s_unit_slot), '__UM');
	memset(g_unit_globals.slots, 0, 8 * sizeof(s_unit_slot));
	if (needs->no_preallocation() || (count = needs->preallocated_count(g_memory_unit_type) + 1) > 8)
		count = 8;
	RtlInitAnsiString(&name, "\\Device\\MU_0");
	for (dword i = 0; i < count; i++)
	{
		name.Buffer[11] = (char)(i > 9 ? i + 'A' : i + '0');
		if (IoCreateDevice(&g_memory_unit_driver, sizeof(s_unit), &name, 0x3a, 0, &device) < 0)
			break;
		s_unit *unit = (s_unit *)device->DeviceExtension;
		memset(unit, 0, sizeof(*unit));
		unit->device = device;
		unit->index = i;
		unit->flags = 4;
		device->StackSize = 1;
		device->Flags |= 4;
		device->Flags &= ~0x10;
		memory_unit_free(unit);
	}
	g_memory_unit_need.count = (byte)count;
	if (count > 1)
		g_memory_unit_need.bulk_descriptors <<= 1;
	needs->add_need(&g_memory_unit_need);
}

// Takes a unit from the free list.
// @retail 0x409c12
s_unit *__stdcall memory_unit_take()
{
	s_unit *unit = g_unit_globals.free;
	if (unit != 0)
	{
		g_unit_globals.free = unit->next;
		unit->flags = 0;
		unit->next = 0;
	}
	return unit;
}

// Clears a unit and puts it into the free list.
// @retail 0x409c2d
void __stdcall memory_unit_free(s_unit *unit)
{
	memset(&unit->irp, 0, sizeof(s_unit) - 0x10);
	unit->flags = 4;
	unit->next = g_unit_globals.free;
	g_unit_globals.free = unit;
}

// Driver attach: a memory unit was put in; looks for its two bulk endpoints.
// @retail 0x409c55
void __stdcall memory_unit_attach(c_node *node)
{
	dword port = node->get_slot();
	dword which = 0;
	if (port >= 16)
	{
		port -= 16;
		which = 1;
	}
	s_unit_slot *slot = &g_unit_globals.slots[port * 2 + which];
	s_endpoint_descriptor *descriptor = (s_endpoint_descriptor *)node->find_endpoint(2, 1, 0);
	if (descriptor != 0)
	{
		slot->in_number = descriptor->address;
		if (descriptor->packet_size != 0x40)
		{
			node->attach_done(USB_NOT_SUPPORTED);
			return;
		}
		descriptor = (s_endpoint_descriptor *)node->find_endpoint(2, 0, 0);
		if (descriptor != 0)
		{
			slot->out_number = descriptor->address;
			if (descriptor->packet_size != 0x40)
			{
				node->attach_done(USB_NOT_SUPPORTED);
				return;
			}
			node->set_extension(slot);
			slot->node = node;
			slot->interface_number = node->interface_number();
			node->set_type_index(0);
			node->attach_done(0);
			return;
		}
	}
	node->attach_done(USB_NOT_SUPPORTED);
}

// The device object of the unit that is mounted at a port and slot.
// @retail 0x409ceb
DEVICE_OBJECT *__stdcall unit_device(dword port, dword which)
{
	return g_unit_globals.slots[port * 2 + which].unit->device;
}

// Closes one endpoint after the other; each finished request calls it again.
// @retail 0x409d08
void __stdcall memory_unit_close_next_endpoint(s_request *, void *context)
{
	s_unit *unit = (s_unit *)context;
	s_unit_slot *slot = unit->slot;
	if (unit->flags & 0x40000)
	{
		void *endpoint = unit->out_endpoint;
		unit->out_endpoint = 0;
		SET_CLOSE(&unit->close_request, endpoint, memory_unit_close_next_endpoint, unit);
		unit->flags &= ~0x40000;
	}
	else if (unit->flags & 0x20000)
	{
		void *endpoint = unit->in_endpoint;
		unit->in_endpoint = 0;
		SET_CLOSE(&unit->close_request, endpoint, memory_unit_close_next_endpoint, unit);
		unit->flags &= ~0x20000;
	}
	else if (unit->flags & 0x10000)
	{
		SET_CLOSE_CONTROL(&unit->close_request, memory_unit_close_next_endpoint, unit);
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
			slot->node->detach_done();
			slot->node = 0;
			unit->flags = unit->flags & ~2 | 4;
		}
		return;
	}
	slot->node->send_request((s_request *)&unit->close_request);
}

// Begins to close the endpoints of a unit, once.
// @retail 0x409dda
void __fastcall memory_unit_begin_close(s_unit *unit)
{
	if (!(unit->flags & 0x80000))
	{
		unit->flags |= 0x80000;
		memory_unit_close_next_endpoint(0, unit);
	}
}

// Driver detach: a memory unit was taken out.
// @retail 0x409df4
void __stdcall memory_unit_detach(c_node *node)
{
	s_unit_slot *slot = (s_unit_slot *)node->get_extension();
	s_unit *unit = slot->unit;
	if (unit != 0 && !(unit->flags & 4))
	{
		unit->flags |= 2;
		memory_unit_begin_close(unit);
	}
	else
	{
		slot->node->detach_done();
		slot->node = 0;
	}
}

// Closes the endpoints of a unit, waits for that and frees it.
// @retail 0x409e29
void __stdcall memory_unit_unmount(dword port, dword which)
{
	s_unit_slot *slot = &g_unit_globals.slots[port * 2 + which];
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	s_unit *unit = slot->unit;
	if (unit->slot != 0)
	{
		unit->flags |= 1;
		memory_unit_begin_close(unit);
		KfLowerIrql(irql);
		KeWaitForSingleObject(&unit->closed, (KWAIT_REASON)0, 0, 0, 0);
	}
	else
	{
		slot->unit = 0;
		KfLowerIrql(irql);
	}
	memory_unit_free(unit);
}

// Opens the endpoints of the unit at a port and slot and gives the name of its device object.
// @retail 0x409e96
long __stdcall memory_unit_mount(dword port, dword which, STRING *name)
{
	long result = 0;
	s_unit_slot *slot = &g_unit_globals.slots[port * 2 + which];
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	s_unit *unit = memory_unit_take();
	if (unit == 0)
	{
		result = STATUS_NO_MEMORY;
		KfLowerIrql(irql);
		return result;
	}
	if (slot->node == 0)
	{
		memory_unit_free(unit);
		result = STATUS_DEVICE_NOT_CONNECTED;
		KfLowerIrql(irql);
		return result;
	}
	slot->unit = unit;
	unit->slot = slot;
	KeInitializeDpc(&unit->dpc, memory_unit_timed_out, unit);
	KeInitializeTimerEx(&unit->timer, (TIMER_TYPE)0);
	INIT_EVENT(&unit->closed, 0, 0);
	SET_OPEN_CONTROL(&unit->request);
	long status = slot->node->send_request(&unit->request);
	if (status >= 0)
	{
		unit->flags |= 0x10000;
		SET_OPEN(&unit->request, slot->in_number, 2, 0, 0x40);
		status = slot->node->send_request(&unit->request);
		if (status >= 0)
		{
			unit->flags |= 0x20000;
			unit->in_endpoint = unit->request.endpoint;
			SET_OPEN(&unit->request, slot->out_number, 2, 0, 0x40);
			status = slot->node->send_request(&unit->request);
			if (status >= 0)
			{
				unit->flags |= 0x40000;
				unit->out_endpoint = unit->request.endpoint;
			}
		}
	}
	if (status < 0)
		result = usb_nt_status(status);
	KfLowerIrql(irql);
	if ((result & 0xc0000000) == 0xc0000000)
		memory_unit_unmount(port, which);
	else
	{
		name->Length = 12;
		sprintf(name->Buffer, "\\Device\\MU_%x", unit->index);
	}
	return result;
}

// Fills the table of the driver object; most requests are not supported.
// @retail 0x40a04a
void __stdcall memory_unit_init_driver()
{
	PDRIVER_DISPATCH invalid = IoInvalidDeviceRequest;
	g_memory_unit_driver.MajorFunction[0] = invalid;
	g_memory_unit_driver.MajorFunction[1] = invalid;
	g_memory_unit_driver.MajorFunction[4] = invalid;
	g_memory_unit_driver.MajorFunction[5] = invalid;
	g_memory_unit_driver.MajorFunction[6] = invalid;
	g_memory_unit_driver.MajorFunction[7] = invalid;
	g_memory_unit_driver.MajorFunction[8] = invalid;
	g_memory_unit_driver.MajorFunction[9] = invalid;
	g_memory_unit_driver.MajorFunction[12] = invalid;
	g_memory_unit_driver.MajorFunction[13] = invalid;
}
