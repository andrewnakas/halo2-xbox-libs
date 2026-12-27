// Memory units: start, attaching, mounting, unmounting and removal. A slot (s_unit_slot) stands for a place where a memory unit may be put
// in, a unit (s_unit) for one that is mounted. Begin with memory_unit_attach, which fills the slot, and memory_unit_mount, which gives it
// a unit. The other way round: memory_unit_unmount and memory_unit_detach both close the endpoints with memory_unit_begin_close.
// Reading and writing stands in memory_unit_disk.cpp.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

extern s_need g_memory_unit_need;
extern DRIVER_OBJECT g_memory_unit_driver;
extern byte g_memory_unit_type[];        // the public type of the memory units

extern "C" void __stdcall memory_unit_timed_out(KDPC *, void *, void *, void *);

#define k_memory_unit_device_type 0x3a
#define k_device_name "\\Device\\MU_"     // and one digit
#define k_device_name_length 12

// Driver start of the memory units: makes one device object for each unit that may be mounted at the same time, one more than the title
// asked for, at most k_memory_unit_slot_count. If one cannot be made, it goes on with those that it has.
// @retail 0x408940
void __stdcall memory_unit_start(c_needs *needs)
{
	STRING name;
	DEVICE_OBJECT *device;
	dword count;

	memset(&g_unit_globals, 0, sizeof(g_unit_globals));
	InitializeListHead(&g_unit_globals.waiting);
	g_unit_globals.slots = (s_unit_slot *)usb_allocate_at_start(k_memory_unit_slot_count * sizeof(s_unit_slot), '__UM');
	memset(g_unit_globals.slots, 0, k_memory_unit_slot_count * sizeof(s_unit_slot));
	if (needs->no_preallocation() || (count = needs->preallocated_count(g_memory_unit_type) + 1) > k_memory_unit_slot_count)
		count = k_memory_unit_slot_count;
	RtlInitAnsiString(&name, k_device_name "0");
	for (dword i = 0; i < count; i++)
	{
		name.Buffer[k_device_name_length - 1] = (char)(i > 9 ? i + 'A' : i + '0');
		if (IoCreateDevice(&g_memory_unit_driver, sizeof(s_unit), &name, k_memory_unit_device_type, 0, &device) < 0)
			break;
		s_unit *unit = (s_unit *)device->DeviceExtension;
		memset(unit, 0, sizeof(*unit));
		unit->device = device;
		unit->index = i;
		unit->flags = k_unit_free;
		device->StackSize = 1;
		// flags of the kernel for which xboxkrnl.h has no names
		device->Flags |= 4;
		device->Flags &= ~0x10;
		memory_unit_free(unit);
	}
	g_memory_unit_need.count = (byte)count;
	if (count > 1)                // two of them may transfer at once
		g_memory_unit_need.bulk_descriptors <<= 1;
	needs->add_need(&g_memory_unit_need);
}

// Takes a unit from the free list; 0 if all are mounted.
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

#define k_unit_kept 0x10                  // the first bytes of s_unit, which stay: device object, index, slot and flags

// Clears a unit and puts it into the free list.
// @retail 0x409c2d
void __stdcall memory_unit_free(s_unit *unit)
{
	memset(&unit->irp, 0, sizeof(s_unit) - k_unit_kept);
	unit->flags = k_unit_free;
	unit->next = g_unit_globals.free;
	g_unit_globals.free = unit;
}

// Driver attach: a memory unit was put in; looks for its two bulk endpoints and notes them in its slot. Refuses it if one is missing or
// has packets of another size.
// @retail 0x409c55
void __stdcall memory_unit_attach(c_node *node)
{
	dword port = node->get_slot();
	dword which = 0;
	if (port >= k_slot_second_socket)
	{
		port -= k_slot_second_socket;
		which = 1;
	}
	s_unit_slot *slot = &g_unit_globals.slots[port * 2 + which];
	s_endpoint_descriptor *descriptor = (s_endpoint_descriptor *)node->find_endpoint(k_endpoint_bulk, 1, 0);
	if (descriptor != 0)
	{
		slot->in_number = descriptor->address;
		if (descriptor->packet_size != k_memory_unit_packet)
		{
			node->attach_done(k_usb_not_supported);
			return;
		}
		descriptor = (s_endpoint_descriptor *)node->find_endpoint(k_endpoint_bulk, 0, 0);
		if (descriptor != 0)
		{
			slot->out_number = descriptor->address;
			if (descriptor->packet_size != k_memory_unit_packet)
			{
				node->attach_done(k_usb_not_supported);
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
	node->attach_done(k_usb_not_supported);
}

// The device object of the unit that is mounted at a port and slot. There must be one: that is not checked.
// @retail 0x409ceb
DEVICE_OBJECT *__stdcall unit_device(dword port, dword which)
{
	return g_unit_globals.slots[port * 2 + which].unit->device;
}

// Closes one endpoint after the other; each finished request calls it again. When all are closed, tells those who wait for it: the thread
// that unmounts the unit, and the enumeration if the unit was taken out. If both apply, both are told.
// @retail 0x409d08
void __stdcall memory_unit_close_next_endpoint(s_request *, void *context)
{
	s_unit *unit = (s_unit *)context;
	s_unit_slot *slot = unit->slot;
	if (unit->flags & k_unit_out_open)
	{
		void *endpoint = unit->out_endpoint;
		unit->out_endpoint = 0;
		SET_CLOSE(&unit->close_request, endpoint, memory_unit_close_next_endpoint, unit);
		unit->flags &= ~k_unit_out_open;
	}
	else if (unit->flags & k_unit_in_open)
	{
		void *endpoint = unit->in_endpoint;
		unit->in_endpoint = 0;
		SET_CLOSE(&unit->close_request, endpoint, memory_unit_close_next_endpoint, unit);
		unit->flags &= ~k_unit_in_open;
	}
	else if (unit->flags & k_unit_control_open)
	{
		SET_CLOSE_CONTROL(&unit->close_request, memory_unit_close_next_endpoint, unit);
		unit->flags &= ~k_unit_control_open;
	}
	else
	{
		unit->flags &= ~k_unit_closing;
		unit->slot = 0;
		if (unit->flags & k_unit_unmounting)
		{
			slot->unit = 0;
			KeSetEvent(&unit->closed, 0, 0);
			unit->flags &= ~k_unit_unmounting;
		}
		if (unit->flags & k_unit_removed)
		{
			slot->node->detach_done();
			slot->node = 0;
			unit->flags = unit->flags & ~k_unit_removed | k_unit_free;
		}
		return;
	}
	slot->node->send_request((s_request *)&unit->close_request);
}

// Begins to close the endpoints of a unit; a second call does nothing.
// @retail 0x409dda
void __fastcall memory_unit_begin_close(s_unit *unit)
{
	if (!(unit->flags & k_unit_closing))
	{
		unit->flags |= k_unit_closing;
		memory_unit_close_next_endpoint(0, unit);
	}
}

// Driver detach: a memory unit was taken out. If it is mounted, its endpoints are closed first, and memory_unit_close_next_endpoint tells
// the enumeration that the removal is complete; otherwise that is said at once. A unit that was mounted stays in its slot until it is
// unmounted.
// @retail 0x409df4
void __stdcall memory_unit_detach(c_node *node)
{
	s_unit_slot *slot = (s_unit_slot *)node->get_extension();
	s_unit *unit = slot->unit;
	if (unit != 0 && !(unit->flags & k_unit_free))
	{
		unit->flags |= k_unit_removed;
		memory_unit_begin_close(unit);
	}
	else
	{
		slot->node->detach_done();
		slot->node = 0;
	}
}

// Unmounts the unit at a port and slot: closes its endpoints, waits for that and frees it. If the memory unit was taken out, they may be
// closed already. There must be a mounted unit: that is not checked.
// @retail 0x409e29
void __stdcall memory_unit_unmount(dword port, dword which)
{
	s_unit_slot *slot = &g_unit_globals.slots[port * 2 + which];
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	s_unit *unit = slot->unit;
	if (unit->slot != 0)
	{
		unit->flags |= k_unit_unmounting;
		memory_unit_begin_close(unit);
		KfLowerIrql(irql);
		KeWaitForSingleObject(&unit->closed, Executive, KernelMode, 0, 0);
	}
	else
	{
		slot->unit = 0;
		KfLowerIrql(irql);
	}
	memory_unit_free(unit);
}

// Mounts the memory unit at a port and slot: takes a unit for it, opens its endpoints and writes the name of the unit's device object into
// the caller's buffer, which must have room for 13 characters. STATUS_NO_MEMORY if as many as possible are mounted already,
// STATUS_DEVICE_NOT_CONNECTED if there is no memory unit; if an endpoint cannot be opened, everything is undone.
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
	KeInitializeTimerEx(&unit->timer, NotificationTimer);
	INIT_EVENT(&unit->closed, NotificationEvent, 0);
	SET_OPEN_CONTROL(&unit->request);
	long status = slot->node->send_request(&unit->request);
	if (status >= 0)
	{
		unit->flags |= k_unit_control_open;
		SET_OPEN(&unit->request, slot->in_number, k_endpoint_bulk, 0, k_memory_unit_packet);
		status = slot->node->send_request(&unit->request);
		if (status >= 0)
		{
			unit->flags |= k_unit_in_open;
			unit->in_endpoint = unit->request.endpoint;
			SET_OPEN(&unit->request, slot->out_number, k_endpoint_bulk, 0, k_memory_unit_packet);
			status = slot->node->send_request(&unit->request);
			if (status >= 0)
			{
				unit->flags |= k_unit_out_open;
				unit->out_endpoint = unit->request.endpoint;
			}
		}
	}
	if (status < 0)
		result = usb_nt_status(status);
	KfLowerIrql(irql);
	if (IS_ERROR(result))
		memory_unit_unmount(port, which);
	else
	{
		name->Length = k_device_name_length;
		sprintf(name->Buffer, k_device_name "%x", unit->index);
	}
	return result;
}

// Enters the requests that memory units do not support into the table of the driver object; the supported ones stand in it from the start.
// @retail 0x40a04a
void __stdcall memory_unit_init_driver()
{
	PDRIVER_DISPATCH invalid = IoInvalidDeviceRequest;
	g_memory_unit_driver.MajorFunction[IRP_MJ_CREATE] = invalid;
	g_memory_unit_driver.MajorFunction[IRP_MJ_CLOSE] = invalid;
	g_memory_unit_driver.MajorFunction[IRP_MJ_QUERY_INFORMATION] = invalid;
	g_memory_unit_driver.MajorFunction[IRP_MJ_SET_INFORMATION] = invalid;
	g_memory_unit_driver.MajorFunction[IRP_MJ_FLUSH_BUFFERS] = invalid;
	g_memory_unit_driver.MajorFunction[IRP_MJ_QUERY_VOLUME_INFORMATION] = invalid;
	g_memory_unit_driver.MajorFunction[IRP_MJ_DIRECTORY_CONTROL] = invalid;
	g_memory_unit_driver.MajorFunction[IRP_MJ_FILE_SYSTEM_CONTROL] = invalid;
	g_memory_unit_driver.MajorFunction[IRP_MJ_SHUTDOWN] = invalid;
	g_memory_unit_driver.MajorFunction[IRP_MJ_CLEANUP] = invalid;
}
