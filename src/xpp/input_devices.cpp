// Input devices: start, the state of the ports, and the entries for the title.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

extern long input_started_408860;          // set once the input devices are initialised
extern s_driver input_driver_408824;
extern s_driver input_driver_b_40883c;
extern s_need input_need_408854;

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
void __stdcall start_input_devices_408a4c(c_needs *needs)
{
	void *types[20];
	dword type_count = 0;
	dword normal = 0;
	dword more = 0;
	dword other = 0;

	if (input_started_408860)
		return;
	input_started_408860 = 1;
	long all = needs->no_preallocation_408d84();
	for (s_input_type **type = input_types_begin_4086c4; type < input_types_end_4086cc; type++)
	{
		if (*type != NODE_ROOT)
		{
			types[type_count++] = (*type)->type;
			if (!all)
				(*type)->free_count = (byte)needs->preallocated_count_408d4d((*type)->type);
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
		input_device_count_483fe8 = 12;
	else if (more)
		input_device_count_483fe8 = 8;
	else
		input_device_count_483fe8 = 4;
	if (normal > 4)
		normal = 4;
	if (more > 4)
		more = 4;
	dword inputs = more + other;
	if (inputs > 8)
		inputs = 8;
	inputs += normal;
	dword size = inputs * sizeof(s_input) + input_device_count_483fe8 * sizeof(s_input_device) + type_count * 4;
	byte *memory = (byte *)allocate_at_start_40c1e9(size, '_DIX');
	input_driver_408824.type_count = type_count;
	input_driver_b_40883c.type_count = type_count;
	input_driver_408824.types_memory = memory;
	input_driver_b_40883c.types_memory = memory;
	memcpy(memory, types, type_count * 4);
	s_input *input = (s_input *)(memory + type_count * 4);
	free_inputs_483ff0 = 0;
	for (; inputs > 0; inputs--)
	{
		input->next = free_inputs_483ff0;
		free_inputs_483ff0 = input;
		input++;
	}
	input_devices_483fec = (s_input_device *)input;
	input_devices_used_483fea = 0;
	for (dword i = 0; i < input_device_count_483fe8; i++)
		input_devices_483fec[i].flags &= ~1;
	if (normal)
	{
		input_need_408854.type = 0;
		input_need_408854.count = (byte)normal;
		needs->add_need_408d90(&input_need_408854);
	}
	if (other)
	{
		input_need_408854.type = 2;
		input_need_408854.count = (byte)other;
		needs->add_need_408d90(&input_need_408854);
	}
	if (more)
	{
		input_need_408854.type = 1;
		input_need_408854.count = (byte)more;
		needs->add_need_408d90(&input_need_408854);
	}
	KeInitializeTimerEx(&attach_timer_484040, (TIMER_TYPE)0);
}

// The type of input device with this number, and its place among the types that are linked in.
s_input_type *__fastcall find_input_type_409800(byte id, byte *index)
{
	*index = 0;
	byte count = 0;
	for (s_input_type **type = input_types_begin_4086c4; type < input_types_end_4086cc; type++)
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
s_input_type *__fastcall find_input_type_of_409837(s_public_type *public_type)
{
	for (s_input_type **type = input_types_begin_4086c4; type < input_types_end_4086cc; type++)
		if (*type != NODE_ROOT && (*type)->type == public_type)
			return *type;
	return 0;
}

// Notes in the public type that a device was connected to or taken from a port.
void __stdcall device_changed_409862(s_public_type *type, dword port, byte connected)
{
	dword bit = 1 << port;
	type->changed |= bit;
	if (connected)
		type->current |= bit;
	else
		type->current &= ~bit;
}

// The ports that have a device now; if asked, also those of the last look, and those whose device was exchanged.
dword __stdcall get_devices_409884(s_public_type *type, dword *previous, dword *exchanged)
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
void __stdcall init_devices_4098c0(dword count, s_preallocation *types)
{
	start_usb_408c57(count, types);
}

// The ports whose device was put in or taken out since the last call; true if there are any.
long __stdcall get_device_changes_4098c5(s_public_type *type, dword *insertions, dword *removals)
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
s_input *__stdcall open_input_409932(s_public_type *public_type, dword port, dword slot, s_polling *polling)
{
	s_input *input = 0;
	s_input_type *type = find_input_type_of_409837(public_type);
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
	dword error = open_input_at_40abf2(type, where, &input, polling);
	if (input == 0)
		SetLastError(error);
	return input;
}

void __stdcall close_input_device_409988(s_input *input)
{
	close_input_40a85e(input);
}

// Asks the device which bits of its reports it uses, first of the output report, then of the input report.
dword __stdcall get_input_capabilities_409994(s_input *input, s_capabilities *capabilities)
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
			request.done = set_event_when_done_40a4e6;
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
			device->node->send_request_40b4df(&request);
			KfLowerIrql(irql);
			wait_for_request_40a4f7(device->node, &request, &event);
			irql = KeRaiseIrqlToDpcLevel();
			if (input->device != 0 && !(device->flags & 2))
			{
				if (request.status >= 0)
				{
					size = device->type->in->size;
					request.size = 0x30;
					request.function = USB_CONTROL;
					request.done = set_event_when_done_40a4e6;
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
					device->node->send_request_40b4df(&request);
					KfLowerIrql(irql);
					wait_for_request_40a4f7(device->node, &request, &event);
					irql = KeRaiseIrqlToDpcLevel();
					if (input->device != 0 && !(device->flags & 2))
					{
						if (request.status < 0)
							result = win32_error_40b149(request.status);
					}
					else
						result = ERROR_DEVICE_NOT_CONNECTED;
				}
				else
					result = win32_error_40b149(request.status);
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
