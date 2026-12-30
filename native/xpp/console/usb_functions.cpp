// The functions of the USB library that the test can name: those that the game, the voice library and the kernel call.
#include "xl.h"
#include "xpp_lib.h"
#include "console.h"

struct s_capabilities;
struct s_wave_format;
extern "C"
{
	void __stdcall XInitDevices(dword count, s_preallocation *types);
	long __stdcall XGetDeviceChanges(s_device_type *type, dword *insertions, dword *removals);
	s_input *__stdcall XInputOpen(s_device_type *device_type, dword port, dword socket_index, s_polling *polling);
	void __stdcall XInputClose(s_input *input);
	dword __stdcall XInputGetCapabilities(s_input *input, s_capabilities *capabilities);
	dword __stdcall XInputGetState(s_input *input, s_state *state);
	dword __stdcall XInputSetState(s_input *input, s_feedback *feedback);
}
dword __stdcall input_get_devices(s_device_type *type, dword *previous, dword *exchanged);
dword __stdcall memory_unit_read_header(dword port, dword socket_index, void *to, dword offset, dword length);
long __stdcall headset_open(s_device_type *type, dword port, dword count, const s_wave_format *format, packet_function callback, void *context, c_media_object **out);

// The methods of an open microphone or headphone, with the object in front as on the console
static long get_info(c_communicator *voice, s_media_info *info) { return voice->get_info(info); }
static long get_status(c_communicator *voice, dword *status) { return voice->get_status(status); }
static long add_packet(c_communicator *voice, const s_media_packet *in, const s_media_packet *out) { return voice->add_packet(in, out); }
static long flush(c_communicator *voice) { return voice->flush(); }
static long end_after_packets(c_communicator *voice) { return voice->end_after_packets(); }
static dword add_reference(c_communicator *voice) { return voice->add_reference(); }
static dword release(c_communicator *voice) { return voice->release(); }
#define METHOD(name) FUNCTION_CALLED("c_communicator::" #name, name)

static const s_function k_functions[] = {
	FUNCTION(XInitDevices), FUNCTION(XGetDeviceChanges), FUNCTION(input_get_devices),
	FUNCTION(XInputOpen), FUNCTION(XInputClose), FUNCTION(XInputGetCapabilities), FUNCTION(XInputGetState), FUNCTION(XInputSetState),
	FUNCTION(memory_unit_mount), FUNCTION(memory_unit_unmount), FUNCTION(memory_unit_device), FUNCTION(memory_unit_read_header),
	FUNCTION(headset_open), METHOD(get_info), METHOD(get_status), METHOD(add_packet), METHOD(flush), METHOD(end_after_packets), METHOD(add_reference),
	METHOD(release),
};
KNOWN_FUNCTIONS(k_functions)

// The library cuts some memory into pieces itself. With 64 bits the test has to know where each lies and what is in it, because a record is longer there than
// on the console. So the linker calls this function in place of usb_allocate_at_start (`asked` in native/build.py).
extern "C"
{
	void *__real_usb_allocate_at_start(dword size, dword tag);
	void *__wrap_usb_allocate_at_start(dword size, dword tag)
	{
		void *memory = __real_usb_allocate_at_start(size, tag);
		if (sizeof(void *) == 8)
			ask("usb_has_allocated", memory, size, tag);
		return memory;
	}
}
