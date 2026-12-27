// Input devices (state, feedback, attaching, polling, opening and closing) and memory units (attaching, mounting).
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

// ---- input devices: state

// Copies the newest data of an input device.
dword __stdcall get_input_state_409b6c(s_input *input, s_state *state)
{
	dword result;
	dword error = 0;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (input->type->flags & 0x10)
		result = ERROR_INVALID_PARAMETER;
	else
	{
		if (input->device == 0 || input->device->flags & 2)
			error = ERROR_DEVICE_NOT_CONNECTED;
		state->packet = input->packet;
		input->flags &= ~0x10;
		memcpy(state->data, input->data, input->type->in->size);
		result = error;
	}
	KfLowerIrql(irql);
	return result;
}

// Sends an output report, such as the motor speeds.
dword __stdcall set_input_state_409bdf(s_input *input, s_feedback *feedback)
{
	if (input->type->flags & 0x20)
		return ERROR_INVALID_PARAMETER;
	feedback->report[0] = 0;
	feedback->report[1] = input->type->out->size + 2;
	return send_feedback_40a8f2(input, feedback);
}

// ---- memory units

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

extern "C" void __stdcall unit_timed_out_40cfec(KDPC *, void *, void *, void *);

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

extern DRIVER_OBJECT memory_unit_driver_4087e0;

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

extern s_input_descriptor attach_descriptor_483ff4;
extern s_request attach_request_484008;     // only one device is attached at a time
extern byte attach_index_484038;
extern KDPC attach_timer_dpc_484068;

// Gives the device that is being attached five seconds to answer.
void __fastcall start_attach_timer_40a082()
{
	start_timer(&attach_timer_484040, -50000000, &attach_timer_dpc_484068);
}

// Timer: cancels the request of the device that is being attached.
void __stdcall attach_timed_out_40a09d(KDPC *, void *context, void *, void *)
{
	((c_node *)context)->cancel_request_40b117(&attach_request_484008);
}

// Forgets a device that was taken out.
void __fastcall free_input_device_40a0ae(s_input_device *device)
{
	device->node->set_extension_40b12e(0);
	device->node->detach_done_40c4e6();
	device->node = 0;
	device->flags &= ~1;
	input_devices_used_483fea--;
}

// The ready device of a type at a port.
s_input_device *__fastcall find_input_device_40a0d1(s_input_type *type, dword port)
{
	s_input_device *result = 0;
	for (byte i = 0; i < input_device_count_483fe8; i++)
	{
		if (input_devices_483fec[i].flags & 1 && input_devices_483fec[i].node->get_slot_40b29f() == port && input_devices_483fec[i].type == type
			&& input_devices_483fec[i].flags & 8 && !(input_devices_483fec[i].flags & 2))
			result = &input_devices_483fec[i];
	}
	return result;
}

// Opens the control endpoint and the interrupt endpoints that the way of polling asks for.
long __fastcall open_input_endpoints_40a13b(s_input *input, s_polling *polling)
{
	s_input_device *device = input->device;
	SET_OPEN_CONTROL(&input->request);
	long status = device->node->send_request_40b4df(&input->request);
	if (status >= 0)
	{
		input->flags |= 2;
		SET_OPEN(&input->request, device->in_number, 3, polling->in_interval, 0x20);
		status = device->node->send_request_40b4df(&input->request);
		if (status >= 0)
		{
			input->in_endpoint = input->request.endpoint;
			if (polling->flags & 2 && device->out_number != 0)
			{
				SET_OPEN(&input->request, device->out_number, 3, polling->out_interval, 0x20);
				status = device->node->send_request_40b4df(&input->request);
				if (status >= 0)
					input->out_endpoint = input->request.endpoint;
			}
		}
	}
	return status;
}

// Closes one endpoint after the other; each finished request calls it again.
void __stdcall close_next_input_endpoint_40a1e6(s_request *request, void *context)
{
	s_input *input = (s_input *)context;
	s_input_device *device = input->device;
	c_node *node = device->node;
	if (input->flags & 2)
	{
		SET_CLOSE_CONTROL(request, close_next_input_endpoint_40a1e6, input);
		input->flags &= ~2;
	}
	else if (input->in_endpoint != 0)
	{
		SET_CLOSE(request, input->in_endpoint, close_next_input_endpoint_40a1e6, input);
		input->in_endpoint = 0;
	}
	else if (input->out_endpoint != 0)
	{
		SET_CLOSE(request, input->out_endpoint, close_next_input_endpoint_40a1e6, input);
		input->out_endpoint = 0;
	}
	else
	{
		device->input = 0;
		input->device = 0;
		if (device->flags & 2)
			free_input_device_40a0ae(device);
		if (input->flags & 1)
			KeSetEvent(input->closed, 0, 0);
		return;
	}
	node->send_request_40b4df(request);
}

void __stdcall input_halt_cleared_40a353(s_request *request, void *context);

// A report has arrived: hands it to the type and asks for the next one. After an error the endpoint is cleared; the fourth
// error in a row resets the device.
void __stdcall input_report_done_40a297(s_request *request, void *context)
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
			device->node->send_request_40b4df(request);
	}
	else
	{
		SET_CONTROL(request, 0, 0, 0, 0, input_halt_cleared_40a353, input, 2, 1, 0, device->in_number, 0);
		device->errors++;
		if (device->errors == 4)
			device->node->reset_device_40c6d4();
		else
			device->node->send_request_40b4df(request);
	}
}

// The halt of the endpoint is cleared: polls again.
void __stdcall input_halt_cleared_40a353(s_request *request, void *context)
{
	s_input *input = (s_input *)context;
	s_input_device *device = input->device;
	if (device->flags & 2 || input->flags & 1)
		return;
	if (request->status >= 0)
	{
		SET_STATE(request, input->in_endpoint, 4);
		device->node->send_request_40b4df(request);
		SET_INTERRUPT(&input->request, input->in_endpoint, input->report, device->in_size, 2, 1, input_report_done_40a297, input);
		device->node->send_request_40b4df(request);
	}
	else
		device->node->reset_device_40c6d4();
}

// Takes over the data of a gamepad. Analog buttons below 0x20 count as not pressed; a pressed one keeps the console from
// switching itself off.
void __fastcall new_gamepad_data_40a3dd(s_input *input)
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

// Takes over the data as they are; any report keeps the console from switching itself off.
void __fastcall new_input_data_40a42f(s_input *input)
{
	memcpy(input->data, input->report_data, input->request.length - 2);
	XAutoPowerDownResetTimer();
}

// Stores the result of an output report and wakes the caller.
void __fastcall feedback_done_40a453(s_request *request, s_feedback *feedback)
{
	KEVENT *event = feedback->event_object;
	feedback->status = win32_error_40b149(request->status);
	if (event != 0)
	{
		KeSetEvent(event, 0, 0);
		ObfDereferenceObject(event);
	}
}

// The halt of the output endpoint is cleared; the report itself still counts as failed.
void __stdcall output_halt_cleared_40a480(s_request *request, void *context)
{
	s_feedback *feedback = (s_feedback *)context;
	s_input *input = feedback->input;
	s_input_device *device = input->device;
	if (!(input->flags & 1) && !(device->flags & 2))
	{
		if (request->status >= 0)
		{
			SET_STATE(request, input->out_endpoint, 4);
			device->node->send_request_40b4df(request);
		}
		request->status = USB_HALTED;
	}
	else
		request->status = USB_DEVICE_GONE;
	feedback_done_40a453(request, feedback);
}

// Callback of requests that somebody waits for.
void __stdcall set_event_when_done_40a4e6(s_request *, void *event)
{
	KeSetEvent((KEVENT *)event, 0, 0);
}

// Waits 50 ms for a request, then cancels it and waits for its end.
void __fastcall wait_for_request_40a4f7(c_node *node, s_request *request, KEVENT *event)
{
	LARGE_INTEGER timeout;
	timeout.QuadPart = -500000;
	if (KeWaitForSingleObject(event, (KWAIT_REASON)0, 0, 0, &timeout) == STATUS_TIMEOUT)
	{
		node->cancel_request_40b117(request);
		KeWaitForSingleObject(event, (KWAIT_REASON)0, 0, 0, 0);
	}
}

// Last step of a keyboard: the idle rate is set.
void __stdcall keyboard_ready_40a544(s_request *, void *context)
{
	s_input_device *device = (s_input_device *)context;
	KeCancelTimer(&attach_timer_484040);
	s_input_type *type = find_input_type_409800(2, &device->type_index);
	if (type != 0 && find_input_device_40a0d1(type, device->node->get_slot_40b29f()) == 0)
	{
		device->subtype = 0;
		device->type = type;
		device->in_size = 8;
		device->out_size = 1;
		device->node->set_type_index_40b13f(device->type_index);
		device->node->attach_done_40c8b2(0);
		device->flags |= 8;
	}
	else
	{
		c_node *node = device->node;
		device->node = 0;
		device->flags &= ~1;
		input_devices_used_483fea--;
		node->set_extension_40b12e(0);
		node->attach_done_40c8b2(USB_NOT_SUPPORTED);
	}
}

// Last step of a mouse: the idle rate is set.
void __stdcall mouse_ready_40a5ce(s_request *, void *context)
{
	s_input_device *device = (s_input_device *)context;
	KeCancelTimer(&attach_timer_484040);
	s_input_type *type = find_input_type_409800(4, &device->type_index);
	if (type != 0 && find_input_device_40a0d1(type, device->node->get_slot_40b29f()) == 0)
	{
		device->type = type;
		device->subtype = 0;
		byte size = type->in->size;
		if (device->in_packet < size)
			device->in_size = device->in_packet;
		else
			device->in_size = size;
		device->out_size = 0;
		device->node->set_type_index_40b13f(device->type_index);
		device->node->attach_done_40c8b2(0);
		device->flags |= 8;
	}
	else
	{
		c_node *node = device->node;
		device->flags &= ~1;
		device->node = 0;
		input_devices_used_483fea--;
		node->set_extension_40b12e(0);
		node->attach_done_40c8b2(USB_NOT_SUPPORTED);
	}
}

// Begins to close an input device, once.
void __fastcall begin_input_close_40a66b(s_input *input)
{
	if (!(input->flags & 4))
	{
		input->flags |= 4;
		close_next_input_endpoint_40a1e6((s_request *)&input->close_request, input);
	}
}

// An output report was sent; a halted endpoint is cleared first.
void __stdcall feedback_sent_40a689(s_request *request, void *context)
{
	s_feedback *feedback = (s_feedback *)context;
	s_input *input = feedback->input;
	s_input_device *device = input->device;
	if (input->flags & 1 || device->flags & 2)
		request->status = USB_DEVICE_GONE;
	if (request->status == USB_HALTED && request->function == USB_TRANSFER)
	{
		SET_CONTROL(request, 0, 0, 0, 0, output_halt_cleared_40a480, feedback, 2, 1, 0, device->out_number, 0);
		device->node->send_request_40b4df(request);
	}
	else
		feedback_done_40a453(request, feedback);
}

// The keyboard speaks the boot protocol now: tells it to report only changes.
void __stdcall set_keyboard_idle_40a70d(s_request *, void *context)
{
	s_input_device *device = (s_input_device *)context;
	KeCancelTimer(&attach_timer_484040);
	SET_CONTROL(&attach_request_484008, 0, 0, 0, 1, keyboard_ready_40a544, device, 0x21, 10, 0, device->interface_number, 0);
	start_attach_timer_40a082();
	device->node->send_request_40b4df(&attach_request_484008);
}

// Tells the mouse to report only changes.
void __stdcall set_mouse_idle_40a798(s_request *, void *context)
{
	s_input_device *device = (s_input_device *)context;
	KeCancelTimer(&attach_timer_484040);
	SET_CONTROL(&attach_request_484008, 0, 0, 0, 1, mouse_ready_40a5ce, device, 0x21, 10, 0, device->interface_number, 0);
	start_attach_timer_40a082();
	device->node->send_request_40b4df(&attach_request_484008);
}

// Driver detach: the device was taken out.
void __stdcall detach_input_40a823(c_node *node)
{
	s_input_device *device = (s_input_device *)node->get_extension_40b12a();
	device->flags |= 2;
	if (device->input != 0)
	{
		if (device->input->type->removed != 0)
			device->input->type->removed(device->input);
		begin_input_close_40a66b(device->input);
	}
	else
		free_input_device_40a0ae(device);
}

// Closes an input device and waits until its endpoints are closed.
void __fastcall close_input_40a85e(s_input *input)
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
		begin_input_close_40a66b(input);
		KfLowerIrql(irql);
		KeWaitForSingleObject(&event, (KWAIT_REASON)0, 0, 0, 0);
	}
	else
		KfLowerIrql(irql);
	input->type->free_count++;
	input->next = free_inputs_483ff0;
	free_inputs_483ff0 = input;
}

// Sends an output report through the interrupt endpoint, or as a control request if the device has none.
dword __fastcall send_feedback_40a8f2(s_input *input, s_feedback *feedback)
{
	s_input_device *device = input->device;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (device != 0 && !(device->flags & 2))
	{
		if (device->out_size == 0)
			feedback->status = ERROR_NOT_SUPPORTED;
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
				SET_INTERRUPT(&feedback->request, input->out_endpoint, report, feedback->report[1], 1, 0, feedback_sent_40a689, feedback);
			else
				SET_CONTROL(&feedback->request, report, feedback->report[1], 1, 0, feedback_sent_40a689, feedback,
					0x21, 9, 0x200 | id, device->interface_number, feedback->report[1]);
			feedback->input = input;
			feedback->status = win32_error_40b149(device->node->send_request_40b4df(&feedback->request));
		}
	}
	else
		feedback->status = ERROR_DEVICE_NOT_CONNECTED;
	KfLowerIrql(irql);
	return feedback->status;
}

// The device has no descriptor of its own: perhaps it is a standard keyboard or mouse.
void __stdcall try_keyboard_or_mouse_40aa20(s_request *request, void *context)
{
	s_input_device *device = (s_input_device *)context;
	s_interface_descriptor *descriptor = (s_interface_descriptor *)device->node->get_interface_descriptor_40b223();
	if (descriptor->class_code == 3 && descriptor->protocol == 1)
	{
		SET_CONTROL(&attach_request_484008, 0, 0, 0, 1, set_keyboard_idle_40a70d, device, 0x21, 11, 0, device->interface_number, 0);
		start_attach_timer_40a082();
		device->node->send_request_40b4df(&attach_request_484008);
	}
	else if (descriptor->class_code == 3 && descriptor->protocol == 2)
	{
		start_attach_timer_40a082();
		set_mouse_idle_40a798(request, device);
	}
	else
	{
		device->flags &= ~1;
		c_node *node = device->node;
		device->node = 0;
		input_devices_used_483fea--;
		node->set_extension_40b12e(0);
		node->attach_done_40c8b2(USB_NOT_SUPPORTED);
	}
}

// The descriptor of an input device has arrived: looks up its type and checks the sizes of the reports.
void __stdcall input_descriptor_read_40aafe(s_request *request, void *context)
{
	KeCancelTimer(&attach_timer_484040);
	if (request->status >= 0 && request->length >= 8 && attach_descriptor_483ff4.length >= 8 && attach_descriptor_483ff4.type == 0x42 && attach_descriptor_483ff4.version != 0)
	{
		s_input_device *device = (s_input_device *)context;
		device->type = find_input_type_409800(attach_descriptor_483ff4.id, &device->type_index);
		device->subtype = attach_descriptor_483ff4.subtype;
		device->in_size = attach_descriptor_483ff4.in_size;
		device->out_size = attach_descriptor_483ff4.out_size;
		if (device->type != 0 && attach_descriptor_483ff4.in_size >= 2 && attach_descriptor_483ff4.in_size <= 0x20 && device->in_size <= device->in_packet
			&& (device->out_number == 0 || device->out_size <= device->out_packet))
		{
			device->node->set_type_index_40b13f(device->type_index);
			device->node->attach_done_40c8b2(0);
			device->flags |= 8;
		}
		else
		{
			c_node *node = device->node;
			device->flags &= ~1;
			device->node = 0;
			input_devices_used_483fea--;
			node->set_extension_40b12e(0);
			node->attach_done_40c8b2(USB_NOT_SUPPORTED);
		}
	}
	else
		try_keyboard_or_mouse_40aa20(request, context);
}

// Opens the device of a type at a port, reads its first report and starts to poll.
dword __fastcall open_input_at_40abf2(s_input_type *type, dword port, s_input **out, s_polling *polling)
{
	dword result = 0;
	long failed = 0;
	s_input *input;
	s_input *abandoned;
	*out = 0;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	s_input_device *device = find_input_device_40a0d1(type, port);
	if (device == 0)
	{
gone:
		result = ERROR_DEVICE_NOT_CONNECTED;
		goto done;
	}
	if (device->input != 0)
	{
		result = ERROR_SHARING_VIOLATION;
		goto done;
	}
	if (type->free_count == 0)
	{
		result = ERROR_OUTOFMEMORY;
		goto done;
	}
	type->free_count--;
	input = free_inputs_483ff0;
	free_inputs_483ff0 = input->next;
	abandoned = input;
	memset(input, 0, sizeof(*input));
	input->device = device;
	input->type = type;
	input->flags = input->flags & ~0x18 | (polling->flags & 1) << 3;
	device->input = input;
	failed = 1;
	long status;
	status = open_input_endpoints_40a13b(input, polling);
	if (status >= 0)
	{
		if (type->open != 0)
			status = type->open(input) ? 0 : USB_NO_MEMORY;
		if (status >= 0)
		{
			memcpy(input->report_data, type->in->initial, type->in->size);
			memcpy(input->data, input->report_data, sizeof(input->data));
			if (!(type->flags & 0x40))
			{
				KEVENT event;
				INIT_EVENT(&event, 1, 0);
				dword size = device->in_size;
				SET_CONTROL(&input->request, input->report, size, 2, 1, set_event_when_done_40a4e6, &event,
					0xa1, 1, 0x100, device->interface_number, (word)size);
				device->node->send_request_40b4df(&input->request);
				KfLowerIrql(irql);
				wait_for_request_40a4f7(device->node, &input->request, &event);
				irql = KeRaiseIrqlToDpcLevel();
				if (input->device == 0 || device->flags & 2)
				{
					result = ERROR_DEVICE_NOT_CONNECTED;
					goto done;
				}
				if (input->request.status >= 0)
					type->new_data(input);
			}
			SET_INTERRUPT(&input->request, input->in_endpoint, input->report, device->in_size, 2, 1, input_report_done_40a297, input);
			device->errors = 0;
			if (input->flags & 8)
				device->node->send_request_40b4df(&input->request);
			failed = 0;
			*out = input;
			goto done;
		}
	}
	result = win32_error_40b149(status);
done:
	KfLowerIrql(irql);
	if (failed)
		close_input_40a85e(abandoned);
	return result;
}

// Driver attach: takes a free place and asks the new device for its descriptor.
void __stdcall attach_input_40ae42(c_node *node)
{
	byte index = 0;
	if (input_devices_used_483fea < input_device_count_483fe8)
	{
		while (input_devices_483fec[index].flags & 1)
			index++;
		input_devices_used_483fea++;
		s_input_device *device = &input_devices_483fec[index];
		attach_index_484038 = index;
		node->set_extension_40b12e(device);
		device->node = node;
		device->flags = device->flags & 0xf1 | 1;
		device->interface_number = node->interface_number_40b13b();
		device->input = 0;
		s_endpoint_descriptor *descriptor = (s_endpoint_descriptor *)node->find_endpoint_40b229(3, 1, 0);
		device->in_number = descriptor->address;
		device->in_packet = (byte)descriptor->packet_size;
		descriptor = (s_endpoint_descriptor *)node->find_endpoint_40b229(3, 0, 0);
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
		SET_CONTROL(&attach_request_484008, &attach_descriptor_483ff4, sizeof(attach_descriptor_483ff4), 2, 1, input_descriptor_read_40aafe, device,
			0xc1, 6, 0x4200, device->interface_number, sizeof(attach_descriptor_483ff4));
		KeInitializeDpc(&attach_timer_dpc_484068, attach_timed_out_40a09d, node);
		start_attach_timer_40a082();
		node->send_request_40b4df(&attach_request_484008);
	}
	else
		node->attach_done_40c8b2(USB_NO_MEMORY);
}
