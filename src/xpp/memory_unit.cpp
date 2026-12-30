// Memory units: start, attaching, mounting, unmounting and removal. There is a record for each socket in which a memory unit
// may be put (s_unit_socket) and one for each memory unit that may be mounted (s_unit). Begin with memory_unit_attach, which
// notes a new memory unit in its socket, and memory_unit_mount, which gives it an s_unit and opens its endpoints. In the other
// direction, memory_unit_unmount and memory_unit_detach both close the endpoints with memory_unit_begin_close. Reading and
// writing are in memory_unit_disk.cpp.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

extern s_need g_memory_unit_need;              // memory_unit_start sets `count`
extern DRIVER_OBJECT g_memory_unit_driver;    // what the kernel calls for the device objects of the memory units

extern "C" void __stdcall memory_unit_timed_out(KDPC *, void *, void *, void *);    // memory_unit_command.cpp

#define k_memory_unit_device_type 0x3a    // the kernel's number for this kind of device object
#define k_device_name "\\Device\\MU_"     // and one digit
#define k_device_name_length 12
char g_memory_unit_device_name[] = k_device_name "0";    // memory_unit_start writes the digit of each device object into it

// Makes a device object, with an s_unit in it, for each memory unit that may be mounted at the same time, and reports what these need
// of USB (driver start of the memory units). Their number is one more than the title wants, but at most k_memory_unit_socket_count;
// without a list of the title it is that number. If the kernel cannot make one of the device objects, there are only those before it;
// the needs are reported for all of them anyway.
// @retail 0x408940
void __stdcall memory_unit_start(c_needs *needs)
{
	STRING name;
	DEVICE_OBJECT *device;
	dword count;

	memset(&g_unit_globals, 0, sizeof(g_unit_globals));
	InitializeListHead(&g_unit_globals.waiting);
	g_unit_globals.sockets = (s_unit_socket *)usb_allocate_at_start(k_memory_unit_socket_count * sizeof(s_unit_socket), k_pool_tag_memory_units);
	memset(g_unit_globals.sockets, 0, k_memory_unit_socket_count * sizeof(s_unit_socket));
	if (needs->no_preallocation() || (count = needs->preallocated_count(&XDEVICE_TYPE_MEMORY_UNIT_TABLE) + 1) > k_memory_unit_socket_count)
		count = k_memory_unit_socket_count;
	RtlInitAnsiString(&name, g_memory_unit_device_name);
	for (dword i = 0; i < count; i++)
	{
		name.Buffer[k_device_name_length - 1] = (char)(i > 9 ? i + 'A' : i + '0');     // there are at most 8, so it is always a digit
		if (IoCreateDevice(&g_memory_unit_driver, sizeof(s_unit), &name, k_memory_unit_device_type, 0, &device) < 0)
			break;
		s_unit *unit = (s_unit *)device->DeviceExtension;
		memset(unit, 0, sizeof(*unit));
		unit->device = device;
		unit->index = i;
		unit->flags = k_unit_empty;
		device->StackSize = 1;
		// what these two flags of the kernel mean does not show here
		device->Flags |= 4;
		device->Flags &= ~0x10;
		memory_unit_free(unit);
	}
	g_memory_unit_need.count = (byte)count;
	if (count > 1)                        // so that two of them may read or write at once
		g_memory_unit_need.bulk_descriptors <<= 1;
	needs->add_need(&g_memory_unit_need);
}

// Takes an s_unit out of the free list and returns it, or 0 if all are in use.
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

#define k_unit_kept offsetof(s_unit, irp)    // the first bytes of an s_unit, which are not cleared: device object, index, `next` and flags

// Clears an s_unit, except for its device object and its index, and puts it into the free list.
// @retail 0x409c2d
void __stdcall memory_unit_free(s_unit *unit)
{
	memset(&unit->irp, 0, sizeof(s_unit) - k_unit_kept);
	unit->flags = k_unit_empty;
	unit->next = g_unit_globals.free;
	g_unit_globals.free = unit;
}

// Finds the two bulk endpoints of a new memory unit and notes them in its socket (driver attach). Refuses the memory unit if one is
// missing or has packets of another size.
// @retail 0x409c55
void __stdcall memory_unit_attach(c_node *node)
{
	dword port = node->get_slot();        // the slot; the next lines turn it into a port and a socket
	dword socket_index = 0;
	if (port >= k_slot_second_socket)
	{
		port -= k_slot_second_socket;
		socket_index = 1;
	}
	s_unit_socket *socket = UNIT_SOCKET(port, socket_index);
	s_endpoint_descriptor *descriptor = (s_endpoint_descriptor *)node->find_endpoint(k_endpoint_bulk, 1, 0);
	if (descriptor != 0)
	{
		socket->in_endpoint_address = descriptor->address;
		if (descriptor->packet_size != k_memory_unit_packet)
		{
			node->attach_done(k_usb_not_supported);
			return;
		}
		descriptor = (s_endpoint_descriptor *)node->find_endpoint(k_endpoint_bulk, 0, 0);
		if (descriptor != 0)
		{
			socket->out_endpoint_address = descriptor->address;
			if (descriptor->packet_size != k_memory_unit_packet)
			{
				node->attach_done(k_usb_not_supported);
				return;
			}
			node->set_extension(socket);
			socket->node = node;
			socket->interface_number = node->interface_number();
			node->set_type_index(0);
			node->attach_done(0);
			return;
		}
	}
	node->attach_done(k_usb_not_supported);
}

// Returns the device object of the memory unit that is mounted in a socket. It does not check that one is mounted.
// @retail 0x409ceb
DEVICE_OBJECT *__stdcall memory_unit_device(dword port, dword socket_index)
{
	return UNIT_SOCKET(port, socket_index)->unit->device;
}

// Closes one endpoint of a memory unit; when it is closed this is called again for the next one. When none is left, those who
// wait for that are told: the thread in memory_unit_unmount, the enumeration if the memory unit was taken out, or both.
// @retail 0x409d08
void __stdcall memory_unit_close_next_endpoint(s_request *, void *context)
{
	s_unit *unit = (s_unit *)context;
	s_unit_socket *socket = unit->socket;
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
		unit->socket = 0;
		if (unit->flags & k_unit_unmounting)     // memory_unit_unmount waits
		{
			socket->unit = 0;
			KeSetEvent(&unit->closed, 0, 0);
			unit->flags &= ~k_unit_unmounting;
		}
		if (unit->flags & k_unit_removed)        // the enumeration waits
		{
			socket->node->detach_done();
			socket->node = 0;
			unit->flags = unit->flags & ~k_unit_removed | k_unit_empty;
		}
		return;
	}
	socket->node->send_request((s_request *)&unit->close_request);
}

// Begins to close the endpoints of a memory unit. Does nothing if that has begun already.
// @retail 0x409dda
void __fastcall memory_unit_begin_close(s_unit *unit)
{
	if (!(unit->flags & k_unit_closing))
	{
		unit->flags |= k_unit_closing;
		memory_unit_close_next_endpoint(0, unit);
	}
}

// Takes back a memory unit that was taken out (driver detach). If it is mounted, its endpoints are closed first, and
// memory_unit_close_next_endpoint ends the removal. Otherwise the removal ends here. The s_unit stays with the socket until the title
// unmounts it.
// @retail 0x409df4
void __stdcall memory_unit_detach(c_node *node)
{
	s_unit_socket *socket = (s_unit_socket *)node->get_extension();
	s_unit *unit = socket->unit;
	if (unit != 0 && !(unit->flags & k_unit_empty))
	{
		unit->flags |= k_unit_removed;
		memory_unit_begin_close(unit);
	}
	else
	{
		socket->node->detach_done();
		socket->node = 0;
	}
}

// Unmounts the memory unit in a socket: closes its endpoints, waits for that and frees its s_unit. If the memory unit was taken
// out, the endpoints may be closed already. It does not check that one is mounted.
// @retail 0x409e29
void __stdcall memory_unit_unmount(dword port, dword socket_index)
{
	s_unit_socket *socket = UNIT_SOCKET(port, socket_index);
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	s_unit *unit = socket->unit;
	if (unit->socket != 0)
	{
		unit->flags |= k_unit_unmounting;
		memory_unit_begin_close(unit);
		KfLowerIrql(irql);
		KeWaitForSingleObject(&unit->closed, Executive, KernelMode, 0, 0);
	}
	else
	{
		socket->unit = 0;
		KfLowerIrql(irql);
	}
	memory_unit_free(unit);
}

// Mounts the memory unit in a socket: takes an s_unit for it, opens its endpoints and writes the name of its device object into
// `name`, whose buffer must have room for 13 characters. Returns 0 or a status of the kernel: STATUS_NO_MEMORY if no s_unit is
// free, STATUS_DEVICE_NOT_CONNECTED if there is no memory unit, or the error of an endpoint; then everything is undone. It does
// not check whether the memory unit is mounted already.
// @retail 0x409e96
long __stdcall memory_unit_mount(dword port, dword socket_index, STRING *name)
{
	long result = 0;
	s_unit_socket *socket = UNIT_SOCKET(port, socket_index);
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	s_unit *unit = memory_unit_take();
	if (unit == 0)
	{
		result = STATUS_NO_MEMORY;
		KfLowerIrql(irql);
		return result;
	}
	if (socket->node == 0)
	{
		memory_unit_free(unit);
		result = STATUS_DEVICE_NOT_CONNECTED;
		KfLowerIrql(irql);
		return result;
	}
	// From here on memory_unit_unmount can undo everything.
	socket->unit = unit;
	unit->socket = socket;
	KeInitializeDpc(&unit->dpc, memory_unit_timed_out, unit);
	KeInitializeTimerEx(&unit->timer, NotificationTimer);
	INIT_EVENT(&unit->closed, NotificationEvent, 0);
	// the three endpoints
	SET_OPEN_CONTROL(&unit->request);
	long status = socket->node->send_request(&unit->request);
	if (status >= 0)
	{
		unit->flags |= k_unit_control_open;
		SET_OPEN(&unit->request, socket->in_endpoint_address, k_endpoint_bulk, 0, k_memory_unit_packet);
		status = socket->node->send_request(&unit->request);
		if (status >= 0)
		{
			unit->flags |= k_unit_in_open;
			unit->in_endpoint = unit->request.endpoint;
			SET_OPEN(&unit->request, socket->out_endpoint_address, k_endpoint_bulk, 0, k_memory_unit_packet);
			status = socket->node->send_request(&unit->request);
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
		memory_unit_unmount(port, socket_index);
	else
	{
		name->Length = k_device_name_length;
		sprintf(name->Buffer, k_device_name "%x", unit->index);
	}
	return result;
}

// Fills in the driver object of the memory units: requests of the kinds that they do not support go to the function with which
// the kernel refuses a request. The entries for reading, writing and control requests are in the table from the start.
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
