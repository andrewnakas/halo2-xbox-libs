// Input devices: attaching, polling, feedback, opening and closing.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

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

extern s_input_descriptor g_attach_descriptor;
extern s_request g_attach_request;     // only one device is attached at a time
extern byte g_attach_index;
extern KDPC g_attach_timer_dpc;

void __stdcall input_halt_cleared(s_request *request, void *context);

// Copies the newest data of an input device.
// @retail 0x409b6c
dword __stdcall input_get_state(s_input *input, s_state *state)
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
// @retail 0x409bdf
dword __stdcall input_set_state(s_input *input, s_feedback *feedback)
{
	if (input->type->flags & 0x20)
		return ERROR_INVALID_PARAMETER;
	feedback->report[0] = 0;
	feedback->report[1] = input->type->out->size + 2;
	return input_send_feedback(input, feedback);
}

// Gives the device that is being attached five seconds to answer.
// @retail 0x40a082
void __fastcall input_start_attach_timer()
{
	start_timer(&g_attach_timer, -50000000, &g_attach_timer_dpc);
}

// Timer: cancels the request of the device that is being attached.
// @retail 0x40a09d
void __stdcall input_attach_timed_out(KDPC *, void *context, void *, void *)
{
	((c_node *)context)->cancel_request(&g_attach_request);
}

// Forgets a device that was taken out.
// @retail 0x40a0ae
void __fastcall input_free(s_input_device *device)
{
	device->node->set_extension(0);
	device->node->detach_done();
	device->node = 0;
	device->flags &= ~1;
	g_input_devices_used--;
}

// The ready device of a type at a port.
// @retail 0x40a0d1
s_input_device *__fastcall input_find(s_input_type *type, dword port)
{
	s_input_device *result = 0;
	for (byte i = 0; i < g_input_device_count; i++)
	{
		if (g_input_devices[i].flags & 1 && g_input_devices[i].node->get_slot() == port && g_input_devices[i].type == type
			&& g_input_devices[i].flags & 8 && !(g_input_devices[i].flags & 2))
			result = &g_input_devices[i];
	}
	return result;
}

// Opens the control endpoint and the interrupt endpoints that the way of polling asks for.
// @retail 0x40a13b
long __fastcall input_open_endpoints(s_input *input, s_polling *polling)
{
	s_input_device *device = input->device;
	SET_OPEN_CONTROL(&input->request);
	long status = device->node->send_request(&input->request);
	if (status >= 0)
	{
		input->flags |= 2;
		SET_OPEN(&input->request, device->in_number, 3, polling->in_interval, 0x20);
		status = device->node->send_request(&input->request);
		if (status >= 0)
		{
			input->in_endpoint = input->request.endpoint;
			if (polling->flags & 2 && device->out_number != 0)
			{
				SET_OPEN(&input->request, device->out_number, 3, polling->out_interval, 0x20);
				status = device->node->send_request(&input->request);
				if (status >= 0)
					input->out_endpoint = input->request.endpoint;
			}
		}
	}
	return status;
}

// Closes one endpoint after the other; each finished request calls it again.
// @retail 0x40a1e6
void __stdcall input_close_next_endpoint(s_request *request, void *context)
{
	s_input *input = (s_input *)context;
	s_input_device *device = input->device;
	c_node *node = device->node;
	if (input->flags & 2)
	{
		SET_CLOSE_CONTROL(request, input_close_next_endpoint, input);
		input->flags &= ~2;
	}
	else if (input->in_endpoint != 0)
	{
		SET_CLOSE(request, input->in_endpoint, input_close_next_endpoint, input);
		input->in_endpoint = 0;
	}
	else if (input->out_endpoint != 0)
	{
		SET_CLOSE(request, input->out_endpoint, input_close_next_endpoint, input);
		input->out_endpoint = 0;
	}
	else
	{
		device->input = 0;
		input->device = 0;
		if (device->flags & 2)
			input_free(device);
		if (input->flags & 1)
			KeSetEvent(input->closed, 0, 0);
		return;
	}
	node->send_request(request);
}

// A report has arrived: hands it to the type and asks for the next one. After an error the endpoint is cleared; the fourth
// error in a row resets the device.
// @retail 0x40a297
void __stdcall input_report_done(s_request *request, void *context)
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
			device->node->send_request(request);
	}
	else
	{
		SET_CONTROL(request, 0, 0, 0, 0, input_halt_cleared, input, 2, 1, 0, device->in_number, 0);
		device->errors++;
		if (device->errors == 4)
			device->node->reset_device();
		else
			device->node->send_request(request);
	}
}

// The halt of the endpoint is cleared: polls again.
// @retail 0x40a353
void __stdcall input_halt_cleared(s_request *request, void *context)
{
	s_input *input = (s_input *)context;
	s_input_device *device = input->device;
	if (device->flags & 2 || input->flags & 1)
		return;
	if (request->status >= 0)
	{
		SET_STATE(request, input->in_endpoint, 4);
		device->node->send_request(request);
		SET_INTERRUPT(&input->request, input->in_endpoint, input->report, device->in_size, 2, 1, input_report_done, input);
		device->node->send_request(request);
	}
	else
		device->node->reset_device();
}

// Takes over the data of a gamepad. Analog buttons below 0x20 count as not pressed; a pressed one keeps the console from
// switching itself off.
// @retail 0x40a3dd
void __fastcall input_new_gamepad_data(s_input *input)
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
// @retail 0x40a42f
void __fastcall input_new_data(s_input *input)
{
	memcpy(input->data, input->report_data, input->request.length - 2);
	XAutoPowerDownResetTimer();
}

// Stores the result of an output report and wakes the caller.
// @retail 0x40a453
void __fastcall input_feedback_done(s_request *request, s_feedback *feedback)
{
	KEVENT *event = feedback->event_object;
	feedback->status = usb_win32_error(request->status);
	if (event != 0)
	{
		KeSetEvent(event, 0, 0);
		ObfDereferenceObject(event);
	}
}

// The halt of the output endpoint is cleared; the report itself still counts as failed.
// @retail 0x40a480
void __stdcall input_output_halt_cleared(s_request *request, void *context)
{
	s_feedback *feedback = (s_feedback *)context;
	s_input *input = feedback->input;
	s_input_device *device = input->device;
	if (!(input->flags & 1) && !(device->flags & 2))
	{
		if (request->status >= 0)
		{
			SET_STATE(request, input->out_endpoint, 4);
			device->node->send_request(request);
		}
		request->status = USB_HALTED;
	}
	else
		request->status = USB_DEVICE_GONE;
	input_feedback_done(request, feedback);
}

// Callback of requests that somebody waits for.
// @retail 0x40a4e6
void __stdcall input_set_event_when_done(s_request *, void *event)
{
	KeSetEvent((KEVENT *)event, 0, 0);
}

// Waits 50 ms for a request, then cancels it and waits for its end.
// @retail 0x40a4f7
void __fastcall input_wait_for_request(c_node *node, s_request *request, KEVENT *event)
{
	LARGE_INTEGER timeout;
	timeout.QuadPart = -500000;
	if (KeWaitForSingleObject(event, (KWAIT_REASON)0, 0, 0, &timeout) == STATUS_TIMEOUT)
	{
		node->cancel_request(request);
		KeWaitForSingleObject(event, (KWAIT_REASON)0, 0, 0, 0);
	}
}

// Last step of a keyboard: the idle rate is set.
// @retail 0x40a544
void __stdcall input_keyboard_ready(s_request *, void *context)
{
	s_input_device *device = (s_input_device *)context;
	KeCancelTimer(&g_attach_timer);
	s_input_type *type = input_find_type(2, &device->type_index);
	if (type != 0 && input_find(type, device->node->get_slot()) == 0)
	{
		device->subtype = 0;
		device->type = type;
		device->in_size = 8;
		device->out_size = 1;
		device->node->set_type_index(device->type_index);
		device->node->attach_done(0);
		device->flags |= 8;
	}
	else
	{
		c_node *node = device->node;
		device->node = 0;
		device->flags &= ~1;
		g_input_devices_used--;
		node->set_extension(0);
		node->attach_done(USB_NOT_SUPPORTED);
	}
}

// Last step of a mouse: the idle rate is set.
// @retail 0x40a5ce
void __stdcall input_mouse_ready(s_request *, void *context)
{
	s_input_device *device = (s_input_device *)context;
	KeCancelTimer(&g_attach_timer);
	s_input_type *type = input_find_type(4, &device->type_index);
	if (type != 0 && input_find(type, device->node->get_slot()) == 0)
	{
		device->type = type;
		device->subtype = 0;
		byte size = type->in->size;
		if (device->in_packet < size)
			device->in_size = device->in_packet;
		else
			device->in_size = size;
		device->out_size = 0;
		device->node->set_type_index(device->type_index);
		device->node->attach_done(0);
		device->flags |= 8;
	}
	else
	{
		c_node *node = device->node;
		device->flags &= ~1;
		device->node = 0;
		g_input_devices_used--;
		node->set_extension(0);
		node->attach_done(USB_NOT_SUPPORTED);
	}
}

// Begins to close an input device, once.
// @retail 0x40a66b
void __fastcall input_begin_close(s_input *input)
{
	if (!(input->flags & 4))
	{
		input->flags |= 4;
		input_close_next_endpoint((s_request *)&input->close_request, input);
	}
}

// An output report was sent; a halted endpoint is cleared first.
// @retail 0x40a689
void __stdcall input_feedback_sent(s_request *request, void *context)
{
	s_feedback *feedback = (s_feedback *)context;
	s_input *input = feedback->input;
	s_input_device *device = input->device;
	if (input->flags & 1 || device->flags & 2)
		request->status = USB_DEVICE_GONE;
	if (request->status == USB_HALTED && request->function == USB_TRANSFER)
	{
		SET_CONTROL(request, 0, 0, 0, 0, input_output_halt_cleared, feedback, 2, 1, 0, device->out_number, 0);
		device->node->send_request(request);
	}
	else
		input_feedback_done(request, feedback);
}

// The keyboard speaks the boot protocol now: tells it to report only changes.
// @retail 0x40a70d
void __stdcall input_set_keyboard_idle(s_request *, void *context)
{
	s_input_device *device = (s_input_device *)context;
	KeCancelTimer(&g_attach_timer);
	SET_CONTROL(&g_attach_request, 0, 0, 0, 1, input_keyboard_ready, device, 0x21, 10, 0, device->interface_number, 0);
	input_start_attach_timer();
	device->node->send_request(&g_attach_request);
}

// Tells the mouse to report only changes.
// @retail 0x40a798
void __stdcall input_set_mouse_idle(s_request *, void *context)
{
	s_input_device *device = (s_input_device *)context;
	KeCancelTimer(&g_attach_timer);
	SET_CONTROL(&g_attach_request, 0, 0, 0, 1, input_mouse_ready, device, 0x21, 10, 0, device->interface_number, 0);
	input_start_attach_timer();
	device->node->send_request(&g_attach_request);
}

// Driver detach: the device was taken out.
// @retail 0x40a823
void __stdcall input_detach(c_node *node)
{
	s_input_device *device = (s_input_device *)node->get_extension();
	device->flags |= 2;
	if (device->input != 0)
	{
		if (device->input->type->removed != 0)
			device->input->type->removed(device->input);
		input_begin_close(device->input);
	}
	else
		input_free(device);
}

// Closes an input device and waits until its endpoints are closed.
// @retail 0x40a85e
void __fastcall input_close(s_input *input)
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
		input_begin_close(input);
		KfLowerIrql(irql);
		KeWaitForSingleObject(&event, (KWAIT_REASON)0, 0, 0, 0);
	}
	else
		KfLowerIrql(irql);
	input->type->free_count++;
	input->next = g_free_inputs;
	g_free_inputs = input;
}

// Sends an output report through the interrupt endpoint, or as a control request if the device has none.
// @retail 0x40a8f2
dword __fastcall input_send_feedback(s_input *input, s_feedback *feedback)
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
				SET_INTERRUPT(&feedback->request, input->out_endpoint, report, feedback->report[1], 1, 0, input_feedback_sent, feedback);
			else
				SET_CONTROL(&feedback->request, report, feedback->report[1], 1, 0, input_feedback_sent, feedback,
					0x21, 9, 0x200 | id, device->interface_number, feedback->report[1]);
			feedback->input = input;
			feedback->status = usb_win32_error(device->node->send_request(&feedback->request));
		}
	}
	else
		feedback->status = ERROR_DEVICE_NOT_CONNECTED;
	KfLowerIrql(irql);
	return feedback->status;
}

// The device has no descriptor of its own: perhaps it is a standard keyboard or mouse.
// @retail 0x40aa20
void __stdcall input_try_keyboard_or_mouse(s_request *request, void *context)
{
	s_input_device *device = (s_input_device *)context;
	s_interface_descriptor *descriptor = (s_interface_descriptor *)device->node->get_interface_descriptor();
	if (descriptor->class_code == 3 && descriptor->protocol == 1)
	{
		SET_CONTROL(&g_attach_request, 0, 0, 0, 1, input_set_keyboard_idle, device, 0x21, 11, 0, device->interface_number, 0);
		input_start_attach_timer();
		device->node->send_request(&g_attach_request);
	}
	else if (descriptor->class_code == 3 && descriptor->protocol == 2)
	{
		input_start_attach_timer();
		input_set_mouse_idle(request, device);
	}
	else
	{
		device->flags &= ~1;
		c_node *node = device->node;
		device->node = 0;
		g_input_devices_used--;
		node->set_extension(0);
		node->attach_done(USB_NOT_SUPPORTED);
	}
}

// The descriptor of an input device has arrived: looks up its type and checks the sizes of the reports.
// @retail 0x40aafe
void __stdcall input_descriptor_read(s_request *request, void *context)
{
	KeCancelTimer(&g_attach_timer);
	if (request->status >= 0 && request->length >= 8 && g_attach_descriptor.length >= 8 && g_attach_descriptor.type == 0x42 && g_attach_descriptor.version != 0)
	{
		s_input_device *device = (s_input_device *)context;
		device->type = input_find_type(g_attach_descriptor.id, &device->type_index);
		device->subtype = g_attach_descriptor.subtype;
		device->in_size = g_attach_descriptor.in_size;
		device->out_size = g_attach_descriptor.out_size;
		if (device->type != 0 && g_attach_descriptor.in_size >= 2 && g_attach_descriptor.in_size <= 0x20 && device->in_size <= device->in_packet
			&& (device->out_number == 0 || device->out_size <= device->out_packet))
		{
			device->node->set_type_index(device->type_index);
			device->node->attach_done(0);
			device->flags |= 8;
		}
		else
		{
			c_node *node = device->node;
			device->flags &= ~1;
			device->node = 0;
			g_input_devices_used--;
			node->set_extension(0);
			node->attach_done(USB_NOT_SUPPORTED);
		}
	}
	else
		input_try_keyboard_or_mouse(request, context);
}

// Opens the device of a type at a port, reads its first report and starts to poll.
// @retail 0x40abf2
dword __fastcall input_open_at(s_input_type *type, dword port, s_input **out, s_polling *polling)
{
	dword result = 0;
	long failed = 0;
	s_input *input;
	s_input *abandoned;
	*out = 0;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	s_input_device *device = input_find(type, port);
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
	input = g_free_inputs;
	g_free_inputs = input->next;
	abandoned = input;
	memset(input, 0, sizeof(*input));
	input->device = device;
	input->type = type;
	input->flags = input->flags & ~0x18 | (polling->flags & 1) << 3;
	device->input = input;
	failed = 1;
	long status;
	status = input_open_endpoints(input, polling);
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
				SET_CONTROL(&input->request, input->report, size, 2, 1, input_set_event_when_done, &event,
					0xa1, 1, 0x100, device->interface_number, (word)size);
				device->node->send_request(&input->request);
				KfLowerIrql(irql);
				input_wait_for_request(device->node, &input->request, &event);
				irql = KeRaiseIrqlToDpcLevel();
				if (input->device == 0 || device->flags & 2)
				{
					result = ERROR_DEVICE_NOT_CONNECTED;
					goto done;
				}
				if (input->request.status >= 0)
					type->new_data(input);
			}
			SET_INTERRUPT(&input->request, input->in_endpoint, input->report, device->in_size, 2, 1, input_report_done, input);
			device->errors = 0;
			if (input->flags & 8)
				device->node->send_request(&input->request);
			failed = 0;
			*out = input;
			goto done;
		}
	}
	result = usb_win32_error(status);
done:
	KfLowerIrql(irql);
	if (failed)
		input_close(abandoned);
	return result;
}

// Driver attach: takes a free place and asks the new device for its descriptor.
// @retail 0x40ae42
void __stdcall input_attach(c_node *node)
{
	byte index = 0;
	if (g_input_devices_used < g_input_device_count)
	{
		while (g_input_devices[index].flags & 1)
			index++;
		g_input_devices_used++;
		s_input_device *device = &g_input_devices[index];
		g_attach_index = index;
		node->set_extension(device);
		device->node = node;
		device->flags = device->flags & 0xf1 | 1;
		device->interface_number = node->interface_number();
		device->input = 0;
		s_endpoint_descriptor *descriptor = (s_endpoint_descriptor *)node->find_endpoint(3, 1, 0);
		device->in_number = descriptor->address;
		device->in_packet = (byte)descriptor->packet_size;
		descriptor = (s_endpoint_descriptor *)node->find_endpoint(3, 0, 0);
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
		SET_CONTROL(&g_attach_request, &g_attach_descriptor, sizeof(g_attach_descriptor), 2, 1, input_descriptor_read, device,
			0xc1, 6, 0x4200, device->interface_number, sizeof(g_attach_descriptor));
		KeInitializeDpc(&g_attach_timer_dpc, input_attach_timed_out, node);
		input_start_attach_timer();
		node->send_request(&g_attach_request);
	}
	else
		node->attach_done(USB_NO_MEMORY);
}
