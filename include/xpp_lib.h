// USB, input devices, memory units and headsets: the section XPP of the executable.
//
// USB in a few words. The console is the host: devices and hubs only answer when it asks them.
//   frame                 a millisecond. USB divides time into frames
//   endpoint              a source or a target of data in a device. A device has several, each with a number
//   control endpoint      number 0, which each device has: takes orders and answers questions
//   bulk endpoint         for large amounts of data, which moves when a frame has time left
//   interrupt endpoint    for small reports: the host asks for them every few frames, which is called polling
//   isochronous endpoint  for sound: has a fixed share of each frame, and a lost packet is not sent again
//   endpoint address      the number of an endpoint, plus k_endpoint_in if its data goes to the console
//   interface             a part of a device with a purpose and endpoints of its own. A device may have several, each with its own driver
//   DATA0, DATA1          bulk and interrupt endpoints alternate these marks on successive successful packets. The toggle says which
//                         comes next. Isochronous transfers do not use it
//   halt                  the state of an endpoint after an error: nothing moves until the halt is cleared, in the device with a request
//                         to it and on our side with k_usb_set_state
//   enumeration           what is done with a new device: it gets an address, is asked for its descriptors and is given to a driver
//
// Other words that all comments use:
//   the title             the game
//   the controller        the USB host controller, a chip that follows a public standard, OHCI (Open Host Controller Interface). What a
//                         player holds is called a gamepad here
//   a gamepad             is two devices in one: a hub, which is what sits in the port of the console, and behind the hub's first port the
//                         gamepad itself. The hub's other two ports are the sockets
//   the root hub          the part of the controller that has the console's own ports
//   a socket              one of the two places in a gamepad for a memory unit or a headset
//   a slot                the place of a device as one number, see k_slot_second_socket
//   a node                our record of a hub, a device or an interface of a device (c_node)
//   a device type         a kind of device as the title knows it (s_device_type)
//   a descriptor          in the ohci_ files a transfer descriptor, which tells the controller what to move: one packet, or up to eight of
//                         an isochronous endpoint. Elsewhere a record with which a device describes itself
//   to finish a request   to set its status and call its callback if it has one
//   a deferred procedure  a function that the kernel calls soon after an interrupt or when a timer has run out. Until it returns, no other
//                         one runs and no thread. Code that raises the interrupt level to DPC level (deferred procedure call) is not
//                         interrupted by them either
//
// Begin with s_request, the record of a USB request. Control, bulk and interrupt transfers follow this path.
//   a driver               fills the request with one of the SET_ macros at the end of this header and calls
//   c_node::send_request   (usb_nodes.cpp), which adds what the node knows, such as the address of the device, and hands it to
//   ohci_dispatch_request  (ohci_requests.cpp), which calls the function for its kind; a transfer goes on to
//   ohci_transfer          (ohci_transfers.cpp), which queues it if it fits. Descriptors tell the controller what to move.
//   ohci_interrupt_dpc     (ohci_interrupt.cpp) finds the descriptors that are done, and usb_finish_request calls the callback if present.
// usb_enumeration.cpp shows how a new device gets its driver.
#pragma once
#include <stddef.h>
#include "xl.h"
#include <xboxkrnl/xboxkrnl.h>
#include "win32_values.h"
#include "win32_functions.h"
#include "media_objects.h"
#include "controller_ports.h"
#include "device_types.h"
#include "layout_checks.h"
#include "short_addresses.h"

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
	int memcmp(const void *, const void *, unsigned int);
	void __stdcall XAutoPowerDownResetTimer();
	int __cdecl sprintf(char *, const char *, ...);
}
#pragma intrinsic(memcpy, memset, memcmp)

#define HIBYTE(x) ((byte)((word)(x) >> 8))
#define LOBYTE(x) ((byte)(x))

// ---- numbers with a meaning. "Ours" marks names and groups that are made up for this source; the others are from public standards

// The kernel's unit of time is 100 ns. Its timers take a time from now as a negative number, so they get -MILLISECONDS(n).
#define MILLISECONDS(n)          ((n) * 10000)

// what a request asks for (s_request::function), ours. With k_usb_may_come_later in it the answer may come later; then send_request
// waits for it if the caller gives no callback. Bit 7: about the control endpoint of a node
#define k_usb_may_come_later       0x40
#define k_usb_open                 0x02
#define k_usb_get_state            0x04
#define k_usb_set_state            0x05
#define k_usb_get_frame            0x07
#define k_usb_open_isochronous     0x09
#define k_usb_attach_buffer        0x0b
#define k_usb_start_isochronous    0x0c
#define k_usb_stop_isochronous     0x0d
#define k_usb_control              0x40
#define k_usb_transfer             0x41
#define k_usb_close                0x43
#define k_usb_flush                0x46
#define k_usb_close_isochronous    0x4a
#define k_usb_open_control         0x82
#define k_usb_close_control        0xc3

// Status of a request, ours. 0 is a success. The two highest bits are the class: 0 good, 1 not over yet, 2 and 3 failed; so a status
// below 0 is a failure. k_usb_condition | n = the controller's own condition code n (OHCI), see k_condition_good.
#define k_usb_status_class         0xc0000000
#define IS_PENDING(status)       (((status) & k_usb_status_class) == k_usb_pending)
#define k_usb_condition            ((long)0xc0000000)
#define k_usb_reset_low_speed      0x01000000    // a success: the port is reset, and its device is a slow one
#define k_usb_pending              0x40000000
#define k_usb_canceling           0x40020000    // is being canceled; the callback is still to come
#define k_usb_wrong_length         ((long)0x80000000)
#define k_usb_no_memory            ((long)0x80000100)
#define k_usb_unknown_function     ((long)0x80000200)
#define k_usb_no_such_port         ((long)0x80000300)
#define k_usb_not_supported        ((long)0x80000400)
#define k_usb_too_long             ((long)0x80000500)
#define k_usb_failed               ((long)0x80000600)
#define k_usb_device_gone          ((long)0x80000700)
#define k_usb_no_bandwidth         ((long)0x80000800)
#define k_usb_halted               ((long)0xc0000004) // condition 4: the device has halted the endpoint
#define k_usb_canceled             ((long)0xc000000f) // condition 15, k_condition_canceled
#define k_usb_bad_frame            ((long)0xc0000b00)
#define k_usb_ring_full            ((long)0xc0000d00)
#define k_usb_already_running      ((long)0xc0000e00)
#define k_usb_not_running          ((long)0xc0000f00)
#define k_usb_ring_not_full        ((long)0xc0001000)

// types of a node, ours
#define k_node_root                0
#define k_node_hub                 1
#define k_node_device              2       // with one driver for the whole device
#define k_node_single              3       // stands for a device and for its only interface, or the only one that is used
#define k_node_composite           4       // a device with several interfaces; they are its children
#define k_node_interface           5       // one interface of a k_node_composite
#define k_node_current             0xfd    // being enumerated
#define k_node_waiting             0xfe    // in the queue of the enumeration
#define k_node_free                0xff

#define k_node_none                0x80    // in c_node::parent, child and sibling: there is no such node
#define k_node_low_speed           0x80    // in c_node::port: a slow device
#define k_node_port                0x7f    // in c_node::port: the number of the port, from 1
#define LOW_SPEED(port)          ((port) >> 7)   // of c_node::port: 1 for a slow device, else 0
#define k_type_index_none          0xff

#define k_slot_none                0x20    // in c_node::slot (controller_ports.h): not a place for devices, no driver is asked

#define k_hardware_built_in_hub    1       // XboxHardwareInfo.Flags: a hub sits in the first port of the root hub, and all devices behind it

#define k_enumeration_retries      5       // how often a new device that has failed is tried again before it is left alone
#define k_settle_time              MILLISECONDS(100)    // what a new device gets before its port is reset

// stages of the enumeration (c_nodes::stage), ours. They are only noted: nothing reads them.
#define k_stage_reset              0       // the port is being reset
#define k_stage_packet_size        1       // the first 8 bytes of the device descriptor are asked for
#define k_stage_address            2       // that has ended; after a success the device gets its address
#define k_stage_close              3       // the control endpoint is closed: for the new address, or for good
#define k_stage_configuration      4       // the device has its address: its driver or its configuration descriptor is looked for
#define k_stage_select             5       // the request for the descriptor has ended; if that is good, the configuration is selected
#define k_stage_interfaces         6       // that has ended; after a success the drivers of the interfaces are looked for
#define k_stage_attached           7       // a driver has answered, or there was none to ask
#define k_stage_disable            8       // the enumeration has failed: the port is being disabled
#define k_stage_disabled           9
#define k_stage_failed             10      // tries again or gives up
#define k_stage_settle             0x80    // waits before the reset
#define k_stage_after_reset        0x81    // waits before k_stage_packet_size
#define k_stage_after_address      0x84    // waits before k_stage_configuration

// what the timer of the enumeration waits for (c_nodes::timer_purpose), ours
#define k_enumeration_timer_settle     0   // the end of k_settle_time
#define k_enumeration_timer_request    1   // a request that has five seconds
#define k_enumeration_timer_reset      2   // the pause after a reset
#define k_enumeration_timer_address    3   // the pause after a new address

// types of an endpoint (USB)
#define k_endpoint_control         0
#define k_endpoint_isochronous     1
#define k_endpoint_bulk            2
#define k_endpoint_interrupt       3
#define k_endpoint_type_mask       3       // in s_endpoint_descriptor::attributes
#define k_endpoint_in              0x80    // in the address of an endpoint: the data goes to the console

#define k_in_toggle_shift          16      // c_node::toggle has the endpoints to the device in the low half, those to the console in the high one

// direction of a transfer (OHCI)
#define k_direction_setup          0
#define k_direction_out            1       // to the device
#define k_direction_in             2       // to the console

// the first byte of a control transfer (s_setup::type, USB): a sum of up to three values, one for each question
#define k_setup_in                 0x80    // which way does the data go? To the console; without it to the device
#define k_setup_class              0x20    // who has defined the request? The class of the device; without one of these two USB itself
#define k_setup_vendor             0x40    // the maker of the device
#define k_setup_interface          1       // what is it for? An interface; without one of these three the device
#define k_setup_endpoint           2
#define k_setup_port               3       // a port of a hub

// requests to a device (s_setup::request, USB)
#define k_get_status               0
#define k_clear_feature            1
#define k_set_feature              3
#define k_set_address              5
#define k_get_descriptor           6
#define k_set_configuration        9
#define k_feature_endpoint_halt    0

// types of a descriptor (USB). k_get_descriptor wants them in the high byte of the value
#define k_descriptor_device        1
#define k_descriptor_configuration 2
#define k_descriptor_interface     4
#define k_descriptor_endpoint      5
#define k_descriptor_hub           0x29
#define k_descriptor_input         0x42    // of the console's own input devices
#define DESCRIPTOR_VALUE(type)   ((type) << 8)

#define k_class_input              3       // the class HID (human interface device, USB): keyboards, mice and the like
#define k_class_hub                9
#define k_protocol_keyboard        1       // protocols of the class HID
#define k_protocol_mouse           2

// requests of the class HID, and the kinds of report in the high byte of their value
#define k_hid_get_report           1
#define k_hid_set_report           9
#define k_hid_set_idle             10
#define k_hid_set_protocol         11
#define k_hid_input_report         0x100
#define k_hid_output_report        0x200

// status of a port, of the root hub (OHCI) as of others (USB). The first five are also the bits for what has changed
#define k_port_connected           1
#define k_port_enabled             2
#define k_port_suspended           4
#define k_port_overcurrent         8
#define k_port_resetting           0x10
#define k_port_low_speed           0x200

// SCSI commands of the memory units
#define k_scsi_read_capacity       0x25
#define k_scsi_read                0x28
#define k_scsi_write               0x2a
#define k_scsi_verify              0x2f
#define k_scsi_command_size        10      // all of these have ten bytes
#define k_scsi_command_room        16      // the bytes for a command in its wrapper

// Tells whether a status of the kernel is an error. Not nxdk's NT_ERROR, which shifts the status: the code here masks it.
#define IS_ERROR(status)               (((status) & 0xc0000000) == 0xc0000000)

// public names of Windows that nxdk's headers lack
#define k_sl_pending_returned            1
#define STATUS_DATA_ERROR              0xc000003e
#define STATUS_DEVICE_NOT_CONNECTED    0xc000009d
#define STATUS_IO_DEVICE_ERROR         0xc0000185
#define STATUS_REQUEST_ABORTED         0xc0000240
#define ERROR_OUTOFMEMORY              14
#define ERROR_GEN_FAILURE              31
#define ERROR_SHARING_VIOLATION        32
#define ERROR_BUSY                     170
#define ERROR_IO_DEVICE                0x45d
#define ERROR_DEVICE_NOT_CONNECTED     0x48f
#define ERROR_CANCELLED                0x4c7
#define ERROR_NO_SYSTEM_RESOURCES      0x5aa
#define k_ioctl_disk_verify              0x70014

struct s_request;
struct s_isochronous_buffer;
struct s_host;
struct c_node;
struct s_unit;
struct s_driver;

typedef void (__stdcall *port_callback)(long status, void *context);        // a port of the root hub is reset, or that has failed
typedef void (__stdcall *buffer_callback)(void *result, void *context);     // the controller is done with an isochronous buffer

// ---- requests to the host controller

typedef void (__stdcall *request_callback)(s_request *request, void *context);

struct s_setup                    // the 8 bytes that begin a control transfer (USB)
{
	byte type;                    // k_setup_ bits for direction, kind of request and recipient
	byte request;
	word value;
	word index;                   // depends on the request, often an interface number, endpoint address or port
	word length;                  // bytes of data that follow
};
CHECK_SIZE(s_setup, 0x8);

// s_request::size, how much of the record is used, for a request about a state, and for one that opens an endpoint. The others have records of their own, or
// use all of it
#define k_request_size_state       (offsetof(s_request, state) + sizeof(dword))
#define k_request_size_open        (offsetof(s_request, open) + sizeof(((s_request *)0)->open))

// s_request::flags, of a transfer
#define k_request_is_canceled      1
#define k_request_is_queued        2       // waits in a queue, so the controller does not know it yet; stays set if it is canceled there
#define k_request_is_started       4       // the controller has got its descriptors; stays set when they are done
#define k_request_is_finished      8

// s_request::state. k_usb_get_state answers with the first two; k_usb_set_state takes 1, 4 and 8
#define k_endpoint_state_halted    1       // to set: leave the halt as it is, otherwise it is cleared
#define k_endpoint_state_busy      2       // has requests
#define k_endpoint_state_data0     4       // go on with a DATA0
#define k_endpoint_state_data1     8       // go on with a DATA1

// Each form of the union has its pointers in the same places: usb_close_enumeration_endpoint finds as close.toggle what the last transfer had as `buffer`.
struct s_request
{
	byte size;                    // 0x0: bytes of the record that are used
	byte function;                // 0x1: k_usb_open .. k_usb_close_control
	word pad_02;
	long status;                  // 0x4: USB result. Negative means failure. IS_PENDING includes cancellation in progress
	request_callback done;        // 0x8: 0 = none
	void *context;                // 0xc: passed to done with this request
	void *endpoint;               // 0x10: an s_endpoint
	union
	{
		struct                    // open an endpoint
		{
			byte device_address;  // 0x14
			byte endpoint_address;    // 0x15
			byte type;            // 0x16: k_endpoint_control .. k_endpoint_interrupt
			byte interval;        // 0x17: of an interrupt endpoint, in frames
			dword *toggle;        // 0x18: c_node::toggle, or 0 to begin with DATA0
			word packet_size;     // 0x1c: maximum bytes per packet
			byte low_speed;       // 0x1e
			byte pad_1f;
		} open;
		struct                    // close or flush an endpoint
		{
			s_request *link;      // 0x14: the next one that waits for the end of the frame
			dword *toggle;        // 0x18: where to note how the endpoint goes on, or 0
		} close;
		dword state;              // 0x14: k_endpoint_state_ bits; the answer of k_usb_get_frame is here, too
		struct                    // open an isochronous endpoint
		{
			byte device_address;  // 0x14
			byte endpoint_address;    // 0x15
			word packet_size;     // 0x16: maximum bytes per frame
			word repeat;          // 0x18: bit 0 repeats the ring. All places must have buffers before it starts
		} open_isochronous;
		struct                    // give an isochronous endpoint a buffer
		{
			byte delay;           // 0x14: frames before the controller reports completion, or k_delay_no_interrupt
			byte pad_15[3];
			s_isochronous_buffer *buffer;    // 0x18: the controller keeps the data after the attach request ends
		} attach;
		struct                    // start an isochronous endpoint
		{
			dword frame;          // 0x14: first frame, from the next one through k_start_ahead_most frames after it
			byte at_once;         // 0x18: bit 0 selects the next frame and ignores frame
		} start;
		struct                    // a transfer
		{
			dword length;         // 0x14: bytes to move; from the start on, bytes that were moved
			void *buffer;         // 0x18
			byte direction;       // 0x1c: k_direction_out or k_direction_in; 0 is allowed if there is no data
			byte short_ok;        // 0x1d: it is no error if the device sends less than `length`
			byte interrupt_delay; // 0x1e: how many frames the controller may wait before it reports the end; always 0
			byte pad_1f;
			union
			{
				word descriptors_needed;    // 0x20: while the request is queued
				word locked_bytes;          // 0x20: once it is started: bytes of the buffer that are locked in memory
			};
			word flags;           // 0x22: k_request_is_ bits
			s_request *next;      // 0x24: in the queue, or in the list of those to cancel
			s_setup setup;        // 0x28: only for k_usb_control
		};
	};
};
CHECK_SIZE(s_request, 0x30);

struct s_request_queue            // transfers that wait for descriptors, linked by s_request::next
{
	s_request *first;             // 0x0
	s_request *last;              // 0x4: of an empty queue 0, but see ohci_cancel_queued_requests

	// Takes a request out. It must be in the queue, because nothing stops the search at the end.
	__forceinline void unlink(s_request *request)
	{
		s_request *before = 0;
		s_request *entry = first;
		while (entry != request)
		{
			before = entry;
			entry = entry->next;
		}
		if (before == 0)
			first = entry->next;
		else
			before->next = entry->next;
		if (request == last)
			last = before;
	}
};
CHECK_SIZE(s_request_queue, 0x8);

struct s_transfer_request         // the first 0x28 bytes of a request, enough for a transfer
{
	byte size;                    // 0x0
	byte function;                // 0x1
	word pad_02;
	long status;                  // 0x4
	byte body[offsetof(s_request, setup) - offsetof(s_request, done)];    // 0x8: laid out as in s_request, from `done` up to `setup`
};
CHECK_SIZE(s_transfer_request, 0x28);

struct s_close_request            // the first 0x1c bytes of a request, enough to close an endpoint
{
	byte size;                    // 0x0
	byte function;                // 0x1
	word pad_02;
	long status;                  // 0x4
	request_callback done;        // 0x8
	void *context;                // 0xc
	void *endpoint;               // 0x10
	s_request *link;              // 0x14: as in s_request::close
	dword *toggle;                // 0x18: where to save the next DATA toggle, or 0
};
CHECK_SIZE(s_close_request, 0x1c);

// Tags of memory: four characters that the kernel's pool keeps with each block, to show where it belongs. They are written backward here,
// because the last character of such a constant comes first in memory.
#define k_pool_tag_usb             'DBSU'  // "USBD" in memory
#define k_pool_tag_hubs            'HBSU'  // "USBH"
#define k_pool_tag_input           '_DIX'  // "XID_"
#define k_pool_tag_memory_units    '__UM'  // "MU__"
#define k_pool_tag_headsets        'kwah'  // "hawk"

// ---- what the drivers ask for before the memory of the host stack is allocated

// Where the devices of a need sit (s_need::place), ours.
#define k_need_at_port             0       // in a port of the console, at most 4
#define k_need_one_socket          1       // in one socket of a gamepad, at most 4
#define k_need_two_sockets         2       // in both sockets, at most 8

struct s_need                     // what a driver needs for its devices
{
	byte place;                   // 0x0: k_need_at_port ..
	byte count;                   // 0x1: how many devices there may be at a time. The numbers of interfaces and endpoints are for one of them
	byte interfaces;
	byte control_endpoints;
	byte bulk_endpoints;
	byte interrupt_endpoints;
	byte control_descriptors;     // transfer descriptors of the largest control request
	byte bulk_descriptors;        // of all bulk requests that run at once
	byte isochronous_endpoints;
	byte isochronous_descriptors; // in the ring of each isochronous endpoint
};
CHECK_SIZE(s_need, 0xa);

struct s_pool_need                // what the host controller has to allocate for all drivers together
{
	dword endpoints;              // control, bulk and interrupt endpoints together
	dword isochronous_endpoints;
	dword descriptors;            // transfer descriptors
	byte control_descriptors;     // the largest number that a driver has named, but at least k_control_descriptors_least (usb_start.cpp)
	byte bulk_descriptors;        // the largest number that a driver has named
	byte isochronous_descriptors; // the same: of one ring
	byte pad_0f;

	void allocate_memory();
};
CHECK_SIZE(s_pool_need, 0x10);

#define k_needs_kept 4                     // how many values of each kind count: one for each port of the console
#define k_needs_per_list (k_needs_kept + 1)

struct s_preallocation { void *type; dword count; };    // how many devices of this device type the title wants
CHECK_SIZE(s_preallocation, 0x8);

// @symbol ??0c_needs@@QAE@KPAUs_preallocation@@@Z 0x40af96
struct c_needs                    // counts what all drivers need
{
	// For each place a list, in which each count of endpoints is sorted by itself: the four largest ones, the largest first. The last
	// entry takes what falls out. `interfaces` is only used in the first entry, for the largest value.
	s_need at_port[k_needs_per_list];       // 0x0
	s_need one_socket[k_needs_per_list];    // 0x32
	s_need two_sockets[k_needs_per_list];   // 0x64
	dword type_count;             // 0x98
	s_preallocation *types;       // 0x9c: the title's list, or 0
	byte node_count;              // 0xa0
	byte most_interfaces;         // 0xa1: how many interfaces of one device are used at most
	s_pool_need pool;             // 0xa4

	c_needs(dword count, s_preallocation *types);
	dword preallocated_count(void *type);
	long no_preallocation();
	void add_need(s_need *need);
	void sum_needs();
};
CHECK_SIZE(c_needs, 0xb4);

// ---- the tree of hubs, devices and interfaces

struct s_controller               // one host controller, as the tree of nodes sees it
{
	dword index;                  // 0x0: from 1
	c_node *root;                 // 0x4: the root hub
	dword used_addresses[4];      // 0x8: device addresses, one bit each: bit 0 for address 1
	// after it in the same memory is an s_host, what the ohci_ files keep about it
};
CHECK_SIZE(s_controller, 0x18);
#define HOST(controller) ((s_host *)((s_controller *)(controller) + 1))
#define CONTROLLER(host) ((s_controller *)(host) - 1)

// @symbol ??0c_node@@QAE@XZ 0x40c251
// @symbol ??_H@YGXPAXIHP6EPAX0@Z@Z 0x20670
struct c_node                     // a hub, a device or an interface
{
	byte type;                    // 0x0: k_node_root .. k_node_free
	union
	{
		byte parent;              // 0x1: number of the node above, or k_node_none
		byte next_free;           // 0x1: of a free node: number of the next free one
	};
	union
	{
		byte child;               // 0x2: number of the first node below, or k_node_none
		byte own_interface;       // 0x2: of a k_node_interface or k_node_single: number of the interface that it stands for
	};
	byte sibling;                 // 0x3: number of the next node with the same parent, or k_node_none
	byte port;                    // 0x4: k_node_port and k_node_low_speed
	union
	{
		byte address;             // 0x5: USB address 1 to 127, 0 before assignment
		byte waiting_retries;     // 0x5: of a node in the queue of the enumeration: how often it may be tried again
	};
	byte packet_size;             // 0x6: maximum bytes per packet on the control endpoint
	byte type_index;              // 0x7: place of its device type in s_driver::types, or k_type_index_none
	void *endpoint;               // 0x8: the control endpoint, 0 if it is not open
	s_controller *controller;     // 0xc
	union
	{
		c_node *next;             // 0x10: in the queue of the enumeration
		s_driver *driver;         // 0x10: 0 = none
	};
	dword slot;                   // 0x14: console port from 0, plus k_slot_second_socket for the second socket, or k_slot_none
	union
	{
		LARGE_INTEGER time;       // 0x18: deadline for a queued device to settle, in 100 ns units of system time
		struct
		{
			dword toggle;         // 0x18: how each closed endpoint goes on: 1 = DATA1. One bit for each number, see k_in_toggle_shift
			void *extension;      // 0x1c: the driver's own record for this node
		};
	};

	c_node();
	c_node *get_parent();
	c_node *get_child();
	c_node *get_sibling();
	void cancel_request(s_request *request);
	void *get_extension();
	void *set_extension(void *extension);
	byte interface_number();
	void set_type_index(byte value);
	void *get_interface_descriptor();
	void *find_endpoint(byte type, byte in, byte skip);
	dword get_slot();
	long open_control_endpoint(s_request *request);
	long close_control_endpoint(s_request *request);
	c_node *find_child(byte port);
	void add_child(c_node *node);
	byte remove_child(c_node *node);
	void find_slot(c_node **path, dword depth);
	long send_request(s_request *request);
	void find_slot_behind_hub(c_node **path, dword depth);
	void set_slot();
	void device_connected(byte port, byte retries_left);
	void hub_reset_done(long status, c_node *node);
	void detach_done();
	void device_removed(byte port);
	void reset_device();
	void give_up_or_retry();
	void port_disabled(long status, c_node *node);
	void attach_done(long status);
	void attach_driver(dword key);
};
CHECK_SIZE(c_node, 0x20);

// Descriptors (USB). `length` is the size of the descriptor itself, `type` one of k_descriptor_device ..
#pragma pack(push, 1)
struct s_interface_descriptor
{
	byte length, type, number, alternate, endpoint_count, class_code, subclass, protocol, string;
};
CHECK_SIZE(s_interface_descriptor, 0x9);

struct s_device_descriptor        // the first 8 bytes of 18
{
	byte length, type;
	word version;
	byte class_code, subclass, protocol;    // class 0: each interface has a class of its own
	byte packet_size;             // maximum bytes per packet on the control endpoint
};
CHECK_SIZE(s_device_descriptor, 0x8);

struct s_configuration            // the descriptor of a configuration, with those of its interfaces and endpoints after it
{
	byte length, type;
	word total_length;            // bytes of this descriptor and all that follow in this configuration
	byte interface_count;         // 0x4
	byte value;                   // 0x5: selects this configuration, see k_set_configuration
	byte rest[0x4a];
};
CHECK_SIZE(s_configuration, 0x50);

struct s_endpoint_descriptor
{
	byte length;
	byte type;
	byte address;                 // endpoint number with k_endpoint_in for data going to the console
	byte attributes;              // low bits select the type (k_endpoint_type_mask)
	word packet_size;             // maximum bytes per packet
	byte interval;                // polling interval in frames for an interrupt endpoint
};
CHECK_SIZE(s_endpoint_descriptor, 0x7);
#pragma pack(pop)

struct c_nodes                    // all nodes, and the state of the enumeration
{
	byte busy;                    // 0x0: a device is being enumerated
	byte current_removed;         // it was taken out meanwhile
	byte retries_left;            // 0x2: how often it may be tried again
	byte stage;                   // 0x3: k_stage_reset ..
	s_request request;            // 0x4: the one of the enumeration
	KDPC dpc;                     // 0x34
	KTIMER timer;                 // 0x50
	byte timer_purpose;           // 0x78: k_enumeration_timer_settle ..
	byte first_free;              // 0x79: number of the first free node
	byte count;                   // 0x7a: of all nodes
	byte most_interfaces;         // 0x7b: as in c_needs
	c_node *waiting;              // 0x7c: the first one that waits for its enumeration
	c_node *current;              // 0x80: the one that is being enumerated
	s_device_descriptor device_descriptor;    // 0x84
	union
	{
		byte configuration[sizeof(s_configuration)];    // 0x8c: the descriptor of the configuration, as bytes
		s_configuration header;   // 0x8c: the same
	};
	byte *interface_descriptor;   // 0xdc: in `configuration`: of the interface whose driver is asked
	c_node *nodes;                // 0xe0
	dword active_hubs;            // 0xe4: only counted, see usb_hub_set_active; nothing here reads it

	void allocate(dword node_count, dword max_interfaces);
	c_node *take_node();
	void free_node(c_node *node);
};
CHECK_SIZE(c_nodes, 0xe8);

// ---- the host controller

#define k_page_offset              (PAGE_SIZE - 1)

// The controller uses physical addresses. The s_shared, the endpoints and the descriptors lie in one block of memory,
// g_host_memory.areas[0], in which the physical and the virtual address differ by a constant. (For the buffers of the transfers the kernel
// is asked, MmGetPhysicalAddress.) The low bits of a link are flags, k_link_flags.
#define PHYSICAL(p) (SHORT_ADDRESS(p) - g_host_memory.to_physical)
#define VIRTUAL(type, address) FROM_SHORT_ADDRESS(type, g_host_memory.to_physical + (address))
#define LINK_ADDRESS(x) ((x) & ~k_link_flags)

// bits of the registers (OHCI)
#define k_control_ratio            2       // three control packets for each bulk packet
#define k_control_periodic         4       // the lists that the controller works on
#define k_control_isochronous      8
#define k_control_control          0x10
#define k_control_bulk             0x20
#define k_control_operational      0x80    // k_state_operational
#define k_control_routed           0x100   // the firmware has the controller and gets its interrupts
#define k_state_reset              0       // values of the field `state` in the same register. 3 = suspended
#define k_state_resume             1
#define k_state_operational        2

#define k_command_reset            1
#define k_command_control_filled   2       // there is something new in the control list
#define k_command_bulk_filled      4
#define k_command_take_over        8       // asks the firmware for the controller

// for interrupt_status, interrupt_enable and interrupt_disable
#define k_interrupt_overrun        1       // there was more to do than a frame holds
#define k_interrupt_done           2       // the controller has written the list of finished descriptors
#define k_interrupt_frame          4       // a frame begins
#define k_interrupt_broken         0x10    // an error that the controller cannot get over
#define k_interrupt_frame_number   0x20    // bit 15 of the number of the frame has changed
#define k_interrupt_root_hub       0x40    // something has changed at the ports
#define k_interrupt_all            0x80000000    // the master switch
#define k_interrupts_at_start      (k_interrupt_all | k_interrupt_frame_number | k_interrupt_broken | k_interrupt_done | k_interrupt_overrun)

#define k_root_always_powered      0x200   // root_a: the ports cannot be switched off,
#define k_root_no_overcurrent      0x1000  // and do not report too much current
#define k_root_no_wakeup           0x80000000    // root_status, written: a new device does not wake a suspended controller

#define k_root_port_count          4

// root_port when it is written: orders. When it is read the same bits are k_port_connected and k_port_resetting. The high half has
// the bits for changes in both cases; a 1 written there clears the bit.
#define k_port_order_disable       1
#define k_port_order_reset         0x10

// s_endpoint::head has two flags in its low bits
#define k_head_halted              1
#define k_head_data1               2       // the next packet is a DATA1, otherwise a DATA0
#define k_link_flags               0xf     // the low bits of a link are not part of the address

// Condition of a descriptor, how it went (OHCI). That of an isochronous packet is in the high four bits of its status.
#define k_condition_good           0
#define k_condition_data_overrun   8       // the device sent more than was asked for
#define k_condition_data_underrun  9       // it sent less
#define k_condition_not_accessed   14      // what we write: the controller has not been there yet
#define k_condition_canceled       15      // ours: the request was canceled

#define k_delay_no_interrupt       7       // s_transfer_descriptor::control.delay: no interrupt at the end of this one
#define k_toggle_data0             2       // s_transfer_descriptor::control.toggle. Below 2: as the endpoint says
#define k_toggle_data1             3

// s_endpoint::flags, ours. The first three are for isochronous endpoints
#define k_endpoint_repeats         1       // plays its ring of buffers round and round
#define k_endpoint_runs            2
#define k_endpoint_stopped         4       // was running; see s_endpoint::frame
#define k_endpoint_closing         0x10
#define k_endpoint_paused          0x20    // see ohci_pause_endpoint
#define k_endpoint_frame_more      0x40    // has to wait one frame longer

// s_transfer_descriptor::kind and flags, ours
#define k_kind_data                0
#define k_kind_setup               1       // the 8 bytes that begin a control transfer. They lie in a descriptor of their own
#define k_kind_status              2       // the empty packet that ends a control transfer
#define k_kind_tail                3       // unused: marks the end of the queue
#define k_last_of_request          2

#define k_interval_leaves          32      // the longest interval of polling is 32 frames, so there are lists for 32 frames
#define k_interval_leaves_width    5       // 32 is 2 to the 5th
// Places in the tree of intervals: place 0 is for isochronous endpoints, in each frame; interrupt endpoints with the interval n
// have the places n to 2n - 1. The head of ohci_endpoints.cpp explains the tree.
#define k_interval_count           64
#define k_frame_bits               12000   // bit times in a frame: how many bits the line can carry in a millisecond, about

struct s_registers                // of the controller, with the names of OHCI
{
	dword revision;               // 0x0
	dword control;                // 0x4: k_control_ bits
	dword command_status;         // 0x8: k_command_ bits
	dword interrupt_status;       // 0xc
	dword interrupt_enable;       // 0x10
	dword interrupt_disable;      // 0x14
	dword hcca;                   // 0x18: address of the s_shared
	dword period_current;         // 0x1c
	dword control_head;           // 0x20
	dword control_current;        // 0x24
	dword bulk_head;              // 0x28
	dword bulk_current;           // 0x2c
	dword done_head;              // 0x30
	dword frame_interval;         // 0x34: a u_frame_interval
	dword frame_remaining;        // 0x38
	dword frame_number;           // 0x3c
	dword periodic_start;         // 0x40
	dword low_speed_threshold;    // 0x44
	dword root_a;                 // 0x48
	dword root_b;                 // 0x4c
	dword root_status;            // 0x50
	dword root_port[k_root_port_count];    // 0x54: each a u_port_status
};
CHECK_SIZE(s_registers, 0x64);

struct s_isochronous_descriptor;

struct s_endpoint                 // the first 16 bytes are for the controller (OHCI), the others are our own
{
	union
	{
		dword value;
		struct
		{
			dword device_address : 7;
			dword endpoint_number : 4;
			dword direction : 2;   // k_direction_in or k_direction_out. With k_direction_setup each descriptor chooses
			dword low_speed : 1;
			dword skip : 1;       // the controller leaves the endpoint alone
			dword isochronous : 1;
			dword packet_size : 11;   // maximum bytes per packet
			dword unused : 5;
		};
	} control;                    // 0x0
	dword tail;                   // 0x4: address of the descriptor at which the controller stops: an unused one, or the last one of a full ring
	dword head;                   // 0x8: address of the first one, with k_head_halted and k_head_data1
	dword next_address;           // 0xc: of the next endpoint in the list
	byte flags;                   // 0x10: k_endpoint_repeats .. k_endpoint_frame_more
	byte type;                    // 0x11: k_endpoint_control .. k_endpoint_interrupt
	byte interval_index;          // 0x12: its place in the tree of intervals
	byte interval;                // 0x13: requested frames between polls, rounded down to a power of two at most 32
	dword address;                // 0x14: of this record, for the controller
	s_endpoint *next;             // 0x18: in the list, or the next free one
	dword frame;                  // 0x1c: once it is paused or stopped: from this frame on, or one later (k_endpoint_frame_more), it is free
	byte pauses;                  // 0x20: calls of ohci_pause_endpoint that are not taken back yet
	byte pad_21;
	word bandwidth;               // 0x22: bit times of its packet
	union
	{
		struct
		{
			word used;            // 0x24: of an interrupt endpoint: descriptors that its requests have
			byte pending;         // 0x26: requests in the queue
			byte running;         // 0x27: requests that the controller has
			s_request_queue queue;    // 0x28: of an interrupt endpoint; the others share the queues in s_host
		};
		struct                    // of an isochronous endpoint
		{
			byte ring_size;       // 0x24: number of its descriptors
			byte attached;        // 0x25: how many of them have a buffer
			byte current;         // 0x26: the one for the next buffer
			byte pad_27;
			dword next_frame;     // 0x28: the first one without a buffer
			s_isochronous_descriptor *descriptors;    // 0x2c: the ring
		};
	};
};
CHECK_SIZE(s_endpoint, 0x30);

struct s_transfer_descriptor      // one packet. The first 16 bytes are for the controller (OHCI), the others are our own
{
	union
	{
		dword value;
		struct
		{
			dword unused : 16;
			dword isochronous : 1;    // ours: 0, see s_isochronous_descriptor
			dword unused_17 : 1;
			dword rounding : 1;   // a short packet is no error
			dword direction : 2;   // k_direction_setup, k_direction_in or k_direction_out
			dword delay : 3;      // frames until its end is reported, or k_delay_no_interrupt
			dword toggle : 2;     // 0 or 1 uses the endpoint's toggle, else k_toggle_data0 or k_toggle_data1
			dword errors : 2;
			dword condition : 4;   // controller result, initially k_condition_not_accessed
		};
	} control;                    // 0x0
	dword buffer;                 // 0x4: address of the next byte, 0 when all are done
	dword next;                   // 0x8: next physical address. The driver reverses the done list with SHORT_ADDRESS links
	dword end;                    // 0xc: address of the last byte
	dword address;                // 0x10: of this record, for the controller
	union
	{
		s_endpoint *endpoint;     // 0x14
		s_transfer_descriptor *free;    // 0x14: the next free one
	};
	s_request *request;           // 0x18
	byte flags;                   // 0x1c: k_last_of_request or 0
	byte length;                  // 0x1d: bytes of the request's data in it; 0 for a setup packet or a status packet
	byte kind;                    // 0x1e: k_kind_data ..
	byte allocation_tag;          // 0x1f: number of the host; 0xfe less that number for the bytes of a k_kind_setup; 0xff free
};
CHECK_SIZE(s_transfer_descriptor, 0x20);

#define k_isochronous_packets_most 8       // in one descriptor

struct s_isochronous_buffer       // what the caller hands over: data for some frames, one packet for each
{
	dword count;                  // 0x0: packets, 1 to 8
	byte *data;                   // 0x4: packets back to back, spanning at most two pages
	word lengths[k_isochronous_packets_most];    // 0x8: bytes of each packet
	buffer_callback done;         // 0x18: called when the buffer finishes. Closing drops buffers still attached
	void *context;                // 0x1c
};
CHECK_SIZE(s_isochronous_buffer, 0x20);

// up to eight packets. The first 32 bytes are for the controller (OHCI), which finds such a record only at a multiple of 32; the others are our own
struct __declspec(align(32)) s_isochronous_descriptor
{
	union
	{
		dword value;
		struct
		{
			dword frame : 16;     // of the first packet
			dword isochronous : 1;    // ours: 1, to tell the two kinds of descriptors apart
			dword unused : 4;
			dword delay : 3;      // as in s_transfer_descriptor
			dword packets_minus_one : 3;
			dword unused_27 : 1;
			dword condition : 4;   // controller result for the whole buffer
		};
	} control;                    // 0x0
	dword buffer;                 // 0x4: address of the first byte; the controller only takes its page
	dword next;                   // 0x8
	dword end;                    // 0xc: address of the last byte
	word offsets[k_isochronous_packets_most];    // 0x10: byte offsets from the first page, then packet status with the condition in the top four bits
	s_endpoint *endpoint;         // 0x20
	buffer_callback done;         // 0x24
	void *context;                // 0x28
	byte index;                   // 0x2c: its place in the ring
	byte previous;                // 0x2d: place of the one before it
	word unknown_2e;              // nothing uses it
	word saved[k_isochronous_packets_most];    // 0x30: the offsets as they were, for a ring that repeats
};
CHECK_SIZE(s_isochronous_descriptor, 0x40);

struct s_resources                // where the host controller sits
{
	byte unknown_00[0x10];        // nothing here looks at it
	byte type;                    // 0x10: 3 = memory
	dword address;                // 0x14: of its registers
	dword length;                 // 0x18: of their range in memory, in bytes
	dword vector;                 // 0x1c: of its interrupt
	dword unknown_20;             // nothing here looks at it
	KIRQL irql;                   // 0x24: interrupt level
};
CHECK_SIZE(s_resources, 0x28);

struct s_port_changes { word changed; word connected; };   // both masks use bit 0 for port 1. Only changed ports are reported
CHECK_SIZE(s_port_changes, 0x4);

struct s_shared                   // memory that the controller reads and writes; OHCI calls it the communications area, HCCA
{
	dword periodic[k_interval_leaves];  // 0x0: address of the first endpoint for each of 32 frames
	word frame;                   // 0x80: number of the current frame
	word pad_82;
	dword done_head;              // 0x84: address of the descriptor that was finished last; each has a link to the one before
};
CHECK_SIZE(s_shared, 0x88);

union u_frame_interval            // the register frame_interval
{
	dword value;
	struct
	{
		dword interval : 14;      // length of a frame in bit times, less one
		dword unused : 2;
		dword largest_packet : 15;    // most bits that may be sent at once
		dword toggle : 1;         // changed with each new value
	};
};
CHECK_SIZE(u_frame_interval, 0x4);

struct s_interval                 // a place in the tree of intervals: endpoints that are polled in the same frames
{
	word unknown_00;              // nothing uses it
	word own;                     // 0x2: bandwidth of its endpoints, in bit times like the next two
	word below;                   // 0x4: of the fuller one of its two branches
	word above;                   // 0x6: of all places above it, which share its frames
	s_endpoint *first;            // 0x8
	s_endpoint *last;             // 0xc
};
CHECK_SIZE(s_interval, 0x10);

struct s_frame_limits             // how much of a frame may be used
{
	word periodic;                // bit times that interrupt and isochronous endpoints may use together
	word largest_packet;          // 0x2: as in u_frame_interval; nothing here reads it
};
CHECK_SIZE(s_frame_limits, 0x4);

struct s_host                     // the state of a host controller
{
	volatile s_registers *registers;   // 0x0
	dword registers_size;         // 0x4: bytes of the register range. Nothing here reads it
	union
	{
		void *hcca;               // 0x8
		s_shared *shared;         // 0x8: the same
	};
	s_interval intervals[k_interval_count];     // 0xc: the tree
	s_endpoint *control_list;     // 0x40c: all control endpoints
	s_endpoint *bulk_list;        // 0x410: all bulk endpoints
	s_frame_limits frame_limits;  // 0x414
	dword frame_high;             // 0x418: continues the 16 bits of the controller, see whole_frame
	s_request_queue control_queue;    // 0x41c: requests of all control endpoints
	s_request_queue bulk_queue;   // 0x424: and of all bulk endpoints
	s_request *canceled;          // 0x42c: lists of what waits for the end of a frame: requests to cancel,
	s_request *flushed;           // 0x430: to flush an endpoint
	s_request *closed;            // 0x434: and to close one
	dword interrupts;             // 0x438: k_interrupt_ bits left for ohci_interrupt_dpc
	dword unknown_43c;            // nothing uses it
	KDPC interrupt_dpc;           // 0x440
	dword index;                  // 0x45c: from 0
	byte port_count;              // 0x460
	byte connected;               // 0x461: ports whose device was reported, bit 0 for port 1
	byte unknown_462[0x470 - 0x462]; // nothing uses it
	port_callback port_done;      // 0x470: of the port that is being reset, or 0
	void *port_context;           // 0x474
	KTIMER port_timer;            // 0x478
	KDPC port_dpc;                // 0x4a0
	byte unknown_4bc[4];          // nothing uses it
	HAL_SHUTDOWN_REGISTRATION shutdown;   // 0x4c0
	// for ohci_follow_sound_clock:
	long clock_offset;            // 0x4d0: how far the sound clock was behind when it was measured, in samples; 0 = not measured yet
	long clock_drift;             // 0x4d4: how much more it was behind at the last change of that, in whole frames
	dword clock_frame;            // 0x4d8: number of the frame in which one of the two, or the length of a frame, was set last
	dword pad_4dc;
};
CHECK_SIZE(s_host, 0x4e0);

struct s_host_globals             // the memory shared with the controller, and what is free of it
{
	dword to_physical;            // 0x0: the SHORT_ADDRESS of that memory minus its physical address
	byte *areas[1];               // 0x4: where it begins: with the s_shared of the controller
	s_endpoint *endpoints;        // 0x8: free ones
	s_transfer_descriptor *descriptors;       // 0xc: free ones
	s_transfer_descriptor *first_descriptor;  // 0x10: of all
	s_transfer_descriptor *last_descriptor;   // 0x14: last descriptor in memory, inclusive
	dword field_18;               // 0x18: set to 0 at the start; nothing here reads it
	dword field_1c;               // 0x1c: set to 1000 at the start; nothing here reads it
	word control_limit;           // 0x20: descriptors for control requests: all,
	word control_left;            // 0x22: and those that are not reserved
	word bulk_limit;              // 0x24: the same for bulk requests
	word bulk_left;               // 0x26
	void *isochronous_endpoints;  // 0x28: free blocks, each a ring with its endpoint
	dword ring_size;              // 0x2c: number of descriptors in a ring
	byte unknown_30[0x10];        // nothing uses it
	KINTERRUPT interrupts[1];     // 0x40
};
CHECK_SIZE(s_host_globals, 0xb0);
extern s_host_globals g_host_memory;

// Puts an endpoint into the free list. ohci_take_endpoint takes it out again.
__forceinline void free_endpoint(s_endpoint *endpoint)
{
	endpoint->next = g_host_memory.endpoints;
	g_host_memory.endpoints = endpoint;
}

// Puts an isochronous endpoint with its ring, which are one block, into the other free list. ohci_take_isochronous_block takes it out again.
// The first bytes of a free block are the link.
__forceinline void free_isochronous_block(void *block)
{
	*(void **)block = g_host_memory.isochronous_endpoints;
	g_host_memory.isochronous_endpoints = block;
}

// Returns the bit of an endpoint in c_node::toggle.
__forceinline dword toggle_bit(s_endpoint *endpoint)
{
	dword mask = 1 << endpoint->control.endpoint_number;
	if (endpoint->control.direction == k_direction_in)
		mask <<= k_in_toggle_shift;
	return mask;
}

// ---- hubs

union u_port_status               // of a port, or of a hub itself; the register root_port has the same form
{
	dword value;
	struct { word current; word changed; };    // k_port_ bits for a port. For the hub, changed reports power (1) and overcurrent (2)
};
CHECK_SIZE(u_port_status, 0x4);

// s_hub::flags, ours; the value 0x10 is the field `active`
#define k_hub_used                 1
#define k_hub_removed              2       // was taken out
#define k_hub_failed               8       // gave up after errors, no request is under way

struct s_hub                      // an external hub
{
	union
	{
		byte flags;               // 0x0: k_hub_used ..
		struct
		{
			byte other_flags : 4;
			byte active : 1;      // see usb_hub_set_active
		};
	};
	byte endpoint_address;        // 0x1: of the interrupt endpoint, which reports changes
	byte port_count;              // 0x2: clipped to k_hub_ports_most
	byte port;                    // 0x3: the one being asked, 0 = the hub itself
	byte waiting;                 // 0x4: what has changed and is still to be asked: bit 0 the hub itself, bit n port n
	byte connected;               // 0x5: which ports have a device: bit 0 port 1, bit n port n + 1
	byte errors;                  // 0x6: in a row
	byte packet_size;             // 0x7: bytes read per interrupt, at most the size of status
	s_request request;            // 0x8
	u_port_status status;         // 0x38: the last answer
	void *endpoint;               // 0x3c: the interrupt endpoint
};
CHECK_SIZE(s_hub, 0x40);
extern KTIMER g_hub_timer;
extern s_hub *g_new_hub;          // counts as active until its first report, or until the timer runs out or is needed otherwise
extern word g_hub_count;
extern word g_hubs_used;
extern s_hub *g_hubs;

// ---- device drivers

#define k_driver_of_devices        0x81    // the class is that of a whole device,
#define k_driver_of_interfaces     0x82    // or that of an interface

struct s_driver                   // a driver for a class of devices or interfaces
{
	byte kind;                    // k_driver_of_devices or k_driver_of_interfaces
	byte class_code;              // 0x1: usb_find_driver matches this and kind
	byte subclass_slot;           // 0x2: these two bytes line up with u_driver_key. usb_find_driver ignores both.
	byte protocol_slot;           // 0x3: nothing here looks at them
	void (__stdcall *start)(c_needs *);    // 0x4: called once at the start; tells what the driver needs
	void (__stdcall *attach)(c_node *);    // 0x8: a new device; the driver answers with c_node::attach_done
	void (__stdcall *detach)(c_node *);    // 0xc: it was taken out; the answer is c_node::detach_done
	dword type_count;             // 0x10
	union
	{
		void *types_memory;
		s_device_type **types;    // 0x14: the device types of the driver
	};
};
CHECK_SIZE(s_driver, 0x18);

// ---- input devices

struct s_input;
struct s_input_device;

#define k_input_header_size        2       // the header of a report: its number and its size, a byte each. See k_input_type_bare_output
#define k_input_report_most        0x20    // bytes of the largest report, with its header
#define k_input_data_most          (k_input_report_most - k_input_header_size)
#define k_input_id_keyboard        2       // s_input_type::id
#define k_input_id_mouse           4

// s_input_type::flags, ours. A type with neither of the two for sockets sits in a port of the console
#define k_input_type_no_capabilities   1       // cannot be asked for its capabilities
#define k_input_type_bare_output       2       // its output reports are sent without the header
#define k_input_type_one_socket        4       // as k_need_one_socket
#define k_input_type_two_sockets       8       // as k_need_two_sockets
#define k_input_type_no_state          0x10    // XInputGetState does not work with it
#define k_input_type_no_output         0x20    // XInputSetState does not work with it
#define k_input_type_no_first_report   0x40    // input_open_at does not ask for a first report over the control endpoint

// s_input_device::flags, ours; the high four bits are `errors`
#define k_input_device_used        1
#define k_input_device_removed     2       // was taken out
#define k_input_device_ready       8       // is attached and may be opened

#define k_input_failed_polls       4       // after this many in a row the device is reset

// s_input::flags, ours
#define k_input_closed             1       // by the title, which waits for the event `closed`
#define k_input_control_open       2       // the control endpoint is open
#define k_input_close_begun        4       // the endpoints are being closed, for the title or because the device is gone
#define k_input_polls              8       // asks for the next report by itself
#define k_input_new_data           0x10    // a report has come since the title looked

// s_polling::flags
#define k_polling_automatic        1       // sets k_input_polls
#define k_polling_out_endpoint     2       // output reports go through an endpoint of their own, if the device has one

#pragma pack(push, 1)
struct s_report { byte size; void *initial; };    // the data of a report: how many bytes, without the header, and the first values
CHECK_SIZE(s_report, 0x5);

struct s_polling { byte flags; byte in_interval; byte out_interval; byte unknown_03; };   // the intervals in frames; nothing uses unknown_03
CHECK_SIZE(s_polling, 0x4);

struct s_input_type               // what the library knows of a kind of input device. The title links in those that it wants
{
	byte id;                      // 0x0: as in the descriptor of the device
	byte free_count;              // 0x1: how many more of them may be opened
	word pad_02;
	s_device_type *type;          // 0x4
	s_report *in;                 // 0x8: report from the device
	s_report *out;                // 0xc: report to the device
	s_polling *polling;           // 0x10: the usual settings
	void (__stdcall *start)();    // 0x14: this one and the next three may be 0
	long (__fastcall *open)(s_input *);        // 0x18: returns 0 if the device cannot be opened
	void (__fastcall *close)(s_input *);       // 0x1c
	void (__fastcall *removed)(s_input *);     // 0x20
	void (__fastcall *new_data)(s_input *);    // 0x24: copies a report: input_new_gamepad_data or input_new_data
	dword flags;                  // 0x28: k_input_type_no_capabilities ..
};
CHECK_SIZE(s_input_type, 0x2c);

struct s_input_device             // an input device that is put in
{
	c_node *node;                 // 0x0
	union
	{
		byte flags;               // 0x4: k_input_device_used ..
		struct
		{
			byte other_flags : 4;
			byte errors : 4;      // failed polls in a row
		};
	};
	byte interface_number;        // 0x5
	byte in_packet;               // 0x6: size of a packet of the endpoint for its reports, in bytes
	byte out_packet;              // 0x7: the same of the endpoint for reports to it
	byte in_endpoint_address;     // 0x8
	byte out_endpoint_address;    // 0x9: 0 = there is no such endpoint
	byte type_index;              // 0xa: as in c_node
	byte subtype;                 // 0xb: from its descriptor
	byte in_size;                 // 0xc: bytes of its report as it sends it: with the header, if it has one
	byte out_size;                // 0xd: the same of a report to it; 0 = it takes none
	s_input_type *type;           // 0xe
	s_input *input;               // 0x12: 0 = not open
};
CHECK_SIZE(s_input_device, 0x16);

struct s_input                    // an open input device, as the title has it
{
	s_input_device *device;       // 0x0: 0 once its endpoints are closed; before that a device that was taken out has k_input_device_removed
	dword field_4;                // 0x4: set to 0 after each good report; nothing here reads it
	dword packet_number;          // 0x8: counts the reports, but not the first one, which input_open_at asks for
	void *in_endpoint;            // 0xc: 0 = not open
	void *out_endpoint;           // 0x10
	byte data[k_input_data_most]; // 0x14: latest report payload, initially the type's defaults if no report arrived at open
	byte report_header[k_input_header_size];    // 0x32: here a report arrives, with its data in the next field
	byte report_data[k_input_data_most];        // 0x34
	s_request request;            // 0x52
	s_close_request close_request;    // 0x82
	KEVENT *closed;               // 0x9e: input_close waits for it
	byte flags;                   // 0xa2: k_input_closed .. k_input_new_data
	s_input_type *type;           // 0xa3
	s_input *next;                // 0xa7: the next free record
};
CHECK_SIZE(s_input, 0xab);
#pragma pack(pop)

struct s_state                    // what the title gets of an input device
{
	dword packet_number;          // 0x0: another number = there may be new data
	byte data[k_input_data_most]; // 0x4: as many bytes as the type has
};
CHECK_SIZE(s_state, 0x24);

struct s_feedback                 // a report to an input device; must stay in memory until `status` tells the end
{
	dword status;                 // 0x0: a Win32 error; ERROR_IO_PENDING until the report is sent
	void *event;                  // 0x4: the caller's handle, or 0
	s_input *input;               // 0x8
	KEVENT *event_object;         // 0xc: the event behind the handle
	s_request request;            // 0x10
	byte report_header[k_input_header_size];    // 0x40: report number and byte count. For report 0 the count is capped at the device's out_size
	byte data[1];                 // 0x42: as many bytes as the type has
};
CHECK_SIZE(s_feedback, 0x44);

// ---- memory units

#define k_memory_unit_socket_count (k_port_count * k_sockets_per_port)
#define k_memory_unit_packet       0x40    // bytes of a packet
#define k_memory_unit_retries      2       // how often a command that failed is sent again
#define k_sector_bytes             0x1000  // a sector: the kernel reads and writes whole ones
#define k_erase_block_most         0x4000  // An erase block is the smallest piece that the unit can write. Larger ones are not supported
#define k_corrupt_mark             "951F0EF630DC46d9_CORRUPT_SECTOR"    // begins a sector whose data was lost

// s_transfer::direction, ours. Not the values of k_direction_in and k_direction_out!
#define k_unit_direction_none      0
#define k_unit_direction_in        1
#define k_unit_direction_out       2
#define k_unit_direction_mask      3
#define k_unit_shared_ends         4       // the beginning and the end go to or come from the shared block

// s_unit::flags, ours
#define k_unit_unmounting          1
#define k_unit_removed             2       // was taken out
#define k_unit_empty               4       // no memory unit belongs to it: it is free, or the title has not unmounted it since the removal
#define k_unit_gone                (k_unit_removed | k_unit_empty)
#define k_unit_timer_runs          0x100
#define k_unit_request_1_runs      0x200   // `request` is under way
#define k_unit_request_2_runs      0x400   // `second_request` is
#define k_unit_error_waits         0x800   // one of the two has failed and waits for the end of the other one
#define k_unit_clears_in           0x1000  // the three steps of the recovery after an error
#define k_unit_clears_out          0x2000
#define k_unit_resets              0x4000
#define k_unit_recovery            (k_unit_clears_in | k_unit_clears_out | k_unit_resets)
#define k_unit_control_open        0x10000 // these endpoints are open
#define k_unit_in_open             0x20000
#define k_unit_out_open            0x40000
#define k_unit_closing             0x80000
#define k_unit_part_first          0x2000000   // a write begins inside an erase block,
#define k_unit_part_last           0x4000000   // ends inside one,
#define k_unit_part_inside         0x8000000   // or does both in the same one
#define k_unit_parts               (k_unit_part_first | k_unit_part_last | k_unit_part_inside)
#define k_unit_step                0xf0000000  // a number: the step of such a write, see memory_unit_disk.cpp

#pragma pack(push, 1)
struct s_unit_socket              // a socket for a memory unit: two for each port of the console
{
	c_node *node;                 // 0x0: the memory unit that is put in, 0 = none
	byte interface_number;        // 0x4
	byte in_endpoint_address;     // 0x5
	byte out_endpoint_address;    // 0x6
	byte pad_07;
	s_unit *unit;                 // 0x8: 0 = not mounted
};
CHECK_SIZE(s_unit_socket, 0xc);

struct s_command                  // a SCSI command in its wrapper (USB mass storage, bulk only)
{
	dword signature;
	dword tag;                    // SHORT_ADDRESS of the disk request, echoed in the answer
	dword length;                 // bytes of data that follow
	byte flags;                   // 0x80 = the data goes to the console
	byte lun;                     // number of a part of the device (logical unit); a memory unit has only 0
	byte size;                    // bytes of the command, which begins with `code`
	byte code[2];                 // 0xf: k_scsi_read .., and a byte of options, always 0
	dword address;                // 0x11: the first block, high byte first
	byte reserved_15;             // 0x15: 0; SCSI reserves it
	word count;                   // 0x16: blocks, high byte first
	byte unused_18[7];            // 0x18: 0: the last byte of the command, and the room that the wrapper has for longer ones
};
CHECK_SIZE(s_command, 0x1f);

struct s_transfer                 // one SCSI command with its data
{
	byte *buffer;                 // 0x0: 0 = no data
	dword length;                 // 0x4: bytes of data
	void (__stdcall *done)(s_unit *, long);    // 0x8: gets a status of the kernel
	word timeout_10ms;            // 0xc: for the status at the end, in steps of 10 ms
	byte retries;                 // 0xe: how often it may be sent again
	byte direction;               // 0xf: k_unit_direction_none .., perhaps with k_unit_shared_ends
	dword buffer_from;            // 0x10: with k_unit_shared_ends: `buffer` is for the bytes from here
	dword buffer_to;              // 0x14: first byte past that part. The shared block supplies the rest
	s_command command;            // 0x18
};
CHECK_SIZE(s_transfer, 0x37);

struct s_command_status           // the unit's answer to a command (USB mass storage, bulk only)
{
	dword signature;              // 0x0
	dword tag;                    // 0x4: of the command
	dword residue;                // 0x8: bytes the unit says were left over. The driver ignores this count
	byte status;                  // 0xc: 0 good, or one of these
};
CHECK_SIZE(s_command_status, 0xd);
#define k_command_failed           1
#define k_command_out_of_step      2       // the unit and we do not agree on where the command is

struct s_unit                     // a mounted memory unit: the extension of its device object
{
	DEVICE_OBJECT *device;        // 0x0
	dword index;                  // 0x4: number in the device name, independent of the socket
	union
	{
		s_unit_socket *socket;    // 0x8: 0 once all is closed
		s_unit *next;             // 0x8: the next free one
	};
	dword flags;                  // 0xc: k_unit_unmounting .. k_unit_step
	IRP *irp;                     // 0x10: the disk request that is being worked on
	dword unknown_14;             // nothing uses it
	dword first_part;             // 0x18: of a write: bytes up to the end of the erase block in which it begins
	union
	{
		dword last_part;          // 0x1c: of a write: bytes in the erase block in which it ends
		dword bytes_after;        // 0x1c: of a write inside one erase block: bytes from its end to the end of the block
	};
	void *in_endpoint;            // 0x20
	void *out_endpoint;           // 0x24
	s_transfer transfer;          // 0x28: the current command
	s_command_status status;      // 0x5f
	union
	{
		dword bytes_started;      // 0x6c: bytes of the command's data in the pieces that were started so far
		long recovery_error;      // 0x6c: during the recovery: the error that began it
	};
	KTIMER timer;                 // 0x70
	KDPC dpc;                     // 0x98
	dword unknown_b4;             // nothing uses it
	s_request request;            // 0xb8
	s_transfer_request second_request;    // 0xe8: the data of a command moves in two requests at a time
	s_close_request close_request;    // 0x110
	KEVENT closed;                // 0x12c: memory_unit_unmount waits for it
	dword pad_13c;
	DISK_GEOMETRY geometry;       // 0x140: one track per cylinder, one erase block per track
	dword block_shift;            // 0x158: right shift from bytes to SCSI blocks, each a power of two up to k_sector_bytes
	dword pad_15c;
	LARGE_INTEGER partition_size; // 0x160: bytes of the whole unit; 0 = not known yet
	dword erase_block_bytes;      // 0x168: multiple of k_sector_bytes, at most k_erase_block_most
	dword pad_16c;
};
CHECK_SIZE(s_unit, 0x170);
#pragma pack(pop)

struct s_verify { LARGE_INTEGER offset; dword length; };    // the range that a request wants verified, in bytes
CHECK_SIZE(s_verify, 0x10);

#define k_io_complete_address      0x80    // s_io_stack::flags: there is an address in `buffer` and not an offset

struct s_io_stack                 // what a disk request of the kernel (IRP) is about: its current stack location
{
	byte major;                   // 0x0: IRP_MJ_READ, IRP_MJ_WRITE or IRP_MJ_DEVICE_CONTROL
	byte minor;
	byte flags;                   // 0x2: k_io_complete_address selects buffer instead of buffer_offset
	byte control;                 // 0x3
	dword length;                 // 0x4: bytes in whole sectors for a read or write
	union
	{
		dword buffer_offset;      // 0x8: bytes from the start of the caller's buffer
		byte *buffer;             // 0x8: with k_io_complete_address, and once memory_unit_read_write has begun: the address of the data
		s_verify *verify;         // 0x8: of k_ioctl_disk_verify: what is to be verified
	};
	dword offset;                 // 0xc: byte offset on the unit, aligned to a sector. The high half follows
	union
	{
		dword offset_high;        // 0x10
		dword control_code;       // 0x10: partition information, drive geometry or k_ioctl_disk_verify
	};
	DEVICE_OBJECT *device;        // 0x14
};
CHECK_SIZE(s_io_stack, 0x18);
#define STACK(irp) ((s_io_stack *)(irp)->Tail.Overlay.CurrentStackLocation)

// Sets up an event, as KeInitializeEvent of the kernel would.
#define INIT_EVENT(event, type_, state) \
	((event)->Header.Type = (type_), (event)->Header.Size = sizeof(KEVENT) / sizeof(long), (event)->Header.SignalState = (state), \
	InitializeListHead(&(event)->Header.WaitListHead))

struct s_unit_globals
{
	s_unit *free;                 // 0x0
	LIST_ENTRY waiting;           // 0x4: disk requests that need the shared block; the first one has it
	byte block[k_erase_block_most - k_sector_bytes];    // 0xc: the shared block, for what a write has to keep of an erase block. At
	                              // least one sector of the block is new, so there is no place for it
	s_unit_socket *sockets;       // 0x300c: see UNIT_SOCKET
};
CHECK_SIZE(s_unit_globals, 0x3010);
extern s_unit_globals g_unit_globals;
#define UNIT_SOCKET(port, socket_index) (&g_unit_globals.sockets[(port) * k_sockets_per_port + (socket_index)])    // socket 0 or 1 at a port of the console

// ---- communicators: a headset has two of them, a microphone and a headphone

struct s_packet_entry : s_media_packet    // a packet in one of our lists. `data` and `size` tell what is still to be moved
{
	s_packet_entry *next;         // 0x18
};
CHECK_SIZE(s_packet_entry, 0x1c);

struct s_packet_list
{
	s_packet_entry *first;
	s_packet_entry *last;

	void append(s_packet_entry *entry);
	s_packet_entry *take_first();
};
CHECK_SIZE(s_packet_list, 0x8);

class c_communicator;

struct s_voice_transfer           // up to eight frames of sound, which the controller moves with one descriptor
{
	c_communicator *owner;        // 0x0
	s_packet_entry *packet;       // 0x4
	byte *data;                   // 0x8: its part of the packet
	dword length;                 // 0xc: bytes of this part. Those of a split transfer in the next packet are s_voice_stream::next_bytes
	byte split;                   // 0x10: its last frame goes on in the next packet; so all of it goes through s_voice_stream::block
	signed char phase;            // 0x11: s_voice_stream::phase at its first frame
	byte bit;                     // 0x12: its bit in s_voice_stream::idle
	byte last;                    // 0x13: it has the end of the packet
};
CHECK_SIZE(s_voice_transfer, 0x14);

struct s_voice_stream             // what an open communicator needs
{
	union
	{
		s_packet_entry *entries;  // 0x0: memory for the packets
		s_voice_stream *next;     // 0x0: the next free one
	};
	s_packet_list waiting;        // 0x4: packets of the title
	s_packet_list free;           // 0xc: entries without a packet
	signed char frame_size;       // 0x14: bytes per millisecond before any extra sample
	signed char period;           // 0x15: after how many frames one has a sample more than frame_size, 0 = none has
	signed char phase;            // 0x16: frames counted toward the next extra sample. An overrun can shift the count
	byte idle;                    // 0x17: one bit for each transfer: it is not under way
	s_voice_transfer transfers[2];    // 0x18: one runs while the other one is refilled
	s_packet_entry *next_packet;  // 0x40: for a split transfer: the second packet, 0 = there was none
	byte *next_data;              // 0x44: its part of that packet
	dword next_bytes;             // 0x48: bytes of that part
	byte block[0x304];            // 0x4c: the data of a split transfer
	KEVENT closed;                // 0x350: c_communicator::close waits for it
	s_close_request close_request;    // 0x360
	void *endpoint;               // 0x37c: 0 once it is closed
};
CHECK_SIZE(s_voice_stream, 0x380);

// some of c_communicator's flags, for more than one at a time
#define k_communicator_used        2
#define k_communicator_busy        4
#define k_communicator_open        0x20

// @symbol ??_7c_communicator@@6B@ 0x417544
class c_communicator              // one direction of a headset
{
public:
	c_node *node;                 // 0x4: 0 = not put in
	word packet_size;             // 0x8: of the endpoint, in bytes
	byte endpoint_address;        // 0xa: of the isochronous endpoint
	union
	{
		byte flags;               // 0xb: the eight bits below, from low to high
		struct
		{
			byte connected : 1;   // the headset is put in
			byte used : 1;        // the title has it open
			byte busy : 1;        // 4: a thread waits: in set_rate or set_option for a request, in close for the endpoint
			byte removed : 1;     // 8: was taken out, and the enumeration was not told yet that all is closed
			byte input : 1;       // 0x10: a microphone
			byte open : 1;        // 0x20: takes packets
			byte closing : 1;     // 0x40: waiting for the isochronous endpoint to close
			byte wide : 1;        // 0x80: a microphone of another subclass, with other rates
		};
	};
	long references;              // 0xc
	packet_function callback;     // 0x10: of the title, with its context: is called for each packet that is done
	void *context;                // 0x14
	s_voice_stream *stream;       // 0x18: 0 = not open

	c_communicator() : node(0), packet_size(0), endpoint_address(0), flags(0), references(0), callback(0), context(0), stream(0) {}
	virtual dword __stdcall add_reference();
	virtual dword __stdcall release();
	virtual long __stdcall get_info(s_media_info *info);
	virtual long __stdcall get_status(dword *status);
	virtual long __stdcall add_packet(const s_media_packet *in, const s_media_packet *out);
	virtual long __stdcall end_after_packets();
	virtual long __stdcall flush();
	long set_rate(byte rate, KIRQL irql);
	long set_option(byte value, KIRQL irql);
	long open_stream(dword count, dword rate);
	void fill_transfers();
	void return_packets();
	void begin_close();
	void close();
};
CHECK_SIZE(c_communicator, 0x1c);
extern c_communicator g_microphones[4];    // one for each port of the console
extern c_communicator g_headphones[4];

#define k_first_packet_size 8             // bytes: each device can take a control packet of this size

// ---- filling a request

#define k_all_or_error 0                  // `short_ok`: the device must send all of `length`
#define k_may_be_short 1                  // it may send less

#define SET_OPEN_CONTROL(r) \
	((r)->size = k_request_size_open, (r)->function = k_usb_open_control, (r)->done = 0)
#define SET_OPEN(r, endpoint_address_, type_, interval_, packet_size_) \
	((r)->size = k_request_size_open, (r)->function = k_usb_open, (r)->done = 0, (r)->open.endpoint_address = (endpoint_address_), \
	(r)->open.type = (type_), (r)->open.interval = (interval_), (r)->open.packet_size = (packet_size_))
#define SET_CLOSE_CONTROL(r, done_, context_) \
	((r)->size = sizeof(s_close_request), (r)->function = k_usb_close_control, (r)->done = (done_), (r)->context = (context_))
#define SET_CLOSE(r, endpoint_, done_, context_) \
	((r)->size = sizeof(s_close_request), (r)->function = k_usb_close, (r)->done = (done_), (r)->context = (context_), (r)->endpoint = (endpoint_))
#define SET_STATE(r, endpoint_, state_) \
	((r)->size = k_request_size_state, (r)->function = k_usb_set_state, (r)->done = 0, (r)->endpoint = (endpoint_), (r)->state = (state_))
// Fills in the data of a transfer and what is called at its end, with its context.
#define SET_DATA(r, endpoint_, buffer_, length_, direction_, short_ok_, done_, context_) \
	((r)->done = (done_), (r)->context = (context_), (r)->endpoint = (endpoint_), (r)->buffer = (buffer_), (r)->length = (length_), \
	(r)->direction = (direction_), (r)->short_ok = (short_ok_), (r)->interrupt_delay = 0)
// Fills in a transfer of an interrupt or a bulk endpoint. `length_` must not be 0: without data ohci_start_request uses a null pointer.
#define SET_TRANSFER(r, endpoint_, buffer_, length_, direction_, short_ok_, done_, context_) \
	((r)->size = sizeof(s_transfer_request), (r)->function = k_usb_transfer, \
	SET_DATA(r, endpoint_, buffer_, length_, direction_, short_ok_, done_, context_))
// Fill in a control transfer; the last five arguments are the s_setup. SET_CONTROL leaves the endpoint to c_node::send_request.
#define SET_CONTROL(r, buffer_, length_, direction_, short_ok_, done_, context_, setup_type_, setup_request_, value_, index_, setup_length_) \
	SET_CONTROL_ON(r, 0, buffer_, length_, direction_, short_ok_, done_, context_, setup_type_, setup_request_, value_, index_, setup_length_)
#define SET_CONTROL_ON(r, endpoint_, buffer_, length_, direction_, short_ok_, done_, context_, setup_type_, setup_request_, value_, index_, setup_length_) \
	((r)->size = sizeof(s_request), (r)->function = k_usb_control, \
	SET_DATA(r, endpoint_, buffer_, length_, direction_, short_ok_, done_, context_), \
	(r)->setup.type = (setup_type_), (r)->setup.request = (setup_request_), (r)->setup.value = (value_), (r)->setup.index = (index_), \
	(r)->setup.length = (setup_length_))
// Fills in a control transfer that is only an order: no data follows.
#define SET_CONTROL_NO_DATA(r, done_, context_, setup_type_, setup_request_, value_, index_) \
	SET_CONTROL(r, 0, 0, 0, 0, done_, context_, setup_type_, setup_request_, value_, index_, 0)

// Starts a timer whose end calls the deferred procedure `dpc`. The time is in units of 100 ns; below 0 it counts from now.
__forceinline void start_timer(KTIMER *timer, int64 time, KDPC *dpc)
{
	LARGE_INTEGER due;
	due.QuadPart = time;
	KeSetTimer(timer, due, dpc);
}

// Returns the number of a frame in 32 bits. The controller counts only 16. `high` is s_host::frame_high, which ohci_interrupt brings up to
// date each time bit 15 of the count changes. If bit 15 differs in the two, that interrupt is still to come: 0x8000 more.
__forceinline dword whole_frame(dword frame, dword high)
{
	return ((frame & 0x7fff) | high) + ((frame ^ high) & 0x8000);
}

extern c_nodes g_usb_nodes;

// usb_start.cpp
void __stdcall usb_start(dword count, s_preallocation *types);
void __stdcall usb_add_controller(s_resources *resources, dword size);

// usb_nodes.cpp
void *__stdcall usb_allocate_at_start(dword size, dword tag);
void __stdcall usb_finish_request(s_request *request);
long __stdcall usb_win32_error(long status);
long __stdcall usb_nt_status(long status);
word __stdcall usb_bus_time(word size, byte type, byte low_speed);
s_driver *__stdcall usb_find_driver(dword key);

// usb_enumeration.cpp
byte __fastcall usb_take_address(s_controller *controller);
void __fastcall usb_free_address(s_controller *controller, byte address);
void __stdcall usb_port_reset_done(long status, void *node);
void __stdcall usb_detach(c_node *node);
void __stdcall usb_enumerate_next(s_request *request, void *node);
void __stdcall usb_disable_port(s_request *request, void *node);
void __stdcall usb_root_port_removed(s_host *host, byte port);
void __stdcall usb_root_port_connected(s_host *host, byte port);
void usb_hub_count_active();
void usb_hub_count_idle();

// usb_hub.cpp
void __stdcall usb_hub_set_port(c_node *node, byte port, c_node *device, byte disable);
void __stdcall usb_hub_disable_before_enumeration(c_node *node);
void __stdcall usb_hub_set_active(s_hub *hub, dword active);
void __stdcall usb_hub_start_timer(dword purpose);
void __stdcall usb_hub_handle_port_changes(c_node *node);
void __stdcall usb_hub_close_control(s_request *request, void *node);
void __stdcall usb_hub_close(c_node *node);
void __stdcall usb_hub_ask_next_port(c_node *node);
void __stdcall usb_hub_port_change_cleared(s_request *request, void *node);

// ohci_start.cpp
void __stdcall ohci_allocate_memory(s_pool_need *pool);
void __stdcall ohci_find_controllers();
long __stdcall ohci_start(s_host *host, byte index, s_resources *resources);

// ohci_ports.cpp
void __fastcall ohci_report_port_changes(s_host *host, s_port_changes *changes);
void __stdcall ohci_reset_root_port(s_host *host, dword port, port_callback done, void *context);
void __stdcall ohci_disable_root_port(s_host *host, dword port);
void __fastcall ohci_root_hub_changed(s_host *host);

// ohci_requests.cpp
long __stdcall ohci_dispatch_request(s_host *host, s_request *request);
long __stdcall ohci_cancel_request(s_host *host, s_request *request);
s_endpoint *__stdcall ohci_take_endpoint();
long __fastcall ohci_open_endpoint(s_host *host, s_request *request);
long __fastcall ohci_get_endpoint_state(s_host *host, s_request *request);
long __fastcall ohci_set_endpoint_state(s_host *host, s_request *request);
void __fastcall ohci_unlink_control_request(s_host *host, s_request *request);
void __fastcall ohci_unlink_bulk_request(s_host *host, s_request *request);
void __fastcall ohci_unlink_interrupt_request(s_endpoint *endpoint, s_request *request);
void __fastcall ohci_cancel_queued_requests(s_host *host, s_endpoint *endpoint);
void __fastcall ohci_pause_endpoint(s_host *host, s_endpoint *endpoint);
long __fastcall ohci_close_endpoint(s_host *host, s_request *request);
long __fastcall ohci_flush_endpoint(s_host *host, s_request *request);

// ohci_endpoints.cpp
void __fastcall ohci_link_endpoint(s_host *host, s_endpoint *endpoint);
void __fastcall ohci_unlink_endpoint(s_host *host, s_endpoint *endpoint);
void __fastcall ohci_link_interval(s_host *host, dword address, byte index);
long __fastcall ohci_link_periodic_endpoint(s_host *host, s_endpoint *endpoint);
void __fastcall ohci_unlink_periodic_endpoint(s_host *host, s_endpoint *endpoint);

// ohci_interrupt.cpp
void __fastcall ohci_follow_sound_clock(s_host *host);
void __fastcall ohci_request_done(s_host *host, s_endpoint *endpoint, s_request *request);
void __fastcall ohci_descriptor_freed(s_host *host, s_endpoint *endpoint);
void __fastcall ohci_descriptor_failed(s_host *host, s_transfer_descriptor *descriptor);
void __fastcall ohci_descriptor_done(s_host *host, s_transfer_descriptor *descriptor);
byte __fastcall ohci_finish_canceled(s_host *host, dword frame);
void __fastcall ohci_cancel_running(s_host *host, s_endpoint *endpoint);
byte __fastcall ohci_finish_flushed(s_host *host, dword frame);
byte __fastcall ohci_finish_closed(s_host *host, dword frame);

// ohci_isochronous.cpp
long __fastcall ohci_open_isochronous(s_host *host, s_request *request);
long __fastcall ohci_close_isochronous(s_host *host, s_request *request);
long __fastcall ohci_attach_isochronous_buffer(s_host *host, s_request *request);
long __fastcall ohci_start_isochronous(s_host *host, s_request *request);
long __fastcall ohci_stop_isochronous(s_host *host, s_request *request);
void __fastcall ohci_free_isochronous(s_host *host, s_request *request);
void __fastcall ohci_isochronous_done(s_host *host, s_isochronous_descriptor *descriptor);

// ohci_transfers.cpp
long __fastcall ohci_transfer(s_host *host, s_request *request);
dword __fastcall ohci_count_descriptors(s_request *request, s_endpoint *endpoint);
dword __fastcall ohci_next_page_piece(byte **buffer, dword *left, dword *count);
void __fastcall ohci_start_request(s_host *host, s_endpoint *endpoint, s_request *request);
void __fastcall ohci_start_interrupt_requests(s_host *host, s_endpoint *endpoint);
void __fastcall ohci_start_bulk_requests(s_host *host);
void __fastcall ohci_start_control_requests(s_host *host);

// ohci_pool.cpp
void __stdcall ohci_free_descriptor(s_transfer_descriptor *descriptor);
s_transfer_descriptor *__stdcall ohci_take_descriptor(byte tag);
byte __stdcall ohci_reserve_control_descriptors(word count);
byte __stdcall ohci_reserve_bulk_descriptors(word count);
void *__stdcall ohci_take_isochronous_block();
dword __fastcall ohci_current_frame(s_host *host);
dword __fastcall ohci_reverse_bits(dword count, dword value);

// input_devices.cpp
s_input_type *__fastcall input_find_type_by_id(byte id, byte *index);
void __stdcall input_device_changed(s_device_type *type, dword slot, byte connected);

// input_polling.cpp
dword __fastcall input_open_at(s_input_type *type, dword slot, s_input **out, s_polling *polling);
void __fastcall input_close(s_input *input);
dword __fastcall input_send_feedback(s_input *input, s_feedback *feedback);
void __fastcall input_wait_for_request(c_node *node, s_request *request, KEVENT *event);

// Sends a request whose callback signals `event`, and waits for its end as input_wait_for_request does. The caller has raised the interrupt
// level to that of deferred procedures; it goes back to `irql` for the wait and is raised again after it. Returns 1 if the device is still
// there, 0 if it was taken out meanwhile.
__forceinline long input_send_and_wait(s_input *input, s_input_device *device, s_request *request, KEVENT *event, KIRQL *irql)
{
	device->node->send_request(request);
	KfLowerIrql(*irql);
	input_wait_for_request(device->node, request, event);
	*irql = KeRaiseIrqlToDpcLevel();
	return input->device != 0 && !(device->flags & k_input_device_removed);
}
void __stdcall input_set_event_when_done(s_request *request, void *event);

// memory_unit.cpp
long __stdcall memory_unit_mount(dword port, dword socket_index, STRING *name);
void __stdcall memory_unit_unmount(dword port, dword socket_index);
DEVICE_OBJECT *__stdcall memory_unit_device(dword port, dword socket_index);
void __stdcall memory_unit_free(s_unit *unit);

// memory_unit_disk.cpp
void __stdcall memory_unit_start_request(DEVICE_OBJECT *device, IRP *irp);

// memory_unit_command.cpp
void __fastcall memory_unit_send_command(s_unit *unit);

// memory_unit_helpers.cpp
void __fastcall memory_unit_run_command(s_unit *unit);
void __stdcall memory_unit_start_next_partial_write();
void __fastcall memory_unit_mark_corrupt(s_transfer *transfer);
dword __stdcall memory_unit_swap_dword(dword value);
long __stdcall memory_unit_is_power_of_two_above_one(dword value);
byte __stdcall memory_unit_lowest_bit(dword value);

// tables that the linker collects from the object files: the drivers, and the types of input devices. An entry may be 0
extern s_driver *g_drivers_begin[];
extern s_driver *g_drivers_end[];
extern s_input_type *g_input_types_begin[];
extern s_input_type *g_input_types_end[];

extern word g_input_device_count;          // number of records in g_input_devices
extern word g_input_devices_used;
extern s_input_device *g_input_devices;
extern s_input *g_free_inputs;
extern KTIMER g_attach_timer;              // runs out if an input device takes too long to answer while it is being attached
extern byte g_more_hubs;                   // set = room for 14 hubs instead of 6, and a hub may sit behind a hub
