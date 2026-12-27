// The section XPP: the USB host stack, the input devices and the memory units.
#pragma once
#include <xboxkrnl/xboxkrnl.h>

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

// what a request asks for (s_request::function), ours. Bit 6: may take a while; bit 7: about the control endpoint of a node
#define USB_OPEN                 0x02
#define USB_GET_STATE            0x04
#define USB_SET_STATE            0x05
#define USB_GET_FRAME            0x07
#define USB_OPEN_ISOCHRONOUS     0x09
#define USB_ATTACH_BUFFER        0x0b
#define USB_START                0x0c
#define USB_STOP                 0x0d
#define USB_CONTROL              0x40
#define USB_TRANSFER             0x41
#define USB_CLOSE                0x43
#define USB_FLUSH                0x46
#define USB_CLOSE_ISOCHRONOUS    0x4a
#define USB_OPEN_CONTROL         0x82
#define USB_CLOSE_CONTROL        0xc3

// status of a request, ours. 0xc0000000 | n = the controller's own condition code n (OHCI)
#define USB_PENDING              0x40000000
#define USB_CANCELLING           0x40020000
#define USB_WRONG_LENGTH         0x80000000
#define USB_NO_MEMORY            0x80000100
#define USB_UNKNOWN_FUNCTION     0x80000200
#define USB_NO_SUCH_PORT         0x80000300
#define USB_NOT_SUPPORTED        0x80000400
#define USB_TOO_LONG             0x80000500
#define USB_FAILED               0x80000600
#define USB_DEVICE_GONE          0x80000700
#define USB_NO_BANDWIDTH         0x80000800
#define USB_HALTED               0xc0000004
#define USB_CANCELLED            0xc000000f
#define USB_BAD_FRAME            0xc0000b00
#define USB_RING_FULL            0xc0000d00
#define USB_ALREADY_RUNNING      0xc0000e00
#define USB_NOT_RUNNING          0xc0000f00
#define USB_RING_NOT_FULL        0xc0001000

// types of a node, ours
#define NODE_ROOT                0
#define NODE_HUB                 1
#define NODE_DEVICE              2       // with a driver for the whole device
#define NODE_SINGLE              3       // a device with one interface
#define NODE_COMPOSITE           4       // a device with several interfaces, which are its children
#define NODE_INTERFACE           5
#define NODE_CURRENT             0xfd    // being enumerated
#define NODE_WAITING             0xfe    // in the queue of the enumeration
#define NODE_FREE                0xff

// types of an endpoint (USB)
#define ENDPOINT_CONTROL         0
#define ENDPOINT_ISOCHRONOUS     1
#define ENDPOINT_BULK            2
#define ENDPOINT_INTERRUPT       3

// SCSI commands of the memory units
#define SCSI_READ_CAPACITY       0x25
#define SCSI_READ                0x28
#define SCSI_WRITE               0x2a
#define SCSI_VERIFY              0x2f

// public names of Windows that nxdk's headers lack
#define STATUS_DATA_ERROR              0xc000003e
#define STATUS_DEVICE_NOT_CONNECTED    0xc000009d
#define STATUS_UNRECOGNIZED_VOLUME     0xc000014f
#define STATUS_IO_DEVICE_ERROR         0xc0000185
#define STATUS_REQUEST_ABORTED         0xc0000240
#define ERROR_OUTOFMEMORY              14
#define ERROR_GEN_FAILURE              31
#define ERROR_SHARING_VIOLATION        32
#define ERROR_NOT_SUPPORTED            50
#define ERROR_INVALID_PARAMETER        87
#define ERROR_IO_PENDING               0x3e5
#define ERROR_IO_DEVICE                0x45d
#define ERROR_DEVICE_NOT_CONNECTED     0x48f
#define ERROR_CANCELLED                0x4c7
#define ERROR_NO_SYSTEM_RESOURCES      0x5aa
#define IOCTL_DISK_VERIFY              0x70014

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

struct s_request                  // `size` tells how much of it is used: 0x18, 0x1c, 0x20, 0x28 or 0x30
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
			byte direction;       // 0x1c: 1 out, 2 in
			byte short_ok;        // 0x1d
			byte immediate;       // 0x1e
			byte unknown_1f;
			union
			{
				dword field_20;
				struct
				{
					word locked;  // 0x20: bytes of the buffer that are locked in memory
					word flags;   // 0x22: 1 cancelled, 2 queued, 8 finished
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

struct s_transfer_request         // the first 0x28 bytes, enough for a transfer
{
	byte size;                    // 0x0
	byte function;                // 0x1
	word unknown_02;
	long status;                  // 0x4
	byte unknown_08[0x20];
};

struct s_close_request            // the first 0x1c bytes of a request, enough to close an endpoint
{
	byte size;                    // 0x0
	byte function;                // 0x1
	word unknown_02;
	long status;                  // 0x4
	request_callback done;        // 0x8
	void *context;                // 0xc
	void *endpoint;               // 0x10
	dword unknown_14;
	s_request *next;              // 0x18
};

// ---- what the drivers ask for before the memory of the host stack is allocated

struct s_need                     // 0xa bytes
{
	byte type;                    // 0x0: 0, 1 or 2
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

	void allocate_409463();
};

struct s_preallocation { void *type; dword count; };

// @symbol ??0c_needs@@QAE@KPAUs_preallocation@@@Z 0x40af96
struct c_needs                    // 0xb4 bytes
{
	s_need normal[5];             // 0x0: the four largest, the fifth is overflow
	s_need more[5];               // 0x32
	s_need other[5];              // 0x64
	dword type_count;             // 0x98
	s_preallocation *types;       // 0x9c
	byte node_count;              // 0xa0
	byte most_interfaces;         // the most interfaces a device may have
	s_pool_need pool;             // 0xa4

	c_needs(dword count, s_preallocation *types);
	dword preallocated_count_408d4d(void *type);
	long no_preallocation_408d84();
	void add_need_408d90(s_need *need);
	void sum_needs_408f92();
};

// ---- the tree of hubs, devices and interfaces

struct s_controller
{
	dword index;                  // 0x0
	c_node *root;                 // 0x4
	dword addresses[4];           // 0x8: one bit per used device address
	// the state of the host controller follows at 0x18
};
#define HOST(controller) ((s_host *)((s_controller *)(controller) + 1))

// @symbol ??0c_node@@QAE@XZ 0x40c251
// @symbol ??_H@YGXPAXIHP6EPAX0@Z@Z 0x20670
struct c_node                     // 0x20 bytes
{
	byte type;                    // 0x0: 0 root, 1 hub, 5 interface, 0xfd..0xff in work or free
	byte parent;                  // 0x1: 0x80 = none
	byte child;                   // 0x2
	byte sibling;                 // 0x3
	byte port;                    // 0x4: bit 7 = low speed
	byte address;                 // 0x5
	byte packet_size;             // 0x6
	byte type_index;              // which public type of the driver, 0xff = none
	void *endpoint;               // 0x8: the control endpoint
	s_controller *controller;     // 0xc
	union
	{
		c_node *next;             // 0x10
		s_driver *driver;
	};
	dword slot;                   // 0x14
	union
	{
		LARGE_INTEGER time;       // 0x18
		struct
		{
			dword toggle;         // 0x18
			void *extension;      // 0x1c
		};
	};

	c_node();
	c_node *get_parent_40b0d2();
	c_node *get_child_40b0e9();
	c_node *get_sibling_40b100();
	void cancel_request_40b117(s_request *request);
	void *get_extension_40b12a();
	void *set_extension_40b12e(void *extension);
	byte interface_number_40b13b();
	void set_type_index_40b13f(byte value);
	void *get_interface_descriptor_40b223();
	void *find_endpoint_40b229(byte type, byte in, byte skip);
	dword get_slot_40b29f();
	long open_control_endpoint_40b2a3(s_request *request);
	long close_control_endpoint_40b329(s_request *request);
	c_node *find_child_40b395(byte port);
	void add_child_40b3c6(c_node *child);
	byte remove_child_40b40e(c_node *child);
	void find_slot_40b46a(c_node **path, dword depth);
	long send_request_40b4df(s_request *request);
	void find_slot_behind_hub_40b5c9(c_node **path, dword depth);
	void set_slot_40b60b();
	void device_connected_40c295(byte port, byte value);
	void hub_reset_done_40c4e1(long status, c_node *node);
	void detach_done_40c4e6();
	void device_removed_40c65d(byte port);
	void reset_device_40c6d4();
	void give_up_or_retry_40c719();
	void port_disabled_40c7ad(long status, c_node *node);
	void attach_done_40c8b2(long status);
	void attach_driver_40ca3e(dword kind);
};

#pragma pack(push, 1)
struct s_interface_descriptor
{
	byte length, type, number, alternate, endpoint_count, class_code, subclass, protocol, string;
};

struct s_device_descriptor
{
	byte length, type;
	word version;
	byte class_code, subclass, protocol, packet_size;
};

struct s_configuration
{
	byte length, type;
	word total_length;
	byte interface_count;         // 0x4
	byte value;                   // 0x5
	byte unknown_06[0x4a];
};

struct s_endpoint_descriptor
{
	byte length;
	byte type;
	byte address;
	byte attributes;
	word packet_size;
	byte interval;
};
#pragma pack(pop)

struct c_nodes                    // 0xe8 bytes: all nodes, and the state of the enumeration
{
	byte busy;                    // 0x0
	byte removed;                 // the device was taken out while it is being enumerated
	byte tries;                   // 0x2: how often the current device may still be tried
	byte state;                   // 0x3
	s_request request;            // 0x4
	KDPC dpc;                     // 0x34
	KTIMER timer;                 // 0x50
	byte timer_state;             // 0x78
	byte free;                    // 0x79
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

	void allocate_4090db(dword node_count, dword field);
	c_node *take_node_40aff0();
	void free_node_40c263(c_node *node);
};

// ---- the host controller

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
	byte flags;                   // 0x10: 1 repeats, 2 runs, 4 stops (isochronous), 0x10 being closed, 0x20 paused, 0x40 one frame more
	byte type;                    // 0x11: 0 control, 1 isochronous, 2 bulk, 3 interrupt
	byte interval_index;          // 0x12: its place in the tree of intervals
	byte interval;                // 0x13
	dword address;                // 0x14: of this structure, for the controller
	s_endpoint *next;             // 0x18
	dword frame;                  // 0x1c: when the controller has left it alone
	byte pauses;                  // 0x20
	byte unknown_21;
	word bandwidth;               // 0x22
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
			byte attached;        // 0x25
			byte current;         // 0x26
			byte unknown_27;
			dword next_frame;     // 0x28
			s_isochronous_descriptor *descriptors;    // 0x2c
		};
	};
};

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
			dword direction : 2;  // 0 setup, 1 out, 2 in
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
	byte flags;                   // 0x1c: 2 = last one of the request
	byte length;                  // 0x1d
	byte kind;                    // 0x1e: 1 = has a block for a buffer end, 2 = end of the queue
	byte unknown_1f;
};

struct s_isochronous_buffer       // what the caller hands over
{
	dword count;                  // 0x0: packets
	byte *data;                   // 0x4
	word lengths[8];              // 0x8
	void (__stdcall *done)(void *result, void *context);    // 0x18
	void *context;                // 0x1c
};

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

struct s_port_changes { word changed; word connected; };   // one bit per port of the root hub

struct s_shared                   // what the controller reads and writes in memory
{
	dword periodic[32];           // 0x0: the first endpoint for each of 32 frames
	word frame;                   // 0x80
	word unknown_82;
	dword done_head;              // 0x84
};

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

struct s_interval                 // 0x10 bytes: the endpoints polled every n frames
{
	word unknown_00;
	word own;                     // 0x2: bandwidth of its endpoints
	word below;                   // 0x4: the larger one of its two branches
	word above;                   // 0x6: of the shorter intervals that share its frames
	s_endpoint *first;            // 0x8
	s_endpoint *last;             // 0xc
};

struct s_host                     // 0x4e0 bytes
{
	volatile s_registers *registers;   // 0x0
	dword resource;               // 0x4
	union
	{
		void *hcca;               // 0x8
		s_shared *shared;
	};
	s_interval intervals[64];     // 0xc: a tree, 0 = the root (every frame), 32..63 the leaves
	s_endpoint *control_list;     // 0x40c
	s_endpoint *bulk_list;        // 0x410
	word periodic_limit;          // bandwidth of a frame that polled endpoints may use
	word largest_packet;
	dword frame_high;             // 0x418: continues the 16 bits of the controller
	s_request *control_queue;     // 0x41c
	s_request *control_queue_end; // 0x420
	s_request *bulk_queue;        // 0x424
	s_request *bulk_queue_end;    // 0x428
	s_request *cancelled;         // 0x42c: lists of what waits for the end of the frame
	s_request *flushed;           // 0x430
	s_request *closed;            // 0x434
	dword interrupts;             // 0x438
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
	long clock_offset;            // 0x4d0
	long clock_drift;             // 0x4d4
	dword clock_frame;            // 0x4d8
	dword unknown_4dc;
};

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
extern s_host_globals host_memory_55f000;

// ---- hubs

union s_port_status
{
	dword value;
	struct { word current; word changed; };
};

struct s_hub                      // 0x40 bytes
{
	union
	{
		byte flags;               // 0x0: 1 used, 2 removed, 8 failed, 0x10 active
		struct
		{
			byte unknown_flags : 4;
			byte active : 1;
		};
	};
	byte number;                  // 0x1: of the interrupt endpoint
	byte port_count;              // 0x2
	byte port;                    // 0x3: the one being asked, 0 = the hub itself
	byte waiting;                 // 0x4: ports with changes, one bit each
	byte connected;               // 0x5
	byte errors;                  // 0x6
	byte packet_size;             // 0x7
	s_request request;            // 0x8
	s_port_status status;         // 0x38
	void *endpoint;               // 0x3c
};
extern KTIMER hub_timer_4841e0;
extern s_hub *new_hub_484228;         // a hub that is not needed for long
extern word hub_count_484230;          // number of hubs
extern word hubs_used_484232;          // how many are used
extern s_hub *hubs_484234;

// ---- device drivers

struct s_public_type;

struct s_driver                   // describes one driver of a device or interface class
{
	byte kind;                    // 0x81 = for a device class, 0x82 = for an interface class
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

// ---- input devices

struct s_input;
struct s_input_device;

struct s_public_type { dword current; dword changed; dword previous; };   // one bit per port

#pragma pack(push, 1)
struct s_report { byte size; void *initial; };

struct s_polling { byte flags; byte in_interval; byte out_interval; byte field_3; };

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
	dword flags;                  // 0x28
};

struct s_input_device             // 0x16 bytes
{
	c_node *node;                 // 0x0
	union
	{
		byte flags;               // 0x4: 1 used, 2 removed, 8 ready
		struct
		{
			byte unknown_flags : 4;
			byte errors : 4;      // failed polls in a row
		};
	};
	byte interface_number;        // 0x5
	byte in_packet;               // 0x6
	byte out_packet;              // 0x7
	byte in_number;               // 0x8
	byte out_number;              // 0x9
	byte type_index;              // 0xa
	byte subtype;                 // 0xb
	byte in_size;                 // 0xc
	byte out_size;                // 0xd
	s_input_type *type;           // 0xe
	s_input *input;               // 0x12
};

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
	byte flags;                   // 0xa2: 1 being closed, 2 control endpoint open, 4 closing, 8 polls by itself, 0x10 new data
	s_input_type *type;           // 0xa3
	s_input *next;                // 0xa7
};
#pragma pack(pop)

struct s_state                    // what the caller gets of an input device
{
	dword packet;                 // 0x0
	byte data[30];                // 0x4
};

struct s_feedback                 // sent to an input device
{
	dword status;                 // 0x0
	void *event;                  // 0x4
	s_input *input;               // 0x8
	KEVENT *event_object;         // 0xc
	s_request request;            // 0x10
	byte report[2];               // 0x40
	byte data[1];                 // 0x42
};

// ---- memory units

#pragma pack(push, 1)
struct s_unit_slot                // 0xc bytes: 16 ports with two units each
{
	c_node *node;                 // 0x0
	byte interface_number;        // 0x4
	byte in_number;               // 0x5
	byte out_number;              // 0x6
	byte unknown_07;
	s_unit *unit;                 // 0x8
};

struct s_command                  // the SCSI command in its wrapper: 0x1f bytes
{
	dword signature;
	dword tag;
	dword length;
	byte flags;
	byte lun;
	byte size;
	byte code[2];                 // 0xf
	dword address;                // 0x11
	byte unknown_15;
	word count;                   // 0x16
	byte unknown_18[7];
};

struct s_transfer                 // 0x37 bytes: one SCSI command
{
	byte *buffer;                 // 0x0
	dword length;                 // 0x4
	void (__stdcall *done)(s_unit *, long);    // 0x8
	word timeout;                 // 0xc
	byte retries;                 // 0xe
	byte direction;               // 0xf: 1 in, 2 out; + 4 = the ends go to or come from the shared block
	dword skip_head;              // 0x10
	dword skip_tail;              // 0x14
	s_command command;            // 0x18
};

struct s_command_status           // 0xd bytes: the answer to a command
{
	dword signature;              // 0x0
	dword tag;                    // 0x4
	dword residue;                // 0x8
	byte status;                  // 0xc: 0 good, 1 failed, 2 out of step
};

struct s_unit                     // 0x170 bytes: the extension of a memory unit's device object
{
	DEVICE_OBJECT *device;        // 0x0
	dword index;                  // 0x4
	union
	{
		s_unit_slot *slot;        // 0x8
		s_unit *next;
	};
	dword flags;                  // 0xc: 1 being unmounted, 2 taken out, 4 free
	                              // 0x100 timer runs, 0x200 and 0x400 first and second request under way, 0x800 an error waits for the other one
	                              // 0x1000, 0x2000, 0x4000 step of the recovery after an error
	                              // 0x10000, 0x20000, 0x40000 control, in and out endpoint open, 0x80000 being closed
	                              // 0x2000000, 0x4000000 first and last block not whole, 0x8000000 inside one block
	                              // the high four bits: step of a write with such blocks
	IRP *irp;                     // 0x10
	dword unknown_14;
	dword head;                   // 0x18
	dword tail;                   // 0x1c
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
	dword block_shift;            // 0x158
	dword unknown_15c;
	LARGE_INTEGER partition_size; // 0x160
	dword block_size;             // 0x168
	dword unknown_16c;
};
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
#define STACK(irp) ((s_io_stack *)(irp)->Tail.Overlay.CurrentStackLocation)

// the kernel's own function is not used for this
#define INIT_EVENT(event, type_, state) \
	((event)->Header.Type = (type_), (event)->Header.Size = sizeof(KEVENT) / sizeof(long), (event)->Header.SignalState = (state), \
	InitializeListHead(&(event)->Header.WaitListHead))

struct s_unit_globals
{
	s_unit *free;                 // 0x0
	LIST_ENTRY waiting;           // 0x4: requests that need the shared block
	byte block[0x3000];           // 0xc: the shared block
	s_unit_slot *slots;           // 0x300c
};
extern s_unit_globals unit_globals_480fd8;


// ---- communicators (the headset at a controller)

struct s_media_packet             // 0x18 bytes
{
	byte *data;                   // 0x0
	dword size;                   // 0x4
	dword *done;                  // 0x8
	dword *status;                // 0xc
	void *context;                // 0x10
	void *time;                   // 0x14
};

struct s_packet_entry : s_media_packet    // 0x1c bytes
{
	s_packet_entry *next;         // 0x18
};

struct s_packet_list
{
	s_packet_entry *first;
	s_packet_entry *last;

	void append_41085a(s_packet_entry *entry);
	s_packet_entry *take_first_410876();
};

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
	virtual dword __stdcall add_reference_41058f();
	virtual dword __stdcall release_4112dc();
	virtual long __stdcall get_info_4105ab(dword *info);
	virtual long __stdcall get_status_410603(dword *status);
	virtual long __stdcall queue_packet_410e77(const s_media_packet *in, const s_media_packet *out);
	virtual long __stdcall do_nothing_4105fe();
	virtual long __stdcall not_supported_4105f6();
	long set_rate_410646(byte rate, KIRQL irql);
	long set_option_410755(byte rate, KIRQL irql);
	long open_stream_41088c(dword count, dword rate);
	void fill_transfers_4109de();
	void return_packets_410df6();
	void begin_close_411173();
	void close_4111ce();
};
extern c_communicator microphones_4842b0[4];     // from the headset
extern c_communicator earphones_484320[4];     // to the headset

// ---- filling a request

#define SET_OPEN_CONTROL(r) \
	((r)->size = 0x20, (r)->function = USB_OPEN_CONTROL, (r)->done = 0)
#define SET_OPEN(r, number_, type_, interval_, packet_size_) \
	((r)->size = 0x20, (r)->function = USB_OPEN, (r)->done = 0, (r)->open.number = (number_), (r)->open.type = (type_), \
	(r)->open.interval = (interval_), (r)->open.packet_size = (packet_size_))
#define SET_CLOSE_CONTROL(r, done_, context_) \
	((r)->size = 0x1c, (r)->function = USB_CLOSE_CONTROL, (r)->done = (done_), (r)->context = (context_))
#define SET_CLOSE(r, endpoint_, done_, context_) \
	((r)->size = 0x1c, (r)->function = USB_CLOSE, (r)->done = (done_), (r)->context = (context_), (r)->endpoint = (endpoint_))
#define SET_STATE(r, endpoint_, state_) \
	((r)->size = 0x18, (r)->function = USB_SET_STATE, (r)->done = 0, (r)->endpoint = (endpoint_), (r)->state = (state_))
#define SET_INTERRUPT(r, endpoint_, buffer_, length_, direction_, short_ok_, done_, context_) \
	((r)->size = 0x28, (r)->function = USB_TRANSFER, (r)->done = (done_), (r)->context = (context_), (r)->endpoint = (endpoint_), \
	(r)->buffer = (buffer_), (r)->length = (length_), (r)->direction = (direction_), (r)->short_ok = (short_ok_), (r)->immediate = 0)
#define SET_CONTROL(r, buffer_, length_, direction_, short_ok_, done_, context_, setup_type_, setup_request_, value_, index_, setup_length_) \
	SET_CONTROL_ON(r, 0, buffer_, length_, direction_, short_ok_, done_, context_, setup_type_, setup_request_, value_, index_, setup_length_)
#define SET_CONTROL_ON(r, endpoint_, buffer_, length_, direction_, short_ok_, done_, context_, setup_type_, setup_request_, value_, index_, setup_length_) \
	((r)->size = 0x30, (r)->function = USB_CONTROL, (r)->done = (done_), (r)->context = (context_), (r)->endpoint = (endpoint_), \
	(r)->buffer = (buffer_), (r)->length = (length_), (r)->direction = (direction_), (r)->short_ok = (short_ok_), (r)->immediate = 0, \
	(r)->setup.type = (setup_type_), (r)->setup.request = (setup_request_), (r)->setup.value = (value_), (r)->setup.index = (index_), \
	(r)->setup.length = (setup_length_))

__forceinline void start_timer(KTIMER *timer, int64 time, KDPC *dpc)
{
	LARGE_INTEGER due;
	due.QuadPart = time;
	KeSetTimer(timer, due, dpc);
}

// the controller counts 16 bits; bit 15 tells whether the high part is up to date
__forceinline dword whole_frame(dword frame, dword high)
{
	return ((frame & 0x7fff) | high) + ((frame ^ high) & 0x8000);
}

extern c_nodes usb_nodes_484090;

void *__stdcall allocate_at_start_40c1e9(dword size, dword tag);
void __stdcall start_usb_408c57(dword count, s_preallocation *types);
void __stdcall add_controller_408cd0(s_resources *resources, dword size);
void __stdcall allocate_host_memory_40917e(s_pool_need *pool);
void __stdcall find_controllers_40918a();
long __stdcall start_host_4091cc(s_host *host, byte index, s_resources *resources);
void __stdcall free_descriptor_40ebf0(s_transfer_descriptor *descriptor);
void __fastcall link_endpoint_40ec0d(s_host *host, s_endpoint *endpoint);
void __fastcall report_port_changes_40ea0d(s_host *host, s_port_changes *changes);
void __fastcall close_input_40a85e(s_input *input);
dword __fastcall open_input_at_40abf2(s_input_type *type, dword port, s_input **input, s_polling *polling);
void __fastcall wait_for_request_40a4f7(c_node *node, s_request *request, KEVENT *event);
void __stdcall free_unit_409c2d(s_unit *unit);

void __fastcall send_unit_command_40d465(s_unit *unit);
s_endpoint *__stdcall take_endpoint_40d73c();
long __fastcall open_endpoint_40d74f(s_host *host, s_request *request);
long __fastcall get_endpoint_state_40d8c3(s_host *host, s_request *request);
long __fastcall set_endpoint_state_40d8e4(s_host *host, s_request *request);
void __fastcall unlink_control_request_40d912(s_host *host, s_request *request);
void __fastcall unlink_bulk_request_40d94b(s_host *host, s_request *request);
void __fastcall unlink_interrupt_request_40d984(s_endpoint *endpoint, s_request *request);
void __fastcall cancel_queued_requests_40d9b3(s_host *host, s_endpoint *endpoint);
void __fastcall pause_endpoint_40da29(s_host *host, s_endpoint *endpoint);
long __fastcall close_endpoint_40db58(s_host *host, s_request *request);
long __fastcall flush_endpoint_40dbbf(s_host *host, s_request *request);
void __fastcall unlink_endpoint_40ec4a(s_host *host, s_endpoint *endpoint);
long __fastcall link_periodic_endpoint_40ed27(s_host *host, s_endpoint *endpoint);
void __fastcall unlink_periodic_endpoint_40ef03(s_host *host, s_endpoint *endpoint);
dword __fastcall current_frame_40f112(s_host *host);
long __fastcall open_isochronous_40f878(s_host *host, s_request *request);
long __fastcall close_isochronous_40fa25(s_host *host, s_request *request);
long __fastcall attach_isochronous_buffer_40faf2(s_host *host, s_request *request);
long __fastcall start_isochronous_40fc59(s_host *host, s_request *request);
long __fastcall stop_isochronous_40fd78(s_host *host, s_request *request);
long __fastcall transfer_410422(s_host *host, s_request *request);
void __stdcall root_port_removed_40c79a(s_host *host, byte port);
void __stdcall root_port_connected_40c46a(s_host *host, byte port);
void hub_active_40c45c();
void hub_idle_40c463();
void __stdcall clear_connect_change_40dd7a(c_node *node);
void __stdcall set_hub_active_40ddd7(s_hub *hub, dword active);
void __stdcall start_hub_timer_40de7e(dword step);
void __stdcall handle_port_changes_40dee1(c_node *node);
void __stdcall close_hub_control_40e179(s_request *request, void *node);
void __stdcall close_hub_40e19b(c_node *node);
void __stdcall ask_next_port_40e55b(c_node *node);
void __stdcall port_change_cleared_40e62e(s_request *request, void *node);
void __fastcall root_hub_changed_40eb31(s_host *host);
dword __fastcall reverse_bits_40ec9a(dword count, dword value);
void __fastcall link_interval_40ecb0(s_host *host, dword address, byte index);
void __fastcall follow_sound_clock_40f136(s_host *host);
void __fastcall request_done_40f249(s_host *host, s_endpoint *endpoint, s_request *request);
void __fastcall descriptor_done_40f2c5(s_host *host, s_endpoint *endpoint);
void __fastcall transfer_failed_40f2f7(s_host *host, s_transfer_descriptor *descriptor);
void __fastcall transfer_done_40f3eb(s_host *host, s_transfer_descriptor *descriptor);
byte __fastcall finish_cancelled_40f497(s_host *host, dword frame);
void __fastcall cancel_running_40f599(s_host *host, s_endpoint *endpoint);
byte __fastcall finish_flushed_40f5ef(s_host *host, dword frame);
byte __fastcall finish_closed_40f676(s_host *host, dword frame);
void *__stdcall take_isochronous_block_40f866();
s_transfer_descriptor *__stdcall take_descriptor_40fec2(byte index);
byte __stdcall take_control_descriptors_40fee2(word count);
byte __stdcall take_bulk_descriptors_40ff01(word count);
dword __fastcall count_descriptors_40ff20(s_request *request, s_endpoint *endpoint);
dword __fastcall next_page_piece_40ff52(byte **buffer, dword *left, dword *count);
void __fastcall start_request_40ff8c(s_host *host, s_endpoint *endpoint, s_request *request);
void __fastcall free_isochronous_40fa69(s_host *host, s_request *request);
void __fastcall isochronous_done_40fdd2(s_host *host, s_isochronous_descriptor *descriptor);
void __fastcall start_interrupt_requests_41028a(s_host *host, s_endpoint *endpoint);
void __fastcall start_bulk_requests_4102dd(s_host *host);
void __fastcall start_control_requests_41032a(s_host *host);
long __stdcall dispatch_request_40dc12(s_host *host, s_request *request);
long __stdcall cancel_host_request_40daa1(s_host *host, s_request *request);
void __stdcall finish_request_40b040(s_request *request);
long __stdcall win32_error_40b149(long status);
long __stdcall nt_status_40b1b7(long status);
word __stdcall bus_time_40b054(word size, byte kind, byte low_speed);
s_driver *__stdcall find_driver_40b09d(dword kind);
s_input_type *__fastcall find_input_type_409800(byte id, byte *index);
dword __fastcall send_feedback_40a8f2(s_input *input, s_feedback *feedback);

void __stdcall set_event_when_done_40a4e6(s_request *request, void *event);
dword __stdcall swap_dword_40b656(dword value);
void __stdcall start_next_partial_write_40b710();
void __fastcall mark_corrupt_40b72c(s_transfer *transfer);
long __stdcall is_power_of_two_40b753(dword value);
byte __stdcall lowest_bit_40b76d(dword value);
void __fastcall run_unit_command_40d70e(s_unit *unit);
void __stdcall start_unit_request_40c178(DEVICE_OBJECT *device, IRP *irp);

byte __fastcall take_address_40c3f7(s_controller *controller);
void __fastcall free_address_40c428(s_controller *controller, byte address);
void __stdcall port_reset_done_40c37b(long status, void *node);
void __stdcall detach_40c55c(c_node *node);
void __stdcall enumerate_next_40c5ae(s_request *request, void *node);
void __stdcall disable_port_40c7e0(s_request *request, void *node);
void __stdcall set_hub_port_40e092(c_node *hub, byte port, c_node *node, byte enable);
void __stdcall reset_root_port_40ea9c(s_host *host, dword port, void (__stdcall *done)(long, void *), void *context);
void __stdcall disable_root_port_40eae9(s_host *host, dword port);
void __stdcall device_changed_409862(s_public_type *type, dword port, byte connected);

extern s_driver *drivers_begin_4086d4[];   // the drivers of the classes, collected by the linker
extern s_driver *drivers_end_4086ec[];
extern s_input_type *input_types_begin_4086c4[];
extern s_input_type *input_types_end_4086cc[];
extern word input_device_count_483fe8;          // number of input devices
extern word input_devices_used_483fea;          // how many are used
extern s_input_device *input_devices_483fec;
extern s_input *free_inputs_483ff0;      // free ones
extern KTIMER attach_timer_484040;
extern byte more_hubs_4086f0;
