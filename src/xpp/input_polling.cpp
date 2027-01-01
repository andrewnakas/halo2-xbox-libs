// Input devices: attaching, opening, polling, feedback, closing. There are three ways in:
//   input_attach          a device was put in. It is asked for its descriptor, or tried as a standard keyboard or mouse
//   input_open_at         the title opens it. From then on input_report_done takes each report and hands it to the function of the type,
//                         input_new_gamepad_data or input_new_data. XInputGetState gives the title the newest data
//   input_send_feedback   the title sends a report to it. input_feedback_sent tells the title the result
// input_close closes an open device for the title. input_detach closes its endpoints when it is taken out.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"
#include "layout_checks.h"

#pragma pack(push, 1)
// The descriptor of the console's own input devices.
struct s_input_descriptor
{
	byte length;                  // 0x0
	byte type;                    // 0x1: k_descriptor_input
	word version;                 // 0x2
	byte id;                      // 0x4: as in s_input_type
	byte subtype;                 // 0x5
	byte in_size;                 // 0x6: bytes of a report from the device, with its header
	byte out_size;                // 0x7: the same of a report to it
	word optional_tail[4];        // The driver accepts a descriptor without these last eight bytes.
};
CHECK_SIZE(s_input_descriptor, 0x10);
#pragma pack(pop)

#define k_attach_time MILLISECONDS(5000)  // what a device has for each answer while it is being attached
#define k_request_time MILLISECONDS(50)   // what an open one has for a request that somebody waits for
#define k_descriptor_least 8              // bytes of an s_input_descriptor that must have come

#define k_keyboard_in_size 8              // bytes of the reports of the boot protocol: the keys, and the lights
#define k_keyboard_out_size 1
#define k_hid_boot_protocol 0

// The data of a gamepad: two bytes with a bit for each digital button, then a byte for each of eight analog buttons, then the sticks.
#define k_gamepad_buttons_at 2            // where the analog buttons begin
#define k_gamepad_button_count 8
#define k_gamepad_button_least 0x20       // an analog button with less does not count as pressed
#define k_gamepad_digital_buttons 0x3f    // the digital buttons of the first byte that count as use of the gamepad

// Only one device is being attached at a time.
extern s_input_descriptor g_attach_descriptor;
extern s_request g_attach_request;
extern byte g_attach_index;               // the number of its record; nothing reads it
extern KDPC g_attach_timer_dpc;

void __stdcall input_halt_cleared(s_request *request, void *context);

// Gives the title the newest data of an input device. Returns 0, or ERROR_DEVICE_NOT_CONNECTED if the device was taken out; then
// the title gets the last data that came. For a type with k_input_type_no_state nothing is copied, and the result is
// ERROR_INVALID_PARAMETER.
// @retail 0x409b6c
extern "C" dword __stdcall XInputGetState(s_input *input, s_state *state)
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
		state->packet_number = input->packet_number;
		input->flags &= ~k_input_new_data;
		memcpy(state->data, input->data, input->type->in->size);
		result = error;
	}
	KfLowerIrql(irql);
	return result;
}

// Sends a report of the title to an input device. The title has put its data into feedback->data, for example the speeds of a
// gamepad's motors. Returns ERROR_INVALID_PARAMETER for a type with k_input_type_no_output, else what input_send_feedback returns;
// how long `feedback` has to stay in memory is said there, too. As in the original the type of the remote control lacks that flag though it
// has no output report: for it a null pointer is used.
// @retail 0x409bdf
extern "C" dword __stdcall XInputSetState(s_input *input, s_feedback *feedback)
{
	if (input->type->flags & k_input_type_no_output)
		return ERROR_INVALID_PARAMETER;
	feedback->report_header[0] = 0;       // its number
	feedback->report_header[1] = input->type->out->size + k_input_header_size;
	return input_send_feedback(input, feedback);
}

// Gives the device that is being attached five seconds to answer. After that input_attach_timed_out cancels the request.
// @retail 0x40a082
void __fastcall input_start_attach_timer()
{
	start_timer(&g_attach_timer, -k_attach_time, &g_attach_timer_dpc);
}

// Cancels the request of the device that is being attached, which has taken too long.
// @retail 0x40a09d
void __stdcall input_attach_timed_out(KDPC *, void *context, void *, void *)
{
	((c_node *)context)->cancel_request(&g_attach_request);
}

// Ends the removal of a device: frees its record and tells the enumeration.
// @retail 0x40a0ae
void __fastcall input_free_device(s_input_device *device)
{
	device->node->set_extension(0);
	device->node->detach_done();
	device->node = 0;
	device->flags &= ~k_input_device_used;
	g_input_devices_used--;
}

// Finds the device of a type in a slot that is attached and still there, whether it is open or not. Returns 0 if there is none.
// @retail 0x40a0d1
s_input_device *__fastcall input_find_device(s_input_type *type, dword slot)
{
	s_input_device *result = 0;
	for (byte i = 0; i < g_input_device_count; i++)
	{
		if (g_input_devices[i].flags & k_input_device_used && g_input_devices[i].node->get_slot() == slot && g_input_devices[i].type == type
			&& g_input_devices[i].flags & k_input_device_ready && !(g_input_devices[i].flags & k_input_device_removed))
			result = &g_input_devices[i];
	}
	return result;
}

// Opens the endpoints of a device: the control endpoint, the interrupt endpoint for reports from the device, and the one for
// reports to it if `polling` asks for that and the device has one. Returns 0, or the status of the first one that cannot be
// opened. Those that are open by then stay open; the caller closes them with input_close.
// @retail 0x40a13b
long __fastcall input_open_endpoints(s_input *input, s_polling *polling)
{
	s_input_device *device = input->device;
	SET_OPEN_CONTROL(&input->request);
	long status = device->node->send_request(&input->request);
	if (status >= 0)
	{
		input->flags |= k_input_control_open;
		SET_OPEN(&input->request, device->in_endpoint_address, k_endpoint_interrupt, polling->in_interval, k_input_report_most);
		status = device->node->send_request(&input->request);
		if (status >= 0)
		{
			input->in_endpoint = input->request.endpoint;
			if (polling->flags & k_polling_out_endpoint && device->out_endpoint_address != 0)
			{
				SET_OPEN(&input->request, device->out_endpoint_address, k_endpoint_interrupt, polling->out_interval, k_input_report_most);
				status = device->node->send_request(&input->request);
				if (status >= 0)
					input->out_endpoint = input->request.endpoint;
			}
		}
	}
	return status;
}

// Closes one endpoint; when it is closed this is called again for the next one. When none is left, the device and its open
// record forget each other, and those who wait for that are told: the enumeration if the device was taken out, and the thread in
// input_close.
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
			input_free_device(device);
		if (input->flags & k_input_closed)
			KeSetEvent(input->closed, 0, 0);
		return;
	}
	node->send_request(request);
}

// Takes a report from the device: hands it to the function of the type and, with k_input_polls, asks for the next one. After an
// error the device is told to clear the halt of the endpoint, but the fourth error in a row resets the device. Does nothing if
// the title is closing the device or if it was taken out.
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
		input->packet_number++;
		input->unused_4 = 0;
		request->length = device->in_size;
		if (input->flags & k_input_polls)
			device->node->send_request(request);
	}
	else
	{
		SET_CONTROL_NO_DATA(request, input_halt_cleared, input, k_setup_endpoint, k_clear_feature, k_feature_endpoint_halt, device->in_endpoint_address);
		device->errors++;
		if (device->errors == k_input_failed_polls)
			device->node->reset_device();
		else
			device->node->send_request(request);
	}
}

// Fills in the transfer for the next report of a device, whose end calls input_report_done.
__forceinline void set_report_transfer(s_input *input, s_input_device *device)
{
	SET_TRANSFER(&input->request, input->in_endpoint, input->report_header, device->in_size, k_direction_in, k_may_be_short,
		input_report_done, input);
}

// Polls again when the device has cleared the halt of the endpoint. If it has not, the device is reset. Does nothing if the
// title is closing the device or if it was taken out.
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
		set_report_transfer(input, device);
		device->node->send_request(request);     // which is input->request
	}
	else
		device->node->reset_device();
}

// Takes over the data of a gamepad's report. An analog button below k_gamepad_button_least becomes 0. A report with an analog
// button at or above that threshold or one of k_gamepad_digital_buttons pressed resets the power-down timer. The sticks do
// not count. A report shorter than its header leaves the data alone.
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

// Takes over the data of a report as it is. Each report keeps the console from switching itself off for a while. The length
// of the report is not tested here.
// @retail 0x40a42f
void __fastcall input_new_data(s_input *input)
{
	memcpy(input->data, input->report_data, input->request.length - k_input_header_size);
	XAutoPowerDownResetTimer();
}

// Tells the title how a report to the device has ended: puts 0 or the error into feedback->status and signals the event, if there
// is one.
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

// Ends a report that has halted the output endpoint, after the device was told to clear the halt. If the device has cleared it,
// this clears it on our side, too. The report has failed in any case: with k_usb_halted, or with k_usb_device_gone if the device
// was closed or taken out meanwhile.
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

// Signals the event that was given as the context. This is the callback of requests for which somebody waits; the status of the
// request tells how it has ended.
// @retail 0x40a4e6
void __stdcall input_set_event_when_done(s_request *, void *event)
{
	KeSetEvent((KEVENT *)event, 0, 0);
}

// Waits for a request whose callback signals `event`. After 50 ms it cancels the request and waits for the end of that. The status
// of the request tells how it has ended.
// @retail 0x40a4f7
void __fastcall input_wait_for_request(c_node *node, s_request *request, KEVENT *event)
{
	LARGE_INTEGER timeout;
	timeout.QuadPart = -k_request_time;
	if (KeWaitForSingleObject(event, Executive, KernelMode, 0, &timeout) == STATUS_TIMEOUT)
	{
		node->cancel_request(request);
		KeWaitForSingleObject(event, Executive, KernelMode, 0, 0);
	}
}

// Accepts a new device, which may be opened from now on.
__forceinline void input_accept_attach(s_input_device *device)
{
	device->node->set_type_index(device->type_index);
	device->node->attach_done(0);
	device->flags |= k_input_device_ready;
}

// Refuses a new device and frees its record.
__forceinline void input_reject_attach(s_input_device *device)
{
	c_node *node = device->node;
	device->node = 0;
	device->flags &= ~k_input_device_used;
	g_input_devices_used--;
	node->set_extension(0);
	node->attach_done(k_usb_not_supported);
}

// Finds the type with this number for a new device. True if the title has linked it in and there is none in this slot yet.
#define FIND_FREE_TYPE(type, device, id) \
	((type = input_find_type_by_id(id, &(device)->type_index)) != 0 && input_find_device(type, (device)->node->get_slot()) == 0)

// Accepts a keyboard, with reports of fixed sizes. Refuses it if the title has no keyboards linked in, or if there is one in this
// slot already. This is the callback of the order that sets the idle rate; whether that has worked makes no difference.
// @retail 0x40a544
void __stdcall input_keyboard_ready(s_request *, void *context)
{
	s_input_device *device = (s_input_device *)context;
	KeCancelTimer(&g_attach_timer);
	s_input_type *type;
	if (FIND_FREE_TYPE(type, device, k_input_id_keyboard))
	{
		device->subtype = 0;
		device->type = type;
		device->in_size = k_keyboard_in_size;
		device->out_size = k_keyboard_out_size;
		input_accept_attach(device);
	}
	else
		input_reject_attach(device);
}

// Accepts a mouse. Its reports are as large as a packet of its endpoint, but no larger than those of the type. Refuses it if the
// title has no mice linked in, or if there is one in this slot already. This is the callback of the order that sets the idle
// rate; whether that has worked makes no difference.
// @retail 0x40a5ce
void __stdcall input_mouse_ready(s_request *, void *context)
{
	s_input_device *device = (s_input_device *)context;
	KeCancelTimer(&g_attach_timer);
	s_input_type *type;
	if (FIND_FREE_TYPE(type, device, k_input_id_mouse))
	{
		device->type = type;
		device->subtype = 0;
		byte size = type->in->size;
		if (device->in_packet < size)
			device->in_size = device->in_packet;
		else
			device->in_size = size;
		device->out_size = 0;
		input_accept_attach(device);
	}
	else
		input_reject_attach(device);
}

// Begins to close the endpoints of an open input device. Does nothing if that has begun already.
// @retail 0x40a66b
void __fastcall input_begin_close(s_input *input)
{
	if (!(input->flags & k_input_close_begun))
	{
		input->flags |= k_input_close_begun;
		input_close_next_endpoint((s_request *)&input->close_request, input);
	}
}

// Tells the title that a report was sent to the device, or that it has failed. If it has halted the output endpoint, the device
// is first told to clear the halt, for the next report; this one is not sent again.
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
		SET_CONTROL_NO_DATA(request, input_output_halt_cleared, feedback, k_setup_endpoint, k_clear_feature, k_feature_endpoint_halt,
			device->out_endpoint_address);
		device->node->send_request(request);
	}
	else
		input_feedback_done(request, feedback);
}

// Tells a keyboard or mouse to report only when something has changed: the idle rate 0. `done` is the next step.
__forceinline void set_idle(s_input_device *device, request_callback done)
{
	SET_CONTROL(&g_attach_request, 0, 0, 0, k_may_be_short, done, device, k_setup_class | k_setup_interface, k_hid_set_idle, 0, device->interface_number, 0);
	input_start_attach_timer();
	device->node->send_request(&g_attach_request);
}

// Tells a keyboard to report only changes. This is the callback of the order to use the boot protocol; whether that has worked
// makes no difference.
// @retail 0x40a70d
void __stdcall input_set_keyboard_idle(s_request *, void *context)
{
	s_input_device *device = (s_input_device *)context;
	KeCancelTimer(&g_attach_timer);
	set_idle(device, input_keyboard_ready);
}

// Tells a mouse to report only changes. input_try_keyboard_or_mouse calls this directly, and not as a callback.
// @retail 0x40a798
void __stdcall input_set_mouse_idle(s_request *, void *context)
{
	s_input_device *device = (s_input_device *)context;
	KeCancelTimer(&g_attach_timer);
	set_idle(device, input_mouse_ready);
}

// Takes back an input device that was taken out (driver detach). If it is open, its type is told, if that has a function `removed`, and
// the endpoints are closed; then input_close_next_endpoint ends the removal. Otherwise the removal ends here.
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
		input_free_device(device);
}

// Closes an open input device for the title and waits until its endpoints are closed. If the device was taken out, that may have
// happened already. Then the record is free for another device.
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

// Sends a report to an input device, through the output endpoint if that is open, else through the control endpoint. Returns
// ERROR_IO_PENDING while the report is under way; `feedback` must stay in memory until feedback->status becomes something else.
// input_feedback_done puts the result there before it signals the event, if any. An invalid event handle is cleared.
// Returns another Win32 error if the report cannot be sent. ERROR_NOT_SUPPORTED means the device takes none and
// ERROR_DEVICE_NOT_CONNECTED means the device is absent. Neither signals the event. The callback handles USB errors.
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
			// The report: number, size, data. With the number 0 it may be no larger than the device takes.
			byte *report = feedback->report_header;
			byte id = *report;
			if (id == 0 && device->out_size < feedback->report_header[1])
				feedback->report_header[1] = device->out_size;
			if (device->type->flags & k_input_type_bare_output)
				report = feedback->data;
			if (input->out_endpoint != 0)
				SET_TRANSFER(&feedback->request, input->out_endpoint, report, feedback->report_header[1], k_direction_out, k_all_or_error,
					input_feedback_sent, feedback);
			else
				SET_CONTROL(&feedback->request, report, feedback->report_header[1], k_direction_out, k_all_or_error,
					input_feedback_sent, feedback,
					k_setup_class | k_setup_interface, k_hid_set_report, k_hid_output_report | id, device->interface_number, feedback->report_header[1]);
			feedback->input = input;
			feedback->status = usb_win32_error(device->node->send_request(&feedback->request));
		}
	}
	else
		feedback->status = ERROR_DEVICE_NOT_CONNECTED;
	KfLowerIrql(irql);
	return feedback->status;
}

// Tries a device as a standard keyboard or mouse, after the request for a descriptor of the console's own kind has brought none that
// is good, or has failed. A keyboard is told to use the simple reports of the boot protocol; a mouse goes on with
// input_set_mouse_idle at once. Any other device is refused.
// @retail 0x40aa20
void __stdcall input_try_keyboard_or_mouse(s_request *request, void *context)
{
	s_input_device *device = (s_input_device *)context;
	s_interface_descriptor *descriptor = (s_interface_descriptor *)device->node->get_interface_descriptor();
	if (descriptor->class_code == k_class_input && descriptor->protocol == k_protocol_keyboard)
	{
		SET_CONTROL(&g_attach_request, 0, 0, 0, k_may_be_short, input_set_keyboard_idle, device, k_setup_class | k_setup_interface, k_hid_set_protocol,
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
		input_reject_attach(device);
}

// Accepts a linked type if the input size is in range and each interrupt endpoint can carry its report. Otherwise refuses it.
// If the descriptor request fails or the descriptor header is invalid, input_try_keyboard_or_mouse goes on.
// @retail 0x40aafe
void __stdcall input_descriptor_read(s_request *request, void *context)
{
	KeCancelTimer(&g_attach_timer);
	if (request->status >= 0 && request->length >= k_descriptor_least && g_attach_descriptor.length >= k_descriptor_least
		&& g_attach_descriptor.type == k_descriptor_input && g_attach_descriptor.version != 0)
	{
		s_input_device *device = (s_input_device *)context;
		device->type = input_find_type_by_id(g_attach_descriptor.id, &device->type_index);
		device->subtype = g_attach_descriptor.subtype;
		device->in_size = g_attach_descriptor.in_size;
		device->out_size = g_attach_descriptor.out_size;
		if (device->type != 0 && g_attach_descriptor.in_size >= k_input_header_size && g_attach_descriptor.in_size <= k_input_report_most
			&& device->in_size <= device->in_packet
			&& (device->out_endpoint_address == 0 || device->out_size <= device->out_packet))
		{
			input_accept_attach(device);
		}
		else
			input_reject_attach(device);
	}
	else
		input_try_keyboard_or_mouse(request, context);
}

// Takes a free record for an open device and clears it. There must be one, see s_input_type::free_count.
__forceinline s_input *input_take()
{
	s_input *input = g_free_inputs;
	g_free_inputs = input->next;
	memset(input, 0, sizeof(*input));
	return input;
}

// Opens the device of a type in a slot, asks for its first report and, with k_polling_automatic, starts to poll it. If the request for
// the first report fails, or the type has k_input_type_no_first_report, the first data is that of the type; this is no failure.
// Returns 0 or a Win32 error: ERROR_DEVICE_NOT_CONNECTED if there is none or if it is taken out meanwhile, ERROR_SHARING_VIOLATION if it
// is open already, ERROR_OUTOFMEMORY if the title has as many open as it asked for or the function `open` of the type has failed, or the
// error of an endpoint. After a failure `out` is 0 and everything is closed again.
// @retail 0x40abf2
dword __fastcall input_open_at(s_input_type *type, dword slot, s_input **out, s_polling *polling)
{
	dword result = 0;
	long must_close = 0;                  // there is something to close if the opening fails
	s_input *input;
	*out = 0;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	// the device
	s_input_device *device = input_find_device(type, slot);
	if (device == 0)
	{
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
	// a record for it
	type->free_count--;
	input = input_take();
	input->device = device;
	input->type = type;
	input->flags = input->flags & ~(k_input_polls | k_input_new_data) | (polling->flags & k_polling_automatic) << 3;    // makes k_input_polls of it
	device->input = input;
	must_close = 1;
	// the endpoints
	long status;
	status = input_open_endpoints(input, polling);
	if (status >= 0)
	{
		if (type->open != 0)
			status = type->open(input) ? 0 : k_usb_no_memory;
		if (status >= 0)
		{
			// the first data: that of the type, then that of the device, if it answers
			memcpy(input->report_data, type->in->initial, type->in->size);
			memcpy(input->data, input->report_data, sizeof(input->data));
			if (!(type->flags & k_input_type_no_first_report))
			{
				KEVENT event;
				INIT_EVENT(&event, SynchronizationEvent, 0);
				dword size = device->in_size;
				SET_CONTROL(&input->request, input->report_header, size, k_direction_in, k_may_be_short, input_set_event_when_done, &event,
					k_setup_in | k_setup_class | k_setup_interface, k_hid_get_report, k_hid_input_report, device->interface_number, (word)size);
				if (!input_send_and_wait(input, device, &input->request, &event, &irql))
				{
					result = ERROR_DEVICE_NOT_CONNECTED;
					goto done;
				}
				if (input->request.status >= 0)
					type->new_data(input);
			}
			// the polling
			set_report_transfer(input, device);
			device->errors = 0;
			if (input->flags & k_input_polls)
				device->node->send_request(&input->request);
			must_close = 0;
			*out = input;
			goto done;
		}
	}
	result = usb_win32_error(status);
done:               // On failure close any partially opened device after lowering the interrupt level.
	KfLowerIrql(irql);
	if (must_close)
		input_close(input);
	return result;
}

// Takes a free record for a new input device and asks the device for its descriptor (driver attach). Refuses the device if all
// records are used. It does not check that the device has an interrupt endpoint for its reports; without one it uses a null pointer.
// @retail 0x40ae42
void __stdcall input_attach(c_node *node)
{
	byte index = 0;
	if (g_input_devices_used < g_input_device_count)
	{
		// a free record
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
		// the endpoints for reports from the device, and for those to it if it has one
		s_endpoint_descriptor *descriptor = (s_endpoint_descriptor *)node->find_endpoint(k_endpoint_interrupt, 1, 0);
		device->in_endpoint_address = descriptor->address;
		device->in_packet = (byte)descriptor->packet_size;
		descriptor = (s_endpoint_descriptor *)node->find_endpoint(k_endpoint_interrupt, 0, 0);
		if (descriptor != 0)
		{
			device->out_endpoint_address = descriptor->address;
			device->out_packet = (byte)descriptor->packet_size;
		}
		else
		{
			device->out_endpoint_address = 0;
			device->out_packet = 0;
		}
		// asks for the descriptor; input_descriptor_read goes on
		SET_CONTROL(&g_attach_request, &g_attach_descriptor, sizeof(g_attach_descriptor), k_direction_in, k_may_be_short,
			input_descriptor_read, device,
			k_setup_in | k_setup_vendor | k_setup_interface, k_get_descriptor, DESCRIPTOR_VALUE(k_descriptor_input), device->interface_number,
				sizeof(g_attach_descriptor));
		KeInitializeDpc(&g_attach_timer_dpc, input_attach_timed_out, node);
		input_start_attach_timer();
		node->send_request(&g_attach_request);
	}
	else
		node->attach_done(k_usb_no_memory);
}
