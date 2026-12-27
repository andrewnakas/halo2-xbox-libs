// Input devices: start, the state of the ports, and the entries for the title.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

extern long g_input_started;          // set once the input devices are initialised
extern s_driver g_input_driver;
extern s_driver g_input_driver_b;
extern s_need g_input_need;

#pragma pack(push, 1)
struct s_capabilities             // 0x19 bytes
{
	byte subtype;                 // 0x0
	word reserved;                // 0x1
	byte in[0x10];                // 0x3
	byte out[6];                  // 0x13
};
#pragma pack(pop)

// Driver start of the input devices: counts how many may be open at once and takes the memory for them.
// @retail 0x408a4c
void __stdcall input_start(c_needs *needs)
{
	void *types[20];
	dword type_count = 0;
	dword normal = 0;
	dword more = 0;
	dword other = 0;

	if (g_input_started)
		return;
	g_input_started = 1;
	long all = needs->no_preallocation();
	for (s_input_type **type = g_input_types_begin; type < g_input_types_end; type++)
	{
		if (*type != NODE_ROOT)
		{
			types[type_count++] = (*type)->type;
			if (!all)
				(*type)->free_count = (byte)needs->preallocated_count((*type)->type);
			if ((*type)->start != 0)
				(*type)->start();
			if ((*type)->flags & 4)
				more += (*type)->free_count;
			else if ((*type)->flags & 8)
				other += (*type)->free_count;
			else
				normal += (*type)->free_count;
		}
	}
	if (other)
		g_input_device_count = 12;
	else if (more)
		g_input_device_count = 8;
	else
		g_input_device_count = 4;
	if (normal > 4)
		normal = 4;
	if (more > 4)
		more = 4;
	dword inputs = more + other;
	if (inputs > 8)
		inputs = 8;
	inputs += normal;
	dword size = inputs * sizeof(s_input) + g_input_device_count * sizeof(s_input_device) + type_count * 4;
	byte *memory = (byte *)usb_allocate_at_start(size, '_DIX');
	g_input_driver.type_count = type_count;
	g_input_driver_b.type_count = type_count;
	g_input_driver.types_memory = memory;
	g_input_driver_b.types_memory = memory;
	memcpy(memory, types, type_count * 4);
	s_input *input = (s_input *)(memory + type_count * 4);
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
		g_input_devices[i].flags &= ~1;
	if (normal)
	{
		g_input_need.type = 0;
		g_input_need.count = (byte)normal;
		needs->add_need(&g_input_need);
	}
	if (other)
	{
		g_input_need.type = 2;
		g_input_need.count = (byte)other;
		needs->add_need(&g_input_need);
	}
	if (more)
	{
		g_input_need.type = 1;
		g_input_need.count = (byte)more;
		needs->add_need(&g_input_need);
	}
	KeInitializeTimerEx(&g_attach_timer, (TIMER_TYPE)0);
}

// The type of input device with this number, and its place among the types that are linked in.
// @retail 0x409800
s_input_type *__fastcall input_find_type(byte id, byte *index)
{
	*index = 0;
	byte count = 0;
	for (s_input_type **type = g_input_types_begin; type < g_input_types_end; type++)
	{
		if (*type != NODE_ROOT)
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

// The type of input device behind a public type.
// @retail 0x409837
s_input_type *__fastcall input_find_type_of(s_public_type *public_type)
{
	for (s_input_type **type = g_input_types_begin; type < g_input_types_end; type++)
		if (*type != NODE_ROOT && (*type)->type == public_type)
			return *type;
	return 0;
}

// Notes in the public type that a device was connected to or taken from a port.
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

// The ports that have a device now; if asked, also those of the last look, and those whose device was exchanged.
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

// The ports whose device was put in or taken out since the last call; true if there are any.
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

// Opens the input device at a port and slot.
// @retail 0x409932
s_input *__stdcall input_open(s_public_type *public_type, dword port, dword slot, s_polling *polling)
{
	s_input *input = 0;
	s_input_type *type = input_find_type_of(public_type);
	if (type == NODE_ROOT)
	{
		SetLastError(ERROR_INVALID_PARAMETER);
		return 0;
	}
	if (polling == 0)
		polling = type->polling;
	dword where = port;
	if (slot == 1)
		where += 16;
	dword error = input_open_at(type, where, &input, polling);
	if (input == 0)
		SetLastError(error);
	return input;
}

// @retail 0x409988
void __stdcall input_close_device(s_input *input)
{
	input_close(input);
}

// Asks the device which bits of its reports it uses, first of the output report, then of the input report.
// @retail 0x409994
dword __stdcall input_get_capabilities(s_input *input, s_capabilities *capabilities)
{
	s_request request;
	KEVENT event;
	dword result = 0;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	s_input_device *device = input->device;
	dword size;

	if (device != 0 && !(device->flags & 2))
	{
		memset(capabilities, 0, sizeof(*capabilities));
		capabilities->subtype = device->subtype;
		if (device->type->flags & 1)
			result = 5;
		else
		{
			size = device->type->out->size;
			INIT_EVENT(&event, 0, 0);
			request.size = 0x30;
			request.function = USB_CONTROL;
			request.done = input_set_event_when_done;
			request.context = &event;
			request.endpoint = 0;
			request.buffer = capabilities->out;
			request.length = size + 2;
			request.direction = 2;
			request.short_ok = 1;
			request.immediate = 0;
			request.setup.type = 0xc1;
			request.setup.request = 1;
			request.setup.value = 0x200;
			request.setup.index = device->interface_number;
			request.setup.length = (word)(size + 2);
			device->node->send_request(&request);
			KfLowerIrql(irql);
			input_wait_for_request(device->node, &request, &event);
			irql = KeRaiseIrqlToDpcLevel();
			if (input->device != 0 && !(device->flags & 2))
			{
				if (request.status >= 0)
				{
					size = device->type->in->size;
					request.size = 0x30;
					request.function = USB_CONTROL;
					request.done = input_set_event_when_done;
					request.context = &event;
					request.endpoint = 0;
					request.buffer = (byte *)capabilities + 1;
					request.length = size + 2;
					request.direction = 2;
					request.short_ok = 1;
					request.immediate = 0;
					request.setup.type = 0xc1;
					request.setup.request = 1;
					request.setup.value = 0x100;
					request.setup.index = device->interface_number;
					request.setup.length = (word)(size + 2);
					INIT_EVENT(&event, 0, 0);
					device->node->send_request(&request);
					KfLowerIrql(irql);
					input_wait_for_request(device->node, &request, &event);
					irql = KeRaiseIrqlToDpcLevel();
					if (input->device != 0 && !(device->flags & 2))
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
