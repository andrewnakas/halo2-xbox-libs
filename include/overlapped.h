// The record of a transfer that can go on after the call that started it has returned: OVERLAPPED of Win32. For a transfer of a socket its members mean
// something else than for one of a file.
#pragma once
#include <stddef.h>
#include "layout_checks.h"

typedef struct s_overlapped
{
	// for a file the kernel writes the first two, as its IO_STATUS_BLOCK: so each is as long as an address
	union
	{
		size_t internal;                     // file: how the transfer ends: a status of the kernel, STATUS_PENDING until then
		void *request;                       // socket: what the network library keeps while the transfer waits, an s_receive_request or s_send_request
	};
	union
	{
		size_t internal_high;                // 0x4: file: bytes that were moved
		unsigned long flags;                 // socket result, 0 or MSG_PARTIAL. An immediate stream read keeps the caller flags
	};
	union
	{
		unsigned long offset;                // 0x8: file byte offset, low half
		unsigned long bytes;                 // socket: how many have been received or sent
	};
	union
	{
		unsigned long offset_high;           // 0xc: file: the upper half of the offset
		unsigned long status;                // socket: k_status_pending while it waits, then the result
	};
	void *event;                             // 0x10: set at completion, 0 for none. On files bit 0 suppresses the completion port notice
} s_overlapped;
CHECK_SIZE(s_overlapped, 0x14);
