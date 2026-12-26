// Input devices (state, feedback, attaching, polling, opening and closing) and memory units (attaching, mounting).
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

// ---- input devices: state

dword __stdcall function_409b6c(s_input *input, s_state *state)
{
	dword result;
	dword error = 0;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (input->type->flags & 0x10)
		result = 87;
	else
	{
		if (input->device == 0 || input->device->flags & 2)
			error = 0x48f;
		state->packet = input->packet;
		input->flags &= ~0x10;
		memcpy(state->data, input->data, input->type->in->size);
		result = error;
	}
	KfLowerIrql(irql);
	return result;
}

dword __stdcall function_409bdf(s_input *input, s_feedback *feedback)
{
	if (input->type->flags & 0x20)
		return 87;
	feedback->report[0] = 0;
	feedback->report[1] = input->type->out->size + 2;
	return function_40a8f2(input, feedback);
}

// ---- memory units

s_unit *__stdcall function_409c12()
{
	s_unit *unit = data_480fd8.free;
	if (unit != 0)
	{
		data_480fd8.free = unit->next;
		unit->flags = 0;
		unit->next = 0;
	}
	return unit;
}

void __stdcall function_409c2d(s_unit *unit)
{
	memset(&unit->irp, 0, sizeof(s_unit) - 0x10);
	unit->flags = 4;
	unit->next = data_480fd8.free;
	data_480fd8.free = unit;
}

void __stdcall function_409c55(c_node *node)
{
	dword port = node->function_40b29f();
	dword which = 0;
	if (port >= 16)
	{
		port -= 16;
		which = 1;
	}
	s_unit_slot *slot = &data_480fd8.slots[port * 2 + which];
	s_endpoint_descriptor *descriptor = (s_endpoint_descriptor *)node->function_40b229(2, 1, 0);
	if (descriptor == 0)
	{
		node->function_40c8b2(0x80000400);
		return;
	}
	slot->in_number = descriptor->address;
	if (descriptor->packet_size != 0x40)
	{
		node->function_40c8b2(0x80000400);
		return;
	}
	descriptor = (s_endpoint_descriptor *)node->function_40b229(2, 0, 0);
	if (descriptor == 0)
	{
		node->function_40c8b2(0x80000400);
		return;
	}
	slot->out_number = descriptor->address;
	if (descriptor->packet_size != 0x40)
	{
		node->function_40c8b2(0x80000400);
		return;
	}
	node->function_40b12e(slot);
	slot->node = node;
	slot->interface_number = node->function_40b13b();
	node->function_40b13f(0);
	node->function_40c8b2(0);
}

DEVICE_OBJECT *__stdcall function_409ceb(dword port, dword which)
{
	return data_480fd8.slots[port * 2 + which].unit->device;
}

void __stdcall function_409d08(s_request *, void *context)
{
	s_unit *unit = (s_unit *)context;
	s_unit_slot *slot = unit->slot;
	if (unit->flags & 0x40000)
	{
		void *endpoint = unit->in_endpoint;
		unit->in_endpoint = 0;
		unit->close_request.function = 0x43;
		unit->close_request.endpoint = endpoint;
		unit->flags &= ~0x40000;
	}
	else if (unit->flags & 0x20000)
	{
		void *endpoint = unit->out_endpoint;
		unit->out_endpoint = 0;
		unit->close_request.function = 0x43;
		unit->close_request.endpoint = endpoint;
		unit->flags &= ~0x20000;
	}
	else if (unit->flags & 0x10000)
	{
		unit->close_request.function = 0xc3;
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
			slot->node->function_40c4e6();
			slot->node = 0;
			unit->flags = unit->flags & ~2 | 4;
		}
		return;
	}
	unit->close_request.size = 0x1c;
	unit->close_request.done = function_409d08;
	unit->close_request.context = unit;
	slot->node->function_40b4df((s_request *)&unit->close_request);
}

void __fastcall function_409dda(s_unit *unit)
{
	if (!(unit->flags & 0x80000))
	{
		unit->flags |= 0x80000;
		function_409d08(0, unit);
	}
}

void __stdcall function_409df4(c_node *node)
{
	s_unit_slot *slot = (s_unit_slot *)node->function_40b12a();
	s_unit *unit = slot->unit;
	if (unit != 0 && !(unit->flags & 4))
	{
		unit->flags |= 2;
		function_409dda(unit);
	}
	else
	{
		slot->node->function_40c4e6();
		slot->node = 0;
	}
}

void __stdcall function_409e29(dword port, dword which)
{
	s_unit_slot *slot = &data_480fd8.slots[port * 2 + which];
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	s_unit *unit = slot->unit;
	if (unit->slot != 0)
	{
		unit->flags |= 1;
		function_409dda(unit);
		KfLowerIrql(irql);
		KeWaitForSingleObject(&unit->closed, (KWAIT_REASON)0, 0, 0, 0);
	}
	else
	{
		slot->unit = 0;
		KfLowerIrql(irql);
	}
	function_409c2d(unit);
}

extern "C" void __stdcall function_40cfec(KDPC *, void *, void *, void *);

long __stdcall function_409e96(dword port, dword which, STRING *name)
{
	long result = 0;
	s_unit_slot *slot = &data_480fd8.slots[port * 2 + which];
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	s_unit *unit = function_409c12();
	if (unit == 0)
	{
		result = 0xc0000017;
		KfLowerIrql(irql);
		return result;
	}
	if (slot->node == 0)
	{
		function_409c2d(unit);
		result = 0xc000009d;
		KfLowerIrql(irql);
		return result;
	}
	slot->unit = unit;
	unit->slot = slot;
	KeInitializeDpc(&unit->dpc, function_40cfec, unit);
	KeInitializeTimerEx(&unit->timer, (TIMER_TYPE)0);
	INIT_EVENT(&unit->closed, 0, 0);
	SET_OPEN_CONTROL(&unit->request);
	long status = slot->node->function_40b4df(&unit->request);
	if (status >= 0)
	{
		unit->flags |= 0x10000;
		SET_OPEN(&unit->request, slot->in_number, 2, 0, 0x40);
		status = slot->node->function_40b4df(&unit->request);
		if (status >= 0)
		{
			unit->flags |= 0x20000;
			unit->out_endpoint = unit->request.endpoint;
			SET_OPEN(&unit->request, slot->out_number, 2, 0, 0x40);
			status = slot->node->function_40b4df(&unit->request);
			if (status >= 0)
			{
				unit->flags |= 0x40000;
				unit->in_endpoint = unit->request.endpoint;
			}
		}
	}
	if (status < 0)
		result = function_40b1b7(status);
	KfLowerIrql(irql);
	if ((result & 0xc0000000) == 0xc0000000)
		function_409e29(port, which);
	else
	{
		name->Length = 12;
		sprintf(name->Buffer, "\\Device\\MU_%x", unit->index);
	}
	return result;
}

extern DRIVER_OBJECT data_4087e0;

void __stdcall function_40a04a()
{
	PDRIVER_DISPATCH invalid = IoInvalidDeviceRequest;
	data_4087e0.MajorFunction[0] = invalid;
	data_4087e0.MajorFunction[1] = invalid;
	data_4087e0.MajorFunction[4] = invalid;
	data_4087e0.MajorFunction[5] = invalid;
	data_4087e0.MajorFunction[6] = invalid;
	data_4087e0.MajorFunction[7] = invalid;
	data_4087e0.MajorFunction[8] = invalid;
	data_4087e0.MajorFunction[9] = invalid;
	data_4087e0.MajorFunction[12] = invalid;
	data_4087e0.MajorFunction[13] = invalid;
}

// ---- input devices: attaching and polling

#pragma pack(push, 1)
struct s_input_descriptor         // 0x10 bytes
{
	byte length;                  // 0x0
	byte type;                    // 0x1
	word version;                 // 0x2
	byte id;                      // 0x4
	byte subtype;                 // 0x5
	byte in_size;                 // 0x6
	byte out_size;                // 0x7
	word alternate[4];
};
#pragma pack(pop)

extern s_input_descriptor data_483ff4;
extern s_request data_484008;     // only one device is attached at a time
extern byte data_484038;
extern KDPC data_484068;

void __fastcall function_40a082()
{
	start_timer(&data_484040, -50000000, &data_484068);
}

void __stdcall function_40a09d(KDPC *, void *context, void *, void *)
{
	((c_node *)context)->function_40b117(&data_484008);
}

void __fastcall function_40a0ae(s_input_device *device)
{
	device->node->function_40b12e(0);
	device->node->function_40c4e6();
	device->node = 0;
	device->flags &= ~1;
	data_483fea--;
}

s_input_device *__fastcall function_40a0d1(s_input_type *type, dword port)
{
	s_input_device *result = 0;
	for (byte i = 0; i < data_483fe8; i++)
	{
		if (data_483fec[i].flags & 1 && data_483fec[i].node->function_40b29f() == port && data_483fec[i].type == type
			&& data_483fec[i].flags & 8 && !(data_483fec[i].flags & 2))
			result = &data_483fec[i];
	}
	return result;
}

long __fastcall function_40a13b(s_input *input, s_polling *polling)
{
	s_input_device *device = input->device;
	SET_OPEN_CONTROL(&input->request);
	long status = device->node->function_40b4df(&input->request);
	if (status >= 0)
	{
		input->flags |= 2;
		SET_OPEN(&input->request, device->in_number, 3, polling->in_interval, 0x20);
		status = device->node->function_40b4df(&input->request);
		if (status >= 0)
		{
			input->in_endpoint = input->request.endpoint;
			if (polling->flags & 2 && device->out_number != 0)
			{
				SET_OPEN(&input->request, device->out_number, 3, polling->out_interval, 0x20);
				status = device->node->function_40b4df(&input->request);
				if (status >= 0)
					input->out_endpoint = input->request.endpoint;
			}
		}
	}
	return status;
}

void __stdcall function_40a1e6(s_request *request, void *context)
{
	s_input *input = (s_input *)context;
	s_input_device *device = input->device;
	c_node *node = device->node;
	if (input->flags & 2)
	{
		SET_CLOSE_CONTROL(request, function_40a1e6, input);
		input->flags &= ~2;
	}
	else if (input->in_endpoint != 0)
	{
		SET_CLOSE(request, input->in_endpoint, function_40a1e6, input);
		input->in_endpoint = 0;
	}
	else if (input->out_endpoint != 0)
	{
		SET_CLOSE(request, input->out_endpoint, function_40a1e6, input);
		input->out_endpoint = 0;
	}
	else
	{
		device->input = 0;
		input->device = 0;
		if (device->flags & 2)
			function_40a0ae(device);
		if (input->flags & 1)
			KeSetEvent(input->closed, 0, 0);
		return;
	}
	node->function_40b4df(request);
}

void __stdcall function_40a353(s_request *request, void *context);

void __stdcall function_40a297(s_request *request, void *context)
{
	s_input *input = (s_input *)context;
	s_input_device *device = input->device;
	if (input->flags & 1 || device->flags & 2)
		return;
	if (request->status >= 0)
	{
		device->errors = 0;
		device->type->new_data(input);
		input->flags |= 0x10;
		input->packet++;
		input->field_4 = 0;
		request->length = device->in_size;
		if (input->flags & 8)
			device->node->function_40b4df(request);
	}
	else
	{
		SET_CONTROL(request, 0, 0, 0, 0, function_40a353, input, 2, 1, 0, device->in_number, 0);
		device->errors++;
		if (device->errors == 4)
			device->node->function_40c6d4();
		else
			device->node->function_40b4df(request);
	}
}

void __stdcall function_40a353(s_request *request, void *context)
{
	s_input *input = (s_input *)context;
	s_input_device *device = input->device;
	if (device->flags & 2 || input->flags & 1)
		return;
	if (request->status >= 0)
	{
		SET_STATE(request, input->in_endpoint, 4);
		device->node->function_40b4df(request);
		SET_INTERRUPT(&input->request, input->in_endpoint, input->report, device->in_size, 2, 1, function_40a297, input);
		device->node->function_40b4df(request);
	}
	else
		device->node->function_40c6d4();
}

void __fastcall function_40a3dd(s_input *input)
{
	byte *data = input->data;
	long active = 0;
	if (input->request.length >= 2)
	{
		memcpy(data, input->report_data, input->request.length - 2);
		for (dword i = 0; i < 8; i++)
		{
			if (data[i + 2] < 0x20)
				data[i + 2] = 0;
			else
				active = 1;
		}
		if (active || data[0] & 0x3f)
			XAutoPowerDownResetTimer();
	}
}

void __fastcall function_40a42f(s_input *input)
{
	memcpy(input->data, input->report_data, input->request.length - 2);
	XAutoPowerDownResetTimer();
}

void __fastcall function_40a453(s_request *request, s_feedback *feedback)
{
	KEVENT *event = feedback->event_object;
	feedback->status = function_40b149(request->status);
	if (event != 0)
	{
		KeSetEvent(event, 0, 0);
		ObfDereferenceObject(event);
	}
}

void __stdcall function_40a480(s_request *request, void *context)
{
	s_feedback *feedback = (s_feedback *)context;
	s_input *input = feedback->input;
	s_input_device *device = input->device;
	if (!(input->flags & 1) && !(device->flags & 2))
	{
		if (request->status >= 0)
		{
			SET_STATE(request, input->out_endpoint, 4);
			device->node->function_40b4df(request);
		}
		request->status = 0xc0000004;
	}
	else
		request->status = 0x80000700;
	function_40a453(request, feedback);
}

void __stdcall function_40a4e6(s_request *, void *event)
{
	KeSetEvent((KEVENT *)event, 0, 0);
}

void __fastcall function_40a4f7(c_node *node, s_request *request, KEVENT *event)
{
	LARGE_INTEGER timeout;
	timeout.QuadPart = -500000;
	if (KeWaitForSingleObject(event, (KWAIT_REASON)0, 0, 0, &timeout) == 0x102)
	{
		node->function_40b117(request);
		KeWaitForSingleObject(event, (KWAIT_REASON)0, 0, 0, 0);
	}
}

void __stdcall function_40a544(s_request *, void *context)
{
	s_input_device *device = (s_input_device *)context;
	KeCancelTimer(&data_484040);
	s_input_type *type = function_409800(2, &device->type_index);
	if (type != 0 && function_40a0d1(type, device->node->function_40b29f()) == 0)
	{
		device->subtype = 0;
		device->type = type;
		device->in_size = 8;
		device->out_size = 1;
		device->node->function_40b13f(device->type_index);
		device->node->function_40c8b2(0);
		device->flags |= 8;
	}
	else
	{
		c_node *node = device->node;
		device->node = 0;
		device->flags &= ~1;
		data_483fea--;
		node->function_40b12e(0);
		node->function_40c8b2(0x80000400);
	}
}

void __stdcall function_40a5ce(s_request *, void *context)
{
	s_input_device *device = (s_input_device *)context;
	KeCancelTimer(&data_484040);
	s_input_type *type = function_409800(4, &device->type_index);
	if (type != 0 && function_40a0d1(type, device->node->function_40b29f()) == 0)
	{
		device->type = type;
		device->subtype = 0;
		byte size = type->in->size;
		if (device->in_packet < size)
			device->in_size = device->in_packet;
		else
			device->in_size = size;
		device->out_size = 0;
		device->node->function_40b13f(device->type_index);
		device->node->function_40c8b2(0);
		device->flags |= 8;
	}
	else
	{
		c_node *node = device->node;
		device->flags &= ~1;
		device->node = 0;
		data_483fea--;
		node->function_40b12e(0);
		node->function_40c8b2(0x80000400);
	}
}

void __fastcall function_40a66b(s_input *input)
{
	if (!(input->flags & 4))
	{
		input->flags |= 4;
		function_40a1e6((s_request *)&input->close_request, input);
	}
}

void __stdcall function_40a689(s_request *request, void *context)
{
	s_feedback *feedback = (s_feedback *)context;
	s_input *input = feedback->input;
	s_input_device *device = input->device;
	if (input->flags & 1 || device->flags & 2)
		request->status = 0x80000700;
	if (request->status == 0xc0000004 && request->function == 0x41)
	{
		SET_CONTROL(request, 0, 0, 0, 0, function_40a480, feedback, 2, 1, 0, device->out_number, 0);
		device->node->function_40b4df(request);
	}
	else
		function_40a453(request, feedback);
}

void __stdcall function_40a70d(s_request *, void *context)
{
	s_input_device *device = (s_input_device *)context;
	KeCancelTimer(&data_484040);
	SET_CONTROL(&data_484008, 0, 0, 0, 1, function_40a544, device, 0x21, 10, 0, device->interface_number, 0);
	function_40a082();
	device->node->function_40b4df(&data_484008);
}

void __stdcall function_40a798(s_request *, void *context)
{
	s_input_device *device = (s_input_device *)context;
	KeCancelTimer(&data_484040);
	SET_CONTROL(&data_484008, 0, 0, 0, 1, function_40a5ce, device, 0x21, 10, 0, device->interface_number, 0);
	function_40a082();
	device->node->function_40b4df(&data_484008);
}

void __stdcall function_40a823(c_node *node)
{
	s_input_device *device = (s_input_device *)node->function_40b12a();
	device->flags |= 2;
	if (device->input != 0)
	{
		if (device->input->type->removed != 0)
			device->input->type->removed(device->input);
		function_40a66b(device->input);
	}
	else
		function_40a0ae(device);
}

void __fastcall function_40a85e(s_input *input)
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (input->type->close != 0)
		input->type->close(input);
	if (input->device != 0)
	{
		KEVENT event;
		input->flags |= 1;
		INIT_EVENT(&event, 0, 0);
		input->closed = &event;
		function_40a66b(input);
		KfLowerIrql(irql);
		KeWaitForSingleObject(&event, (KWAIT_REASON)0, 0, 0, 0);
	}
	else
		KfLowerIrql(irql);
	input->type->free_count++;
	input->next = data_483ff0;
	data_483ff0 = input;
}

dword __fastcall function_40a8f2(s_input *input, s_feedback *feedback)
{
	s_input_device *device = input->device;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (device != 0 && !(device->flags & 2))
	{
		if (device->out_size == 0)
			feedback->status = 50;
		else
		{
			if (feedback->event != 0)
			{
				if (ObReferenceObjectByHandle(feedback->event, &ExEventObjectType, (void **)&feedback->event_object) < 0)
				{
					feedback->event = 0;
					feedback->event_object = 0;
				}
			}
			else
				feedback->event_object = 0;
			byte *report = feedback->report;
			byte id = *report;
			if (id == 0 && device->out_size < feedback->report[1])
				feedback->report[1] = device->out_size;
			if (device->type->flags & 2)
				report = feedback->data;
			if (input->out_endpoint != 0)
				SET_INTERRUPT(&feedback->request, input->out_endpoint, report, feedback->report[1], 1, 0, function_40a689, feedback);
			else
				SET_CONTROL(&feedback->request, report, feedback->report[1], 1, 0, function_40a689, feedback,
					0x21, 9, 0x200 | id, device->interface_number, feedback->report[1]);
			feedback->input = input;
			feedback->status = function_40b149(device->node->function_40b4df(&feedback->request));
		}
	}
	else
		feedback->status = 0x48f;
	KfLowerIrql(irql);
	return feedback->status;
}

void __stdcall function_40aa20(s_request *request, void *context)
{
	s_input_device *device = (s_input_device *)context;
	s_interface_descriptor *descriptor = (s_interface_descriptor *)device->node->function_40b223();
	if (descriptor->class_code == 3 && descriptor->protocol == 1)
	{
		SET_CONTROL(&data_484008, 0, 0, 0, 1, function_40a70d, device, 0x21, 11, 0, device->interface_number, 0);
		function_40a082();
		device->node->function_40b4df(&data_484008);
	}
	else if (descriptor->class_code == 3 && descriptor->protocol == 2)
	{
		function_40a082();
		function_40a798(request, device);
	}
	else
	{
		device->flags &= ~1;
		c_node *node = device->node;
		device->node = 0;
		data_483fea--;
		node->function_40b12e(0);
		node->function_40c8b2(0x80000400);
	}
}

void __stdcall function_40aafe(s_request *request, void *context)
{
	KeCancelTimer(&data_484040);
	if (request->status >= 0 && request->length >= 8 && data_483ff4.length >= 8 && data_483ff4.type == 0x42 && data_483ff4.version != 0)
	{
		s_input_device *device = (s_input_device *)context;
		device->type = function_409800(data_483ff4.id, &device->type_index);
		device->subtype = data_483ff4.subtype;
		device->in_size = data_483ff4.in_size;
		device->out_size = data_483ff4.out_size;
		if (device->type != 0 && data_483ff4.in_size >= 2 && data_483ff4.in_size <= 0x20 && device->in_size <= device->in_packet
			&& (device->out_number == 0 || device->out_size <= device->out_packet))
		{
			device->node->function_40b13f(device->type_index);
			device->node->function_40c8b2(0);
			device->flags |= 8;
		}
		else
		{
			c_node *node = device->node;
			device->flags &= ~1;
			device->node = 0;
			data_483fea--;
			node->function_40b12e(0);
			node->function_40c8b2(0x80000400);
		}
	}
	else
		function_40aa20(request, context);
}

dword __fastcall function_40abf2(s_input_type *type, dword port, s_input **out, s_polling *polling)
{
	dword result = 0;
	long failed = 0;
	s_input *input;
	*out = 0;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	s_input_device *device = function_40a0d1(type, port);
	if (device == 0)
	{
gone:
		result = 0x48f;
	}
	else if (device->input != 0)
		result = 0x20;
	else if (type->free_count == 0)
		result = 14;
	else
	{
		type->free_count--;
		input = data_483ff0;
		data_483ff0 = input->next;
		memset(input, 0, sizeof(*input));
		input->device = device;
		input->type = type;
		input->flags = input->flags & ~0x18 | (polling->flags & 1) << 3;
		device->input = input;
		failed = 1;
		long status = function_40a13b(input, polling);
		if (status >= 0)
		{
			if (type->open != 0)
				status = type->open(input) ? 0 : 0x80000100;
			if (status >= 0)
			{
				memcpy(input->report_data, type->in->initial, type->in->size);
				memcpy(input->data, input->report_data, sizeof(input->data));
				if (!(type->flags & 0x40))
				{
					KEVENT event;
					INIT_EVENT(&event, 1, 0);
					SET_CONTROL(&input->request, input->report, device->in_size, 2, 1, function_40a4e6, &event,
						0xa1, 1, 0x100, device->interface_number, device->in_size);
					device->node->function_40b4df(&input->request);
					KfLowerIrql(irql);
					function_40a4f7(device->node, &input->request, &event);
					irql = KeRaiseIrqlToDpcLevel();
					if (input->device == 0 || device->flags & 2)
						goto gone;
					if (input->request.status >= 0)
						type->new_data(input);
				}
				SET_INTERRUPT(&input->request, input->in_endpoint, input->report, device->in_size, 2, 1, function_40a297, input);
				device->errors = 0;
				if (input->flags & 8)
					device->node->function_40b4df(&input->request);
				failed = 0;
				*out = input;
			}
		}
		if (status < 0)
			result = function_40b149(status);
	}
	KfLowerIrql(irql);
	if (failed)
		function_40a85e(input);
	return result;
}

void __stdcall function_40ae42(c_node *node)
{
	byte index = 0;
	if (data_483fea < data_483fe8)
	{
		while (data_483fec[index].flags & 1)
			index++;
		data_483fea++;
		s_input_device *device = &data_483fec[index];
		data_484038 = index;
		node->function_40b12e(device);
		device->node = node;
		device->flags = device->flags & 0xf1 | 1;
		device->interface_number = node->function_40b13b();
		device->input = 0;
		s_endpoint_descriptor *descriptor = (s_endpoint_descriptor *)node->function_40b229(3, 1, 0);
		device->in_number = descriptor->address;
		device->in_packet = (byte)descriptor->packet_size;
		descriptor = (s_endpoint_descriptor *)node->function_40b229(3, 0, 0);
		if (descriptor != 0)
		{
			device->out_number = descriptor->address;
			device->out_packet = (byte)descriptor->packet_size;
		}
		else
		{
			device->out_number = 0;
			device->out_packet = 0;
		}
		SET_CONTROL(&data_484008, &data_483ff4, sizeof(data_483ff4), 2, 1, function_40aafe, device,
			0xc1, 6, 0x4200, device->interface_number, sizeof(data_483ff4));
		KeInitializeDpc(&data_484068, function_40a09d, node);
		function_40a082();
		node->function_40b4df(&data_484008);
	}
	else
		node->function_40c8b2(0x80000100);
}
