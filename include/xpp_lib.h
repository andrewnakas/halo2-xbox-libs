// The section XPP: the USB host stack, the input devices, the memory units and the headsets.
//
// Begin with s_request: everything that a driver wants from the USB is such a record. This is its way:
//   a driver           fills it with one of the SET_ macros at the end of this header, and calls
//   c_node::send_request   (usb_nodes.cpp), which adds the address of the device, and
//   ohci_dispatch_request  (ohci_requests.cpp), which hands it to the function for its kind; a transfer goes on to
//   ohci_transfer      (ohci_transfers.cpp), which puts it into a queue and cuts it into descriptors for the controller.
//   ohci_interrupt_dpc (ohci_interrupt.cpp) finds the finished descriptors, and usb_finish_request calls the driver's callback.
// How a new device finds its driver stands in usb_enumeration.cpp.
//
// Words that all comments use:
//   the controller     the USB host controller of the console (OHCI)
//   the root hub       the part of the controller that has the console's own ports
//   a node             our record of a hub, a device or an interface of a device (c_node)
//   a descriptor       in the ohci_ files: a transfer descriptor, one packet for the controller. Elsewhere: what a device tells about itself
//   to finish a request  to set its status and call its callback
//   the title          the game
#pragma once
#include <xboxkrnl/xboxkrnl.h>
#include "layout_checks.h"

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
	int memcmp(const void *, const void *, unsigned int);
	void __stdcall SetLastError(unsigned long);
	void __stdcall XAutoPowerDownResetTimer();
	int __cdecl sprintf(char *, const char *, ...);
}
#pragma intrinsic(memcpy, memset, memcmp)

#define HIBYTE(x) ((byte)((word)(x) >> 8))
#define LOBYTE(x) ((byte)(x))

// ---- numbers with a meaning (the names marked "ours" are made up for this source)

// The kernel's unit of time is 100 ns. Its timers take a time from now as a negative number, so they get -MILLISECONDS(n).
#define MILLISECONDS(n)          ((n) * 10000)

// what a request asks for (s_request::function), ours. Bit 6: the answer may come later; then send_request waits for it if the
// caller gives no callback. Bit 7: about the control endpoint of a node
#define k_usb_may_come_later       0x40
#define k_usb_open                 0x02
#define k_usb_get_state            0x04
#define k_usb_set_state            0x05
#define k_usb_get_frame            0x07
#define k_usb_open_isochronous     0x09
#define k_usb_attach_buffer        0x0b
#define k_usb_start                0x0c
#define k_usb_stop                 0x0d
#define k_usb_control              0x40
#define k_usb_transfer             0x41
#define k_usb_close                0x43
#define k_usb_flush                0x46
#define k_usb_close_isochronous    0x4a
#define k_usb_open_control         0x82
#define k_usb_close_control        0xc3

// status of a request, ours. The two highest bits are its class: 0 good, 1 not over yet, 2 and 3 failed.
// k_usb_condition | n = the controller's own condition code n (OHCI)
#define k_usb_status_class         0xc0000000
#define IS_PENDING(status)       (((status) & k_usb_status_class) == k_usb_pending)
#define k_usb_condition            0xc0000000
#define k_usb_reset_low_speed      0x01000000    // the port is reset, and its device is a slow one
#define k_usb_pending              0x40000000
#define k_usb_cancelling           0x40020000
#define k_usb_wrong_length         0x80000000
#define k_usb_no_memory            0x80000100
#define k_usb_unknown_function     0x80000200
#define k_usb_no_such_port         0x80000300
#define k_usb_not_supported        0x80000400
#define k_usb_too_long             0x80000500
#define k_usb_failed               0x80000600
#define k_usb_device_gone          0x80000700
#define k_usb_no_bandwidth         0x80000800
#define k_usb_halted               0xc0000004
#define k_usb_cancelled            0xc000000f
#define k_usb_bad_frame            0xc0000b00
#define k_usb_ring_full            0xc0000d00
#define k_usb_already_running      0xc0000e00
#define k_usb_not_running          0xc0000f00
#define k_usb_ring_not_full        0xc0001000

// types of a node, ours
#define k_node_root                0
#define k_node_hub                 1
#define k_node_device              2       // with a driver for the whole device
#define k_node_single              3       // a device with one interface
#define k_node_composite           4       // a device with several interfaces, which are its children
#define k_node_interface           5
#define k_node_current             0xfd    // being enumerated
#define k_node_waiting             0xfe    // in the queue of the enumeration
#define k_node_free                0xff

#define k_node_none                0x80    // in c_node::parent, child and sibling: there is no such node
#define k_node_low_speed           0x80    // in c_node::port: a slow device
#define k_node_port                0x7f    // in c_node::port: the number of the port, from 1
#define k_type_index_none          0xff

// The slot of a device (c_node::slot): 0..3 = in a port of the console, or in the first socket of the controller there;
// 16..19 = in the second socket.
#define k_slot_second_socket       16
#define k_slot_none                0x20    // not a place for devices: no driver is asked

#define k_hardware_built_in_hub    1       // XboxHardwareInfo.Flags: a hub sits in the first port of the root, and all devices behind it

#define k_enumeration_tries        5       // how often a new device may fail before it is left alone, the first time not counted
#define USB_SETTLE_TIME          MILLISECONDS(100)    // what a new device gets before its port is reset

// stages of the enumeration (c_nodes::state), ours. Nothing reads them; perhaps they are for the debugger.
#define k_stage_reset              0       // the port is being reset
#define k_stage_packet_size        1       // the first 8 bytes of the device descriptor are asked for
#define k_stage_address            2       // they have come, or not; the device gets its address
#define k_stage_close              3       // the control endpoint is closed: for the new address, or for good
#define k_stage_configuration      4       // the descriptor of the configuration is asked for
#define k_stage_select             5       // it has come, or not; the configuration is selected
#define k_stage_interfaces         6       // that is done, or failed; the interfaces are looked at
#define k_stage_attached           7       // a driver has answered
#define k_stage_disable            8       // it failed: the port is being disabled
#define k_stage_disabled           9
#define k_stage_failed             10      // tries again or gives up
#define k_stage_settle             0x80    // waits before the reset
#define k_stage_after_reset        0x81    // waits before k_stage_packet_size
#define k_stage_after_address      0x84    // waits before k_stage_configuration

// what the timer of the enumeration waits for (c_nodes::timer_state), ours
#define k_enumeration_timer_settle     0   // the end of USB_SETTLE_TIME
#define k_enumeration_timer_request    1   // a request that has five seconds
#define k_enumeration_timer_reset      2   // the pause after a reset
#define k_enumeration_timer_address    3   // the pause after a new address

// types of an endpoint (USB)
#define k_endpoint_control         0
#define k_endpoint_isochronous     1
#define k_endpoint_bulk            2
#define k_endpoint_interrupt       3
#define k_endpoint_type_mask       3       // in s_endpoint_descriptor::attributes
#define k_endpoint_in              0x80    // in the number of an endpoint: the data goes to the console

// direction of a transfer (OHCI)
#define k_direction_setup          0
#define k_direction_out            1       // to the device
#define k_direction_in             2

// the first byte of a control transfer (s_setup::type, USB): add up one of each group
#define k_setup_in                 0x80    // the answer of the device follows
#define k_setup_class              0x20    // the request belongs to the class of the device
#define k_setup_vendor             0x40    // the request belongs to the maker of the device
#define k_setup_interface          1       // it is for an interface; without one of these three for the device
#define k_setup_endpoint           2
#define k_setup_port               3       // for a port of a hub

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

#define k_class_input              3       // the class HID (USB)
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

// for a status of the kernel. Not nxdk's NT_ERROR, which shifts: retail masks
#define IS_ERROR(status)               (((status) & 0xc0000000) == 0xc0000000)

// public names of Windows that nxdk's headers lack
#define k_sl_pending_returned            1
#define E_NOTIMPL                      0x80004001
#define E_ABORT                        0x80004004
#define E_FAIL                         0x80004005
#define STATUS_DATA_ERROR              0xc000003e
#define STATUS_DEVICE_NOT_CONNECTED    0xc000009d
#define STATUS_UNRECOGNIZED_VOLUME     0xc000014f
#define STATUS_IO_DEVICE_ERROR         0xc0000185
#define STATUS_REQUEST_ABORTED         0xc0000240
#define ERROR_ACCESS_DENIED            5
#define ERROR_OUTOFMEMORY              14
#define ERROR_GEN_FAILURE              31
#define ERROR_SHARING_VIOLATION        32
#define ERROR_NOT_SUPPORTED            50
#define ERROR_INVALID_PARAMETER        87
#define ERROR_BUSY                     170
#define ERROR_IO_PENDING               0x3e5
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

// ---- requests to the host controller

typedef void (__stdcall *request_callback)(s_request *request, void *context);

#pragma pack(push, 1)
struct s_setup                    // the 8 bytes of a control transfer
{
	byte type;
	byte request;
	word value;
	word index;
	word length;
};
CHECK_SIZE(s_setup, 0x8);

#define k_request_size_state       0x18    // s_request::size, how much of the record is used, for a request about a state,
#define k_request_size_open        0x20    // and for one that opens an endpoint. The others have records of their own, or use all of it

// s_request::flags, of a transfer
#define k_request_is_cancelled     1
#define k_request_is_queued        2       // waits in a queue of ours
#define k_request_is_started       4       // the controller has its descriptors
#define k_request_is_finished      8

// s_request::state. k_usb_get_state answers with the first two; k_usb_set_state takes 1, 4 and 8
#define k_endpoint_state_halted    1       // to set: leave the halt as it is, otherwise it is cleared
#define k_endpoint_state_busy      2       // has requests
#define k_endpoint_state_data0     4       // begin again with the packet DATA0
#define k_endpoint_state_data1     8

struct s_request
{
	byte size;                    // 0x0
	byte function;                // 0x1
	word unknown_02;
	long status;                  // 0x4
	request_callback done;        // 0x8
	void *context;                // 0xc
	void *endpoint;               // 0x10
	union
	{
		struct                    // open an endpoint
		{
			byte address;         // 0x14
			byte number;          // 0x15
			byte type;            // 0x16
			byte interval;        // 0x17
			dword *toggle;        // 0x18
			word packet_size;     // 0x1c
			byte low_speed;       // 0x1e
			byte unknown_1f;
		} open;
		struct
		{
			s_request *link;      // 0x14: the next one that waits for the end of the frame
			union
			{
				s_request *next;  // 0x18
				dword *toggle;
			};
		} close;
		dword state;              // 0x14
		struct                    // open an isochronous endpoint
		{
			byte address;         // 0x14
			byte number;          // 0x15
			word packet_size;     // 0x16
			word repeat;          // 0x18
		} open_isochronous;
		struct                    // a buffer for an isochronous endpoint
		{
			byte delay;           // 0x14
			byte unknown_15[3];
			s_isochronous_buffer *buffer;    // 0x18
		} attach;
		struct                    // start an isochronous endpoint
		{
			dword frame;          // 0x14
			byte at_once;         // 0x18
		} start;
		struct                    // a transfer
		{
			dword length;         // 0x14
			void *buffer;         // 0x18
			byte direction;       // 0x1c: k_direction_out or k_direction_in
			byte short_ok;        // 0x1d: the transfer may end before `length`
			byte interrupt_delay; // 0x1e: how many frames the controller may wait before it reports the end; always 0
			byte unknown_1f;
			union
			{
				dword field_20;
				struct
				{
					union         // 0x20
					{
						word descriptors_needed;    // while the request is queued
						word locked_bytes;          // once it is started: bytes of the buffer that are locked in memory
					};
					word flags;   // 0x22: REQUEST_IS_...
				};
			};
			union
			{
				dword field_24;
				s_request *queued;    // 0x24: the next one in the queue
			};
			s_setup setup;        // 0x28
		};
	};
};
CHECK_SIZE(s_request, 0x30);

struct s_transfer_request         // the first 0x28 bytes, enough for a transfer
{
	byte size;                    // 0x0
	byte function;                // 0x1
	word unknown_02;
	long status;                  // 0x4
	byte body[0x20];              // 0x8: laid out as in s_request, up to `setup`
};
CHECK_SIZE(s_transfer_request, 0x28);

struct s_close_request            // the first 0x1c bytes of a request, enough to close an endpoint
{
	byte size;                    // 0x0
	byte function;                // 0x1
	word unknown_02;
	long status;                  // 0x4
	request_callback done;        // 0x8
	void *context;                // 0xc
	void *endpoint;               // 0x10
	s_request *link;              // 0x14: as in s_request::close
	s_request *next;              // 0x18
};
CHECK_SIZE(s_close_request, 0x1c);

// ---- what the drivers ask for before the memory of the host stack is allocated

// Where the devices of a need sit (s_need::type), ours. Told from who uses them: the controllers of the players, the headsets,
// the memory units.
#define k_need_at_port             0       // in a port of the console, at most 4
#define k_need_one_socket          1       // in one socket of a controller, at most 4
#define k_need_two_sockets         2       // in both sockets, at most 8

struct s_need                     // 0xa bytes
{
	byte type;                    // 0x0: NEED_...
	byte count;                   // 0x1
	byte interfaces;              // interfaces of one device
	byte control_endpoints;
	byte bulk_endpoints;
	byte interrupt_endpoints;
	byte control_descriptors;     // transfer descriptors of the largest control request
	byte bulk_descriptors;        // of all bulk requests that run at once
	byte isochronous_endpoints;
	byte isochronous_descriptors; // in the ring of each isochronous endpoint
};
CHECK_SIZE(s_need, 0xa);
#pragma pack(pop)

struct s_pool_need                // 0x10 bytes
{
	dword endpoints;
	dword isochronous_endpoints;
	dword descriptors;            // transfer descriptors
	byte control_descriptors;
	byte bulk_descriptors;
	byte isochronous_descriptors;
	byte unknown_0f;

	void allocate_memory();
};
CHECK_SIZE(s_pool_need, 0x10);

#define k_needs_per_list 5

struct s_preallocation { void *type; dword count; };
CHECK_SIZE(s_preallocation, 0x8);

// @symbol ??0c_needs@@QAE@KPAUs_preallocation@@@Z 0x40af96
struct c_needs                    // 0xb4 bytes
{
	// The four largest values of each field, sorted downwards; the fifth place takes what falls out. `interfaces` has only one value,
	// the largest, in the first place.
	s_need at_port[k_needs_per_list];       // 0x0
	s_need one_socket[k_needs_per_list];    // 0x32
	s_need two_sockets[k_needs_per_list];   // 0x64
	dword type_count;             // 0x98
	s_preallocation *types;       // 0x9c
	byte node_count;              // 0xa0
	byte most_interfaces;         // the most interfaces a device may have
	s_pool_need pool;             // 0xa4

	c_needs(dword count, s_preallocation *types);
	dword preallocated_count(void *type);
	long no_preallocation();
	void add_need(s_need *need);
	void sum_needs();
};
CHECK_SIZE(c_needs, 0xb4);

// ---- the tree of hubs, devices and interfaces

struct s_controller
{
	dword index;                  // 0x0
	c_node *root;                 // 0x4
	dword addresses[4];           // 0x8: one bit per used device address
	// the state of the host controller follows at 0x18
};
CHECK_SIZE(s_controller, 0x18);
#define HOST(controller) ((s_host *)((s_controller *)(controller) + 1))

// @symbol ??0c_node@@QAE@XZ 0x40c251
// @symbol ??_H@YGXPAXIHP6EPAX0@Z@Z 0x20670
struct c_node                     // 0x20 bytes
{
	byte type;                    // 0x0: k_node_root .. k_node_free
	byte parent;                  // 0x1: number of the node, or k_node_none; in a free node the next free one
	byte child;                   // 0x2: the same; in a node for an interface the number of the interface
	byte sibling;                 // 0x3
	byte port;                    // 0x4: k_node_port and k_node_low_speed
	byte address;                 // 0x5: in a node that waits for its enumeration, the tries that are left
	byte packet_size;             // 0x6
	byte type_index;              // which public type of the driver, or k_type_index_none
	void *endpoint;               // 0x8: the control endpoint
	s_controller *controller;     // 0xc
	union
	{
		c_node *next;             // 0x10
		s_driver *driver;
	};
	dword slot;                   // 0x14: see k_slot_second_socket
	union
	{
		LARGE_INTEGER time;       // 0x18: when a node that waits for its enumeration has settled
		struct
		{
			dword toggle;         // 0x18: where each closed endpoint goes on, DATA0 or DATA1; out in the low half, in in the high one
			void *extension;      // 0x1c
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
	void attach_driver(dword kind);
};
CHECK_SIZE(c_node, 0x20);

#pragma pack(push, 1)
struct s_interface_descriptor
{
	byte length, type, number, alternate, endpoint_count, class_code, subclass, protocol, string;
};
CHECK_SIZE(s_interface_descriptor, 0x9);

struct s_device_descriptor
{
	byte length, type;
	word version;
	byte class_code, subclass, protocol, packet_size;
};
CHECK_SIZE(s_device_descriptor, 0x8);

struct s_configuration
{
	byte length, type;
	word total_length;
	byte interface_count;         // 0x4
	byte value;                   // 0x5
	byte unknown_06[0x4a];
};
CHECK_SIZE(s_configuration, 0x50);

struct s_endpoint_descriptor
{
	byte length;
	byte type;
	byte address;
	byte attributes;
	word packet_size;
	byte interval;
};
CHECK_SIZE(s_endpoint_descriptor, 0x7);
#pragma pack(pop)

struct c_nodes                    // 0xe8 bytes: all nodes, and the state of the enumeration
{
	byte busy;                    // 0x0
	byte removed;                 // the device was taken out while it is being enumerated
	byte tries;                   // 0x2: how often the current device may still be tried
	byte state;                   // 0x3: STAGE_...
	s_request request;            // 0x4
	KDPC dpc;                     // 0x34
	KTIMER timer;                 // 0x50
	byte timer_state;             // 0x78: ENUMERATION_TIMER_...
	byte free;                    // 0x79: number of the first free node
	byte count;                   // 0x7a
	byte most_interfaces;
	c_node *waiting;              // 0x7c
	c_node *current;              // 0x80
	s_device_descriptor device;   // 0x84: its first 8 bytes
	union
	{
		byte configuration[0x50]; // 0x8c
		s_configuration header;
	};
	byte *interface_descriptor;   // 0xdc
	c_node *nodes;                // 0xe0
	dword active_hubs;

	void allocate(dword node_count, dword max_interfaces);
	c_node *take_node();
	void free_node(c_node *node);
};
CHECK_SIZE(c_nodes, 0xe8);

// ---- the host controller

#define PAGE_SHIFT               12
#define k_page_offset              (PAGE_SIZE - 1)

// bits of the registers (OHCI)
#define k_control_ratio            2       // three control packets for each bulk packet
#define k_control_periodic         4       // the lists that the controller works on
#define k_control_isochronous      8
#define k_control_control          0x10
#define k_control_bulk             0x20
#define k_control_operational      0x80    // state 2 of the controller
#define k_control_routed           0x100   // the interrupts go to the firmware
#define k_state_reset              0       // values of the field `state` in the same register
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

// condition of a descriptor (OHCI). The number of an isochronous packet's condition stands in the high four bits of its status
#define k_condition_good           0
#define k_condition_data_overrun   8       // the device sent more than was asked for
#define k_condition_data_underrun  9       // it sent less
#define k_condition_not_accessed   14      // what we write: the controller has not been there yet
#define k_condition_cancelled      15      // ours: the request was cancelled

#define k_delay_no_interrupt       7       // s_transfer_descriptor::control.delay: do not report the end of this one
#define k_toggle_data0             2       // s_transfer_descriptor::control.toggle. Below 2: as the endpoint says
#define k_toggle_data1             3

// s_endpoint::flags, ours. The first three are for isochronous endpoints
#define k_endpoint_repeats         1       // plays its ring of buffers round and round
#define k_endpoint_runs            2
#define k_endpoint_stopped         4       // was running; the controller may use it until the frame s_endpoint::frame
#define k_endpoint_closing         0x10
#define k_endpoint_paused          0x20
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
// have the places n to 2n - 1.
#define k_interval_count           64
#define k_frame_bits               12000   // bit times in a frame, about

struct s_registers                // OHCI
{
	dword revision;               // 0x0
	dword control;                // 0x4
	dword command_status;         // 0x8
	dword interrupt_status;       // 0xc
	dword interrupt_enable;       // 0x10
	dword interrupt_disable;      // 0x14
	dword hcca;                   // 0x18
	dword period_current;         // 0x1c
	dword control_head;           // 0x20
	dword control_current;        // 0x24
	dword bulk_head;              // 0x28
	dword bulk_current;           // 0x2c
	dword done_head;              // 0x30
	dword frame_interval;         // 0x34
	dword frame_remaining;        // 0x38
	dword frame_number;           // 0x3c
	dword periodic_start;         // 0x40
	dword low_speed_threshold;    // 0x44
	dword root_a;                 // 0x48
	dword root_b;                 // 0x4c
	dword root_status;            // 0x50
	dword root_port[4];           // 0x54
};
CHECK_SIZE(s_registers, 0x64);

struct s_isochronous_descriptor;

struct s_endpoint                 // 0x30 bytes: what the controller reads (OHCI), and our own part
{
	union
	{
		dword value;
		struct
		{
			dword address : 7;
			dword number : 4;
			dword direction : 2;
			dword low_speed : 1;
			dword skip : 1;
			dword isochronous : 1;
			dword packet_size : 11;
			dword unused : 5;
		};
	} control;                    // 0x0
	dword tail;                   // 0x4
	dword head;                   // 0x8
	dword next_address;           // 0xc
	byte flags;                   // 0x10: k_endpoint_repeats .. k_endpoint_frame_more
	byte type;                    // 0x11: k_endpoint_control .. k_endpoint_interrupt
	byte interval_index;          // 0x12: its place in the tree of intervals
	byte interval;                // 0x13
	dword address;                // 0x14: of this structure, for the controller
	s_endpoint *next;             // 0x18
	dword frame;                  // 0x1c: the first frame in which the controller leaves it alone
	byte pauses;                  // 0x20: how many wait for that
	byte unknown_21;
	word bandwidth;               // 0x22: bit times of its packet
	union
	{
		struct
		{
			word used;            // 0x24: transfer descriptors of an interrupt endpoint
			byte pending;         // 0x26: requests in the queue
			byte running;         // 0x27: requests the controller has
			s_request *queue;     // 0x28: of an interrupt endpoint
			s_request *queue_end; // 0x2c
		};
		struct
		{
			byte limit;           // 0x24: number of descriptors of an isochronous endpoint
			byte attached;        // 0x25: how many of them have a buffer
			byte current;         // 0x26: the one for the next buffer
			byte unknown_27;
			dword next_frame;     // 0x28: the first one without a buffer
			s_isochronous_descriptor *descriptors;    // 0x2c
		};
	};
};
CHECK_SIZE(s_endpoint, 0x30);

struct s_transfer_descriptor      // 0x20 bytes
{
	union
	{
		dword value;
		struct
		{
			dword unused : 16;
			dword isochronous : 1;
			dword unused_17 : 1;
			dword rounding : 1;
			dword direction : 2;
			dword delay : 3;
			dword toggle : 2;
			dword errors : 2;
			dword condition : 4;
		};
	} control;                    // 0x0
	dword buffer;                 // 0x4: address of the next byte, 0 when all are done
	dword next;                   // 0x8
	dword end;                    // 0xc: address of the last byte
	dword address;                // 0x10
	union
	{
		s_endpoint *endpoint;     // 0x14
		s_transfer_descriptor *free;
	};
	s_request *request;           // 0x18
	byte flags;                   // 0x1c: k_last_of_request or 0
	byte length;                  // 0x1d
	byte kind;                    // 0x1e: KIND_...
	byte allocation_tag;          // 0x1f: number of the host; 0xfe less that number for the bytes of a k_kind_setup; 0xff free
};
CHECK_SIZE(s_transfer_descriptor, 0x20);

struct s_isochronous_buffer       // what the caller hands over
{
	dword count;                  // 0x0: packets, 1 to 8
	byte *data;                   // 0x4
	word lengths[8];              // 0x8
	void (__stdcall *done)(void *result, void *context);    // 0x18
	void *context;                // 0x1c
};
CHECK_SIZE(s_isochronous_buffer, 0x20);

struct s_isochronous_descriptor   // 0x40 bytes
{
	union
	{
		dword value;
		struct
		{
			dword frame : 16;
			dword isochronous : 1;    // set by us, to tell the two kinds of descriptors apart
			dword unused : 4;
			dword delay : 3;
			dword count : 3;
			dword unused_27 : 1;
			dword condition : 4;
		};
	} control;                    // 0x0
	dword buffer;                 // 0x4
	dword next;                   // 0x8
	dword end;                    // 0xc
	word offsets[8];              // 0x10
	s_endpoint *endpoint;         // 0x20
	void (__stdcall *done)(void *result, void *context);    // 0x24
	void *context;                // 0x28
	byte index;                   // 0x2c
	byte previous;                // 0x2d
	word unknown_2e;
	word saved[8];                // 0x30: the offsets as they were
};
CHECK_SIZE(s_isochronous_descriptor, 0x40);

struct s_resources                // 0x28 bytes: where the host controller sits
{
	byte unknown_00[0x10];
	byte type;                    // 0x10: 3 = memory
	dword address;                // 0x14
	dword length;                 // 0x18
	dword vector;                 // 0x1c
	dword unknown_20;
	KIRQL irql;                   // 0x24
};
CHECK_SIZE(s_resources, 0x28);

struct s_port_changes { word changed; word connected; };   // one bit per port of the root hub
CHECK_SIZE(s_port_changes, 0x4);

struct s_shared                   // what the controller reads and writes in memory
{
	dword periodic[k_interval_leaves];  // 0x0: the first endpoint for each of 32 frames
	word frame;                   // 0x80
	word unknown_82;
	dword done_head;              // 0x84
};
CHECK_SIZE(s_shared, 0x88);

union s_frame_interval
{
	dword value;
	struct
	{
		dword interval : 14;
		dword unused : 2;
		dword largest_packet : 15;
		dword toggle : 1;
	};
};
CHECK_SIZE(s_frame_interval, 0x4);

struct s_interval                 // 0x10 bytes: the endpoints polled every n frames
{
	word unknown_00;
	word own;                     // 0x2: bandwidth of its endpoints, in bit times like the next two
	word below;                   // 0x4: the larger one of its two branches
	word above;                   // 0x6: of the shorter intervals that share its frames
	s_endpoint *first;            // 0x8
	s_endpoint *last;             // 0xc
};
CHECK_SIZE(s_interval, 0x10);

struct s_host                     // 0x4e0 bytes
{
	volatile s_registers *registers;   // 0x0
	dword resource;               // 0x4
	union
	{
		void *hcca;               // 0x8
		s_shared *shared;
	};
	s_interval intervals[k_interval_count];     // 0xc: a tree, 0 = the root (every frame), 32..63 the leaves
	s_endpoint *control_list;     // 0x40c
	s_endpoint *bulk_list;        // 0x410
	word periodic_limit;          // bandwidth of a frame that polled endpoints may use
	word largest_packet;
	dword frame_high;             // 0x418: continues the 16 bits of the controller, see whole_frame
	s_request *control_queue;     // 0x41c
	s_request *control_queue_end; // 0x420
	s_request *bulk_queue;        // 0x424
	s_request *bulk_queue_end;    // 0x428
	s_request *cancelled;         // 0x42c: lists of what waits for the end of the frame
	s_request *flushed;           // 0x430
	s_request *closed;            // 0x434
	dword interrupts;             // 0x438: those that ohci_interrupt has left to ohci_interrupt_dpc
	dword unknown_43c;
	KDPC interrupt_dpc;           // 0x440
	dword index;                  // 0x45c
	byte port_count;              // 0x460
	byte connected;               // 0x461: one bit per port
	byte unknown_462[0x470 - 0x462];
	void (__stdcall *port_done)(long status, void *context);    // 0x470
	void *port_context;           // 0x474
	KTIMER port_timer;            // 0x478
	KDPC port_dpc;                // 0x4a0
	byte unknown_4bc[4];
	HAL_SHUTDOWN_REGISTRATION shutdown;   // 0x4c0
	long clock_offset;            // 0x4d0: how far the sound clock was behind at the first look, in samples (ohci_follow_sound_clock)
	long clock_drift;             // 0x4d4: how much more it was behind at the last change, in frames
	dword clock_frame;            // 0x4d8: when that was
	dword unknown_4dc;
};
CHECK_SIZE(s_host, 0x4e0);

struct s_host_globals
{
	dword to_physical;            // 0x0: address of the pool minus its physical address
	byte *areas[1];               // 0x4: what a controller shares with us; the start of the pool
	s_endpoint *endpoints;        // 0x8: free ones
	s_transfer_descriptor *descriptors;       // 0xc: free ones
	s_transfer_descriptor *first_descriptor;  // 0x10
	s_transfer_descriptor *last_descriptor;   // 0x14
	dword field_18;
	dword field_1c;
	word control_limit;           // descriptors for control requests
	word control_left;
	word bulk_limit;              // descriptors for bulk requests
	word bulk_left;
	void *isochronous_endpoints;  // 0x28: free ones
	dword ring_size;              // number of descriptors of an isochronous endpoint
	byte unknown_30[0x10];
	KINTERRUPT interrupts[1];     // 0x40
};
CHECK_SIZE(s_host_globals, 0xb0);
extern s_host_globals g_host_memory;

// ---- hubs

union s_port_status
{
	dword value;
	struct { word current; word changed; };
};
CHECK_SIZE(s_port_status, 0x4);

// s_hub::flags, ours; bit 4 is `active`
#define k_hub_used                 1
#define k_hub_removed              2
#define k_hub_failed               8       // gave up after errors, no request is under way

struct s_hub                      // 0x40 bytes
{
	union
	{
		byte flags;               // 0x0: HUB_...
		struct
		{
			byte unknown_flags : 4;
			byte active : 1;
		};
	};
	byte number;                  // 0x1: of the interrupt endpoint
	byte port_count;              // 0x2
	byte port;                    // 0x3: the one being asked, 0 = the hub itself
	byte waiting;                 // 0x4: what has changes: bit 0 the hub itself, bit n port n
	byte connected;               // 0x5: which ports have a device: bit 0 port 1, bit n port n + 1
	byte errors;                  // 0x6: in a row
	byte packet_size;             // 0x7
	s_request request;            // 0x8
	s_port_status status;         // 0x38
	void *endpoint;               // 0x3c
};
CHECK_SIZE(s_hub, 0x40);
extern KTIMER g_hub_timer;
extern s_hub *g_new_hub;         // counts as active for its first 75 ms, whether it reports something or not
extern word g_hub_count;          // number of hubs
extern word g_hubs_used;          // how many are used
extern s_hub *g_hubs;

// ---- device drivers

struct s_public_type;

#define k_driver_of_devices        0x81    // the class is that of a whole device,
#define k_driver_of_interfaces     0x82    // or that of an interface

struct s_driver                   // describes one driver of a device or interface class
{
	byte kind;                    // DRIVER_OF_...
	byte class_code;              // 0x1
	byte field_2;
	byte field_3;
	void (__stdcall *start)(c_needs *);    // 0x4
	void (__stdcall *attach)(c_node *);    // 0x8
	void (__stdcall *detach)(c_node *);    // 0xc
	dword type_count;
	union
	{
		void *types_memory;
		s_public_type **types;    // 0x14
	};
};
CHECK_SIZE(s_driver, 0x18);

// ---- input devices

struct s_input;
struct s_input_device;

struct s_public_type { dword current; dword changed; dword previous; };   // one bit per slot
CHECK_SIZE(s_public_type, 0xc);

#define k_input_header_size        2       // a report begins with its number and its size
#define k_input_report_most        0x20    // bytes of the largest report, with its header
#define k_input_id_keyboard        2       // s_input_type::id
#define k_input_id_mouse           4

// s_input_type::flags, ours. Neither of the two for sockets: sits in a port of the console
#define k_input_type_no_capabilities   1       // cannot be asked for its capabilities
#define k_input_type_bare_output       2       // its output reports are sent without the header
#define k_input_type_one_socket        4       // as k_need_one_socket
#define k_input_type_two_sockets       8       // as k_need_two_sockets
#define k_input_type_no_state          0x10    // input_get_state does not work with it
#define k_input_type_no_output         0x20    // input_set_state does not work with it
#define k_input_type_no_first_report   0x40    // input_open_at does not ask for a report at once

// s_input_device::flags, ours; the high four bits are `errors`
#define k_input_device_used        1
#define k_input_device_removed     2
#define k_input_device_ready       8       // is attached and may be opened

#define k_input_failed_polls       4       // so many in a row reset the device

// s_input::flags, ours
#define k_input_closed             1       // by the title, which waits for the event `closed`
#define k_input_control_open       2       // the control endpoint is open
#define k_input_close_begun        4       // the endpoints are being closed, for the title or because the device is gone
#define k_input_polls              8       // asks for the next report by itself
#define k_input_new_data           0x10    // a report has come since the title looked

// s_polling::flags
#define k_polling_automatic        1       // sets k_input_polls
#define k_polling_out_endpoint     2       // output reports through an endpoint of their own, if the device has one

#pragma pack(push, 1)
struct s_report { byte size; void *initial; };
CHECK_SIZE(s_report, 0x5);

struct s_polling { byte flags; byte in_interval; byte out_interval; byte field_3; };   // the intervals in ms
CHECK_SIZE(s_polling, 0x4);

struct s_input_type               // 0x2c bytes
{
	byte id;                      // 0x0
	byte free_count;              // 0x1
	word unknown_02;
	s_public_type *type;          // 0x4
	s_report *in;                 // 0x8
	s_report *out;                // 0xc
	s_polling *polling;           // 0x10
	void (__stdcall *start)();    // 0x14
	long (__fastcall *open)(s_input *);        // 0x18
	void (__fastcall *close)(s_input *);       // 0x1c
	void (__fastcall *removed)(s_input *);     // 0x20
	void (__fastcall *new_data)(s_input *);    // 0x24
	dword flags;                  // 0x28: INPUT_TYPE_...
};
CHECK_SIZE(s_input_type, 0x2c);

struct s_input_device             // 0x16 bytes
{
	c_node *node;                 // 0x0
	union
	{
		byte flags;               // 0x4: INPUT_DEVICE_...
		struct
		{
			byte unknown_flags : 4;
			byte errors : 4;      // failed polls in a row
		};
	};
	byte interface_number;        // 0x5
	byte in_packet;               // 0x6: size of a packet
	byte out_packet;              // 0x7
	byte in_number;               // 0x8: of the endpoint
	byte out_number;              // 0x9: 0 = none
	byte type_index;              // 0xa
	byte subtype;                 // 0xb
	byte in_size;                 // 0xc
	byte out_size;                // 0xd
	s_input_type *type;           // 0xe
	s_input *input;               // 0x12
};
CHECK_SIZE(s_input_device, 0x16);

struct s_input                    // 0xab bytes: an open input device
{
	s_input_device *device;       // 0x0
	dword field_4;
	dword packet;                 // 0x8
	void *in_endpoint;            // 0xc
	void *out_endpoint;           // 0x10
	byte data[30];                // 0x14
	byte report[2];               // 0x32
	byte report_data[30];         // 0x34
	s_request request;            // 0x52
	s_close_request close_request;    // 0x82
	KEVENT *closed;               // 0x9e
	byte flags;                   // 0xa2: k_input_closed .. k_input_new_data
	s_input_type *type;           // 0xa3
	s_input *next;                // 0xa7
};
CHECK_SIZE(s_input, 0xab);
#pragma pack(pop)

struct s_state                    // what the caller gets of an input device
{
	dword packet;                 // 0x0
	byte data[30];                // 0x4
};
CHECK_SIZE(s_state, 0x24);

struct s_feedback                 // sent to an input device
{
	dword status;                 // 0x0: a Win32 error; ERROR_IO_PENDING until the report is sent
	void *event;                  // 0x4: the caller's handle, or 0
	s_input *input;               // 0x8
	KEVENT *event_object;         // 0xc
	s_request request;            // 0x10
	byte report[2];               // 0x40
	byte data[1];                 // 0x42
};
CHECK_SIZE(s_feedback, 0x44);

// ---- memory units

#define k_memory_unit_slot_count   8       // four controllers with two sockets
#define k_memory_unit_packet       0x40    // size of a packet
#define k_memory_unit_retries      2       // how often a command that failed is sent again
#define k_sector_bytes             0x1000  // what the kernel reads and writes at least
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
#define k_unit_free                4
#define k_unit_gone                (k_unit_removed | k_unit_free)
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
#define k_unit_part_first          0x2000000   // the write begins inside an erase block,
#define k_unit_part_last           0x4000000   // ends inside one,
#define k_unit_part_inside         0x8000000   // or does both in the same one
#define k_unit_parts               (k_unit_part_first | k_unit_part_last | k_unit_part_inside)
#define k_unit_state               0xf0000000  // step of such a write, see memory_unit_disk.cpp

#pragma pack(push, 1)
struct s_unit_slot                // 0xc bytes: two for each port
{
	c_node *node;                 // 0x0
	byte interface_number;        // 0x4
	byte in_number;               // 0x5
	byte out_number;              // 0x6
	byte unknown_07;
	s_unit *unit;                 // 0x8
};
CHECK_SIZE(s_unit_slot, 0xc);

struct s_command                  // the SCSI command in its wrapper: 0x1f bytes (USB mass storage, bulk only)
{
	dword signature;
	dword tag;
	dword length;                 // of the data
	byte flags;                   // 0x80 = the data goes to the console
	byte lun;
	byte size;                    // of the command
	byte code[2];                 // 0xf
	dword address;                // 0x11
	byte unknown_15;
	word count;                   // 0x16
	byte unknown_18[7];
};
CHECK_SIZE(s_command, 0x1f);

struct s_transfer                 // 0x37 bytes: one SCSI command
{
	byte *buffer;                 // 0x0
	dword length;                 // 0x4
	void (__stdcall *done)(s_unit *, long);    // 0x8
	word timeout_10ms;            // 0xc: for the status at the end, in steps of 10 ms
	byte retries;                 // 0xe
	byte direction;               // 0xf: UNIT_DIRECTION_..., perhaps with k_unit_shared_ends
	dword skip_head;              // 0x10: with k_unit_shared_ends: `buffer` is for the bytes from here
	dword skip_tail;              // 0x14: to here
	s_command command;            // 0x18
};
CHECK_SIZE(s_transfer, 0x37);

struct s_command_status           // 0xd bytes: the answer to a command
{
	dword signature;              // 0x0
	dword tag;                    // 0x4
	dword residue;                // 0x8
	byte status;                  // 0xc: 0 good, or one of these
};
CHECK_SIZE(s_command_status, 0xd);
#define k_command_failed           1
#define k_command_out_of_step      2

struct s_unit                     // 0x170 bytes: the extension of a memory unit's device object
{
	DEVICE_OBJECT *device;        // 0x0
	dword index;                  // 0x4
	union
	{
		s_unit_slot *slot;        // 0x8
		s_unit *next;
	};
	dword flags;                  // 0xc: k_unit_unmounting .. k_unit_state
	IRP *irp;                     // 0x10
	dword unknown_14;
	dword head;                   // 0x18: bytes from the start of a write to the end of its first erase block
	dword tail;                   // 0x1c: bytes that it has in its last one. Inside one block: from its end to the end of the block
	void *in_endpoint;           // 0x20
	void *out_endpoint;            // 0x24
	s_transfer transfer;          // 0x28
	s_command_status status;      // 0x5f
	dword moved;                  // 0x6c: bytes requested so far, or the status while the unit is reset
	KTIMER timer;                 // 0x70
	KDPC dpc;                     // 0x98
	dword unknown_b4;
	s_request request;            // 0xb8
	s_transfer_request second_request;    // 0xe8
	s_close_request close_request;    // 0x110
	KEVENT closed;                // 0x12c
	dword unknown_13c;
	DISK_GEOMETRY geometry;       // 0x140
	dword block_shift;            // 0x158: from bytes to the blocks of the SCSI commands
	dword unknown_15c;
	LARGE_INTEGER partition_size; // 0x160
	dword erase_block_bytes;      // 0x168: the unit can write only whole blocks of this size
	dword unknown_16c;
};
CHECK_SIZE(s_unit, 0x170);
#pragma pack(pop)

struct s_io_stack                 // the current stack location of an IRP
{
	byte major;                   // 0x0
	byte minor;
	byte flags;                   // 0x2
	byte control;                 // 0x3
	dword length;                 // 0x4
	dword buffer_offset;          // 0x8
	dword offset;                 // 0xc
	dword offset_high;            // 0x10: or the control code
	DEVICE_OBJECT *device;        // 0x14
};
CHECK_SIZE(s_io_stack, 0x18);
#define STACK(irp) ((s_io_stack *)(irp)->Tail.Overlay.CurrentStackLocation)

// the kernel's own function is not used for this
#define INIT_EVENT(event, type_, state) \
	((event)->Header.Type = (type_), (event)->Header.Size = sizeof(KEVENT) / sizeof(long), (event)->Header.SignalState = (state), \
	InitializeListHead(&(event)->Header.WaitListHead))

struct s_unit_globals
{
	s_unit *free;                 // 0x0
	LIST_ENTRY waiting;           // 0x4: requests that need the shared block
	byte block[0x3000];           // 0xc: the shared block, for what a write has to keep of an erase block
	s_unit_slot *slots;           // 0x300c
};
CHECK_SIZE(s_unit_globals, 0x3010);
extern s_unit_globals g_unit_globals;

// ---- communicators (the headset at a controller)

struct s_media_packet             // 0x18 bytes
{
	byte *data;                   // 0x0
	dword size;                   // 0x4
	dword *bytes_completed;       // 0x8: here the caller sees how much is done; may be 0
	dword *status;                // 0xc
	void *context;                // 0x10
	void *time;                   // 0x14
};
CHECK_SIZE(s_media_packet, 0x18);

struct s_packet_entry : s_media_packet    // 0x1c bytes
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

struct s_voice_transfer           // 0x14 bytes: up to 8 frames in one descriptor
{
	c_communicator *owner;        // 0x0
	s_packet_entry *packet;       // 0x4
	byte *data;                   // 0x8
	dword length;                 // 0xc: bytes of this packet
	byte split;                   // 0x10: goes on in the next packet, uses the block
	signed char phase;            // 0x11: at the first frame
	byte bit;                     // 0x12: in the mask of idle transfers
	byte last;                    // 0x13: ends the packet
};
CHECK_SIZE(s_voice_transfer, 0x14);

struct s_voice_stream             // 0x380 bytes: what an open communicator needs
{
	union
	{
		s_packet_entry *entries;  // 0x0
		s_voice_stream *next;
	};
	s_packet_list waiting;        // 0x4
	s_packet_list free;           // 0xc
	signed char frame_size;       // 0x14: bytes in a millisecond
	signed char period;           // 0x15: one frame in so many has a sample more, 0 = none
	signed char phase;            // 0x16
	byte idle;                    // 0x17: one bit per transfer
	s_voice_transfer transfers[2];    // 0x18
	s_packet_entry *next_packet;  // 0x40: the second packet of a transfer
	byte *next_data;              // 0x44
	dword rest;                   // 0x48: bytes for it
	byte block[0x304];            // 0x4c
	KEVENT closed;                // 0x350
	s_close_request close_request;    // 0x360
	void *endpoint;               // 0x37c
};
CHECK_SIZE(s_voice_stream, 0x380);

// some of c_communicator's flags, for more than one at a time
#define k_communicator_used        2
#define k_communicator_busy        4
#define k_communicator_open        0x20

// @symbol ??_7c_communicator@@6B@ 0x417544
class c_communicator              // 0x1c bytes: one direction of a headset
{
public:
	c_node *node;                 // 0x4
	word packet_size;             // 0x8
	byte number;                  // 0xa: of the endpoint
	union
	{
		byte flags;               // 0xb
		struct
		{
			byte connected : 1;
			byte used : 1;
			byte busy : 1;        // 4: somebody waits for a request
			byte removed : 1;     // 8
			byte input : 1;       // 0x10
			byte open : 1;        // 0x20
			byte closing : 1;     // 0x40
			byte wide : 1;        // 0x80: another subclass, with other rates
		};
	};
	long references;              // 0xc
	void *callback;               // 0x10
	void *context;                // 0x14
	s_voice_stream *stream;       // 0x18

	c_communicator() : node(0), packet_size(0), number(0), flags(0), references(0), callback(0), context(0), stream(0) {}
	virtual dword __stdcall add_reference();
	virtual dword __stdcall release();
	virtual long __stdcall get_info(dword *info);
	virtual long __stdcall get_status(dword *status);
	virtual long __stdcall queue_packet(const s_media_packet *in, const s_media_packet *out);
	virtual long __stdcall do_nothing();
	virtual long __stdcall not_supported();
	long set_rate(byte rate, KIRQL irql);
	long set_option(byte value, KIRQL irql);
	long open_stream(dword count, dword rate);
	void fill_transfers();
	void return_packets();
	void begin_close();
	void close();
};
CHECK_SIZE(c_communicator, 0x1c);
extern c_communicator g_microphones[4];     // from the headset
extern c_communicator g_earphones[4];     // to the headset

// ---- filling a request. SET_TRANSFER is for interrupt and for bulk endpoints

#define SET_OPEN_CONTROL(r) \
	((r)->size = k_request_size_open, (r)->function = k_usb_open_control, (r)->done = 0)
#define SET_OPEN(r, number_, type_, interval_, packet_size_) \
	((r)->size = k_request_size_open, (r)->function = k_usb_open, (r)->done = 0, (r)->open.number = (number_), (r)->open.type = (type_), \
	(r)->open.interval = (interval_), (r)->open.packet_size = (packet_size_))
#define SET_CLOSE_CONTROL(r, done_, context_) \
	((r)->size = sizeof(s_close_request), (r)->function = k_usb_close_control, (r)->done = (done_), (r)->context = (context_))
#define SET_CLOSE(r, endpoint_, done_, context_) \
	((r)->size = sizeof(s_close_request), (r)->function = k_usb_close, (r)->done = (done_), (r)->context = (context_), (r)->endpoint = (endpoint_))
#define SET_STATE(r, endpoint_, state_) \
	((r)->size = k_request_size_state, (r)->function = k_usb_set_state, (r)->done = 0, (r)->endpoint = (endpoint_), (r)->state = (state_))
#define SET_TRANSFER(r, endpoint_, buffer_, length_, direction_, short_ok_, done_, context_) \
	((r)->size = sizeof(s_transfer_request), (r)->function = k_usb_transfer, (r)->done = (done_), (r)->context = (context_), (r)->endpoint = (endpoint_), \
	(r)->buffer = (buffer_), (r)->length = (length_), (r)->direction = (direction_), (r)->short_ok = (short_ok_), (r)->interrupt_delay = 0)
#define SET_CONTROL(r, buffer_, length_, direction_, short_ok_, done_, context_, setup_type_, setup_request_, value_, index_, setup_length_) \
	SET_CONTROL_ON(r, 0, buffer_, length_, direction_, short_ok_, done_, context_, setup_type_, setup_request_, value_, index_, setup_length_)
#define SET_CONTROL_ON(r, endpoint_, buffer_, length_, direction_, short_ok_, done_, context_, setup_type_, setup_request_, value_, index_, setup_length_) \
	((r)->size = sizeof(s_request), (r)->function = k_usb_control, (r)->done = (done_), (r)->context = (context_), (r)->endpoint = (endpoint_), \
	(r)->buffer = (buffer_), (r)->length = (length_), (r)->direction = (direction_), (r)->short_ok = (short_ok_), (r)->interrupt_delay = 0, \
	(r)->setup.type = (setup_type_), (r)->setup.request = (setup_request_), (r)->setup.value = (value_), (r)->setup.index = (index_), \
	(r)->setup.length = (setup_length_))

__forceinline void start_timer(KTIMER *timer, int64 time, KDPC *dpc)
{
	LARGE_INTEGER due;
	due.QuadPart = time;
	KeSetTimer(timer, due, dpc);
}

// The number of a frame in 32 bits. The controller counts only 16. `high` is s_host::frame_high, which ohci_interrupt brings up to
// date each time bit 15 of the count changes. If bit 15 differs in the two, that interrupt is still to come: 0x8000 more.
__forceinline dword whole_frame(dword frame, dword high)
{
	return ((frame & 0x7fff) | high) + ((frame ^ high) & 0x8000);
}

extern c_nodes g_usb_nodes;

void *__stdcall usb_allocate_at_start(dword size, dword tag);
void __stdcall usb_start(dword count, s_preallocation *types);
void __stdcall usb_add_controller(s_resources *resources, dword size);
void __stdcall ohci_allocate_memory(s_pool_need *pool);
void __stdcall ohci_find_controllers();
long __stdcall ohci_start(s_host *host, byte index, s_resources *resources);
void __stdcall ohci_free_descriptor(s_transfer_descriptor *descriptor);
void __fastcall ohci_link_endpoint(s_host *host, s_endpoint *endpoint);
void __fastcall ohci_report_port_changes(s_host *host, s_port_changes *changes);
void __fastcall input_close(s_input *input);
dword __fastcall input_open_at(s_input_type *type, dword port, s_input **input, s_polling *polling);
void __fastcall input_wait_for_request(c_node *node, s_request *request, KEVENT *event);
void __stdcall memory_unit_free(s_unit *unit);

void __fastcall memory_unit_send_command(s_unit *unit);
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
void __fastcall ohci_unlink_endpoint(s_host *host, s_endpoint *endpoint);
long __fastcall ohci_link_periodic_endpoint(s_host *host, s_endpoint *endpoint);
void __fastcall ohci_unlink_periodic_endpoint(s_host *host, s_endpoint *endpoint);
dword __fastcall ohci_current_frame(s_host *host);
long __fastcall ohci_open_isochronous(s_host *host, s_request *request);
long __fastcall ohci_close_isochronous(s_host *host, s_request *request);
long __fastcall ohci_attach_isochronous_buffer(s_host *host, s_request *request);
long __fastcall ohci_start_isochronous(s_host *host, s_request *request);
long __fastcall ohci_stop_isochronous(s_host *host, s_request *request);
long __fastcall ohci_transfer(s_host *host, s_request *request);
void __stdcall usb_root_port_removed(s_host *host, byte port);
void __stdcall usb_root_port_connected(s_host *host, byte port);
void usb_hub_active();
void usb_hub_idle();
void __stdcall usb_hub_disable_before_enumeration(c_node *node);
void __stdcall usb_hub_set_active(s_hub *hub, dword active);
void __stdcall usb_hub_start_timer(dword purpose);
void __stdcall usb_hub_handle_port_changes(c_node *node);
void __stdcall usb_hub_close_control(s_request *request, void *node);
void __stdcall usb_hub_close(c_node *node);
void __stdcall usb_hub_ask_next_port(c_node *node);
void __stdcall usb_hub_port_change_cleared(s_request *request, void *node);
void __fastcall ohci_root_hub_changed(s_host *host);
dword __fastcall ohci_reverse_bits(dword count, dword value);
void __fastcall ohci_link_interval(s_host *host, dword address, byte index);
void __fastcall ohci_follow_sound_clock(s_host *host);
void __fastcall ohci_request_done(s_host *host, s_endpoint *endpoint, s_request *request);
void __fastcall ohci_descriptor_done(s_host *host, s_endpoint *endpoint);
void __fastcall ohci_transfer_failed(s_host *host, s_transfer_descriptor *descriptor);
void __fastcall ohci_transfer_done(s_host *host, s_transfer_descriptor *descriptor);
byte __fastcall ohci_finish_cancelled(s_host *host, dword frame);
void __fastcall ohci_cancel_running(s_host *host, s_endpoint *endpoint);
byte __fastcall ohci_finish_flushed(s_host *host, dword frame);
byte __fastcall ohci_finish_closed(s_host *host, dword frame);
void *__stdcall ohci_take_isochronous_block();
s_transfer_descriptor *__stdcall ohci_take_descriptor(byte tag);
byte __stdcall ohci_take_control_descriptors(word count);
byte __stdcall ohci_take_bulk_descriptors(word count);
dword __fastcall ohci_count_descriptors(s_request *request, s_endpoint *endpoint);
dword __fastcall ohci_next_page_piece(byte **buffer, dword *left, dword *count);
void __fastcall ohci_start_request(s_host *host, s_endpoint *endpoint, s_request *request);
void __fastcall ohci_free_isochronous(s_host *host, s_request *request);
void __fastcall ohci_isochronous_done(s_host *host, s_isochronous_descriptor *descriptor);
void __fastcall ohci_start_interrupt_requests(s_host *host, s_endpoint *endpoint);
void __fastcall ohci_start_bulk_requests(s_host *host);
void __fastcall ohci_start_control_requests(s_host *host);
long __stdcall ohci_dispatch_request(s_host *host, s_request *request);
long __stdcall ohci_cancel_request(s_host *host, s_request *request);
void __stdcall usb_finish_request(s_request *request);
long __stdcall usb_win32_error(long status);
long __stdcall usb_nt_status(long status);
word __stdcall usb_bus_time(word size, byte kind, byte low_speed);
s_driver *__stdcall usb_find_driver(dword kind);
s_input_type *__fastcall input_find_type(byte id, byte *index);
dword __fastcall input_send_feedback(s_input *input, s_feedback *feedback);

void __stdcall input_set_event_when_done(s_request *request, void *event);
dword __stdcall memory_unit_swap_dword(dword value);
void __stdcall memory_unit_start_next_partial_write();
void __fastcall memory_unit_mark_corrupt(s_transfer *transfer);
long __stdcall memory_unit_is_power_of_two_above_one(dword value);
byte __stdcall memory_unit_lowest_bit(dword value);
void __fastcall memory_unit_run_command(s_unit *unit);
void __stdcall memory_unit_start_request(DEVICE_OBJECT *device, IRP *irp);

byte __fastcall usb_take_address(s_controller *controller);
void __fastcall usb_free_address(s_controller *controller, byte address);
void __stdcall usb_port_reset_done(long status, void *node);
void __stdcall usb_detach(c_node *node);
void __stdcall usb_enumerate_next(s_request *request, void *node);
void __stdcall usb_disable_port(s_request *request, void *node);
void __stdcall usb_hub_set_port(c_node *hub, byte port, c_node *node, byte disable);
void __stdcall ohci_reset_root_port(s_host *host, dword port, void (__stdcall *done)(long, void *), void *context);
void __stdcall ohci_disable_root_port(s_host *host, dword port);
void __stdcall input_device_changed(s_public_type *type, dword port, byte connected);

extern s_driver *g_drivers_begin[];   // the drivers of the classes, collected by the linker
extern s_driver *g_drivers_end[];
extern s_input_type *g_input_types_begin[];
extern s_input_type *g_input_types_end[];
extern word g_input_device_count;          // number of input devices
extern word g_input_devices_used;          // how many are used
extern s_input_device *g_input_devices;
extern s_input *g_free_inputs;      // free ones
extern KTIMER g_attach_timer;
extern byte g_more_hubs;
