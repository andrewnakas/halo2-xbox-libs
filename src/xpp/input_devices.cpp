// Input devices: the start, the slots that have a device, and the functions for the title. The title begins with
// input_init_devices, which starts USB and with it input_start. From time to time it asks input_get_device_changes what was put
// in or taken out, and opens a device with input_open. Then it reads with input_get_state, sends with input_set_state (both in
// input_polling.cpp) and ends with input_close_device.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"
#include "layout_checks.h"

extern long g_input_started;              // set once input_start has run
extern s_driver g_input_driver;           // for one class of input devices,
extern s_driver g_input_driver_b;         // and for the other one
extern s_need g_input_need;

#pragma pack(push, 1)
// What the title gets: a 1 in each bit of the reports that the device uses.
struct s_capabilities
{
	byte subtype;                 // 0x0: from the descriptor of the device
	word in_header;               // 0x1: the header of the input report, only while the device answers; the title gets 0
	byte in[0x10];                // 0x3: data of the input report
	byte out[6];                  // 0x13: the output report, with its header
};
CHECK_SIZE(s_capabilities, 0x19);
#pragma pack(pop)

#define k_ports 4                         // of the console, each for a gamepad with two sockets
#define k_types_most 20                   // how many types may be linked in; that is not checked
#define k_input_get_capabilities 1        // a request with k_setup_vendor; the value says of which report, as with k_hid_get_report

// Driver start of the input devices: works out how many may be open at once, allocates their records and reports what they need
// of USB. Two drivers have this start, one for each class that input devices come with; the second call does nothing.
// @retail 0x408a4c
void __stdcall input_start(c_needs *needs)
{
	void *types[k_types_most];
	dword type_count = 0;
	dword at_port_count = 0;              // see k_need_at_port and the others
	dword one_socket_count = 0;
	dword two_sockets_count = 0;

	if (g_input_started)
		return;
	g_input_started = 1;
	// How many devices the title wants, added up by where they sit. Without a list free_count of each type keeps the value that is linked in.
	long all = needs->no_preallocation();
	for (s_input_type **type = g_input_types_begin; type < g_input_types_end; type++)
	{
		if (*type != 0)
		{
			types[type_count++] = (*type)->type;
			if (!all)
				(*type)->free_count = (byte)needs->preallocated_count((*type)->type);
			if ((*type)->start != 0)
				(*type)->start();
			if ((*type)->flags & k_input_type_one_socket)
				one_socket_count += (*type)->free_count;
			else if ((*type)->flags & k_input_type_two_sockets)
				two_sockets_count += (*type)->free_count;
			else
				at_port_count += (*type)->free_count;
		}
	}
	// Records for the devices that may be put in: one for each port of the console, and one or two more for the sockets of the gamepad there
	// if the title wants types that sit in them.
	if (two_sockets_count)
		g_input_device_count = k_ports * 3;
	else if (one_socket_count)
		g_input_device_count = k_ports * 2;
	else
		g_input_device_count = k_ports;
	// Records for open devices: as many as the title wants, but no more than there are places.
	if (at_port_count > k_ports)
		at_port_count = k_ports;
	if (one_socket_count > k_ports)
		one_socket_count = k_ports;
	dword inputs = one_socket_count + two_sockets_count;
	if (inputs > k_ports * 2)
		inputs = k_ports * 2;
	inputs += at_port_count;
	// One block of memory for the table of the device types, the records for open devices and those for the devices that are put in.
	dword size = inputs * sizeof(s_input) + g_input_device_count * sizeof(s_input_device) + type_count * sizeof(types[0]);
	byte *memory = (byte *)usb_allocate_at_start(size, k_pool_tag_input);
	g_input_driver.type_count = type_count;
	g_input_driver_b.type_count = type_count;
	g_input_driver.types_memory = memory;
	g_input_driver_b.types_memory = memory;
	memcpy(memory, types, type_count * sizeof(types[0]));
	s_input *input = (s_input *)(memory + type_count * sizeof(types[0]));
	g_free_inputs = 0;
	for (; inputs > 0; inputs--)
	{
		input->next = g_free_inputs;
		g_free_inputs = input;
		input++;
	}
	g_input_devices = (s_input_device *)input;
	g_input_devices_used = 0;
	for (dword i = 0; i < g_input_device_count; i++)
		g_input_devices[i].flags &= ~k_input_device_used;
	// what they need of USB
	if (at_port_count)
	{
		g_input_need.place = k_need_at_port;
		g_input_need.count = (byte)at_port_count;
		needs->add_need(&g_input_need);
	}
	if (two_sockets_count)
	{
		g_input_need.place = k_need_two_sockets;
		g_input_need.count = (byte)two_sockets_count;
		needs->add_need(&g_input_need);
	}
	if (one_socket_count)
	{
		g_input_need.place = k_need_one_socket;
		g_input_need.count = (byte)one_socket_count;
		needs->add_need(&g_input_need);
	}
	KeInitializeTimerEx(&g_attach_timer, NotificationTimer);
}

// Finds the type of input device with this number; 0 if it is not linked in. `index` gets its place among the types that are
// linked in, which is also its place in s_driver::types.
// @retail 0x409800
s_input_type *__fastcall input_find_type_by_id(byte id, byte *index)
{
	*index = 0;
	byte count = 0;
	for (s_input_type **type = g_input_types_begin; type < g_input_types_end; type++)
	{
		if (*type != 0)
		{
			if ((*type)->id == id)
			{
				*index = count;
				return *type;
			}
			count++;
		}
	}
	return 0;
}

// Finds the type of input device that belongs to a device type; 0 if it is not linked in.
// @retail 0x409837
s_input_type *__fastcall input_find_type_by_device_type(s_device_type *device_type)
{
	for (s_input_type **type = g_input_types_begin; type < g_input_types_end; type++)
		if (*type != 0 && (*type)->type == device_type)
			return *type;
	return 0;
}

// Notes for the title that a device was put into a slot, or taken out if `connected` is 0. The enumeration calls this for all
// device types, also for those of memory units and headsets.
// @retail 0x409862
void __stdcall input_device_changed(s_device_type *type, dword slot, byte connected)
{
	dword bit = 1 << slot;
	type->changed |= bit;
	if (connected)
		type->current |= bit;
	else
		type->current &= ~bit;
}

// Returns the slots that have a device now, one bit for each. If they are not 0, `previous` gets those that had one at the last
// input_get_device_changes, and `exchanged` those whose device was exchanged since then. This changes nothing: the next
// input_get_device_changes still reports these changes.
// @retail 0x409884
dword __stdcall input_get_devices(s_device_type *type, dword *previous, dword *exchanged)
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	dword current = type->current;
	if (previous != 0)
		*previous = type->previous;
	if (exchanged != 0)
		*exchanged = type->previous & type->changed & type->current;
	KfLowerIrql(irql);
	return current;
}

// Starts USB for the title. The parameters are its list of device types, see usb_start.
// @retail 0x4098c0
void __stdcall input_init_devices(dword count, s_preallocation *types)
{
	usb_start(count, types);
}

// Tells the title into which slots a device was put since the last call (`insertions`) and out of which one was taken
// (`removals`), one bit for each slot. Returns 1 if there are any, else 0. A slot whose device was exchanged is in both. A device
// that was put in and taken out again between two calls is not reported.
// @retail 0x4098c5
long __stdcall input_get_device_changes(s_device_type *type, dword *insertions, dword *removals)
{
	if (type->changed == 0)
	{
		*insertions = 0;
		*removals = 0;
		return 0;
	}
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	*insertions = type->current & ~type->previous;
	*removals = type->previous & ~type->current;
	// volatile: a new change may come in from the interrupt side (docs/STEERED.md)
	dword both = ((volatile s_device_type *)type)->changed & type->previous & type->current;
	*removals |= both;
	*insertions |= both;
	type->changed = 0;
	type->previous = type->current;
	KfLowerIrql(irql);
	return (*insertions | *removals) != 0;
}

// Opens the input device in a port of the console for the title, or, for a type that sits in the sockets of a gamepad, the one
// in socket 0 or 1 there. If `polling` is 0 the usual settings of the type are taken. After a failure it returns 0 and sets the
// thread's last error to the reason.
// @retail 0x409932
s_input *__stdcall input_open(s_device_type *device_type, dword port, dword socket_index, s_polling *polling)
{
	s_input *input = 0;
	s_input_type *type = input_find_type_by_device_type(device_type);
	if (type == 0)
	{
		SetLastError(ERROR_INVALID_PARAMETER);
		return 0;
	}
	if (polling == 0)
		polling = type->polling;
	dword slot = port;
	if (socket_index == 1)
		slot += k_slot_second_socket;
	dword error = input_open_at(type, slot, &input, polling);
	if (input == 0)
		SetLastError(error);
	return input;
}

// Closes an input device for the title.
// @retail 0x409988
void __stdcall input_close_device(s_input *input)
{
	input_close(input);
}

// Asks a device which bits of its reports it uses, first those of the output report, then those of the input report. Returns 0
// or a Win32 error: ERROR_ACCESS_DENIED if devices of this type cannot be asked, ERROR_DEVICE_NOT_CONNECTED if the device was
// taken out, or that of a request that has failed. The device has 50 ms for each answer.
// @retail 0x409994
dword __stdcall input_get_capabilities(s_input *input, s_capabilities *capabilities)
{
	s_request request;
	KEVENT event;
	dword result = 0;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	s_input_device *device = input->device;
	dword size;

	if (device != 0 && !(device->flags & k_input_device_removed))
	{
		memset(capabilities, 0, sizeof(*capabilities));
		capabilities->subtype = device->subtype;
		if (device->type->flags & k_input_type_no_capabilities)
			result = ERROR_ACCESS_DENIED;
		else
		{
			size = device->type->out->size;
			INIT_EVENT(&event, NotificationEvent, 0);
			// the output report
			SET_CONTROL(&request, capabilities->out, size + k_input_header_size, k_direction_in, 1, input_set_event_when_done, &event,
				k_setup_in | k_setup_vendor | k_setup_interface, k_input_get_capabilities, k_hid_output_report, device->interface_number,
				(word)(size + k_input_header_size));
			device->node->send_request(&request);
			KfLowerIrql(irql);
			input_wait_for_request(device->node, &request, &event);
			irql = KeRaiseIrqlToDpcLevel();
			if (input->device != 0 && !(device->flags & k_input_device_removed))
			{
				if (request.status >= 0)
				{
					size = device->type->in->size;
					// the input report
					SET_CONTROL(&request, &capabilities->in_header, size + k_input_header_size, k_direction_in, 1, input_set_event_when_done, &event,
						k_setup_in | k_setup_vendor | k_setup_interface, k_input_get_capabilities, k_hid_input_report, device->interface_number,
						(word)(size + k_input_header_size));
					INIT_EVENT(&event, NotificationEvent, 0);
					device->node->send_request(&request);
					KfLowerIrql(irql);
					input_wait_for_request(device->node, &request, &event);
					irql = KeRaiseIrqlToDpcLevel();
					if (input->device != 0 && !(device->flags & k_input_device_removed))
					{
						if (request.status < 0)
							result = usb_win32_error(request.status);
					}
					else
						result = ERROR_DEVICE_NOT_CONNECTED;
				}
				else
					result = usb_win32_error(request.status);
			}
			else
				result = ERROR_DEVICE_NOT_CONNECTED;
		}
	}
	else
		result = ERROR_DEVICE_NOT_CONNECTED;
	capabilities->in_header = 0;
	KfLowerIrql(irql);
	return result;
}
