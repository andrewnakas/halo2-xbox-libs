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

struct s_request;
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
			dword unknown_14;
			s_request *next;      // 0x18
		} close;
		dword state;              // 0x14
		struct                    // a transfer
		{
			dword length;         // 0x14
			void *buffer;         // 0x18
			byte direction;       // 0x1c: 1 out, 2 in
			byte short_ok;        // 0x1d
			byte immediate;       // 0x1e
			byte unknown_1f;
			dword field_20;
			dword field_24;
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
	byte field_2;
	byte field_3;
	byte field_4;
	byte field_5;
	byte field_6;
	byte field_7;
	byte field_8;
	byte field_9;
};
#pragma pack(pop)

struct s_pool_need                // 0x10 bytes
{
	dword field_0;
	dword field_4;
	dword field_8;
	byte field_c;
	byte field_d;
	byte field_e;
	byte unknown_0f;

	void function_409463();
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
	byte field_a1;
	s_pool_need pool;             // 0xa4

	c_needs(dword count, s_preallocation *types);
	dword function_408d4d(void *type);
	long function_408d84();
	void function_408d90(s_need *need);
	void function_408f92();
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
	byte field_7;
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
	c_node *function_40b0d2();
	c_node *function_40b0e9();
	c_node *function_40b100();
	void function_40b117(s_request *request);
	void *function_40b12a();
	void *function_40b12e(void *extension);
	byte function_40b13b();
	void function_40b13f(byte value);
	void *function_40b223();
	void *function_40b229(byte type, byte in, byte skip);
	dword function_40b29f();
	long function_40b2a3(s_request *request);
	long function_40b329(s_request *request);
	c_node *function_40b395(byte port);
	void function_40b3c6(c_node *child);
	byte function_40b40e(c_node *child);
	void function_40b46a(c_node **path, dword depth);
	long function_40b4df(s_request *request);
	void function_40b5c9(c_node **path, dword depth);
	void function_40b60b();
	void function_40c295(byte port, byte value);
	void function_40c4e1(long status, c_node *node);
	void function_40c4e6();
	void function_40c65d(byte port);
	void function_40c6d4();
	void function_40c719();
	void function_40c7ad(long status, c_node *node);
	void function_40c8b2(long status);
	void function_40ca3e(dword kind);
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
	byte field_1;
	byte port;                    // 0x2
	byte state;                   // 0x3
	s_request request;            // 0x4
	KDPC dpc;                     // 0x34
	KTIMER timer;                 // 0x50
	byte timer_state;             // 0x78
	byte free;                    // 0x79
	byte count;                   // 0x7a
	byte field_7b;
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
	dword field_e4;

	void function_4090db(dword node_count, dword field);
	c_node *function_40aff0();
	void function_40c263(c_node *node);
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
	byte field_10;
	byte type;                    // 0x11
	byte unknown_12[2];
	dword address;                // 0x14: of this structure, for the controller
	s_endpoint *next;             // 0x18
	byte unknown_1c[0x14];
};

struct s_transfer_descriptor      // 0x20 bytes
{
	byte unknown_00[0x10];
	dword address;                // 0x10
	byte unknown_14[0xc];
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

struct s_port_changes { word current; word changed; };   // one bit per port of the root hub

struct s_host                     // 0x4e0 bytes
{
	volatile s_registers *registers;   // 0x0
	dword resource;               // 0x4
	void *hcca;                   // 0x8
	byte unknown_00c[0x414 - 0xc];
	word field_414;
	word field_416;
	byte unknown_418[0x440 - 0x418];
	KDPC interrupt_dpc;           // 0x440
	dword index;                  // 0x45c
	byte port_count;              // 0x460
	byte unknown_461[0x478 - 0x461];
	KTIMER port_timer;            // 0x478
	KDPC port_dpc;                // 0x4a0
	byte unknown_4bc[4];
	HAL_SHUTDOWN_REGISTRATION shutdown;   // 0x4c0
	byte unknown_4d0[0x10];
};

// ---- device drivers

struct s_public_type;

struct s_driver                   // describes one driver of a device or interface class
{
	byte field_0;
	byte class_code;              // 0x1
	byte field_2;
	byte field_3;
	void (__stdcall *start)(c_needs *);    // 0x4
	void (__stdcall *attach)(c_node *);    // 0x8
	void (__stdcall *detach)(c_node *);    // 0xc
	dword field_10;
	union
	{
		void *field_14;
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
	byte direction;               // 0xf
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
	dword flags;                  // 0xc: high four bits = step of a write with partial blocks
	IRP *irp;                     // 0x10
	dword unknown_14;
	dword head;                   // 0x18
	dword tail;                   // 0x1c
	void *out_endpoint;           // 0x20
	void *in_endpoint;            // 0x24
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
extern s_unit_globals data_480fd8;


// ---- filling a request

#define SET_OPEN_CONTROL(r) \
	((r)->size = 0x20, (r)->function = 0x82, (r)->done = 0)
#define SET_OPEN(r, number_, type_, interval_, packet_size_) \
	((r)->size = 0x20, (r)->function = 2, (r)->done = 0, (r)->open.number = (number_), (r)->open.type = (type_), \
	(r)->open.interval = (interval_), (r)->open.packet_size = (packet_size_))
#define SET_CLOSE_CONTROL(r, done_, context_) \
	((r)->size = 0x1c, (r)->function = 0xc3, (r)->done = (done_), (r)->context = (context_))
#define SET_CLOSE(r, endpoint_, done_, context_) \
	((r)->size = 0x1c, (r)->function = 0x43, (r)->done = (done_), (r)->context = (context_), (r)->endpoint = (endpoint_))
#define SET_STATE(r, endpoint_, state_) \
	((r)->size = 0x18, (r)->function = 5, (r)->done = 0, (r)->endpoint = (endpoint_), (r)->state = (state_))
#define SET_INTERRUPT(r, endpoint_, buffer_, length_, direction_, short_ok_, done_, context_) \
	((r)->size = 0x28, (r)->function = 0x41, (r)->done = (done_), (r)->context = (context_), (r)->endpoint = (endpoint_), \
	(r)->buffer = (buffer_), (r)->length = (length_), (r)->direction = (direction_), (r)->short_ok = (short_ok_), (r)->immediate = 0)
#define SET_CONTROL(r, buffer_, length_, direction_, short_ok_, done_, context_, setup_type_, setup_request_, value_, index_, setup_length_) \
	SET_CONTROL_ON(r, 0, buffer_, length_, direction_, short_ok_, done_, context_, setup_type_, setup_request_, value_, index_, setup_length_)
#define SET_CONTROL_ON(r, endpoint_, buffer_, length_, direction_, short_ok_, done_, context_, setup_type_, setup_request_, value_, index_, setup_length_) \
	((r)->size = 0x30, (r)->function = 0x40, (r)->done = (done_), (r)->context = (context_), (r)->endpoint = (endpoint_), \
	(r)->buffer = (buffer_), (r)->length = (length_), (r)->direction = (direction_), (r)->short_ok = (short_ok_), (r)->immediate = 0, \
	(r)->setup.type = (setup_type_), (r)->setup.request = (setup_request_), (r)->setup.value = (value_), (r)->setup.index = (index_), \
	(r)->setup.length = (setup_length_))

__forceinline void start_timer(KTIMER *timer, int64 time, KDPC *dpc)
{
	LARGE_INTEGER due;
	due.QuadPart = time;
	KeSetTimer(timer, due, dpc);
}

extern c_nodes data_484090;

void *__stdcall function_40c1e9(dword size, dword tag);
void __stdcall function_408c57(dword count, s_preallocation *types);
void __stdcall function_408cd0(s_resources *resources, dword size);
void __stdcall function_40917e(s_pool_need *pool);
void __stdcall function_40918a();
long __stdcall function_4091cc(s_host *host, byte index, s_resources *resources);
s_endpoint *__stdcall function_40d73c();
void __stdcall function_40ebf0(s_transfer_descriptor *descriptor);
void __fastcall function_40ec0d(s_host *host, s_endpoint *endpoint);
void __fastcall function_40ea0d(s_host *host, s_port_changes *changes);
void __fastcall function_40a85e(s_input *input);
dword __fastcall function_40abf2(s_input_type *type, dword port, s_input **input, s_polling *polling);
void __fastcall function_40a4f7(c_node *node, s_request *request, KEVENT *event);
void __stdcall function_409c2d(s_unit *unit);

long __stdcall function_40dc12(s_host *host, s_request *request);
void __stdcall function_40daa1(s_host *host, s_request *request);
void __stdcall function_40b040(s_request *request);
long __stdcall function_40b149(long status);
long __stdcall function_40b1b7(long status);
word __stdcall function_40b054(word size, byte kind, byte low_speed);
s_driver *__stdcall function_40b09d(dword kind);
s_input_type *__fastcall function_409800(byte id, byte *index);
dword __fastcall function_40a8f2(s_input *input, s_feedback *feedback);

void __stdcall function_40a4e6(s_request *request, void *event);
dword __stdcall function_40b656(dword value);
void __stdcall function_40b710();
void __fastcall function_40b72c(s_transfer *transfer);
long __stdcall function_40b753(dword value);
byte __stdcall function_40b76d(dword value);
void __fastcall function_40d70e(s_unit *unit);
void __stdcall function_40c178(DEVICE_OBJECT *device, IRP *irp);

byte __fastcall function_40c3f7(s_controller *controller);
void __fastcall function_40c428(s_controller *controller, byte address);
void __stdcall function_40c37b(long status, void *node);
void __stdcall function_40c55c(c_node *node);
void __stdcall function_40c5ae(s_request *request, void *node);
void __stdcall function_40c7e0(s_request *request, void *node);
void __stdcall function_40e092(c_node *hub, dword port, c_node *node, byte enable);
void __stdcall function_40ea9c(s_host *host, dword port, void (__stdcall *done)(long, void *), void *context);
void __stdcall function_40eae9(s_host *host, dword port);
void __stdcall function_409862(s_public_type *type, dword port, byte connected);

extern s_driver *data_4086d4[];   // the drivers of the classes, collected by the linker
extern s_driver *data_4086ec[];
extern s_input_type *data_4086c4[];
extern s_input_type *data_4086cc[];
extern word data_483fe8;          // number of input devices
extern word data_483fea;          // how many are used
extern s_input_device *data_483fec;
extern s_input *data_483ff0;      // free ones
extern KTIMER data_484040;
extern byte data_4086f0;
