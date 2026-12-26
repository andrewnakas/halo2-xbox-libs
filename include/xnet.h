// The network library: the stack object, sockets, packets, timers. Used by every file of src/xnet.
#pragma once
#include "xl.h"
#include <xboxkrnl/xboxkrnl.h>

// error codes of the socket interface, and the same as NTSTATUS-like values inside the stack
enum
{
	k_error_access = 0x271d,          // 10013
	k_error_fault = 0x271e,           // 10014
	k_error_invalid = 0x2726,         // 10022
	k_error_would_block = 0x2733,     // 10035
	k_error_not_socket = 0x2736,      // 10038
	k_error_protocol_option = 0x273a, // 10042
	k_error_no_buffers = 0x2747,      // 10055
	k_error_not_connected = 0x2749,   // 10057
	k_error_not_started = 0x276d,     // 10093
	k_error_pending = 0x3e5,          // 997
};
#define NET_ERROR(code) ((long)(0x80070000 | (code)))
#define k_status_pending ((dword)0x800703e5)

inline dword compare_exchange(volatile dword *destination, dword value, dword comparand)
{
	__asm
	{
		mov eax, comparand
		mov ecx, destination
		mov edx, value
		cmpxchg [ecx], edx
	}
}

inline void link_remove(LIST_ENTRY *entry)
{
	LIST_ENTRY *next = entry->Flink;
	LIST_ENTRY *previous = entry->Blink;
	previous->Flink = next;
	next->Blink = previous;
}

inline void link_initialize(LIST_ENTRY *head)
{
	head->Flink = head->Blink = head;
}

struct s_overlapped               // the caller's request block
{
	dword flags;
	dword bytes;                  // 0x4
	dword result_flags;           // 0x8
	dword status;                 // 0xc
	HANDLE event;                 // 0x10
};

struct s_buffer { dword size; char *data; };
struct s_address { short family; word port; dword address; byte zero[8]; };
struct s_fd_set { dword count; dword sockets[64]; };

struct s_receive_request          // 0x1c bytes
{
	KEVENT *event;
	s_overlapped *overlapped;     // 0x4
	dword flags;                  // 0x8
	dword *bytes;                 // 0xc
	char *data;                   // 0x10
	dword size;                   // 0x14
	s_address *address;           // 0x18
};

struct s_send_request             // 0x18 bytes
{
	KEVENT *event;
	s_overlapped *overlapped;     // 0x4
	s_buffer *buffers;            // 0x8
	dword buffer_count;           // 0xc
	dword size;                   // 0x10
	s_address *address;           // 0x14
};

struct c_stack;

// calls back at `time`; kept in a list sorted by time
struct s_timer
{
	s_timer *next;
	s_timer *previous;            // 0x4
	dword time;                   // 0x8
	void (__stdcall *callback)(s_timer *);   // 0xc; called with the stack in ecx
};

struct s_packet                   // the header of every packet buffer
{
	byte *data;                   // 0x0
	word size;                    // 0x4
	word field_6;
	dword flags;                  // 0x8
	s_packet *next;               // 0xc
	void (__stdcall *release)(s_packet *);   // 0x10; called with the stack in ecx
	LIST_ENTRY link;              // 0x14
	byte unknown_1c[8];
	long references;              // 0x24

	byte *function_3d03ea();
	byte *function_3d03fe();
	void function_3d040e(word source, word destination);
	byte *function_3d0501();
	byte *function_3d0542();
	byte *function_3d0821();
};

struct s_packet_list
{
	s_packet *head;
	s_packet *tail;

	void function_3cfe7d(s_packet *packet);
	void function_3cfe92(s_packet *packet);
	s_packet *function_3cfeae();
	void function_3cfec2(s_packet *packet);
	void function_3d057e(s_packet_list *other);
	void function_3d05a7(c_stack *stack);
	void function_3d05c4(c_stack *stack);
};

struct s_port
{
	word value;
	s_port(word port) : value(port) {}
};

enum                              // s_socket::flags
{
	_socket_pooled = 1,           // the memory comes from the stack's own heap
	_socket_stream = 2,
	_socket_raw = 4,
	_socket_send_closed = 8,
	_socket_receive_closed = 0x10,
	_socket_bound = 0x20,
	_socket_connected = 0x40,
};

enum { k_socket_free = '+COS' };  // s_socket::signature

struct s_socket                   // 0x60 bytes, 0xe8 for a stream
{
	s_socket *next;
	s_socket *previous;           // 0x4
	dword signature;              // 0x8: free, in use, closed
	dword flags;                  // 0xc
	KEVENT event;                 // 0x10
	s_receive_request *receive;   // 0x20
	LIST_ENTRY received;          // 0x24
	dword received_size;          // 0x2c
	s_send_request *send;         // 0x30
	LIST_ENTRY sending;           // 0x34
	dword sending_size;           // 0x3c
	NTSTATUS status;              // 0x40
	dword remote_address;         // 0x44
	word remote_port;             // 0x48
	word port;                    // 0x4a
	void *field_4c;               // 0x4c
	long send_timeout;            // 0x50
	long receive_timeout;         // 0x54
	long send_size;               // 0x58
	long receive_size;            // 0x5c
	// streams only
	s_socket *field_60;
	LIST_ENTRY field_64;
	s_timer timer;                // 0x6c
	byte state;                   // 0x7c
	byte field_7d;
	byte field_7e;
	byte field_7f;
	word linger_on;               // 0x80
	word linger_time;             // 0x82
	dword field_84;
	dword field_88;
	dword field_8c;
	dword field_90;
	dword close_time;             // 0x94
	byte unknown_98[0xb4 - 0x98];
	dword field_b4;
	dword field_b8;
	dword field_bc;
	byte unknown_c0[0xcc - 0xc0];
	dword field_cc;
	byte unknown_d0[4];
	dword field_d4;
	dword field_d8;
	dword field_dc;
	byte unknown_e0[8];

	void function_3cd7e7(dword mask, dword bits);

	void set(dword bits) { function_3cd7e7(0xffffffff, bits); }
	void clear(dword bits) { function_3cd7e7(~bits, 0); }
	void change(dword mask, dword bits) { function_3cd7e7(~mask, bits & mask); }
};

struct s_parameters               // 0x4c bytes: the settings of the stack
{
	byte field_4;
	byte field_5;
	byte heap_pages;              // 0x6
	byte field_7;
	byte field_8;
	byte field_9;
	byte max_sockets;             // 0xa
	byte receive_kilobytes;       // 0xb
	byte send_kilobytes;          // 0xc
	byte unknown_0d[0x32 - 0xd];
	byte max_send_kilobytes;      // 0x32
	byte max_receive_kilobytes;   // 0x33
	byte unknown_34[2];
	byte field_36;
	byte field_37;
	byte field_38;
	byte unknown_39[0x50 - 0x39];
};

struct s_heap_block               // 32 bytes units, header 8 bytes
{
	byte unused;
	byte used;                    // 0x1
	word tag;                     // 0x2
	word size;                    // 0x4
	word previous_size;           // 0x6
	LIST_ENTRY link;              // 0x8
};
