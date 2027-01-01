// What the USB library calls of other libraries and of the game. Here each asks the test, see native/xpp/tests/usb_console.py.
#include "console.h"
#include "media_objects.h"

extern "C"
{
	void __stdcall XAutoPowerDownResetTimer() { ask("XAutoPowerDownResetTimer"); }
	void __stdcall SetLastError(dword error) { ask("SetLastError", error); }
	void *__stdcall XMemAlloc(dword size, dword attributes) { return (void *)ask("XMemAlloc", size, attributes); }
	void __stdcall XMemFree(void *memory, dword attributes) { ask("XMemFree", memory, attributes); }
}

void __stdcall sound_packet_begin(const s_media_packet *packet) { ask("sound_packet_begin", packet); }

void __stdcall sound_packet_finish(const s_media_packet *packet, dword done, packet_function callback, void *context, dword status)
{
	ask("sound_packet_finish", packet, done, callback, context, status);
}
