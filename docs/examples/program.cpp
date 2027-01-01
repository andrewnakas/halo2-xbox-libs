#include "message.h"
#include "xpp_lib.h"
#include "usb_console.h"

extern "C" s_device_type XDEVICE_TYPE_GAMEPAD_TABLE;  // Its address asks for gamepads.
extern "C" void XInitDevices(dword, s_preallocation *);
extern "C" s_input *XInputOpen(s_device_type *, dword, dword, s_polling *);
extern "C" dword XInputGetState(s_input *, s_state *);
extern "C" void XInputClose(s_input *);

int main()
{
	s_preallocation wanted = { &XDEVICE_TYPE_GAMEPAD_TABLE, 1 };
	gamepads_start();
	XInitDevices(1, &wanted);
	gamepad_plug(0, true);
	gamepads_pass_time(500);  // Allow time for USB detection.

	static s_input *pad;
	gamepads_wait_for([](void *) { pad = XInputOpen(&XDEVICE_TYPE_GAMEPAD_TABLE, 0, 0, 0); }, 0);
	if (!pad)
		give_up("Cannot open gamepad on port 0");
	s_gamepad_data press = { 0, 0, { 200 }, { -4000 } };
	gamepad_press(0, &press);
	gamepads_pass_time(16);   // The driver polls every 8 ms.
	s_state state;
	dword error = XInputGetState(pad, &state);
	gamepads_wait_for([](void *) { XInputClose(pad); }, 0);
	if (error)
		give_up("Cannot read gamepad state");
	s_gamepad_data data;
	memcpy(&data, state.data, sizeof data);
	printf("A %d, left stick x %d\n", data.analog[0], data.sticks[0]);
}
