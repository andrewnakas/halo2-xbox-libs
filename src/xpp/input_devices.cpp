// Input devices: start, the state of the ports, and the entries for the title. The title begins with input_init_devices, which leads to
// input_start; it asks input_get_device_changes from time to time what was put in or taken out, and opens a device with input_open. Then
// it reads with input_get_state, sends with input_set_state (both in input_polling.cpp) and ends with input_close_device.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"
#include "layout_checks.h"

extern long g_input_started;          // set once the input devices are initialised
extern s_driver g_input_driver;
extern s_driver g_input_driver_b;
extern s_need g_input_need;

#pragma pack(push, 1)
struct s_capabilities             // 0x19 bytes
{
	byte subtype;                 // 0x0
	word reserved;                // 0x1: the answer for the input report begins here with its header, which is cleared afterwards
	byte in[0x10];                // 0x3
	byte out[6];                  // 0x13: header and data of the output report
};
CHECK_SIZE(s_capabilities, 0x19);
#pragma pack(pop)

#define k_ports 4                         // of the console, each for a controller with two sockets
#define k_types_most 20
#define k_input_get_capabilities 1        // request to the maker's interface; the value says of which report, as with k_hid_get_report

// Driver start of the input devices: counts how many may be open at once, takes the memory for them and notes what they need of the USB
// stack. It is the driver of two classes and is called for both; the second call does nothing.
// @retail 0x408a4c
void __stdcall input_start(c_needs *needs)
{
	void *types[k_types_most];
	dword type_count = 0;
	dword at_port_count = 0;      // see k_need_at_port and the others
	dword one_socket_count = 0;
	dword two_sockets_count = 0;

	if (g_input_started)
		return;
	g_input_started = 1;
	// How many of each type the title wants, sorted by where they sit.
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
	// Records for all devices that may be put in, whether the title wants them or not: one at each port, and one or two in its sockets.
	if (two_sockets_count)
		g_input_device_count = k_ports * 3;
	else if (one_socket_count)
		g_input_device_count = k_ports * 2;
	else
		g_input_device_count = k_ports;
	// Records for open devices: as many as the title wants, but not more than have a place.
	if (at_port_count > k_ports)
		at_port_count = k_ports;
	if (one_socket_count > k_ports)
		one_socket_count = k_ports;
	dword inputs = one_socket_count + two_sockets_count;
	if (inputs > k_ports * 2)
		inputs = k_ports * 2;
	inputs += at_port_count;
	// One block of memory: the table of the public types, the open devices, the devices.
	dword size = inputs * sizeof(s_input) + g_input_device_count * sizeof(s_input_device) + type_count * sizeof(types[0]);
	byte *memory = (byte *)usb_allocate_at_start(size, '_DIX');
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
	// what they need of the USB stack
	if (at_port_count)
	{
		g_input_need.type = k_need_at_port;
		g_input_need.count = (byte)at_port_count;
		needs->add_need(&g_input_need);
	}
	if (two_sockets_count)
	{
		g_input_need.type = k_need_two_sockets;
		g_input_need.count = (byte)two_sockets_count;
		needs->add_need(&g_input_need);
	}
	if (one_socket_count)
	{
		g_input_need.type = k_need_one_socket;
		g_input_need.count = (byte)one_socket_count;
		needs->add_need(&g_input_need);
	}
	KeInitializeTimerEx(&g_attach_timer, NotificationTimer);
}

// The type of input device with this number, and in `index` its place among the types that are linked in; 0 if there is none.
// @retail 0x409800
s_input_type *__fastcall input_find_type(byte id, byte *index)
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

// The type of input device behind a public type; 0 if there is none.
// @retail 0x409837
s_input_type *__fastcall input_find_type_of(s_public_type *public_type)
{
	for (s_input_type **type = g_input_types_begin; type < g_input_types_end; type++)
		if (*type != 0 && (*type)->type == public_type)
			return *type;
	return 0;
}

// Notes in the public type that a device was connected to or taken from a slot.
// @retail 0x409862
void __stdcall input_device_changed(s_public_type *type, dword port, byte connected)
{
	dword bit = 1 << port;
	type->changed |= bit;
	if (connected)
		type->current |= bit;
	else
		type->current &= ~bit;
}

// The slots that have a device now; if asked, also those that had one at the last look, and those whose device was exchanged since then.
// The last look is that of input_get_device_changes: this function only reads.
// @retail 0x409884
dword __stdcall input_get_devices(s_public_type *type, dword *previous, dword *exchanged)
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

// Public entry: starts the USB stack with the title's list of device types.
// @retail 0x4098c0
void __stdcall input_init_devices(dword count, s_preallocation *types)
{
	usb_start(count, types);
}

// The slots whose device was put in or taken out since the last call; true if there are any. A slot whose device was exchanged counts as
// both. A device that was put in and taken out again between two calls does not show.
// @retail 0x4098c5
long __stdcall input_get_device_changes(s_public_type *type, dword *insertions, dword *removals)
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
	dword both = ((volatile s_public_type *)type)->changed & type->previous & type->current;
	*removals |= both;
	*insertions |= both;
	type->changed = 0;
	type->previous = type->current;
	KfLowerIrql(irql);
	return (*insertions | *removals) != 0;
}

// Opens the input device at a port and slot: 1 is the second socket of a controller. Without `polling` the settings of the type count.
// Returns 0 after a failure; SetLastError has the reason.
// @retail 0x409932
s_input *__stdcall input_open(s_public_type *public_type, dword port, dword slot, s_polling *polling)
{
	s_input *input = 0;
	s_input_type *type = input_find_type_of(public_type);
	if (type == 0)
	{
		SetLastError(ERROR_INVALID_PARAMETER);
		return 0;
	}
	if (polling == 0)
		polling = type->polling;
	dword where = port;
	if (slot == 1)
		where += k_slot_second_socket;
	dword error = input_open_at(type, where, &input, polling);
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

// Asks the device which bits of its reports it uses, first of the output report, then of the input report. Returns a Win32 error, 0 if all
// is well; ERROR_ACCESS_DENIED if devices of this type cannot be asked. The device has 50 ms for each answer.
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
					SET_CONTROL(&request, &capabilities->reserved, size + k_input_header_size, k_direction_in, 1, input_set_event_when_done, &event,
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
	capabilities->reserved = 0;
	KfLowerIrql(irql);
	return result;
}
