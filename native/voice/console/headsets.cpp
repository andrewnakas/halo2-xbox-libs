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

// This one belongs to a codec, like those in codecs.cpp. It says its parameters, because two of them are words: a call leaves the rest of their places undefined.
HRESULT __stdcall speech_encoder_init_format(s_wma_format *format, DWORD samples_per_second, word channels, DWORD bytes_per_second, word buffer_packets, int mode)
{
	return ask("speech_encoder_init_format", format, samples_per_second, channels, bytes_per_second, buffer_packets, mode);
}

// ---- for native/layouts.py, which with 64 bits asks the compiler what a function gets. The compiler says so of a function that is called or defined in a file.
// Nobody calls these two

// The engine only hands on the addresses of these two functions of a codec.
__attribute__((used)) static HRESULT call_both(void *codec, byte *data, DWORD *count, __int64 *time)
{
	return speech_decoder_decode(codec, data, *count, count, 0, *time, count) | speech_decoder_get_samples(codec, count, data, *count, count, time);
}

// The packets go to methods of a headset and of a stream, and these are functions of the test.
__attribute__((used)) static const void *data_of(const s_media_packet *packet) { return packet->data; }
