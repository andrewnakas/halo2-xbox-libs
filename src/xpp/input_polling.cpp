// Input devices: attaching, opening, polling, feedback, closing. There are three ways in:
//   input_attach          a device was put in: it is asked for its descriptor, or tried as a standard keyboard or mouse
//   input_open_at         the title opens it. From then on each report comes in through input_report_done, which hands it to the
//                         function of the type (input_new_gamepad_data or input_new_data); input_get_state gives the title the newest
//   input_send_feedback   the title sends a report; input_feedback_sent tells it the result
// An open device is closed by input_close, or by input_detach when it is taken out.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"
#include "layout_checks.h"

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
CHECK_SIZE(s_input_descriptor, 0x10);
#pragma pack(pop)

#define ATTACH_TIME MILLISECONDS(5000)  // what a device has for each answer while it is being attached
#define REQUEST_TIME MILLISECONDS(50)   // what an open one has for a request that somebody waits for
#define k_descriptor_least 8              // bytes of an s_input_descriptor that must have come

#define k_keyboard_in_size 8              // reports of the boot protocol: the keys, and the lights
#define k_keyboard_out_size 1
#define k_hid_boot_protocol 0

#define k_gamepad_buttons_at 2            // the data of a gamepad: two bytes of digital buttons, then eight analog ones
#define k_gamepad_button_count 8
#define k_gamepad_button_least 0x20       // less does not count as pressed
#define k_gamepad_digital_buttons 0x3f    // of the first byte: these keep the console from switching itself off

extern s_input_descriptor g_attach_descriptor;
extern s_request g_attach_request;     // only one device is attached at a time
extern byte g_attach_index;
extern KDPC g_attach_timer_dpc;

void __stdcall input_halt_cleared(s_request *request, void *context);

// Copies the newest data of an input device. If it was taken out, the old data is copied and the result is ERROR_DEVICE_NOT_CONNECTED;
// for a type without such data nothing is copied, and it is ERROR_INVALID_PARAMETER.
// @retail 0x409b6c
dword __stdcall input_get_state(s_input *input, s_state *state)
{
	dword result;
	dword error = 0;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (input->type->flags & k_input_type_no_state)
		result = ERROR_INVALID_PARAMETER;
	else
	{
		if (input->device == 0 || input->device->flags & k_input_device_removed)
			error = ERROR_DEVICE_NOT_CONNECTED;
		state->packet = input->packet;
		input->flags &= ~k_input_new_data;
		memcpy(state->data, input->data, input->type->in->size);
		result = error;
	}
	KfLowerIrql(irql);
	return result;
}

// Sends an output report, such as the motor speeds. Returns what input_send_feedback returns, or ERROR_INVALID_PARAMETER for a type that
// takes none in this way.
// @retail 0x409bdf
dword __stdcall input_set_state(s_input *input, s_feedback *feedback)
{
	if (input->type->flags & k_input_type_no_output)
		return ERROR_INVALID_PARAMETER;
	feedback->report[0] = 0;
	feedback->report[1] = input->type->out->size + k_input_header_size;
	return input_send_feedback(input, feedback);
}

// Gives the device that is being attached five seconds to answer; then its request is cancelled.
// @retail 0x40a082
void __fastcall input_start_attach_timer()
{
	start_timer(&g_attach_timer, -ATTACH_TIME, &g_attach_timer_dpc);
}

// Timer: cancels the request of the device that is being attached.
// @retail 0x40a09d
void __stdcall input_attach_timed_out(KDPC *, void *context, void *, void *)
{
	((c_node *)context)->cancel_request(&g_attach_request);
}

// Forgets a device that was taken out and tells the enumeration that its removal is complete.
// @retail 0x40a0ae
void __fastcall input_free(s_input_device *device)
{
	device->node->set_extension(0);
	device->node->detach_done();
	device->node = 0;
	device->flags &= ~k_input_device_used;
	g_input_devices_used--;
}

// The ready device of a type at a port; 0 if there is none.
// @retail 0x40a0d1
s_input_device *__fastcall input_find(s_input_type *type, dword port)
{
	s_input_device *result = 0;
	for (byte i = 0; i < g_input_device_count; i++)
	{
		if (g_input_devices[i].flags & k_input_device_used && g_input_devices[i].node->get_slot() == port && g_input_devices[i].type == type
			&& g_input_devices[i].flags & k_input_device_ready && !(g_input_devices[i].flags & k_input_device_removed))
			result = &g_input_devices[i];
	}
	return result;
}

// Opens the control endpoint and the interrupt endpoint for reports from the device, and the one to the device if `polling` asks for it
// and the device has one. Stops at the first that fails and returns its status; what is open by then stays open and is closed by
// input_close_next_endpoint.
// @retail 0x40a13b
long __fastcall input_open_endpoints(s_input *input, s_polling *polling)
{
	s_input_device *device = input->device;
	SET_OPEN_CONTROL(&input->request);
	long status = device->node->send_request(&input->request);
	if (status >= 0)
	{
		input->flags |= k_input_control_open;
		SET_OPEN(&input->request, device->in_number, k_endpoint_interrupt, polling->in_interval, k_input_report_most);
		status = device->node->send_request(&input->request);
		if (status >= 0)
		{
			input->in_endpoint = input->request.endpoint;
			if (polling->flags & k_polling_out_endpoint && device->out_number != 0)
			{
				SET_OPEN(&input->request, device->out_number, k_endpoint_interrupt, polling->out_interval, k_input_report_most);
				status = device->node->send_request(&input->request);
				if (status >= 0)
					input->out_endpoint = input->request.endpoint;
			}
		}
	}
	return status;
}

// Closes one endpoint after the other; each finished request calls it again. When all are closed, the device and its open side let go of
// each other, and those who wait are told: the enumeration if the device was taken out, and the thread in input_close.
// @retail 0x40a1e6
void __stdcall input_close_next_endpoint(s_request *request, void *context)
{
	s_input *input = (s_input *)context;
	s_input_device *device = input->device;
	c_node *node = device->node;
	if (input->flags & k_input_control_open)
	{
		SET_CLOSE_CONTROL(request, input_close_next_endpoint, input);
		input->flags &= ~k_input_control_open;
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
		if (device->flags & k_input_device_removed)
			input_free(device);
		if (input->flags & k_input_closed)
			KeSetEvent(input->closed, 0, 0);
		return;
	}
	node->send_request(request);
}

// A report has arrived: hands it to the type and, with k_input_polls, asks for the next one. After an error the halt of the endpoint is
// cleared; the fourth error in a row resets the device. Does nothing if the device is being closed or was taken out.
// @retail 0x40a297
void __stdcall input_report_done(s_request *request, void *context)
{
	s_input *input = (s_input *)context;
	s_input_device *device = input->device;
	if (input->flags & k_input_closed || device->flags & k_input_device_removed)
		return;
	if (request->status >= 0)
	{
		device->errors = 0;
		device->type->new_data(input);
		input->flags |= k_input_new_data;
		input->packet++;
		input->field_4 = 0;
		request->length = device->in_size;
		if (input->flags & k_input_polls)
			device->node->send_request(request);
	}
	else
	{
		SET_CONTROL(request, 0, 0, 0, 0, input_halt_cleared, input, k_setup_endpoint, k_clear_feature, k_feature_endpoint_halt, device->in_number, 0);
		device->errors++;
		if (device->errors == k_input_failed_polls)
			device->node->reset_device();
		else
			device->node->send_request(request);
	}
}

// The halt of the endpoint is cleared: polls again. If that has failed, the device is reset. Does nothing if the device is being closed or
// was taken out.
// @retail 0x40a353
void __stdcall input_halt_cleared(s_request *request, void *context)
{
	s_input *input = (s_input *)context;
	s_input_device *device = input->device;
	if (device->flags & k_input_device_removed || input->flags & k_input_closed)
		return;
	if (request->status >= 0)
	{
		SET_STATE(request, input->in_endpoint, k_endpoint_state_data0);
		device->node->send_request(request);
		SET_TRANSFER(&input->request, input->in_endpoint, input->report, device->in_size, k_direction_in, 1, input_report_done, input);
		device->node->send_request(request);
	}
	else
		device->node->reset_device();
}

// Takes over the data of a gamepad. Analog buttons below k_gamepad_button_least count as not pressed. A pressed button, also a digital one,
// keeps the console from switching itself off; the sticks do not. An empty report changes nothing.
// @retail 0x40a3dd
void __fastcall input_new_gamepad_data(s_input *input)
{
	byte *data = input->data;
	long active = 0;
	if (input->request.length >= k_input_header_size)
	{
		memcpy(data, input->report_data, input->request.length - k_input_header_size);
		for (dword i = 0; i < k_gamepad_button_count; i++)
		{
			if (data[i + k_gamepad_buttons_at] < k_gamepad_button_least)
				data[i + k_gamepad_buttons_at] = 0;
			else
				active = 1;
		}
		if (active || data[0] & k_gamepad_digital_buttons)
			XAutoPowerDownResetTimer();
	}
}

// Takes over the data as they are; any report keeps the console from switching itself off. A report shorter than its header is not expected:
// its length is not checked here, and less than two bytes would copy far too much.
// @retail 0x40a42f
void __fastcall input_new_data(s_input *input)
{
	memcpy(input->data, input->report_data, input->request.length - k_input_header_size);
	XAutoPowerDownResetTimer();
}

// Stores the result of an output report, good or bad, and wakes the caller if he waits.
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

// The order to clear the halt of the output endpoint has ended; only if it went well our side of the endpoint is cleared as well. The
// report itself counts as failed in any case: with k_usb_halted, or k_usb_device_gone if the device was closed or taken out meanwhile.
// @retail 0x40a480
void __stdcall input_output_halt_cleared(s_request *request, void *context)
{
	s_feedback *feedback = (s_feedback *)context;
	s_input *input = feedback->input;
	s_input_device *device = input->device;
	if (!(input->flags & k_input_closed) && !(device->flags & k_input_device_removed))
	{
		if (request->status >= 0)
		{
			SET_STATE(request, input->out_endpoint, k_endpoint_state_data0);
			device->node->send_request(request);
		}
		request->status = k_usb_halted;
	}
	else
		request->status = k_usb_device_gone;
	input_feedback_done(request, feedback);
}

// Callback of requests that somebody waits for: signals the event that was given as the context. Whether the request went well stands in
// its status.
// @retail 0x40a4e6
void __stdcall input_set_event_when_done(s_request *, void *event)
{
	KeSetEvent((KEVENT *)event, 0, 0);
}

// Waits for a request whose callback signals `event`; after 50 ms cancels it and waits for its end. The status tells how it went.
// @retail 0x40a4f7
void __fastcall input_wait_for_request(c_node *node, s_request *request, KEVENT *event)
{
	LARGE_INTEGER timeout;
	timeout.QuadPart = -REQUEST_TIME;
	if (KeWaitForSingleObject(event, Executive, KernelMode, 0, &timeout) == STATUS_TIMEOUT)
	{
		node->cancel_request(request);
		KeWaitForSingleObject(event, Executive, KernelMode, 0, 0);
	}
}

// Gives the place of a device back and refuses it.
__forceinline void input_reject_attach(s_input_device *device)
{
	c_node *node = device->node;
	device->node = 0;
	device->flags &= ~k_input_device_used;
	g_input_devices_used--;
	node->set_extension(0);
	node->attach_done(k_usb_not_supported);
}

// Last step of a keyboard: it was told its idle rate, and whether it has listened is not looked at. Makes the device ready with fixed
// sizes of its reports. Refuses it if the title has no keyboards linked in, or there is one at this place already.
// @retail 0x40a544
void __stdcall input_keyboard_ready(s_request *, void *context)
{
	s_input_device *device = (s_input_device *)context;
	KeCancelTimer(&g_attach_timer);
	s_input_type *type = input_find_type(k_input_id_keyboard, &device->type_index);
	if (type != 0 && input_find(type, device->node->get_slot()) == 0)
	{
		device->subtype = 0;
		device->type = type;
		device->in_size = k_keyboard_in_size;
		device->out_size = k_keyboard_out_size;
		device->node->set_type_index(device->type_index);
		device->node->attach_done(0);
		device->flags |= k_input_device_ready;
	}
	else
	{
		input_reject_attach(device);
	}
}

// Last step of a mouse: it was told its idle rate, and whether it has listened is not looked at. Makes the device ready; its reports are as
// large as a packet, but not larger than the type allows. Refuses it as input_keyboard_ready does.
// @retail 0x40a5ce
void __stdcall input_mouse_ready(s_request *, void *context)
{
	s_input_device *device = (s_input_device *)context;
	KeCancelTimer(&g_attach_timer);
	s_input_type *type = input_find_type(k_input_id_mouse, &device->type_index);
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
		device->flags |= k_input_device_ready;
	}
	else
	{
		input_reject_attach(device);
	}
}

// Begins to close the endpoints of an input device; a second call does nothing.
// @retail 0x40a66b
void __fastcall input_begin_close(s_input *input)
{
	if (!(input->flags & k_input_close_begun))
	{
		input->flags |= k_input_close_begun;
		input_close_next_endpoint((s_request *)&input->close_request, input);
	}
}

// An output report was sent, or has failed: tells the caller. If the output endpoint has halted, that is cleared first, for the next
// report; this one is not sent again.
// @retail 0x40a689
void __stdcall input_feedback_sent(s_request *request, void *context)
{
	s_feedback *feedback = (s_feedback *)context;
	s_input *input = feedback->input;
	s_input_device *device = input->device;
	if (input->flags & k_input_closed || device->flags & k_input_device_removed)
		request->status = k_usb_device_gone;
	if (request->status == k_usb_halted && request->function == k_usb_transfer)
	{
		SET_CONTROL(request, 0, 0, 0, 0, input_output_halt_cleared, feedback, k_setup_endpoint, k_clear_feature, k_feature_endpoint_halt, device->out_number, 0);
		device->node->send_request(request);
	}
	else
		input_feedback_done(request, feedback);
}

// Tells a keyboard or mouse to report only when something has changed: the idle rate 0. `done` is the next step.
__forceinline void set_idle(s_input_device *device, request_callback done)
{
	SET_CONTROL(&g_attach_request, 0, 0, 0, 1, done, device, k_setup_class | k_setup_interface, k_hid_set_idle, 0, device->interface_number, 0);
	input_start_attach_timer();
	device->node->send_request(&g_attach_request);
}

// The keyboard was asked to use the simple reports of the boot protocol; whether it does is not looked at. Tells it to report only
// changes.
// @retail 0x40a70d
void __stdcall input_set_keyboard_idle(s_request *, void *context)
{
	s_input_device *device = (s_input_device *)context;
	KeCancelTimer(&g_attach_timer);
	set_idle(device, input_keyboard_ready);
}

// Tells the mouse to report only changes.
// @retail 0x40a798
void __stdcall input_set_mouse_idle(s_request *, void *context)
{
	s_input_device *device = (s_input_device *)context;
	KeCancelTimer(&g_attach_timer);
	set_idle(device, input_mouse_ready);
}

// Driver detach: the device was taken out. If it is open, its type is told and its endpoints are closed, and the removal is complete when
// they are (input_close_next_endpoint); otherwise it is complete at once.
// @retail 0x40a823
void __stdcall input_detach(c_node *node)
{
	s_input_device *device = (s_input_device *)node->get_extension();
	device->flags |= k_input_device_removed;
	if (device->input != 0)
	{
		if (device->input->type->removed != 0)
			device->input->type->removed(device->input);
		input_begin_close(device->input);
	}
	else
		input_free(device);
}

// Closes an input device and waits until its endpoints are closed; if it was taken out, they may be closed already. Then the record of the
// open device is free for another one.
// @retail 0x40a85e
void __fastcall input_close(s_input *input)
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (input->type->close != 0)
		input->type->close(input);
	if (input->device != 0)
	{
		KEVENT event;
		input->flags |= k_input_closed;
		INIT_EVENT(&event, NotificationEvent, 0);
		input->closed = &event;
		input_begin_close(input);
		KfLowerIrql(irql);
		KeWaitForSingleObject(&event, Executive, KernelMode, 0, 0);
	}
	else
		KfLowerIrql(irql);
	input->type->free_count++;
	input->next = g_free_inputs;
	g_free_inputs = input;
}

// Sends an output report through the interrupt endpoint for that, or as a control request if it is not open: because the device has none, or
// because it was opened without k_polling_out_endpoint. Returns ERROR_IO_PENDING, or the reason why it cannot be sent. When it is sent,
// input_feedback_sent puts the result into feedback->status and signals the caller's event, if he gave one.
// @retail 0x40a8f2
dword __fastcall input_send_feedback(s_input *input, s_feedback *feedback)
{
	s_input_device *device = input->device;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (device != 0 && !(device->flags & k_input_device_removed))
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
			if (device->type->flags & k_input_type_bare_output)
				report = feedback->data;
			if (input->out_endpoint != 0)
				SET_TRANSFER(&feedback->request, input->out_endpoint, report, feedback->report[1], k_direction_out, 0, input_feedback_sent, feedback);
			else
				SET_CONTROL(&feedback->request, report, feedback->report[1], k_direction_out, 0, input_feedback_sent, feedback,
					k_setup_class | k_setup_interface, k_hid_set_report, k_hid_output_report | id, device->interface_number, feedback->report[1]);
			feedback->input = input;
			feedback->status = usb_win32_error(device->node->send_request(&feedback->request));
		}
	}
	else
		feedback->status = ERROR_DEVICE_NOT_CONNECTED;
	KfLowerIrql(irql);
	return feedback->status;
}

// The device has not given a descriptor of the console's own kind that makes sense: perhaps it is a standard keyboard or mouse. A keyboard
// is asked to use the boot protocol, a mouse goes on with its idle rate; everything else is refused.
// @retail 0x40aa20
void __stdcall input_try_keyboard_or_mouse(s_request *request, void *context)
{
	s_input_device *device = (s_input_device *)context;
	s_interface_descriptor *descriptor = (s_interface_descriptor *)device->node->get_interface_descriptor();
	if (descriptor->class_code == k_class_input && descriptor->protocol == k_protocol_keyboard)
	{
		SET_CONTROL(&g_attach_request, 0, 0, 0, 1, input_set_keyboard_idle, device, k_setup_class | k_setup_interface, k_hid_set_protocol,
			k_hid_boot_protocol, device->interface_number, 0);
		input_start_attach_timer();
		device->node->send_request(&g_attach_request);
	}
	else if (descriptor->class_code == k_class_input && descriptor->protocol == k_protocol_mouse)
	{
		input_start_attach_timer();
		input_set_mouse_idle(request, device);
	}
	else
	{
		input_reject_attach(device);
	}
}

// The descriptor of an input device has arrived: looks up its type and checks the sizes of the reports. A type that is not linked in or
// sizes that do not fit the endpoints are refused. If there was an error, or this is no such descriptor, input_try_keyboard_or_mouse goes on.
// @retail 0x40aafe
void __stdcall input_descriptor_read(s_request *request, void *context)
{
	KeCancelTimer(&g_attach_timer);
	if (request->status >= 0 && request->length >= k_descriptor_least && g_attach_descriptor.length >= k_descriptor_least
		&& g_attach_descriptor.type == k_descriptor_input && g_attach_descriptor.version != 0)
	{
		s_input_device *device = (s_input_device *)context;
		device->type = input_find_type(g_attach_descriptor.id, &device->type_index);
		device->subtype = g_attach_descriptor.subtype;
		device->in_size = g_attach_descriptor.in_size;
		device->out_size = g_attach_descriptor.out_size;
		if (device->type != 0 && g_attach_descriptor.in_size >= k_input_header_size && g_attach_descriptor.in_size <= k_input_report_most
			&& device->in_size <= device->in_packet
			&& (device->out_number == 0 || device->out_size <= device->out_packet))
		{
			device->node->set_type_index(device->type_index);
			device->node->attach_done(0);
			device->flags |= k_input_device_ready;
		}
		else
		{
			input_reject_attach(device);
		}
	}
	else
		input_try_keyboard_or_mouse(request, context);
}

// Opens the device of a type at a port, reads its first report and, with k_polling_automatic, starts to poll. Returns a Win32 error, 0 if all
// is well: ERROR_DEVICE_NOT_CONNECTED, ERROR_SHARING_VIOLATION if the device is open already, ERROR_OUTOFMEMORY if as many are open as
// the title asked for. After a failure `out` is 0 and everything is closed again. If only the first report does not come, the data
// stays as the type has it.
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
	input->flags = input->flags & ~(k_input_polls | k_input_new_data) | (polling->flags & k_polling_automatic) << 3;    // to k_input_polls
	device->input = input;
	failed = 1;
	long status;
	status = input_open_endpoints(input, polling);
	if (status >= 0)
	{
		if (type->open != 0)
			status = type->open(input) ? 0 : k_usb_no_memory;
		if (status >= 0)
		{
			memcpy(input->report_data, type->in->initial, type->in->size);
			memcpy(input->data, input->report_data, sizeof(input->data));
			if (!(type->flags & k_input_type_no_first_report))
			{
				KEVENT event;
				INIT_EVENT(&event, SynchronizationEvent, 0);
				dword size = device->in_size;
				SET_CONTROL(&input->request, input->report, size, k_direction_in, 1, input_set_event_when_done, &event,
					k_setup_in | k_setup_class | k_setup_interface, k_hid_get_report, k_hid_input_report, device->interface_number, (word)size);
				device->node->send_request(&input->request);
				KfLowerIrql(irql);
				input_wait_for_request(device->node, &input->request, &event);
				irql = KeRaiseIrqlToDpcLevel();
				if (input->device == 0 || device->flags & k_input_device_removed)
				{
					result = ERROR_DEVICE_NOT_CONNECTED;
					goto done;
				}
				if (input->request.status >= 0)
					type->new_data(input);
			}
			SET_TRANSFER(&input->request, input->in_endpoint, input->report, device->in_size, k_direction_in, 1, input_report_done, input);
			device->errors = 0;
			if (input->flags & k_input_polls)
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

// Driver attach: takes a free place and asks the new device for its descriptor. Refuses it if there is no place. The device must have an
// interrupt endpoint for its reports: that is not checked.
// @retail 0x40ae42
void __stdcall input_attach(c_node *node)
{
	byte index = 0;
	if (g_input_devices_used < g_input_device_count)
	{
		while (g_input_devices[index].flags & k_input_device_used)
			index++;
		g_input_devices_used++;
		s_input_device *device = &g_input_devices[index];
		g_attach_index = index;
		node->set_extension(device);
		device->node = node;
		device->flags = device->flags & ~(k_input_device_removed | 4 | k_input_device_ready) | k_input_device_used;     // 4 is not used
		device->interface_number = node->interface_number();
		device->input = 0;
		s_endpoint_descriptor *descriptor = (s_endpoint_descriptor *)node->find_endpoint(k_endpoint_interrupt, 1, 0);
		device->in_number = descriptor->address;
		device->in_packet = (byte)descriptor->packet_size;
		descriptor = (s_endpoint_descriptor *)node->find_endpoint(k_endpoint_interrupt, 0, 0);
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
		SET_CONTROL(&g_attach_request, &g_attach_descriptor, sizeof(g_attach_descriptor), k_direction_in, 1, input_descriptor_read, device,
			k_setup_in | k_setup_vendor | k_setup_interface, k_get_descriptor, DESCRIPTOR_VALUE(k_descriptor_input), device->interface_number, sizeof(g_attach_descriptor));
		KeInitializeDpc(&g_attach_timer_dpc, input_attach_timed_out, node);
		input_start_attach_timer();
		node->send_request(&g_attach_request);
	}
	else
		node->attach_done(k_usb_no_memory);
}
