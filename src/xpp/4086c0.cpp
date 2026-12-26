// Start of the memory units, input devices and communicators; reading the public state of a type of input device.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

extern s_need data_4087d0;
extern DRIVER_OBJECT data_4087e0;
extern byte data_4087a8[];        // the public type of the memory units

void __stdcall function_408940(c_needs *needs)
{
	STRING name;
	DEVICE_OBJECT *device;
	dword count;

	memset(&data_480fd8, 0, sizeof(data_480fd8));
	InitializeListHead(&data_480fd8.waiting);
	data_480fd8.slots = (s_unit_slot *)function_40c1e9(8 * sizeof(s_unit_slot), '__UM');
	memset(data_480fd8.slots, 0, 8 * sizeof(s_unit_slot));
	if (needs->function_408d84() || (count = needs->function_408d4d(data_4087a8) + 1) > 8)
		count = 8;
	RtlInitAnsiString(&name, "\\Device\\MU_0");
	for (dword i = 0; i < count; i++)
	{
		name.Buffer[11] = (char)(i > 9 ? i + 'A' : i + '0');
		if (IoCreateDevice(&data_4087e0, sizeof(s_unit), &name, 0x3a, 0, &device) < 0)
			break;
		s_unit *unit = (s_unit *)device->DeviceExtension;
		memset(unit, 0, sizeof(*unit));
		unit->device = device;
		unit->index = i;
		unit->flags = 4;
		device->StackSize = 1;
		device->Flags |= 4;
		device->Flags &= ~0x10;
		function_409c2d(unit);
	}
	data_4087d0.count = (byte)count;
	if (count > 1)
		data_4087d0.field_7 <<= 1;
	needs->function_408d90(&data_4087d0);
}

extern long data_408860;          // set once the input devices are initialised
extern word data_483fe8;          // number of input devices
extern word data_483fea;          // how many are used
extern s_input_device *data_483fec;
extern s_input *data_483ff0;      // free ones
extern s_driver data_408824;
extern s_driver data_40883c;
extern s_need data_408854;
extern KTIMER data_484040;

void __stdcall function_408a4c(c_needs *needs)
{
	void *types[20];
	dword type_count = 0;
	dword normal = 0;
	dword more = 0;
	dword other = 0;

	if (data_408860)
		return;
	data_408860 = 1;
	long all = needs->function_408d84();
	for (s_input_type **type = data_4086c4; type < data_4086cc; type++)
	{
		if (*type != 0)
		{
			types[type_count++] = (*type)->type;
			if (!all)
				(*type)->free_count = (byte)needs->function_408d4d((*type)->type);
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
		data_483fe8 = 12;
	else if (more)
		data_483fe8 = 8;
	else
		data_483fe8 = 4;
	if (normal > 4)
		normal = 4;
	if (more > 4)
		more = 4;
	dword inputs = more + other;
	if (inputs > 8)
		inputs = 8;
	inputs += normal;
	dword size = inputs * sizeof(s_input) + data_483fe8 * sizeof(s_input_device) + type_count * 4;
	byte *memory = (byte *)function_40c1e9(size, '_DIX');
	data_408824.field_10 = type_count;
	data_40883c.field_10 = type_count;
	data_408824.field_14 = memory;
	data_40883c.field_14 = memory;
	memcpy(memory, types, type_count * 4);
	s_input *input = (s_input *)(memory + type_count * 4);
	data_483ff0 = 0;
	for (; inputs > 0; inputs--)
	{
		input->next = data_483ff0;
		data_483ff0 = input;
		input++;
	}
	data_483fec = (s_input_device *)input;
	data_483fea = 0;
	for (dword i = 0; i < data_483fe8; i++)
		data_483fec[i].flags &= ~1;
	if (normal)
	{
		data_408854.type = 0;
		data_408854.count = (byte)normal;
		needs->function_408d90(&data_408854);
	}
	if (other)
	{
		data_408854.type = 2;
		data_408854.count = (byte)other;
		needs->function_408d90(&data_408854);
	}
	if (more)
	{
		data_408854.type = 1;
		data_408854.count = (byte)more;
		needs->function_408d90(&data_408854);
	}
	KeInitializeTimerEx(&data_484040, (TIMER_TYPE)0);
}

// ---- communicators

struct s_communicator             // 0x380 bytes
{
	s_communicator *next;
	byte unknown_04[0x37c];
};

extern word data_408884;
extern word data_408888;
extern s_communicator *data_40888c;   // free ones
extern dword data_4842ac;
extern byte data_4088b0[], data_4088bc[], data_4088c8[];   // public types
extern s_need data_408910;
extern long data_40891c;

void __stdcall function_4096f6(dword inputs, dword outputs)
{
	s_communicator *communicator;
	dword count = inputs + outputs;
	if (count)
		communicator = (s_communicator *)ExAllocatePoolWithTag(count * sizeof(s_communicator), 'kwah');
	data_40888c = 0;
	for (dword i = 0; i < count; i++)
	{
		communicator[i].next = data_40888c;
		data_40888c = &communicator[i];
	}
	data_408888 = (word)inputs;
	memset(&data_4842ac, 0, sizeof(data_4842ac));
	data_408884 = (word)outputs;
}

void __stdcall function_40975d(c_needs *needs)
{
	if (data_40891c)
		return;
	data_40891c = 1;
	dword inputs, outputs;
	if (needs->function_408d84())
		inputs = outputs = 4;
	else
	{
		dword both = needs->function_408d4d(data_4088c8);
		inputs = needs->function_408d4d(data_4088b0);
		outputs = needs->function_408d4d(data_4088bc);
		inputs += both;
		if (inputs > 4)
			inputs = 4;
		if (outputs > 4)
			outputs = 4;
	}
	data_408910.count = (byte)inputs;
	needs->function_408d90(&data_408910);
	data_408910.count = (byte)outputs;
	needs->function_408d90(&data_408910);
	function_4096f6(inputs, outputs);
}

// ---- input devices

s_input_type *__fastcall function_409800(byte id, byte *index)
{
	*index = 0;
	byte count = 0;
	for (s_input_type **type = data_4086c4; type < data_4086cc; type++)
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

s_input_type *__fastcall function_409837(s_public_type *public_type)
{
	for (s_input_type **type = data_4086c4; type < data_4086cc; type++)
		if (*type != 0 && (*type)->type == public_type)
			return *type;
	return 0;
}

void __stdcall function_409862(s_public_type *type, dword port, byte connected)
{
	dword bit = 1 << port;
	type->changed |= bit;
	if (connected)
		type->current |= bit;
	else
		type->current &= ~bit;
}

dword __stdcall function_409884(s_public_type *type, dword *previous, dword *unchanged)
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	dword current = type->current;
	if (previous != 0)
		*previous = type->previous;
	if (unchanged != 0)
		*unchanged = type->previous & type->changed & type->current;
	KfLowerIrql(irql);
	return current;
}

void __stdcall function_4098c0(dword count, s_preallocation *types)
{
	function_408c57(count, types);
}

long __stdcall function_4098c5(s_public_type *type, dword *insertions, dword *removals)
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
	dword both = type->changed & type->previous & type->current;
	*removals |= both;
	*insertions |= both;
	type->changed = 0;
	type->previous = type->current;
	KfLowerIrql(irql);
	return (*insertions | *removals) != 0;
}

s_input *__stdcall function_409932(s_public_type *public_type, dword port, dword slot, s_polling *polling)
{
	s_input *input = 0;
	s_input_type *type = function_409837(public_type);
	if (type == 0)
	{
		SetLastError(87);
		return 0;
	}
	if (polling == 0)
		polling = type->polling;
	dword where = port;
	if (slot == 1)
		where += 16;
	dword error = function_40abf2(type, where, &input, polling);
	if (input == 0)
		SetLastError(error);
	return input;
}

void __stdcall function_409988(s_input *input)
{
	function_40a85e(input);
}

#pragma pack(push, 1)
struct s_capabilities             // 0x19 bytes
{
	byte subtype;                 // 0x0
	word reserved;                // 0x1
	byte in[0x10];                // 0x3
	byte out[6];                  // 0x13
};
#pragma pack(pop)

dword __stdcall function_409994(s_input *input, s_capabilities *capabilities)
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
			init_event(&event, 0, 0);
			request.size = 0x30;
			request.function = 0x40;
			request.done = function_40a4e6;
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
			device->node->function_40b4df(&request);
			KfLowerIrql(irql);
			function_40a4f7(device->node, &request, &event);
			irql = KeRaiseIrqlToDpcLevel();
			if (input->device != 0 && !(device->flags & 2))
			{
				if (request.status >= 0)
				{
					size = device->type->in->size;
					request.size = 0x30;
					request.function = 0x40;
					request.done = function_40a4e6;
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
					init_event(&event, 0, 0);
					device->node->function_40b4df(&request);
					KfLowerIrql(irql);
					function_40a4f7(device->node, &request, &event);
					irql = KeRaiseIrqlToDpcLevel();
					if (input->device != 0 && !(device->flags & 2))
					{
						if (request.status < 0)
							result = function_40b149(request.status);
					}
					else
						result = 0x48f;
				}
				else
					result = function_40b149(request.status);
			}
			else
				result = 0x48f;
		}
	}
	else
		result = 0x48f;
	capabilities->reserved = 0;
	KfLowerIrql(irql);
	return result;
}
