// The variables that src/xpp only declares, for whoever uses the library outside of the console. Their values in the original are in the executable. Here most
// begin empty; the tables of the drivers follow from the functions that use them and from the public descriptions of USB; and the numbers that begin with k_our_
// are a choice of ours. Begin with the drivers at the end.
#include "xl.h"
#include "xpp_lib.h"
#include "device_types.h"

// ---- what begins empty

byte g_controller_count, g_more_hubs;
c_nodes g_usb_nodes;
s_host_globals g_host_memory;
dword g_interrupt_count;

byte g_hub_descriptors[0x30] __attribute__((aligned(4)));               // u_hub_descriptors in usb_hub.cpp
s_hub *g_hubs, *g_new_hub;
word g_hub_count, g_hubs_used;
s_request g_hub_port_request;
c_node *g_hub_port_device;
KTIMER g_hub_timer;
KDPC g_hub_timer_dpc;
dword g_hub_timer_purpose;

long g_input_started;
word g_input_device_count, g_input_devices_used;
s_input_device *g_input_devices;
s_input *g_free_inputs;
byte g_attach_descriptor[0x10] __attribute__((aligned(4)));             // s_input_descriptor in input_polling.cpp
s_request g_attach_request;
byte g_attach_index;
KTIMER g_attach_timer;
KDPC g_attach_timer_dpc;

s_unit_globals g_unit_globals;
dword g_mounted_units;
RTL_CRITICAL_SECTION g_mount_lock;                 // your program makes it with RtlInitializeCriticalSection, before the first call for a memory unit

long g_communicators_started;
word g_headphones_left, g_microphones_left;
s_voice_stream *g_free_voice_streams;
byte g_headset_rates[4], g_headset_open_counts[4];

// by the addresses of these a program names the kinds of devices
extern "C" { s_device_type XDEVICE_TYPE_GAMEPAD_TABLE; }
s_device_type XDEVICE_TYPE_MEMORY_UNIT_TABLE, XDEVICE_TYPE_VOICE_MICROPHONE_TABLE, XDEVICE_TYPE_VOICE_HEADPHONE_TABLE, g_wide_microphone_type;

// ---- a choice of ours. The test gives the original the same numbers: OUR_CHOICE in native/xpp/tests/usb_console.py

enum
{
	k_our_gamepad_kind = 0x21,        // s_input_type::id. A real gamepad says its own number in its descriptor: for one of these put it here
	k_our_headset_class = 0xe1,       // of the interfaces of a headset; k_our_headset_class + 1 is the second one. A real headset says its own here, too
	k_our_gamepad_interval = 4,       // a gamepad is asked every so many milliseconds, if the program names no other time
	k_our_control_descriptors = 14,   // what the largest request of an input device may take
	k_our_bulk_descriptors = 48,      // and what the requests of one memory unit that run at once
	k_our_ring = 4,                   // buffers of sound for each direction of a headset
	k_our_start_bytes = 0xf00,        // of the first page of memory, for usb_allocate_at_start
};
dword g_start_page_left = k_our_start_bytes;

// What each kind of device needs of USB. The start of its driver puts in how many of them there may be.
s_need g_input_need = { k_need_at_port, 0, 0, 1, 0, 2, k_our_control_descriptors };              // reports come through one endpoint and go through the other
s_need g_memory_unit_need = { k_need_two_sockets, 0, 0, 1, 2, 0, 0, k_our_bulk_descriptors };    // as for mass storage: one endpoint to it, one from it
s_need g_communicator_need = { k_need_one_socket, 0, 2, 1, 0, 0, 0, 0, 2, k_our_ring };          // an interface with an endpoint for each direction

// ---- the sample rates that headset.cpp allows: k_rates_ordinary and k_rates_wide there have a bit for each

// A frame is a millisecond of samples with 16 bits, without the fraction; so for a fraction one frame in `period` has a sample more
#define RATE(hertz) { hertz, hertz / 1000 * 2, 0 }
#define RATE_WITH_FRACTION(hertz) { hertz, hertz / 1000 * 2, 1000 / (hertz % 1000) }
struct s_voice_rate { word hertz; signed char frame_size; signed char period; };
extern const s_voice_rate g_voice_rates[8] =
{
	RATE(8000), RATE_WITH_FRACTION(11025), RATE(16000), RATE_WITH_FRACTION(22050), RATE(24000), RATE(32000),
	{ 0 },                            // allowed for no headset
	RATE(48000)
};

// ---- gamepads: their reports are those that xpad says, the public driver of Linux: 20 bytes to the console and 6 from it, with 2 in front that the library
// takes off

void __fastcall input_new_gamepad_data(s_input *input);

static byte g_first_state[18], g_first_feedback[4];
static s_report g_gamepad_in = { sizeof(g_first_state), g_first_state }, g_gamepad_out = { sizeof(g_first_feedback), g_first_feedback };
static s_polling g_gamepad_polling = { k_polling_automatic, k_our_gamepad_interval };
s_input_type g_gamepad_input_type =
{
	k_our_gamepad_kind, k_port_count, 0, &XDEVICE_TYPE_GAMEPAD_TABLE,         // one may be open for each port
	&g_gamepad_in, &g_gamepad_out, &g_gamepad_polling,
	0, 0, 0, 0, input_new_gamepad_data,
	0
};

// ---- the drivers. Each has a class of USB and the kinds of devices behind it

void __stdcall input_start(c_needs *needs);
void __stdcall input_attach(c_node *node);
void __stdcall input_detach(c_node *node);
void __stdcall memory_unit_start(c_needs *needs);
void __stdcall memory_unit_attach(c_node *node);
void __stdcall memory_unit_detach(c_node *node);
void __stdcall headset_start(c_needs *needs);
void __stdcall headset_attach(c_node *node);
void __stdcall headset_detach(c_node *node);
void __stdcall usb_hub_start(c_needs *needs);
void __stdcall usb_hub_attach(c_node *node);
void __stdcall usb_hub_detach(c_node *node);

static s_device_type *g_memory_unit_types[] = { &XDEVICE_TYPE_MEMORY_UNIT_TABLE };
static s_device_type *g_headset_types[] = { &XDEVICE_TYPE_VOICE_MICROPHONE_TABLE, &XDEVICE_TYPE_VOICE_HEADPHONE_TABLE, &g_wide_microphone_type };
static s_device_type *g_hub_types[] = { 0 };                               // a program cannot open a hub
#define TYPES(list) sizeof(list) / sizeof(list[0]), { list }

// Gamepads have the class 'X', as in xpad. The library fills in the types of these two itself.
s_driver g_input_driver = { k_driver_of_interfaces, 'X', 0, 0, input_start, input_attach, input_detach, 1, { 0 } };
s_driver g_hid_driver = { k_driver_of_interfaces, k_class_input, 0, 0, input_start, input_attach, input_detach, 1, { 0 } };
s_driver g_memory_unit_usb_driver =                                        // 8 is the class of mass storage
	{ k_driver_of_interfaces, 8, 0, 0, memory_unit_start, memory_unit_attach, memory_unit_detach, TYPES(g_memory_unit_types) };
s_driver g_headset_driver = { k_driver_of_interfaces, k_our_headset_class, 0, 0, headset_start, headset_attach, headset_detach, TYPES(g_headset_types) };
s_driver g_headset_driver_2 = { k_driver_of_interfaces, k_our_headset_class + 1, 0, 0, headset_start, headset_attach, headset_detach, TYPES(g_headset_types) };
s_driver g_hub_driver = { k_driver_of_devices, k_class_hub, 0, 0, usb_hub_start, usb_hub_attach, usb_hub_detach, TYPES(g_hub_types) };

// The two lists: the drivers in the order in which they start, and the kinds of input devices. native/xpp/lists.ld puts the end behind the beginning, and what
// your program adds to a list in between.
#define PART_OF_LIST(name) __attribute__((section(name), used))
PART_OF_LIST("list.DRIVERS$A") s_driver *g_drivers_begin[] =
	{ &g_input_driver, &g_hid_driver, &g_memory_unit_usb_driver, &g_headset_driver, &g_headset_driver_2, &g_hub_driver };
PART_OF_LIST("list.DRIVERS$Z") s_driver *g_drivers_end[1] = { 0 };
PART_OF_LIST("list.INPUTS$A") s_input_type *g_input_types_begin[] = { &g_gamepad_input_type, 0 };
PART_OF_LIST("list.INPUTS$Z") s_input_type *g_input_types_end[1] = { 0 };

// ---- the memory units as disks, for the kernel

long __stdcall memory_unit_queue_request(DEVICE_OBJECT *device, IRP *irp);
void __stdcall memory_unit_init_driver();

DRIVER_OBJECT g_memory_unit_driver;
static struct s_set_up
{
	s_set_up()
	{
		g_memory_unit_driver.DriverStartIo = memory_unit_start_request;
		g_memory_unit_driver.MajorFunction[IRP_MJ_READ] = g_memory_unit_driver.MajorFunction[IRP_MJ_WRITE] = memory_unit_queue_request;
		g_memory_unit_driver.MajorFunction[IRP_MJ_DEVICE_CONTROL] = memory_unit_queue_request;
		g_memory_unit_driver.MajorFunction[IRP_MJ_INTERNAL_DEVICE_CONTROL] = memory_unit_queue_request;
		memory_unit_init_driver();       // all others refuse the request
	}
} g_set_up;
