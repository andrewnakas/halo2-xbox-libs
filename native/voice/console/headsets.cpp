// What the voice engine calls of the input library: its headsets. Each asks the test, see native/voice/tests/headsets.py.
#include "console.h"
#include "xhv_lib.h"

DWORD __stdcall input_get_devices(s_device_type *type, DWORD *taken_out, DWORD *put_in)
{
	return ask("input_get_devices", type, taken_out, put_in);
}

HRESULT __stdcall headset_open(s_device_type *type, DWORD port, DWORD packet_count, const s_wave_format *format, packet_function callback, void *context,
	c_media_object **out)
{
	return ask("headset_open", type, port, packet_count, format, callback, context, out);
}
